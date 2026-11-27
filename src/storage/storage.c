#include "storage.h"
#include "opendatacore.h"

static bool db_decrypt_checkpoint(Database *db,
                                   const char *path,
                                   char decrypted[MAX_FILENAME_LEN]);
static bool db_unpage_checkpoint(Database *db,
                                 const char *path,
                                 char unpacked[MAX_FILENAME_LEN]);

static OpenDataFile *stdio_vfs_open(void *context,
                                    const char *path,
                                    const char *mode) {
    (void)context;
    return (OpenDataFile *)fopen(path, mode);
}

static size_t stdio_vfs_read(void *context, OpenDataFile *file,
                             void *buffer, size_t size) {
    (void)context;
    return fread(buffer, 1, size, (FILE *)file);
}

static size_t stdio_vfs_write(void *context, OpenDataFile *file,
                              const void *buffer, size_t size) {
    (void)context;
    return fwrite(buffer, 1, size, (FILE *)file);
}

static bool stdio_vfs_seek(void *context, OpenDataFile *file,
                           int64_t offset, int origin) {
    (void)context;
#if defined(_WIN32) || defined(_WIN64)
    return _fseeki64((FILE *)file, offset, origin) == 0;
#else
    return fseeko((FILE *)file, (off_t)offset, origin) == 0;
#endif
}

static int64_t stdio_vfs_tell(void *context, OpenDataFile *file) {
    (void)context;
#if defined(_WIN32) || defined(_WIN64)
    return (int64_t)_ftelli64((FILE *)file);
#else
    return (int64_t)ftello((FILE *)file);
#endif
}

static bool stdio_vfs_sync(void *context, OpenDataFile *file) {
    (void)context;
    return fflush((FILE *)file) == 0 &&
#if defined(_WIN32) || defined(_WIN64)
           FlushFileBuffers((HANDLE)_get_osfhandle(_fileno((FILE *)file))) != 0;
#else
           fsync(fileno((FILE *)file)) == 0;
#endif
}

static bool stdio_vfs_close(void *context, OpenDataFile *file) {
    (void)context;
    return fclose((FILE *)file) == 0;
}

static bool stdio_vfs_remove(void *context, const char *path) {
    (void)context;
    return remove(path) == 0;
}

static bool stdio_vfs_replace(void *context,
                              const char *temporary,
                              const char *destination) {
    (void)context;
    return db_replace_file(temporary, destination);
}

static bool stdio_vfs_lock(void *context, const char *path, bool exclusive) {
    (void)context;
    (void)path;
    (void)exclusive;
    return true;
}

static bool stdio_vfs_unlock(void *context, const char *path) {
    (void)context;
    (void)path;
    return true;
}

static const InternalVfs stdio_vfs = {
    sizeof(InternalVfs), OPENDATACORE_VFS_ABI_VERSION, 31u,
    stdio_vfs_open, stdio_vfs_read, stdio_vfs_write, stdio_vfs_seek,
    stdio_vfs_tell, stdio_vfs_sync, stdio_vfs_close, stdio_vfs_remove,
    stdio_vfs_replace, stdio_vfs_lock, stdio_vfs_unlock, NULL
};

static const InternalVfs *database_vfs(const Database *db) {
    return db != NULL && db->vfs != NULL ? db->vfs : &stdio_vfs;
}

OpenDataFile *od_file_open(Database *db, const char *path, const char *mode) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->open(vfs->context, path, mode);
}

size_t od_file_read(Database *db, OpenDataFile *file,
                    void *buffer, size_t size) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->read(vfs->context, file, buffer, size);
}

size_t od_file_write(Database *db, OpenDataFile *file,
                     const void *buffer, size_t size) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->write(vfs->context, file, buffer, size);
}

bool od_file_sync(Database *db, OpenDataFile *file) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->sync(vfs->context, file);
}

bool db_sync_file(Database *db, OpenDataFile *file) {
    if (db != NULL && db->sync_mode == OPENDATA_SYNC_OFF) {
        return true;
    }
    if (!od_file_sync(db, file)) {
        od_set_error(db, OD_ERROR_IO, "File synchronization failed.");
        return false;
    }
    return true;
}

bool od_file_close(Database *db, OpenDataFile *file) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->close(vfs->context, file);
}

bool od_file_seek(Database *db, OpenDataFile *file,
                  int64_t offset, int origin) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->seek(vfs->context, file, offset, origin);
}

int64_t od_file_tell(Database *db, OpenDataFile *file) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->tell(vfs->context, file);
}

bool od_file_remove(Database *db, const char *path) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->remove(vfs->context, path);
}

bool od_file_replace(Database *db,
                     const char *temporary,
                     const char *destination) {
    const InternalVfs *vfs = database_vfs(db);
    return vfs->replace(vfs->context, temporary, destination);
}
bool db_lock_path(char out[MAX_FILENAME_LEN], const char *filename) {
    int length = snprintf(out, MAX_FILENAME_LEN, "%s.lock", filename);
    return length >= 0 && (size_t)length < MAX_FILENAME_LEN;
}

bool db_acquire_lock(Database *db) {
#if defined(__EMSCRIPTEN__)
    db->lock_held = true;
    return true;
#else
    if (db->lock_held) {
        return true;
    }
    if (db->vfs != NULL) {
        if (db->vfs->lock == NULL) {
            od_set_error(db, OD_ERROR_LOCKED,
                         "VFS does not provide process locking.");
            return false;
        }
        if (!db->vfs->lock(db->vfs->context,
                            db->filename, true)) {
            od_set_error(db, OD_ERROR_LOCKED,
                         "Custom VFS lock failed.");
            return false;
        }
        db->lock_held = true;
        return true;
    }

    char lock_path[MAX_FILENAME_LEN];
    if (!db_lock_path(lock_path, db->filename)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Database filename is too long for a lock file.");
        return false;
    }

#if defined(_WIN32) || defined(_WIN64)
    HANDLE handle = CreateFileA(lock_path, GENERIC_READ | GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        od_set_error(db, OD_ERROR_IO,
                     "Unable to open database lock file.");
        return false;
    }
    OVERLAPPED overlapped = {0};
    if (LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
                   0, 1, 0, &overlapped) == 0) {
        od_set_error(db, OD_ERROR_LOCKED,
                     "Database is already open by another process.");
        CloseHandle(handle);
        return false;
    }
    db->lock_handle = handle;
#else
    int descriptor = open(lock_path, O_CREAT | O_RDWR, 0600);
    if (descriptor < 0) {
        od_set_error(db, OD_ERROR_IO,
                     "Unable to open database lock file.");
        return false;
    }
    if (flock(descriptor, LOCK_EX | LOCK_NB) != 0) {
        od_set_error(db, OD_ERROR_LOCKED,
                     "Database is already open by another process.");
        close(descriptor);
        return false;
    }
    db->lock_fd = descriptor;
#endif
    db->lock_held = true;
    return true;
#endif
}

void db_release_lock(Database *db) {
#if defined(__EMSCRIPTEN__)
    db->lock_held = false;
    return;
#else
    if (!db->lock_held) {
        return;
    }
    if (db->vfs != NULL) {
        if (db->vfs->unlock != NULL) {
            db->vfs->unlock(db->vfs->context, db->filename);
        }
        db->lock_held = false;
        return;
    }
#if defined(_WIN32) || defined(_WIN64)
    OVERLAPPED overlapped = {0};
    UnlockFileEx(db->lock_handle, 0, 1, 0, &overlapped);
    CloseHandle(db->lock_handle);
    db->lock_handle = INVALID_HANDLE_VALUE;
#else
    flock(db->lock_fd, LOCK_UN);
    close(db->lock_fd);
    db->lock_fd = -1;
#endif
    db->lock_held = false;
#endif
}

void table_release_rows(Table *table) {
    for (uint32_t i = 0; i < table->chunk_count; i++) {
        RowChunk *chunk = table->row_chunks[i];
        if (chunk != NULL && --chunk->references == 0) {
            for (uint32_t row = 0; row < ROWS_PER_CHUNK; row++) {
                CellValue *cell = (CellValue *)(chunk->data +
                    (size_t)row * table->row_size);
                for (uint32_t column = 0;
                     column < table->column_count; column++) {
                    if (table->columns[column].generated != GENERATED_VIRTUAL) {
                        cell_release(table->owner,
                            cell + table->columns[column].offset /
                                   sizeof(CellValue));
                    }
                }
            }
            od_free(table->owner, chunk->data,
                    (size_t)ROWS_PER_CHUNK * table->row_size);
            od_free(table->owner, chunk, sizeof(*chunk));
        }
    }
    od_free(table->owner, table->row_chunks,
            (size_t)table->chunk_capacity * sizeof(*table->row_chunks));
    table->row_chunks = NULL;
    table->chunk_count = 0;
    table->chunk_capacity = 0;
}

void table_destroy(Table *table) {
    if (table == NULL) {
        return;
    }
    table_release_rows(table);
    fts_destroy_index(table->fts_index);
    rtree_destroy_index(table->rtree_index);
    od_free(table->owner, table, sizeof(*table));
}

void db_destroy(Database *db) {
    if (db == NULL) {
        return;
    }
    if (db->transaction != NULL) {
        Transaction *transaction = db->transaction;
        db->transaction = NULL;
        transaction_destroy(transaction);
    }
    for (uint32_t i = 0; i < db->extension_count; i++) {
        OpenDataExtension *extension = &db->extensions[i];
        if (extension->shutdown != NULL) {
            extension->shutdown();
        }
#if defined(_WIN32) || defined(_WIN64)
        if (extension->library_handle != NULL) {
            FreeLibrary((HMODULE)extension->library_handle);
        }
#elif !defined(__EMSCRIPTEN__)
        if (extension->library_handle != NULL) {
            dlclose(extension->library_handle);
        }
#endif
    }
    for (uint32_t i = 0; i < MAX_TABLES; i++) {
        table_destroy(db->tables[i]);
        db->tables[i] = NULL;
    }
    db_release_lock(db);
    if (db->synchronization_initialized) {
#if !defined(_WIN32) && !defined(_WIN64) && OPENDATA_THREADSAFE
        pthread_rwlock_destroy(&db->read_write_lock);
#endif
        db->synchronization_initialized = false;
    }
    memset(db, 0, sizeof(*db));
#if defined(_WIN32) || defined(_WIN64)
    db->lock_handle = INVALID_HANDLE_VALUE;
#elif OPENDATA_THREADSAFE
    db->lock_fd = -1;
#endif
}

bool db_init_synchronization(Database *db) {
    if (db->synchronization_initialized) {
        return true;
    }
#if defined(_WIN32) || defined(_WIN64)
    InitializeSRWLock(&db->read_write_lock);
    db->synchronization_initialized = true;
    return true;
#else
#if OPENDATA_THREADSAFE
    if (pthread_rwlock_init(&db->read_write_lock, NULL) != 0) {
        return false;
    }
#endif
    db->synchronization_initialized = true;
    return true;
#endif
}

bool db_read_lock(Database *db) {
#if !defined(_WIN32) && !defined(_WIN64) && !OPENDATA_THREADSAFE
    (void)db;
    return true;
#else
#if defined(_WIN32) || defined(_WIN64)
    AcquireSRWLockShared(&db->read_write_lock);
    return true;
#else
    return pthread_rwlock_rdlock(&db->read_write_lock) == 0;
#endif
#endif
}

bool db_write_lock(Database *db) {
#if !defined(_WIN32) && !defined(_WIN64) && !OPENDATA_THREADSAFE
    (void)db;
    return true;
#else
#if defined(_WIN32) || defined(_WIN64)
    AcquireSRWLockExclusive(&db->read_write_lock);
    return true;
#else
    return pthread_rwlock_wrlock(&db->read_write_lock) == 0;
#endif
#endif
}

void db_unlock_read(Database *db) {
#if !defined(_WIN32) && !defined(_WIN64) && !OPENDATA_THREADSAFE
    (void)db;
#else
#if defined(_WIN32) || defined(_WIN64)
    ReleaseSRWLockShared(&db->read_write_lock);
#else
    pthread_rwlock_unlock(&db->read_write_lock);
#endif
#endif
}

void db_unlock_write(Database *db) {
#if !defined(_WIN32) && !defined(_WIN64) && !OPENDATA_THREADSAFE
    (void)db;
#else
#if defined(_WIN32) || defined(_WIN64)
    ReleaseSRWLockExclusive(&db->read_write_lock);
#else
    pthread_rwlock_unlock(&db->read_write_lock);
#endif
#endif
}

Table *db_find_table(Database *db, const char *name) {
    for (uint32_t i = 0; i < db->table_count; i++) {
        if (db->tables[i] != NULL &&
            safe_strcasecmp(db->tables[i]->name, name) == 0) {
            return db->tables[i];
        }
    }
    return NULL;
}

int table_find_column(const Table *table, const char *name) {
    for (uint32_t i = 0; i < table->column_count; i++) {
        if (safe_strcasecmp(table->columns[i].name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

bool table_configure_layout(Table *table) {
    uint32_t offset = 0;
    for (uint32_t i = 0; i < table->column_count; i++) {
        ColumnDef *column = &table->columns[i];
        if (column->generated == GENERATED_VIRTUAL) {
            column->offset = 0;
            continue;
        }
        column->offset = (uint16_t)offset;
        uint32_t width = (uint32_t)sizeof(CellValue);
        if (offset > UINT32_MAX - width) {
            return false;
        }
        offset += width;
    }
    table->row_size = offset;
    return offset > 0;
}

bool table_reserve_rows(Table *table, uint32_t minimum_capacity) {
    if (minimum_capacity == 0) {
        return true;
    }
    if (minimum_capacity > MAX_ROWS) {
        return false;
    }

    uint32_t required_chunks =
        1 + (minimum_capacity - 1) / ROWS_PER_CHUNK;
    if (required_chunks > table->chunk_capacity) {
        uint32_t new_capacity = table->chunk_capacity == 0 ? 16 :
                                table->chunk_capacity;
        while (new_capacity < required_chunks) {
            if (new_capacity > MAX_ROWS / ROWS_PER_CHUNK / 2) {
                new_capacity = MAX_ROWS / ROWS_PER_CHUNK;
                break;
            }
            new_capacity *= 2;
        }
        RowChunk **chunks = od_realloc(
            table->owner, table->row_chunks,
            (size_t)table->chunk_capacity * sizeof(*chunks),
            (size_t)new_capacity * sizeof(*chunks));
        if (chunks == NULL) {
            return false;
        }
        table->row_chunks = chunks;
        table->chunk_capacity = new_capacity;
    }

    while (table->chunk_count < required_chunks) {
        if (table->row_size == 0 || table->row_size > UINT32_MAX / ROWS_PER_CHUNK) {
            return false;
        }
        RowChunk *chunk = od_calloc(table->owner, 1, sizeof(*chunk));
        if (chunk == NULL ||
            (chunk->data = od_calloc(table->owner, ROWS_PER_CHUNK,
                                    table->row_size)) == NULL) {
            od_free(table->owner, chunk, sizeof(*chunk));
            return false;
        }
        chunk->references = 1;
        table->row_chunks[table->chunk_count++] = chunk;
    }
    return true;
}

unsigned char *table_row_data(Table *table, uint32_t index) {
    return table->row_chunks[index / ROWS_PER_CHUNK]->data +
           (size_t)(index % ROWS_PER_CHUNK) * table->row_size;
}

const unsigned char *table_row_data_const(const Table *table,
                                                 uint32_t index) {
    return table->row_chunks[index / ROWS_PER_CHUNK]->data +
           (size_t)(index % ROWS_PER_CHUNK) * table->row_size;
}

void table_clear_row(Table *table, uint32_t index) {
    unsigned char *row = table_row_data(table, index);
    for (uint32_t column = 0; column < table->column_count; column++) {
        if (table->columns[column].generated != GENERATED_VIRTUAL) {
            cell_release(table->owner,
                         (CellValue *)(row + table->columns[column].offset));
        }
    }
    memset(row, 0, table->row_size);
}

bool cell_is_number(const CellValue *value) {
    return value->type == VALUE_INTEGER || value->type == VALUE_REAL;
}

static bool cell_is_variable(const CellValue *value) {
    return value != NULL &&
           (value->type == VALUE_TEXT || value->type == VALUE_BLOB ||
            value->type == VALUE_JSON || value->type == VALUE_JSONB);
}

static ValuePayload *cell_payload(const CellValue *value) {
    if (!cell_is_variable(value) || value->data.blob_val == NULL) {
        return NULL;
    }
    return (ValuePayload *)((unsigned char *)value->data.blob_val -
                            offsetof(ValuePayload, bytes));
}

bool cell_set_bytes(Database *db, CellValue *value, ValueType type,
                    const void *data, size_t length) {
    if (value == NULL || data == NULL ||
        length > MAX_VALUE_LEN ||
        (type != VALUE_TEXT && type != VALUE_BLOB &&
         type != VALUE_JSON && type != VALUE_JSONB)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Scalar value length is invalid.");
        return false;
    }
    size_t allocation_size = sizeof(ValuePayload) + length + 1;
    if (allocation_size > UINT32_MAX) {
        return false;
    }
    ValuePayload *payload = od_malloc(db, allocation_size);
    if (payload == NULL) {
        return false;
    }
    payload->references = 1;
    payload->allocation_size = (uint32_t)allocation_size;
    payload->payload_size = length;
    memcpy(payload->bytes, data, length);
    payload->bytes[length] = 0;
    memset(value, 0, sizeof(*value));
    value->type = type;
    value->length = (uint32_t)length;
    value->data.blob_val = payload->bytes;
    return true;
}

void cell_retain(CellValue *value) {
    ValuePayload *payload = cell_payload(value);
    if (payload != NULL && payload->references != UINT32_MAX) {
        payload->references++;
    }
}

void cell_release(Database *db, CellValue *value) {
    ValuePayload *payload = cell_payload(value);
    if (payload == NULL) {
        return;
    }
    if (--payload->references == 0) {
        od_free(db, payload, payload->allocation_size);
    }
    memset(value, 0, sizeof(*value));
}

void row_release(Database *db, Row *row) {
    if (row == NULL) {
        return;
    }
    for (uint32_t i = 0; i < MAX_COLUMNS; i++) {
        cell_release(db, &row->cells[i]);
    }
}

double cell_number(const CellValue *value) {
    return value->type == VALUE_INTEGER ?
           (double)value->data.int_val : value->data.real_val;
}



bool evaluate_generated(const Table *table,
                               uint32_t row,
                               const ColumnDef *column,
                               CellValue *out) {
    int source = table_find_column(table, column->expression_source);
    if (source < 0) {
        return false;
    }
    CellValue left;
    CellValue right;
    if (!table_get_value(table, row, (uint32_t)source, &left)) {
        return false;
    }
    if (left.type == VALUE_NULL) {
        memset(out, 0, sizeof(*out));
        return true;
    }
    if (column->expression_uses_literal) {
        memset(&right, 0, sizeof(right));
        right.type = VALUE_INTEGER;
        right.data.int_val = column->expression_literal;
    } else {
        int other = table_find_column(table, column->expression_other);
        if (other < 0 ||
            !table_get_value(table, row, (uint32_t)other, &right)) {
            return false;
        }
    }
    if (right.type == VALUE_NULL) {
        memset(out, 0, sizeof(*out));
        return true;
    }
    if (column->expression_operator == '\0') {
        *out = left;
        return true;
    }
    if (!cell_is_number(&left) || !cell_is_number(&right)) {
        return false;
    }
    double result;
    switch (column->expression_operator) {
        case '+': result = cell_number(&left) + cell_number(&right); break;
        case '-': result = cell_number(&left) - cell_number(&right); break;
        case '*': result = cell_number(&left) * cell_number(&right); break;
        case '/':
            if (cell_number(&right) == 0.0) {
                memset(out, 0, sizeof(*out));
                return true;
            }
            result = cell_number(&left) / cell_number(&right);
            break;
        default: return false;
    }
    memset(out, 0, sizeof(*out));
    if (left.type == VALUE_INTEGER && right.type == VALUE_INTEGER &&
        column->expression_operator != '/') {
        out->type = VALUE_INTEGER;
        if (result < INT32_MIN || result > INT32_MAX) {
            out->type = VALUE_REAL;
            out->data.real_val = result;
        } else {
            out->data.int_val = (int32_t)result;
        }
    } else {
        out->type = VALUE_REAL;
        out->data.real_val = result;
    }
    return true;
}

bool table_get_value(const Table *table,
                            uint32_t row,
                            uint32_t column,
                            CellValue *out) {
    const ColumnDef *definition = &table->columns[column];
    if (definition->generated == GENERATED_VIRTUAL) {
        return evaluate_generated(table, row, definition, out);
    }
    memcpy(out,
           table_row_data_const(table, row) + definition->offset,
           sizeof(*out));
    return true;
}

int32_t table_get_int(const Table *table, uint32_t row, uint32_t column) {
    CellValue value;
    table_get_value(table, row, column, &value);
    return value.type == VALUE_INTEGER ? value.data.int_val : 0;
}

Table *table_clone_cow(const Table *source) {
    Table *copy = od_calloc(source->owner, 1, sizeof(*copy));
    if (copy == NULL) {
        return NULL;
    }
    *copy = *source;
    copy->fts_index = NULL;
    copy->rtree_index = NULL;
    copy->row_chunks = od_calloc(copy->owner, copy->chunk_count,
                                 sizeof(*copy->row_chunks));
    if (copy->chunk_count > 0 && copy->row_chunks == NULL) {
        od_free(copy->owner, copy, sizeof(*copy));
        return NULL;
    }
    for (uint32_t i = 0; i < copy->chunk_count; i++) {
        copy->row_chunks[i] = source->row_chunks[i];
        copy->row_chunks[i]->references++;
    }
    return copy;
}

bool db_clone_cow(const Database *source, Database *destination) {
    memset(destination, 0, sizeof(*destination));
    destination->allocation_owner =
        source->allocation_owner != NULL ?
        source->allocation_owner : (Database *)source;
    destination->is_open = source->is_open;
    destination->suppress_save = true;
    destination->open_flags = source->open_flags;
    destination->generation = source->generation;
    destination->allocator = source->allocator;
    destination->vfs = source->vfs;
    destination->features = source->features;
    destination->memory_budget_bytes = source->memory_budget_bytes;
    destination->wal_bytes = source->wal_bytes;
    destination->wal_limit_bytes = source->wal_limit_bytes;
    destination->sync_mode = source->sync_mode;
    destination->fault_point = source->fault_point;
    destination->checkpoint_budget_rows =
        source->checkpoint_budget_rows;
    destination->page_size = source->page_size;
    destination->crypto = source->crypto;
    destination->log_callback = source->log_callback;
    destination->log_context = source->log_context;
    destination->extension_count = 0;
    memcpy(destination->extension_functions,
           source->extension_functions,
           sizeof(destination->extension_functions));
    destination->extension_function_count =
        source->extension_function_count;
    memcpy(destination->extension_collations,
           source->extension_collations,
           sizeof(destination->extension_collations));
    destination->extension_collation_count =
        source->extension_collation_count;
    memcpy(destination->extension_virtual_tables,
           source->extension_virtual_tables,
           sizeof(destination->extension_virtual_tables));
    destination->extension_virtual_table_count =
        source->extension_virtual_table_count;
    safe_strncpy(destination->filename, source->filename,
                 sizeof(destination->filename));
#if defined(_WIN32) || defined(_WIN64)
    destination->lock_handle = INVALID_HANDLE_VALUE;
#else
    destination->lock_fd = -1;
#endif
    for (uint32_t i = 0; i < source->table_count; i++) {
        destination->tables[i] = table_clone_cow(source->tables[i]);
        if (destination->tables[i] == NULL) {
            db_destroy(destination);
            return false;
        }
        destination->table_count++;
    }
    return true;
}

bool table_store_row(Table *table, uint32_t index, const Row *row) {
    uint32_t chunk_index = index / ROWS_PER_CHUNK;
    RowChunk *chunk = table->row_chunks[chunk_index];
    if (chunk->references > 1) {
        RowChunk *copy = od_calloc(table->owner, 1, sizeof(*copy));
        if (copy == NULL) {
            return false;
        }
        copy->data = od_malloc(table->owner,
                               (size_t)ROWS_PER_CHUNK * table->row_size);
        if (copy->data == NULL) {
            od_free(table->owner, copy, sizeof(*copy));
            return false;
        }
        memcpy(copy->data, chunk->data,
               (size_t)ROWS_PER_CHUNK * table->row_size);
        for (uint32_t row = 0; row < ROWS_PER_CHUNK; row++) {
            CellValue *cells = (CellValue *)(copy->data +
                (size_t)row * table->row_size);
            for (uint32_t column = 0;
                 column < table->column_count; column++) {
                if (table->columns[column].generated != GENERATED_VIRTUAL) {
                    cell_retain(cells +
                        table->columns[column].offset / sizeof(CellValue));
                }
            }
        }
        copy->references = 1;
        table->row_chunks[chunk_index] = copy;
        chunk->references--;
    }
    unsigned char *destination = table_row_data(table, index);
    for (uint32_t column = 0; column < table->column_count; column++) {
        if (table->columns[column].generated != GENERATED_VIRTUAL) {
            CellValue *stored = (CellValue *)(destination +
                                           table->columns[column].offset);
            cell_release(table->owner, stored);
        }
    }
    memset(destination, 0, table->row_size);
    for (uint32_t column = 0; column < table->column_count; column++) {
        if (table->columns[column].generated != GENERATED_VIRTUAL) {
            memcpy(destination + table->columns[column].offset,
                   &row->cells[column],
                   sizeof(CellValue));
            cell_retain((CellValue *)(destination +
                                      table->columns[column].offset));
        }
    }
    return true;
}

bool table_validate_schema(const Table *table) {
    if (table->column_count == 0 || table->column_count > MAX_COLUMNS) {
        return false;
    }
    for (uint32_t i = 0; i < table->column_count; i++) {
        const ColumnDef *column = &table->columns[i];
        if (column->type > COL_TYPE_JSONB ||
            column->generated > GENERATED_VIRTUAL ||
            (table->is_strict && column->type == COL_TYPE_ANY)) {
            return false;
        }
        if (column->generated == GENERATED_NONE) {
            if (column->expression_source[0] != '\0' ||
                column->expression_other[0] != '\0' ||
                column->expression_operator != '\0') {
                return false;
            }
            continue;
        }
        int source_index = table_find_column(table, column->expression_source);
        if (!is_identifier(column->expression_source) ||
            source_index < 0 || source_index >= (int)i) {
            return false;
        }
        if (column->expression_operator != '\0' &&
            column->expression_operator != '+' &&
            column->expression_operator != '-' &&
            column->expression_operator != '*' &&
            column->expression_operator != '/') {
            return false;
        }
        if (!column->expression_uses_literal &&
            column->expression_other[0] != '\0') {
            int other_index =
                table_find_column(table, column->expression_other);
            if (other_index < 0 || other_index >= (int)i) {
                return false;
            }
        }
        if (column->expression_operator != '\0' &&
            !column->expression_uses_literal &&
            column->expression_other[0] == '\0') {
            return false;
        }
    }
    return true;
}

/* ----------------------------------------------------------------------------
 */
bool reader_take(Reader *reader, unsigned char *out, size_t length) {
    if ((uint64_t)length > reader->remaining ||
        (length > 0 &&
         od_file_read(reader->db, reader->file, out, length) != length)) {
        return false;
    }
    reader->remaining -= length;
    for (size_t i = 0; i < length; i++) {
        reader->checksum ^= out[i];
        reader->checksum *= UINT32_C(0x01000193);
    }
    return true;
}

bool reader_u8(Reader *reader, uint8_t *out) {
    return reader_take(reader, out, sizeof(*out));
}

bool reader_u16(Reader *reader, uint16_t *out) {
    uint8_t bytes[2];
    if (!reader_take(reader, bytes, sizeof(bytes))) {
        return false;
    }
    *out = (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
    return true;
}

bool reader_u32(Reader *reader, uint32_t *out) {
    uint8_t bytes[4];
    if (!reader_take(reader, bytes, sizeof(bytes))) {
        return false;
    }
    *out = (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
    return true;
}

bool reader_i32(Reader *reader, int32_t *out) {
    uint32_t value;
    if (!reader_u32(reader, &value)) {
        return false;
    }

    if (value <= INT32_MAX) {
        *out = (int32_t)value;
    } else {
        *out = (int32_t)((int64_t)value - INT64_C(4294967296));
    }
    return true;
}

bool reader_u64(Reader *reader, uint64_t *out) {
    uint32_t high;
    uint32_t low;
    if (!reader_u32(reader, &high) || !reader_u32(reader, &low)) {
        return false;
    }
    *out = ((uint64_t)high << 32) | low;
    return true;
}

void writer_bytes(Writer *writer, const void *data, size_t length) {
    if (!writer->ok) {
        return;
    }
    if (writer->bytes_written > MAX_DATABASE_SIZE - length) {
        writer->ok = false;
        return;
    }

    const unsigned char *bytes = data;
    if (length > 0 &&
        od_file_write(writer->db, writer->file, data, length) != length) {
        writer->ok = false;
        return;
    }
    writer->bytes_written += length;
    for (size_t i = 0; i < length; i++) {
        writer->checksum ^= bytes[i];
        writer->checksum *= UINT32_C(0x01000193);
    }
}

void writer_u8(Writer *writer, uint8_t value) {
    writer_bytes(writer, &value, sizeof(value));
}

void writer_u16(Writer *writer, uint16_t value) {
    uint8_t bytes[2] = {
        (uint8_t)value,
        (uint8_t)(value >> 8)
    };
    writer_bytes(writer, bytes, sizeof(bytes));
}

void writer_u32(Writer *writer, uint32_t value) {
    uint8_t bytes[4] = {
        (uint8_t)value,
        (uint8_t)(value >> 8),
        (uint8_t)(value >> 16),
        (uint8_t)(value >> 24)
    };
    writer_bytes(writer, bytes, sizeof(bytes));
}

void writer_i32(Writer *writer, int32_t value) {
    writer_u32(writer, (uint32_t)value);
}

void writer_u64(Writer *writer, uint64_t value) {
    writer_u32(writer, (uint32_t)(value >> 32));
    writer_u32(writer, (uint32_t)value);
}

bool reader_double(Reader *reader, double *out) {
    uint64_t bits;
    if (!reader_u64(reader, &bits)) {
        return false;
    }
    memcpy(out, &bits, sizeof(*out));
    return true;
}

void writer_double(Writer *writer, double value) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    writer_u64(writer, bits);
}

bool reader_cell(Reader *reader, CellValue *value) {
    uint8_t type;
    memset(value, 0, sizeof(*value));
    if (!reader_u8(reader, &type) || type > VALUE_JSONB) {
        return false;
    }
    value->type = (ValueType)type;
    switch (value->type) {
        case VALUE_NULL: return true;
        case VALUE_INTEGER:
            return reader_i32(reader, &value->data.int_val);
        case VALUE_REAL:
            return reader_double(reader, &value->data.real_val);
        case VALUE_TEXT:
        case VALUE_JSON:
            if (!reader_u32(reader, &value->length) ||
                value->length > MAX_VALUE_LEN) {
                return false;
            }
            break;
        case VALUE_BLOB:
        case VALUE_JSONB:
            if (!reader_u32(reader, &value->length) ||
                value->length > MAX_VALUE_LEN) {
                return false;
            }
            break;
    }
    unsigned char *data = od_malloc(reader->db,
                                    (size_t)value->length + 1);
    if (data == NULL ||
        !reader_take(reader, data, value->length)) {
        od_free(reader->db, data, (size_t)value->length + 1);
        return false;
    }
    if (!cell_set_bytes(reader->db, value, value->type, data,
                        value->length)) {
        od_free(reader->db, data, (size_t)value->length + 1);
        return false;
    }
    od_free(reader->db, data, (size_t)value->length + 1);
    return true;
}

static bool reader_cell_legacy(Reader *reader, CellValue *value) {
    uint8_t type;
    uint16_t length;
    memset(value, 0, sizeof(*value));
    if (!reader_u8(reader, &type) || type > VALUE_JSONB) {
        return false;
    }
    value->type = (ValueType)type;
    if (type == VALUE_NULL) return true;
    if (type == VALUE_INTEGER) return reader_i32(reader, &value->data.int_val);
    if (type == VALUE_REAL) return reader_double(reader, &value->data.real_val);
    if (!reader_u16(reader, &length) ||
        (type == VALUE_TEXT || type == VALUE_JSON ?
            length >= 128 : length > 128)) {
        return false;
    }
    unsigned char data[129] = {0};
    if (!reader_take(reader, data, length) ||
        !cell_set_bytes(reader->db, value, (ValueType)type, data, length)) {
        return false;
    }
    return true;
}

void writer_cell(Writer *writer, const CellValue *value) {
    writer_u8(writer, (uint8_t)value->type);
    switch (value->type) {
        case VALUE_NULL: break;
        case VALUE_INTEGER: writer_i32(writer, value->data.int_val); break;
        case VALUE_REAL: writer_double(writer, value->data.real_val); break;
        case VALUE_TEXT:
        case VALUE_JSON:
            writer_u32(writer, value->length);
            writer_bytes(writer, value->data.text_val, value->length);
            break;
        case VALUE_BLOB:
        case VALUE_JSONB:
            writer_u32(writer, value->length);
            writer_bytes(writer, value->data.blob_val, value->length);
            break;
    }
}

bool reader_identifier(Reader *reader, char out[MAX_IDENT_LEN]) {
    uint8_t length;
    if (!reader_u8(reader, &length) || length == 0 || length >= MAX_IDENT_LEN ||
        !reader_take(reader, (unsigned char *)out, length)) {
        return false;
    }
    out[length] = '\0';
    return is_identifier(out);
}

bool reader_short_string(Reader *reader, char out[MAX_IDENT_LEN]) {
    uint8_t length;
    if (!reader_u8(reader, &length) || length >= MAX_IDENT_LEN ||
        !reader_take(reader, (unsigned char *)out, length)) {
        return false;
    }
    out[length] = '\0';
    return true;
}

bool load_database_stream(Database *candidate,
                                 OpenDataFile *file,
                                 uint64_t file_size) {
    if (file_size < (sizeof(CORE_FILE_MAGIC) - 1) + 8 + 4) {
        return false;
    }

    Reader reader = {candidate, file, file_size - 4,
                     UINT32_C(0x811C9DC5)};
    unsigned char magic[sizeof(CORE_FILE_MAGIC) - 1];
    uint32_t version;
    uint32_t generation_high;
    uint32_t generation_low;
    uint32_t table_count;
    if (!reader_take(&reader, magic, sizeof(magic)) ||
        memcmp(magic, CORE_FILE_MAGIC, sizeof(magic)) != 0 ||
        !reader_u32(&reader, &version) ||
        (version != CORE_FILE_VERSION &&
         version != CORE_FILE_VERSION_LEGACY) ||
        !reader_u32(&reader, &generation_high) ||
        !reader_u32(&reader, &generation_low) ||
        !reader_u32(&reader, &table_count) ||
        table_count > MAX_TABLES) {
        return false;
    }
    candidate->generation =
        ((uint64_t)generation_high << 32) | generation_low;

    for (uint32_t table_index = 0; table_index < table_count; table_index++) {
        Table *table = od_calloc(candidate, 1, sizeof(*table));
        if (table != NULL) {
            table->owner = candidate;
        }
        uint32_t column_count;
        uint32_t row_count;
        uint8_t strict;
        uint8_t virtual_type;
        if (table == NULL ||
            !reader_identifier(&reader, table->name) ||
            !reader_u8(&reader, &strict) || strict > 1 ||
            !reader_u8(&reader, &virtual_type) ||
            virtual_type > VIRTUAL_TABLE_RTREE ||
            !reader_u32(&reader, &column_count) ||
            column_count == 0 || column_count > MAX_COLUMNS) {
            table_destroy(table);
            return false;
        }
        table->is_strict = strict != 0;
        table->virtual_type = (VirtualTableType)virtual_type;
        for (uint32_t column_index = 0; column_index < column_count; column_index++) {
            uint8_t type;
            uint8_t generated;
            uint8_t uses_literal;
            uint8_t operator_char;
            if (!reader_identifier(&reader, table->columns[column_index].name) ||
                !reader_u8(&reader, &type) ||
                type > COL_TYPE_JSONB ||
                !reader_u8(&reader, &generated) ||
                generated > GENERATED_VIRTUAL ||
                !reader_short_string(&reader,
                    table->columns[column_index].expression_source) ||
                !reader_short_string(&reader,
                    table->columns[column_index].expression_other) ||
                !reader_u8(&reader, &operator_char) ||
                !reader_u8(&reader, &uses_literal) || uses_literal > 1 ||
                !reader_i32(&reader,
                    &table->columns[column_index].expression_literal)) {
                table_destroy(table);
                return false;
            }
            for (uint32_t previous = 0; previous < column_index; previous++) {
                if (safe_strcasecmp(table->columns[previous].name,
                                    table->columns[column_index].name) == 0) {
                    table_destroy(table);
                    return false;
                }
            }
            table->columns[column_index].type = (ColumnType)type;
            table->columns[column_index].generated = (GeneratedMode)generated;
            table->columns[column_index].expression_operator =
                (char)operator_char;
            table->columns[column_index].expression_uses_literal =
                uses_literal != 0;
        }
        table->column_count = column_count;
        if (!table_validate_schema(table) ||
            !table_configure_layout(table)) {
            table_destroy(table);
            return false;
        }

        if (!reader_u32(&reader, &row_count) || row_count > MAX_ROWS ||
            !table_reserve_rows(table, row_count)) {
            table_destroy(table);
            return false;
        }
        table->row_count = row_count;

        for (uint32_t row_index = 0; row_index < row_count; row_index++) {
            Row row = {0};
            for (uint32_t column_index = 0; column_index < column_count; column_index++) {
                if (table->columns[column_index].generated ==
                    GENERATED_VIRTUAL) {
                    continue;
                }
                if (!(version == CORE_FILE_VERSION ?
                      reader_cell(&reader, &row.cells[column_index]) :
                      reader_cell_legacy(&reader,
                                         &row.cells[column_index]))) {
                    row_release(candidate, &row);
                    table_destroy(table);
                    return false;
                }
            }
            if (!table_store_row(table, row_index, &row)) {
                row_release(candidate, &row);
                table_destroy(table);
                return false;
            }
            row_release(candidate, &row);
        }

        if (db_find_table(candidate, table->name) != NULL) {
            table_destroy(table);
            return false;
        }
        candidate->tables[candidate->table_count++] = table;
    }

    if (reader.remaining != 0) {
        return false;
    }

    uint8_t checksum_bytes[4];
    if (od_file_read(candidate, file, checksum_bytes, sizeof(checksum_bytes)) !=
        sizeof(checksum_bytes)) {
        return false;
    }
    uint32_t stored_checksum =
        (uint32_t)checksum_bytes[0] |
        ((uint32_t)checksum_bytes[1] << 8) |
        ((uint32_t)checksum_bytes[2] << 16) |
        ((uint32_t)checksum_bytes[3] << 24);
    bool valid = reader.checksum == stored_checksum;
    if (valid && version == CORE_FILE_VERSION_LEGACY) {
        candidate->loaded_legacy = true;
    }
    return valid;
}

bool index_save_file(Database *db) {
    char index_path[MAX_FILENAME_LEN];
    int index_length =
        snprintf(index_path, sizeof(index_path), "%s.idx", db->filename);
    if (index_length < 0 ||
        (size_t)index_length >= sizeof(index_path)) {
        return false;
    }
    OpenDataFile *file = od_file_open(db, index_path, "wb");
    if (file == NULL) {
        return false;
    }
    Writer writer = {db, file, UINT32_C(0x811C9DC5), 0, true};
    writer_bytes(&writer, "PODIDX2", 7);
    writer_u64(&writer, db->generation);
    writer_u32(&writer, db->table_count);
    for (uint32_t table_index = 0;
         writer.ok && table_index < db->table_count;
         table_index++) {
        Table *table = db->tables[table_index];
        writer_u8(&writer, (uint8_t)strlen(table->name));
        writer_bytes(&writer, table->name, strlen(table->name));
        writer_u8(&writer, (uint8_t)table->virtual_type);
        writer_u32(&writer, table->row_count);
        if (table->virtual_type == VIRTUAL_TABLE_FTS5 &&
            table->fts_index != NULL) {
            for (uint32_t row = 0; row < table->row_count; row++) {
                FtsDocument *document = &table->fts_index->documents[row];
                writer_u32(&writer, document->term_count);
                for (uint32_t term = 0; term < document->term_count; term++) {
                    TermFrequency *frequency = &document->terms[term];
                    uint8_t length = (uint8_t)strlen(frequency->token);
                    writer_u8(&writer, length);
                    writer_bytes(&writer, frequency->token, length);
                    writer_u32(&writer, frequency->count);
                }
                uint32_t text_length =
                    (uint32_t)strlen(document->normalized_text);
                writer_u32(&writer, text_length);
                writer_bytes(&writer, document->normalized_text, text_length);
            }
        } else if (table->virtual_type == VIRTUAL_TABLE_RTREE &&
                   table->rtree_index != NULL) {
            RTreeIndex *index = table->rtree_index;
            writer_u32(&writer, index->entry_count);
            for (uint32_t i = 0; i < index->entry_count; i++) {
                writer_u32(&writer, index->entries[i].row);
                writer_double(&writer, index->entries[i].min_x);
                writer_double(&writer, index->entries[i].min_y);
                writer_double(&writer, index->entries[i].max_x);
                writer_double(&writer, index->entries[i].max_y);
            }
        }
    }
    if (writer.ok) {
        uint8_t checksum[4] = {
            (uint8_t)writer.checksum,
            (uint8_t)(writer.checksum >> 8),
            (uint8_t)(writer.checksum >> 16),
            (uint8_t)(writer.checksum >> 24)
        };
        writer.ok =
            od_file_write(db, file, checksum, sizeof(checksum)) ==
            sizeof(checksum);
    }
    bool ok = writer.ok && db_sync_file(db, file);
    ok = od_file_close(db, file) && ok;
    if (ok && !db_sync_directory(db, index_path)) {
        ok = false;
    }
    if (!ok) {
        od_file_remove(db, index_path);
    }
    return ok;
}

bool index_restore_file(Database *db) {
    char index_path[MAX_FILENAME_LEN];
    int index_length =
        snprintf(index_path, sizeof(index_path), "%s.idx", db->filename);
    if (index_length < 0 ||
        (size_t)index_length >= sizeof(index_path)) {
        return false;
    }
    OpenDataFile *file = od_file_open(db, index_path, "rb");
    if (file == NULL) {
        return false;
    }
    if (!od_file_seek(db, file, 0, SEEK_END)) {
        od_file_close(db, file);
        return false;
    }
    int64_t size = od_file_tell(db, file);
    if (size < 11 || !od_file_seek(db, file, 0, SEEK_SET)) {
        od_file_close(db, file);
        return false;
    }
    Reader reader = {db, file, (uint64_t)size - 4,
                     UINT32_C(0x811C9DC5)};
    unsigned char magic[7];
    uint64_t generation;
    uint32_t table_count;
    bool valid =
        reader_take(&reader, magic, sizeof(magic)) &&
        memcmp(magic, "PODIDX2", 7) == 0 &&
        reader_u64(&reader, &generation) &&
        generation == db->generation &&
        reader_u32(&reader, &table_count) &&
        table_count == db->table_count;
    for (uint32_t t = 0; valid && t < table_count; t++) {
        uint8_t name_length;
        uint8_t virtual_type;
        uint32_t row_count;
        char name[MAX_IDENT_LEN] = {0};
        valid =
            reader_u8(&reader, &name_length) &&
            name_length > 0 && name_length < sizeof(name) &&
            reader_take(&reader, (unsigned char *)name, name_length) &&
            reader_u8(&reader, &virtual_type) &&
            reader_u32(&reader, &row_count);
        if (valid) {
            name[name_length] = '\0';
        }
        Table *table = valid ? db_find_table(db, name) : NULL;
        valid = valid && table != NULL &&
                virtual_type == table->virtual_type &&
                row_count == table->row_count;
        if (!valid) {
            break;
        }
        if (virtual_type == VIRTUAL_TABLE_FTS5) {
            FtsIndex *index = od_calloc(db, 1, sizeof(*index));
            if (index == NULL) {
                valid = false;
                break;
            }
            index->owner = db;
            index->document_count = row_count;
            index->document_capacity = row_count;
            index->text_column = 0;
            index->documents =
                od_calloc(db, row_count, sizeof(*index->documents));
            if (row_count > 0 && index->documents == NULL) {
                od_free(db, index, sizeof(*index));
                valid = false;
                break;
            }
            for (uint32_t row = 0; valid && row < row_count; row++) {
                uint32_t term_count;
                valid = reader_u32(&reader, &term_count) &&
                term_count <= MAX_VALUE_LEN;
                FtsDocument *document = &index->documents[row];
                document->row = row;
                if (valid && term_count > 0) {
                    document->terms =
                        od_calloc(db, term_count, sizeof(*document->terms));
                    valid = document->terms != NULL;
                }
                document->term_count = valid ? term_count : 0;
                for (uint32_t term = 0;
                     valid && term < term_count; term++) {
                    uint8_t length;
                    valid =
                        reader_u8(&reader, &length) &&
                        length > 0 && length < MAX_IDENT_LEN &&
                        reader_take(&reader,
                                    (unsigned char *)document->terms[term].token,
                                    length) &&
                        reader_u32(&reader, &document->terms[term].count);
                    document->terms[term].token[length] = '\0';
                }
                uint32_t text_length;
                valid = valid &&
                        reader_u32(&reader, &text_length) &&
                        text_length <= MAX_VALUE_LEN;
                if (valid) {
                    document->normalized_text =
                        od_calloc(db, 1, (size_t)text_length + 1);
                    valid =
                        document->normalized_text != NULL &&
                        reader_take(&reader,
                                    (unsigned char *)document->normalized_text,
                                    text_length);
                }
                document->owner = index->owner;
            }
            if (valid) {
                valid = fts_rebuild_postings(index);
            }
            if (valid) {
                fts_destroy_index(table->fts_index);
                table->fts_index = index;
            } else {
                fts_destroy_index(index);
            }
        } else if (virtual_type == VIRTUAL_TABLE_RTREE) {
            uint32_t entry_count;
            valid = reader_u32(&reader, &entry_count) &&
                    entry_count == row_count;
            for (uint32_t row = 0; valid && row < entry_count; row++) {
                uint32_t ignored_row;
                double ignored[4];
                valid =
                    reader_u32(&reader, &ignored_row) &&
                    reader_double(&reader, &ignored[0]) &&
                    reader_double(&reader, &ignored[1]) &&
                    reader_double(&reader, &ignored[2]) &&
                    reader_double(&reader, &ignored[3]);
            }
            if (valid &&
                !opendata_rtree_rebuild(table, 0, 1, 2, 3)) {
                valid = false;
            }
        }
    }
    uint8_t checksum[4];
    valid = valid && reader.remaining == 0 &&
            od_file_read(db, file, checksum, sizeof(checksum)) ==
            sizeof(checksum);
    uint32_t stored = 0;
    if (valid) {
        stored = (uint32_t)checksum[0] |
                 ((uint32_t)checksum[1] << 8) |
                 ((uint32_t)checksum[2] << 16) |
                 ((uint32_t)checksum[3] << 24);
        valid = stored == reader.checksum;
    }
    if (!od_file_close(db, file)) {
        valid = false;
    }
    return valid;
}

bool db_load_file(Database *candidate, const char *filename) {
    char decrypted[MAX_FILENAME_LEN] = {0};
    char unpacked[MAX_FILENAME_LEN] = {0};
    OpenDataFile *probe = od_file_open(candidate, filename, "rb");
    bool encrypted = false;
    if (probe != NULL) {
        unsigned char magic[7];
        encrypted = od_file_read(candidate, probe, magic, sizeof(magic)) ==
                    sizeof(magic) &&
                    memcmp(magic, "PODENC1", sizeof(magic)) == 0;
        od_file_close(candidate, probe);
    }
    if (encrypted) {
        if (!db_decrypt_checkpoint(candidate, filename, decrypted)) {
            return false;
        }
        filename = decrypted;
    }
    probe = od_file_open(candidate, filename, "rb");
    bool paged = false;
    if (probe != NULL) {
        unsigned char magic[8];
        paged = od_file_read(candidate, probe, magic, sizeof(magic)) ==
                sizeof(magic) &&
                memcmp(magic, "PODPAGE1", sizeof(magic)) == 0;
        od_file_close(candidate, probe);
    }
    if (paged) {
        if (!db_unpage_checkpoint(candidate, filename, unpacked)) {
            if (decrypted[0] != '\0') od_file_remove(candidate, decrypted);
            return false;
        }
        filename = unpacked;
    }
    OpenDataFile *file = od_file_open(candidate, filename, "rb");
    if (file == NULL) {
        od_set_error(candidate, OD_ERROR_IO,
                     "Unable to read database file.");
        if (decrypted[0] != '\0') od_file_remove(candidate, decrypted);
        if (unpacked[0] != '\0') od_file_remove(candidate, unpacked);
        return false;
    }


    if (!od_file_seek(candidate, file, 0, SEEK_END)) {
        od_set_error(candidate, OD_ERROR_IO,
                     "Unable to determine database file size.");
        od_file_close(candidate, file);
        return false;
    }
    int64_t signed_size = od_file_tell(candidate, file);
    if (signed_size < 0 || (uint64_t)signed_size > MAX_DATABASE_SIZE ||
        !od_file_seek(candidate, file, 0, SEEK_SET)) {
        od_set_error(candidate, OD_ERROR_CORRUPT,
                     "Database file size is invalid.");
        od_file_close(candidate, file);
        return false;
    }

    bool loaded = load_database_stream(candidate, file, (uint64_t)signed_size);
    bool close_ok = od_file_close(candidate, file);
    if (!close_ok) {
        od_set_error(candidate, OD_ERROR_IO,
                     "Unable to close loaded database file.");
        if (unpacked[0] != '\0') od_file_remove(candidate, unpacked);
        if (decrypted[0] != '\0') od_file_remove(candidate, decrypted);
        return false;
    }

    if (!loaded) {
        od_set_error(candidate, OD_ERROR_CORRUPT,
                     "Database is corrupt, unsupported, or invalid.");
    } else {
        bool restored = index_restore_file(candidate);
        for (uint32_t i = 0; i < candidate->table_count; i++) {
            Table *table = candidate->tables[i];
            if (table->row_count == 0) {
                continue;
            }
            if ((table->virtual_type == VIRTUAL_TABLE_FTS5 &&
                 (!restored || table->fts_index == NULL) &&
                 !opendata_fts_rebuild(table, 0)) ||
                (table->virtual_type == VIRTUAL_TABLE_RTREE &&
                 (!restored || table->rtree_index == NULL) &&
                 !opendata_rtree_rebuild(table, 0, 1, 2, 3))) {
                od_set_error(candidate, OD_ERROR_RECOVERY,
                             "Unable to rebuild virtual index.");
                loaded = false;
                break;
            }
        }
    }
    if (decrypted[0] != '\0') od_file_remove(candidate, decrypted);
    if (unpacked[0] != '\0') od_file_remove(candidate, unpacked);
    return loaded;
}

bool file_sync(FILE *file) {
#if defined(_WIN32) || defined(_WIN64)
    int descriptor = _fileno(file);
    if (descriptor < 0) {
        return false;
    }
    HANDLE handle = (HANDLE)_get_osfhandle(descriptor);
    return handle != INVALID_HANDLE_VALUE && FlushFileBuffers(handle) != 0;
#else
    return fflush(file) == 0 && fsync(fileno(file)) == 0;
#endif
}

bool sync_parent_directory(const char *path) {
#if defined(_WIN32) || defined(_WIN64)
    char directory[MAX_FILENAME_LEN];
    if (path == NULL || strlen(path) >= sizeof(directory)) {
        return false;
    }
    safe_strncpy(directory, path, sizeof(directory));
    char *slash = strrchr(directory, '\\');
    char *forward = strrchr(directory, '/');
    if (forward != NULL && (slash == NULL || forward > slash)) {
        slash = forward;
    }
    if (slash == NULL) {
        directory[0] = '.';
        directory[1] = '\0';
    } else if (slash == directory) {
        slash[1] = '\0';
    } else {
        *slash = '\0';
    }
    char absolute_directory[MAX_PATH];
    DWORD absolute_length =
        GetFullPathNameA(directory, (DWORD)sizeof(absolute_directory),
                         absolute_directory, NULL);
    if (absolute_length == 0 ||
        absolute_length >= sizeof(absolute_directory)) {
        return false;
    }
    HANDLE handle = CreateFileA(absolute_directory,
                                GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE |
                                    FILE_SHARE_DELETE,
                                NULL, OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    bool ok = FlushFileBuffers(handle) != 0;
    CloseHandle(handle);
    return ok;
#else
    char directory[MAX_FILENAME_LEN];
    safe_strncpy(directory, path, sizeof(directory));
    char *slash = strrchr(directory, '/');
    if (slash == NULL) {
        safe_strncpy(directory, ".", sizeof(directory));
    } else if (slash == directory) {
        slash[1] = '\0';
    } else {
        *slash = '\0';
    }
    int descriptor = open(directory, O_RDONLY | O_DIRECTORY);
    if (descriptor < 0) {
        return false;
    }
    bool ok = fsync(descriptor) == 0;
    close(descriptor);
    return ok;
#endif
}

bool db_sync_directory(Database *db, const char *path) {
    if (db == NULL || db->sync_mode != OPENDATA_SYNC_FULL) {
        return true;
    }
    if (db->vfs != NULL &&
        (db->vfs->capabilities & OPENDATA_VFS_DIRECTORY_SYNC) == 0) {
        od_set_error(db, OD_ERROR_IO,
                     "VFS does not provide directory durability.");
        return false;
    }
    if (db->vfs != NULL) {
        return true;
    }
    if (!sync_parent_directory(path)) {
        od_set_error(db, OD_ERROR_IO,
                     "Directory synchronization failed.");
        return false;
    }
    return true;
}

bool db_replace_file(const char *temporary, const char *destination) {
#if defined(_WIN32) || defined(_WIN64)
    for (unsigned attempt = 0; attempt < 1000; attempt++) {
        if (MoveFileExA(temporary, destination,
                        MOVEFILE_REPLACE_EXISTING) != 0) {
            return true;
        }
        DWORD error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION &&
            error != ERROR_LOCK_VIOLATION &&
            error != ERROR_ACCESS_DENIED) {
            return false;
        }
        Sleep(10);
    }
#else
    if (rename(temporary, destination) == 0) {
        return true;
    }
#endif
    return false;
}

static bool db_encrypt_checkpoint(Database *db, const char *path) {
    if (db->crypto.encrypt == NULL || db->crypto.page_size == 0) {
        return true;
    }
    char encrypted[MAX_FILENAME_LEN];
    int encrypted_length =
        snprintf(encrypted, sizeof(encrypted), "%s.enc", path);
    if (encrypted_length < 0 ||
        (size_t)encrypted_length >= sizeof(encrypted)) {
        return false;
    }
    OpenDataFile *input = od_file_open(db, path, "rb");
    OpenDataFile *output = od_file_open(db, encrypted, "wb");
    if (input == NULL || output == NULL) {
        if (input != NULL) od_file_close(db, input);
        if (output != NULL) od_file_close(db, output);
        return false;
    }
    unsigned char *plain = od_malloc(db, db->crypto.page_size);
    unsigned char *cipher =
        od_malloc(db, (size_t)db->crypto.page_size + 256);
    bool ok = plain != NULL && cipher != NULL;
    if (ok) {
        ok = od_file_write(db, output, "PODENC1", 7) == 7 &&
             od_file_write(db, output, &db->crypto.page_size,
                           sizeof(db->crypto.page_size)) ==
             sizeof(db->crypto.page_size);
    }
    uint64_t page = 0;
    while (ok) {
        size_t length = od_file_read(db, input, plain,
                                     db->crypto.page_size);
        if (length == 0) break;
        size_t cipher_length = 0;
        ok = db->crypto.encrypt(db->crypto.context, page++, plain, length,
                                cipher, db->crypto.page_size + 256,
                                &cipher_length) &&
             cipher_length > 0 &&
             cipher_length <= db->crypto.page_size + 256;
        uint32_t lengths[2] = {(uint32_t)length, (uint32_t)cipher_length};
        ok = ok &&
             od_file_write(db, output, lengths, sizeof(lengths)) ==
                 sizeof(lengths) &&
             od_file_write(db, output, cipher, cipher_length) ==
                 cipher_length;
    }
    ok = ok && db_sync_file(db, output);
    ok = od_file_close(db, input) && ok;
    ok = od_file_close(db, output) && ok;
    od_free(db, plain, db->crypto.page_size);
    od_free(db, cipher, (size_t)db->crypto.page_size + 256);
    if (!ok) {
        od_file_remove(db, encrypted);
        return false;
    }
    od_file_remove(db, path);
    return od_file_replace(db, encrypted, path);
}

static bool db_decrypt_checkpoint(Database *db,
                                  const char *path,
                                  char decrypted[MAX_FILENAME_LEN]) {
    OpenDataFile *input = od_file_open(db, path, "rb");
    if (input == NULL) return false;
    unsigned char magic[7];
    if (od_file_read(db, input, magic, sizeof(magic)) != sizeof(magic) ||
        memcmp(magic, "PODENC1", sizeof(magic)) != 0) {
        od_file_seek(db, input, 0, SEEK_SET);
        od_file_close(db, input);
        return false;
    }
    if (db->crypto.decrypt == NULL) {
        od_file_close(db, input);
        od_set_error(db, OD_ERROR_CORRUPT,
                     "Encrypted database requires a decrypt callback.");
        return false;
    }
    uint32_t page_size;
    if (od_file_read(db, input, &page_size, sizeof(page_size)) !=
            sizeof(page_size) ||
        page_size == 0 || page_size > MAX_BUFFER_SIZE * 4) {
        od_file_close(db, input);
        return false;
    }
    int decrypted_length =
        snprintf(decrypted, MAX_FILENAME_LEN, "%s.decrypt", path);
    if (decrypted_length < 0 ||
        (size_t)decrypted_length >= MAX_FILENAME_LEN) {
        od_file_close(db, input);
        return false;
    }
    OpenDataFile *output = od_file_open(db, decrypted, "wb");
    unsigned char *cipher =
        od_malloc(db, (size_t)page_size + 256);
    unsigned char *plain = od_malloc(db, page_size);
    bool ok = output != NULL && cipher != NULL && plain != NULL;
    uint64_t page = 0;
    while (ok) {
        uint32_t lengths[2];
        size_t count =
            od_file_read(db, input, lengths, sizeof(lengths));
        if (count == 0) break;
        if (count != sizeof(lengths) ||
            lengths[0] > page_size ||
            lengths[1] == 0 || lengths[1] > page_size + 256 ||
            od_file_read(db, input, cipher, lengths[1]) != lengths[1]) {
            ok = false;
            break;
        }
        size_t plain_length = 0;
        ok = db->crypto.decrypt(db->crypto.context, page++, cipher,
                                lengths[1], plain, page_size,
                                &plain_length) &&
             plain_length == lengths[0] &&
             (db->crypto.authenticate == NULL ||
              db->crypto.authenticate(db->crypto.context,
                                      plain, plain_length,
                                      cipher, lengths[1])) &&
             od_file_write(db, output, plain, plain_length) == plain_length;
    }
    ok = ok && db_sync_file(db, output);
    if (output != NULL) ok = od_file_close(db, output) && ok;
    ok = od_file_close(db, input) && ok;
    od_free(db, cipher, (size_t)page_size + 256);
    od_free(db, plain, page_size);
    if (!ok) od_file_remove(db, decrypted);
    return ok;
}

static uint32_t checkpoint_page_checksum(const unsigned char *data,
                                         size_t length) {
    uint32_t checksum = UINT32_C(0x811C9DC5);
    for (size_t i = 0; i < length; i++) {
        checksum ^= data[i];
        checksum *= UINT32_C(0x01000193);
    }
    return checksum;
}

static bool db_page_checkpoint(Database *db, const char *path) {
    if (db->page_size == 0) return true;
    char paged_path[MAX_FILENAME_LEN];
    int paged_length =
        snprintf(paged_path, sizeof(paged_path), "%s.page", path);
    if (paged_length < 0 ||
        (size_t)paged_length >= sizeof(paged_path)) {
        return false;
    }
    OpenDataFile *input = od_file_open(db, path, "rb");
    OpenDataFile *output = od_file_open(db, paged_path, "wb");
    unsigned char *page = input == NULL || output == NULL ?
                          NULL : od_malloc(db, db->page_size);
    bool ok = page != NULL;
    if (ok) {
        ok =
            od_file_write(db, output, "PODPAGE1", 8) == 8 &&
            od_file_write(db, output, &db->page_size,
                          sizeof(db->page_size)) ==
                sizeof(db->page_size);
    }
    while (ok) {
        size_t length = od_file_read(db, input, page, db->page_size);
        if (length == 0) break;
        uint32_t header[2] = {
            (uint32_t)length,
            checkpoint_page_checksum(page, length)
        };
        ok = od_file_write(db, output, header, sizeof(header)) ==
                 sizeof(header) &&
             od_file_write(db, output, page, length) == length;
    }
    ok = ok && db_sync_file(db, output);
    if (input != NULL) ok = od_file_close(db, input) && ok;
    if (output != NULL) ok = od_file_close(db, output) && ok;
    od_free(db, page, db->page_size);
    if (!ok) {
        od_file_remove(db, paged_path);
        return false;
    }
    od_file_remove(db, path);
    return od_file_replace(db, paged_path, path);
}

static bool db_unpage_checkpoint(Database *db,
                                 const char *path,
                                 char unpacked[MAX_FILENAME_LEN]) {
    OpenDataFile *input = od_file_open(db, path, "rb");
    if (input == NULL) return false;
    unsigned char magic[8];
    if (od_file_read(db, input, magic, sizeof(magic)) != sizeof(magic) ||
        memcmp(magic, "PODPAGE1", sizeof(magic)) != 0) {
        od_file_close(db, input);
        return false;
    }
    uint32_t page_size;
    if (od_file_read(db, input, &page_size, sizeof(page_size)) !=
            sizeof(page_size) ||
        page_size == 0 || page_size > 1024u * 1024u) {
        od_file_close(db, input);
        return false;
    }
    int unpacked_length =
        snprintf(unpacked, MAX_FILENAME_LEN, "%s.unpage", path);
    if (unpacked_length < 0 ||
        (size_t)unpacked_length >= MAX_FILENAME_LEN) {
        od_file_close(db, input);
        return false;
    }
    OpenDataFile *output = od_file_open(db, unpacked, "wb");
    unsigned char *page = od_malloc(db, page_size);
    bool ok = output != NULL && page != NULL;
    while (ok) {
        uint32_t header[2];
        size_t read = od_file_read(db, input, header, sizeof(header));
        if (read == 0) break;
        if (read != sizeof(header) ||
            header[0] == 0 || header[0] > page_size ||
            od_file_read(db, input, page, header[0]) != header[0] ||
            checkpoint_page_checksum(page, header[0]) != header[1] ||
            od_file_write(db, output, page, header[0]) != header[0]) {
            ok = false;
        }
    }
    ok = ok && db_sync_file(db, output);
    if (output != NULL) ok = od_file_close(db, output) && ok;
    ok = od_file_close(db, input) && ok;
    od_free(db, page, page_size);
    if (!ok) od_file_remove(db, unpacked);
    return ok;
}

bool db_save(Database *db) {
    if (!db->is_open || db->filename[0] == '\0') {
        return true;
    }
    if (db->open_flags & 3u) {
        od_set_error(db, OD_ERROR_READONLY,
                     "Database is open read-only.");
        return false;
    }

    char temporary[MAX_FILENAME_LEN];
    int temporary_length = snprintf(temporary, sizeof(temporary), "%s.tmp", db->filename);
    if (temporary_length < 0 || (size_t)temporary_length >= sizeof(temporary)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Database filename is too long for an atomic save.");
        return false;
    }

    OpenDataFile *file = od_file_open(db, temporary, "wb");
    if (file == NULL) {
        od_set_error(db, OD_ERROR_IO,
                     "Unable to create temporary database file.");
        return false;
    }

    Writer writer = {db, file, UINT32_C(0x811C9DC5), 0, true};
    writer_bytes(&writer, CORE_FILE_MAGIC, sizeof(CORE_FILE_MAGIC) - 1);
    writer_u32(&writer, CORE_FILE_VERSION);
    writer_u32(&writer, (uint32_t)(db->generation >> 32));
    writer_u32(&writer, (uint32_t)db->generation);
    writer_u32(&writer, db->table_count);

    for (uint32_t table_index = 0;
         writer.ok && table_index < db->table_count;
         table_index++) {
        Table *table = db->tables[table_index];
        size_t name_length = strlen(table->name);
        writer_u8(&writer, (uint8_t)name_length);
        writer_bytes(&writer, table->name, name_length);
        writer_u8(&writer, table->is_strict ? 1 : 0);
        writer_u8(&writer, (uint8_t)table->virtual_type);
        writer_u32(&writer, table->column_count);

        for (uint32_t column_index = 0;
             writer.ok && column_index < table->column_count;
             column_index++) {
            ColumnDef *column = &table->columns[column_index];
            name_length = strlen(column->name);
            writer_u8(&writer, (uint8_t)name_length);
            writer_bytes(&writer, column->name, name_length);
            writer_u8(&writer, (uint8_t)column->type);
            writer_u8(&writer, (uint8_t)column->generated);
            writer_u8(&writer, (uint8_t)strlen(column->expression_source));
            writer_bytes(&writer, column->expression_source,
                         strlen(column->expression_source));
            writer_u8(&writer, (uint8_t)strlen(column->expression_other));
            writer_bytes(&writer, column->expression_other,
                         strlen(column->expression_other));
            writer_u8(&writer, (uint8_t)column->expression_operator);
            writer_u8(&writer, column->expression_uses_literal ? 1 : 0);
            writer_i32(&writer, column->expression_literal);
        }

        writer_u32(&writer, table->row_count);
        for (uint32_t row_index = 0;
             writer.ok && row_index < table->row_count;
             row_index++) {
            for (uint32_t column_index = 0;
                 writer.ok && column_index < table->column_count;
                 column_index++) {
                if (table->columns[column_index].generated ==
                    GENERATED_VIRTUAL) {
                    continue;
                }
                CellValue value;
                table_get_value(table, row_index, column_index, &value);
                writer_cell(&writer, &value);
            }
        }
    }

    if (writer.ok) {
        uint8_t checksum[4] = {
            (uint8_t)writer.checksum,
            (uint8_t)(writer.checksum >> 8),
            (uint8_t)(writer.checksum >> 16),
            (uint8_t)(writer.checksum >> 24)
        };
        if (od_file_write(db, file, checksum, sizeof(checksum)) !=
            sizeof(checksum)) {
            writer.ok = false;
        }
    }

    if (db->fault_point == 2u) {
        db->fault_point = 0;
        writer.ok = false;
    } else if (!db_sync_file(db, file)) {
        writer.ok = false;
    }
    if (!od_file_close(db, file)) {
        writer.ok = false;
    }
    if (db->page_size != 0 &&
        !db_page_checkpoint(db, temporary)) {
        od_file_remove(db, temporary);
        od_set_error(db, OD_ERROR_IO, "Paged checkpoint failed.");
        return false;
    }
    if (db->crypto.encrypt != NULL &&
        !db_encrypt_checkpoint(db, temporary)) {
        od_file_remove(db, temporary);
        od_set_error(db, OD_ERROR_IO, "Checkpoint encryption failed.");
        return false;
    }
    if (!writer.ok) {
        od_set_error(db, OD_ERROR_IO,
                     "Failed while writing temporary database file.");
        od_file_remove(db, temporary);
        return false;
    }
    if (db->fault_point == 1u) {
        db->fault_point = 0;
        od_file_remove(db, temporary);
        od_set_error(db, OD_ERROR_IO, "Injected pre-replace failure.");
        return false;
    }
    if (!od_file_replace(db, temporary, db->filename)) {
#if defined(_WIN32) || defined(_WIN64)
        DWORD error = GetLastError();
        char message[96];
        snprintf(message, sizeof(message),
                 "Unable to install temporary database file (Windows %lu).",
                 (unsigned long)error);
        od_set_error(db, OD_ERROR_IO, message);
#else
        od_set_error(db, OD_ERROR_IO,
                     "Unable to install temporary database file.");
#endif
        od_file_remove(db, temporary);
        return false;
    }
    if (!db_sync_directory(db, db->filename)) {
        return false;
    }
    /*
     * The sidecar is derived state. Once the authoritative checkpoint has
     * installed, a sidecar failure must not undo the committed in-memory
     * mutation; a later open rebuilds the indexes from table data.
     */
    if (!index_save_file(db)) {
        char index_path[MAX_FILENAME_LEN];
        if (db_suffix_path(index_path, db->filename, ".idx")) {
            od_file_remove(db, index_path);
        }
    }
    return true;
}

#if defined(__EMSCRIPTEN__)
EMSCRIPTEN_KEEPALIVE
Database *opendata_wasm_create(const char *filename) {
    Database *db = opendata_create();
    if (db == NULL) {
        return NULL;
    }
    if (!opendata_open(db, filename)) {
        opendata_destroy(db);
        return NULL;
    }
    return db;
}

EMSCRIPTEN_KEEPALIVE
int opendata_wasm_execute(Database *db, const char *sql) {
    return opendata_execute(db, sql) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
int opendata_wasm_close(Database *db) {
    bool ok = opendata_close(db);
    opendata_destroy(db);
    return ok ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
int opendata_wasm_export(const Database *db,
                         unsigned char *output,
                         size_t capacity) {
    if (db == NULL || output == NULL || !db->is_open) {
        return 0;
    }
    FILE *file = fopen(db->filename, "rb");
    if (file == NULL) {
        return 0;
    }
    size_t length = fread(output, 1, capacity, file);
    bool complete = feof(file) || length == 0;
    fclose(file);
    return complete ? (int)length : 0;
}
#endif

bool db_persist_mutation(Database *db) {
    return db->suppress_save || db_save(db);
}

static bool db_open_fail(Database *db, Database *candidate) {
    db->last_error = candidate->last_error;
    db_destroy(candidate);
    return false;
}

bool db_open(Database *db, const char *filename) {
    if (filename == NULL || filename[0] == '\0' ||
        strlen(filename) >= MAX_FILENAME_LEN) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid database filename.");
        return false;
    }

    Database candidate = {0};
#if defined(_WIN32) || defined(_WIN64)
    candidate.lock_handle = INVALID_HANDLE_VALUE;
#else
    candidate.lock_fd = -1;
#endif
    safe_strncpy(candidate.filename, filename, sizeof(candidate.filename));
    candidate.is_open = true;
    candidate.open_flags = db->open_flags;
    candidate.features =
        db->features == 0 ? OPENDATA_DEFAULT_FEATURES : db->features;
    candidate.allocator = db->allocator;
    candidate.vfs = db->vfs;
    candidate.sync_mode = db->sync_mode;
    candidate.memory_budget_bytes = db->memory_budget_bytes;
    candidate.wal_limit_bytes = db->wal_limit_bytes;
    candidate.wal_bytes = 0;
    candidate.database_allocation_accounted =
        db->database_allocation_accounted;
    if (candidate.database_allocation_accounted) {
        candidate.allocated_bytes = sizeof(candidate);
        candidate.peak_allocated_bytes = sizeof(candidate);
    }
    candidate.checkpoint_budget_rows =
        db->checkpoint_budget_rows;
    candidate.page_size = db->page_size;
    candidate.crypto = db->crypto;
    candidate.log_callback = db->log_callback;
    candidate.log_context = db->log_context;
    candidate.fault_point = db->fault_point;
    bool same_database = db->is_open &&
                         strcmp(db->filename, candidate.filename) == 0;
    if (!same_database &&
        (candidate.open_flags & 3u) == 0 &&
        !db_acquire_lock(&candidate)) {
        return db_open_fail(db, &candidate);
    }

    OpenDataFile *probe = od_file_open(&candidate, filename, "rb");
    if (probe == NULL) {
        if (errno != ENOENT) {
            od_set_error(&candidate, OD_ERROR_IO,
                         "Unable to open database.");
            return db_open_fail(db, &candidate);
        }
    } else {
        if (!od_file_close(&candidate, probe)) {
            od_set_error(&candidate, OD_ERROR_IO,
                         "Unable to close database probe file.");
            return db_open_fail(db, &candidate);
        }
        if (!db_load_file(&candidate, filename)) {
            return db_open_fail(db, &candidate);
        }
    }

    if ((candidate.open_flags & 2u) == 0 &&
        !db_recover_wal(&candidate)) {
        return db_open_fail(db, &candidate);
    }
    if (!db_init_synchronization(&candidate)) {
        od_set_error(&candidate, OD_ERROR_IO,
                     "Unable to initialize database synchronization.");
        return db_open_fail(db, &candidate);
    }
    if (candidate.loaded_legacy &&
        (candidate.open_flags & (OPENDATA_OPEN_READONLY |
                                 OPENDATA_OPEN_IMMUTABLE)) == 0 &&
        !db_save(&candidate)) {
        return db_open_fail(db, &candidate);
    }

    if (same_database) {
        candidate.lock_held = db->lock_held;
#if defined(_WIN32) || defined(_WIN64)
        candidate.lock_handle = db->lock_handle;
        db->lock_handle = INVALID_HANDLE_VALUE;
#else
        candidate.lock_fd = db->lock_fd;
        db->lock_fd = -1;
#endif
        db->lock_held = false;
    }
    db_destroy(db);
    *db = candidate;
    for (uint32_t i = 0; i < db->table_count; i++) {
        Table *table = db->tables[i];
        table->owner = db;
        if (table->fts_index != NULL) {
            table->fts_index->owner = db;
            for (uint32_t d = 0;
                 d < table->fts_index->document_count; d++) {
                table->fts_index->documents[d].owner = db;
            }
        }
        if (table->rtree_index != NULL) {
            table->rtree_index->owner = db;
        }
    }
    return true;
}

bool opendata_open(Database *db, const char *filename) {
    if (db == NULL) {
        return false;
    }
    return db_open(db, filename);
}

Database *opendata_create(void) {
    return opendata_create_ex(NULL);
}

void opendata_config_init(OpenDataConfig *config) {
    if (config == NULL) {
        return;
    }
    memset(config, 0, sizeof(*config));
    config->struct_size = (uint32_t)sizeof(*config);
    config->abi_version = OPENDATACORE_ABI_VERSION;
    config->page_size = 4096;
    config->wal_limit_bytes = 256u * 1024u * 1024u;
    config->checkpoint_budget_rows = MAX_ROWS;
}

Database *opendata_create_ex(const OpenDataConfig *config) {
    if (config != NULL &&
        (config->struct_size != sizeof(*config) ||
         config->abi_version != OPENDATACORE_ABI_VERSION)) {
        return NULL;
    }
    Database *db = NULL;
    if (config != NULL && config->allocator.allocate != NULL &&
        config->allocator.resize != NULL &&
        config->allocator.release != NULL) {
        if (config->memory_budget_bytes > 0 &&
            config->memory_budget_bytes < sizeof(*db)) {
            return NULL;
        }
        db = config->allocator.allocate(sizeof(*db),
                                        config->allocator.context);
        if (db != NULL) {
            memset(db, 0, sizeof(*db));
        }
    } else {
        db = calloc(1, sizeof(*db));
    }
    if (db == NULL) {
        return NULL;
    }
    db->database_allocation_accounted = true;
    db->allocated_bytes = sizeof(*db);
    db->peak_allocated_bytes = sizeof(*db);
    InternalAllocator allocator = {0};
    InternalVfs *vfs = NULL;
    if (config != NULL) {
        allocator.allocate = config->allocator.allocate;
        allocator.resize = config->allocator.resize;
        allocator.release = config->allocator.release;
        allocator.context = config->allocator.context;
        vfs = (InternalVfs *)(void *)config->vfs;
        db->open_flags = config->flags;
        db->features = config->features;
        db->memory_budget_bytes = config->memory_budget_bytes;
        db->wal_limit_bytes = config->wal_limit_bytes;
        db->checkpoint_budget_rows =
            config->checkpoint_budget_rows;
        db->page_size = config->page_size == 0 ? 4096 : config->page_size;
        db->crypto.encrypt = config->crypto.encrypt;
        db->crypto.decrypt = config->crypto.decrypt;
        db->crypto.authenticate = config->crypto.authenticate;
        db->crypto.context = config->crypto.context;
        db->crypto.page_size = config->crypto.page_size;
    } else {
        db->page_size = 4096;
        db->wal_limit_bytes = 256u * 1024u * 1024u;
    }
    od_set_allocator(db, &allocator);
    od_set_vfs(db, vfs);
    db->features = config != NULL && config->features != 0 ?
                   config->features : OPENDATA_DEFAULT_FEATURES;
    if (db->checkpoint_budget_rows == 0) {
        db->checkpoint_budget_rows = MAX_ROWS;
    }
    return db;
}

void opendata_destroy(Database *db) {
    if (db == NULL) {
        return;
    }
    InternalAllocator allocator = db->allocator;
    db_destroy(db);
    if (allocator.release != NULL) {
        allocator.release(db, allocator.context);
    } else {
        free(db);
    }
}

bool opendata_close(Database *db) {
    if (db == NULL) {
        return false;
    }
    if (db->synchronization_initialized && !db_write_lock(db)) {
        od_set_error(db, OD_ERROR_LOCKED, "Unable to acquire database lock.");
        return false;
    }
    if (db->transaction != NULL) {
        if (!transaction_owned_by_current(db->transaction) ||
            !transaction_rollback(db)) {
            od_set_error(db, OD_ERROR_TRANSACTION,
                         "Unable to roll back active transaction.");
            db_unlock_write(db);
            return false;
        }
    }
    bool saved = (db->open_flags & 3u) != 0 || db_save(db);
    if (db->synchronization_initialized) {
        db_unlock_write(db);
    }
    if (saved) {
        InternalAllocator allocator = db->allocator;
        db_destroy(db);
        db->allocator = allocator;
    }
    return saved;
}

OpenDataError opendata_last_error(const Database *db) {
    return db == NULL ? OPENDATA_ERROR_INVALID_ARGUMENT :
                        (OpenDataError)db->last_error;
}

const char *opendata_error_name(OpenDataError error) {
    static const char *names[] = {
        "OK", "INVALID_ARGUMENT", "OUT_OF_MEMORY", "IO", "CORRUPT",
        "LOCKED", "READONLY", "TRANSACTION", "CONSTRAINT",
        "NOT_SUPPORTED", "MIGRATION", "RECOVERY"
    };
    return (unsigned)error < sizeof(names) / sizeof(names[0]) ?
           names[(unsigned)error] : "UNKNOWN";
}

bool opendata_set_log_callback(Database *db,
                               OpenDataLogCallback callback,
                               void *context) {
    if (db == NULL) {
        return false;
    }
    db->log_callback = callback;
    db->log_context = context;
    return true;
}

bool opendata_metrics(const Database *db, OpenDataMetrics *metrics) {
    if (db == NULL) {
        return false;
    }
    if (metrics == NULL) {
        od_set_error((Database *)db, OD_ERROR_INVALID_ARGUMENT,
                     "Metrics output is required.");
        return false;
    }
    metrics->allocated_bytes = db->allocated_bytes;
    metrics->peak_allocated_bytes = db->peak_allocated_bytes;
    metrics->database_bytes = db->database_bytes;
    metrics->wal_bytes = db->wal_bytes;
    metrics->checkpointed_rows = db->checkpointed_rows;
    metrics->transaction_count = db->transaction_count;
    metrics->recovery_count = db->recovery_count;
    return true;
}

bool opendata_checkpoint(Database *db) {
    if (db == NULL || !db->is_open) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Database is not open.");
        return false;
    }
    if (db->open_flags &
        (OPENDATA_OPEN_READONLY | OPENDATA_OPEN_IMMUTABLE)) {
        od_set_error(db, OD_ERROR_READONLY,
                     "Checkpoint is disabled for read-only databases.");
        return false;
    }
    if (db->synchronization_initialized && !db_write_lock(db)) {
        od_set_error(db, OD_ERROR_LOCKED, "Unable to acquire database lock.");
        return false;
    }
    bool ok = db_save(db);
    if (db->synchronization_initialized) {
        db_unlock_write(db);
    }
    if (ok) {
        od_set_error(db, OD_ERROR_OK, "Checkpoint complete.");
    } else if (db->last_error == OD_ERROR_OK) {
        od_set_error(db, OD_ERROR_IO, "Checkpoint failed.");
    }
    return ok;
}

bool opendata_checkpoint_step(Database *db,
                              uint32_t row_budget,
                              OpenDataCheckpointProgress *progress) {
    (void)row_budget;
    if (db == NULL) {
        return false;
    }
    if (progress == NULL) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Checkpoint progress output is required.");
        return false;
    }
    if (db->synchronization_initialized && !db_write_lock(db)) {
        od_set_error(db, OD_ERROR_LOCKED, "Unable to acquire database lock.");
        return false;
    }
    progress->total_rows = 0;
    for (uint32_t i = 0; i < db->table_count; i++) {
        progress->total_rows += db->tables[i]->row_count;
    }
    if (db->transaction != NULL) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Checkpoint cannot run during an active transaction.");
        if (db->synchronization_initialized) {
            db_unlock_write(db);
        }
        return false;
    }
    uint32_t budget = row_budget == 0 ? db->checkpoint_budget_rows : row_budget;
    if (!db->checkpoint_in_progress) {
        db->checkpoint_cursor_table = 0;
        db->checkpoint_cursor_row = 0;
        db->checkpoint_in_progress = true;
    }
    uint64_t prior = db->checkpointed_rows;
    uint32_t visited = 0;
    while (visited < budget &&
           db->checkpoint_cursor_table < db->table_count) {
        Table *table = db->tables[db->checkpoint_cursor_table];
        uint32_t remaining = table->row_count - db->checkpoint_cursor_row;
        uint32_t step = remaining < budget - visited ?
                        remaining : budget - visited;
        db->checkpoint_cursor_row += step;
        visited += step;
        db->checkpointed_rows += step;
        if (db->checkpoint_cursor_row >= table->row_count) {
            db->checkpoint_cursor_table++;
            db->checkpoint_cursor_row = 0;
        }
    }
    progress->completed_rows = db->checkpointed_rows - prior;
    progress->complete =
        db->checkpoint_cursor_table >= db->table_count;
    if (progress->complete) {
        db->checkpoint_in_progress = false;
        if (!db_save(db)) {
            progress->complete = false;
            progress->completed_rows = 0;
            if (db->synchronization_initialized) {
                db_unlock_write(db);
            }
            return false;
        }
    }
    if (db->synchronization_initialized) {
        db_unlock_write(db);
    }
    return true;
}

uint32_t opendata_vfs_capabilities(const Database *db) {
    if (db == NULL || db->vfs == NULL) {
        return 31u;
    }
    return db->vfs->capabilities;
}

uint32_t opendata_vfs_degradation(const Database *db) {
    const uint32_t required =
        OPENDATA_VFS_RANDOM_ACCESS |
        OPENDATA_VFS_FILE_SYNC |
        OPENDATA_VFS_ATOMIC_REPLACE |
        OPENDATA_VFS_PROCESS_LOCK |
        OPENDATA_VFS_DIRECTORY_SYNC;
    return required & ~opendata_vfs_capabilities(db);
}

bool opendata_index_step(Database *db,
                         uint32_t work_budget,
                         uint32_t *completed_tables) {
    if (db == NULL) {
        return false;
    }
    if (completed_tables == NULL) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Completed table count output is required.");
        return false;
    }
    if (db->synchronization_initialized && !db_write_lock(db)) {
        od_set_error(db, OD_ERROR_LOCKED, "Unable to acquire database lock.");
        return false;
    }
    *completed_tables = 0;
    uint32_t used = 0;
    for (uint32_t i = 0;
         i < db->table_count && used < (work_budget == 0 ? UINT32_MAX : work_budget);
         i++) {
        Table *table = db->tables[i];
        bool ok = true;
        if (table->virtual_type == VIRTUAL_TABLE_FTS5) {
            ok = opendata_fts_rebuild(table, 0);
        } else if (table->virtual_type == VIRTUAL_TABLE_RTREE) {
            ok = opendata_rtree_rebuild(table, 0, 1, 2, 3);
        } else {
            continue;
        }
        if (!ok) {
            od_set_error(db, OD_ERROR_IO, "Index maintenance failed.");
            if (db->synchronization_initialized) {
                db_unlock_write(db);
            }
            return false;
        }
        used += table->row_count;
        (*completed_tables)++;
    }
    if (db->synchronization_initialized) {
        db_unlock_write(db);
    }
    return true;
}

void opendata_set_sync_mode(Database *db, OpenDataSyncMode mode) {
    if (db == NULL) {
        return;
    }
    if ((unsigned)mode <= OPENDATA_SYNC_OFF) {
        db->sync_mode = (unsigned int)mode;
    } else {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid synchronization mode.");
    }
}

void opendata_inject_fault(Database *db, OpenDataFaultPoint point) {
    if (db != NULL) {
        db->fault_point = (unsigned int)point;
    }
}

bool opendata_open_ex(Database *db, const char *filename, uint32_t flags) {
    if (db == NULL) {
        return false;
    }
    db->open_flags = flags;
    return db_open(db, filename);
}

bool opendata_import_stream(Database *db,
                            OpenDataReadCallback read_callback,
                            void *context) {
    if (db == NULL) {
        return false;
    }
    if (read_callback == NULL) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Stream reader callback is required.");
        return false;
    }
    char buffer[MAX_BUFFER_SIZE];
    size_t used = 0;
    for (;;) {
        size_t read = read_callback(context, buffer + used,
                                    sizeof(buffer) - used);
        if (read == 0) {
            break;
        }
        if (read > sizeof(buffer) - used) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Stream reader overran its buffer.");
            return false;
        }
        used += read;
        size_t start = 0;
        for (size_t i = 0; i < used; i++) {
            if (buffer[i] != '\n') {
                continue;
            }
            char saved = buffer[i];
            buffer[i] = '\0';
            if (!opendata_execute(db, buffer + start)) {
                return false;
            }
            buffer[i] = saved;
            start = i + 1;
        }
        if (start > 0) {
            memmove(buffer, buffer + start, used - start);
            used -= start;
        }
        if (used == sizeof(buffer)) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Input stream contains an overlong statement.");
            return false;
        }
    }
    if (used > 0) {
        buffer[used] = '\0';
        return opendata_execute(db, buffer);
    }
    return true;
}

bool opendata_export_stream(Database *db,
                            OpenDataWriteCallback write_callback,
                            void *context) {
    if (db == NULL) {
        return false;
    }
    if (write_callback == NULL) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Stream writer callback is required.");
        return false;
    }
    if (!db_save(db)) {
        od_set_error(db, OD_ERROR_IO, "Unable to checkpoint for export.");
        return false;
    }
    OpenDataFile *file = od_file_open(db, db->filename, "rb");
    if (file == NULL) {
        od_set_error(db, OD_ERROR_IO, "Unable to open export file.");
        return false;
    }
    unsigned char buffer[8192];
    bool ok = true;
    for (;;) {
        size_t read = od_file_read(db, file, buffer, sizeof(buffer));
        if (read == 0) {
            break;
        }
        if (write_callback(context, buffer, read) != read) {
            od_set_error(db, OD_ERROR_IO,
                         "Export callback accepted an incomplete write.");
            ok = false;
            break;
        }
    }
    if (!od_file_close(db, file)) {
        od_set_error(db, OD_ERROR_IO, "Unable to close export file.");
        ok = false;
    }
    return ok;
}

bool opendata_export_snapshot(Database *db,
                              OpenDataWriteCallback write_callback,
                              void *context) {
    if (db == NULL) {
        return false;
    }
    if (write_callback == NULL) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Snapshot writer callback is required.");
        return false;
    }
    if (!db_read_lock(db)) {
        od_set_error(db, OD_ERROR_LOCKED, "Unable to lock snapshot source.");
        return false;
    }
    Database snapshot = {0};
    bool cloned = db_clone_cow(db, &snapshot);
    db_unlock_read(db);
    if (!cloned) {
        od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                     "Unable to clone database for snapshot.");
        return false;
    }
    char path[MAX_FILENAME_LEN];
    int path_length =
        snprintf(path, sizeof(path), "%s.snapshot", db->filename);
    if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Snapshot path is too long.");
        db_destroy(&snapshot);
        return false;
    }
    safe_strncpy(snapshot.filename, path, sizeof(snapshot.filename));
    snapshot.suppress_save = false;
    snapshot.is_open = true;
    if (!db_save(&snapshot)) {
        if (db->last_error == OD_ERROR_OK) {
            od_set_error(db, OD_ERROR_IO, "Snapshot checkpoint failed.");
        }
        db_destroy(&snapshot);
        return false;
    }
    OpenDataFile *file = od_file_open(&snapshot, path, "rb");
    bool ok = file != NULL;
    if (!ok) {
        od_set_error(db, OD_ERROR_IO, "Unable to open snapshot.");
    }
    unsigned char buffer[8192];
    while (ok) {
        size_t read = od_file_read(&snapshot, file, buffer, sizeof(buffer));
        if (read == 0) break;
        ok = write_callback(context, buffer, read) == read;
        if (!ok) {
            od_set_error(db, OD_ERROR_IO,
                         "Snapshot callback accepted an incomplete write.");
        }
    }
    if (file != NULL) ok = od_file_close(&snapshot, file) && ok;
    if (!ok) {
        od_set_error(db, OD_ERROR_IO, "Snapshot export failed.");
    }
    od_file_remove(&snapshot, path);
    char index_path[MAX_FILENAME_LEN];
    int index_length =
        snprintf(index_path, sizeof(index_path), "%s.idx", path);
    if (index_length >= 0 &&
        (size_t)index_length < sizeof(index_path)) {
        od_file_remove(&snapshot, index_path);
    }
    db_destroy(&snapshot);
    return ok;
}

uint32_t opendata_schema_version(const Database *db) {
    return db == NULL ? 0 : (uint32_t)db->generation;
}

bool opendata_migrate(Database *db,
                      uint32_t from_version,
                      uint32_t to_version,
                      bool (*migration)(Database *, uint32_t, void *),
                      void *context) {
    if (db == NULL || migration == NULL ||
        from_version != (uint32_t)db->generation ||
        to_version <= from_version ||
        !transaction_begin(db)) {
        od_set_error(db, OD_ERROR_MIGRATION,
                     "Migration preconditions failed.");
        return false;
    }
    for (uint32_t version = from_version; version < to_version; version++) {
        if (!migration(db, version, context)) {
            transaction_rollback(db);
            od_set_error(db, OD_ERROR_MIGRATION,
                         "Migration callback failed.");
            return false;
        }
    }
    db->transaction->working.generation = to_version;
    if (!transaction_commit(db)) {
        return false;
    }
    return true;
}

bool opendata_vacuum(Database *db) {
    if (db == NULL) {
        return false;
    }
    if ((db->open_flags & OPENDATA_OPEN_READONLY) != 0) {
        od_set_error(db, OD_ERROR_READONLY, "Cannot vacuum read-only database.");
        return false;
    }
    for (uint32_t t = 0; t < db->table_count; t++) {
        Table *table = db->tables[t];
        if (table == NULL) {
            continue;
        }
        if (table->chunk_count < table->chunk_capacity) {
            if (table->chunk_count == 0) {
                od_free(table->owner, table->row_chunks,
                        (size_t)table->chunk_capacity * sizeof(*table->row_chunks));
                table->row_chunks = NULL;
                table->chunk_capacity = 0;
            } else {
                RowChunk **shrunk = od_realloc(
                    table->owner, table->row_chunks,
                    (size_t)table->chunk_capacity * sizeof(*shrunk),
                    (size_t)table->chunk_count * sizeof(*shrunk));
                if (shrunk != NULL) {
                    table->row_chunks = shrunk;
                    table->chunk_capacity = table->chunk_count;
                }
            }
        }
        if (table->virtual_type == VIRTUAL_TABLE_FTS5) {
            (void)opendata_fts_rebuild(table, 0);
        } else if (table->virtual_type == VIRTUAL_TABLE_RTREE) {
            (void)opendata_rtree_rebuild(table, 0, 1, 2, 3);
        }
    }
    if (!db_persist_mutation(db)) {
        return false;
    }
    printf("Database vacuumed and compacted successfully.\n");
    return true;
}



/* ============================================================================
 * Flash-Aware Wear-Leveling VFS Profile
 * ============================================================================ */

typedef struct {
    FILE *fp;
    size_t block_size;
    uint8_t *block_buffer;
    size_t buffered_bytes;
    int64_t current_block_offset;
} FlashVfsFile;

static OpenDataFile *flash_vfs_open(void *context, const char *path, const char *mode) {
    (void)context;
    FILE *fp = fopen(path, mode);
    if (fp == NULL) return NULL;
    FlashVfsFile *f = malloc(sizeof(FlashVfsFile));
    if (f == NULL) {
        fclose(fp);
        return NULL;
    }
    f->fp = fp;
    f->block_size = 4096;
    f->block_buffer = malloc(f->block_size);
    f->buffered_bytes = 0;
    f->current_block_offset = 0;
    if (f->block_buffer == NULL) {
        free(f);
        fclose(fp);
        return NULL;
    }
    return (OpenDataFile *)f;
}

static size_t flash_vfs_read(void *context, OpenDataFile *file, void *buffer, size_t size) {
    (void)context;
    FlashVfsFile *f = (FlashVfsFile *)file;
    if (f == NULL || f->fp == NULL) return 0;
    if (f->buffered_bytes > 0) {
        fwrite(f->block_buffer, 1, f->buffered_bytes, f->fp);
        f->buffered_bytes = 0;
    }
    return fread(buffer, 1, size, f->fp);
}

static size_t flash_vfs_write(void *context, OpenDataFile *file, const void *buffer, size_t size) {
    (void)context;
    FlashVfsFile *f = (FlashVfsFile *)file;
    if (f == NULL || f->fp == NULL) return 0;

    /* If write is small, buffer it into block-aligned chunks */
    const uint8_t *src = (const uint8_t *)buffer;
    size_t remaining = size;

    while (remaining > 0) {
        size_t space = f->block_size - f->buffered_bytes;
        size_t to_copy = remaining < space ? remaining : space;
        memcpy(f->block_buffer + f->buffered_bytes, src, to_copy);
        f->buffered_bytes += to_copy;
        src += to_copy;
        remaining -= to_copy;

        if (f->buffered_bytes == f->block_size) {
            size_t written = fwrite(f->block_buffer, 1, f->block_size, f->fp);
            f->buffered_bytes = 0;
            if (written != f->block_size) {
                return size - remaining;
            }
        }
    }
    return size;
}

static bool flash_vfs_seek(void *context, OpenDataFile *file, int64_t offset, int origin) {
    (void)context;
    FlashVfsFile *f = (FlashVfsFile *)file;
    if (f == NULL || f->fp == NULL) return false;
    if (f->buffered_bytes > 0) {
        fwrite(f->block_buffer, 1, f->buffered_bytes, f->fp);
        f->buffered_bytes = 0;
    }
#if defined(_WIN32) || defined(_WIN64)
    return _fseeki64(f->fp, offset, origin) == 0;
#else
    return fseeko(f->fp, (off_t)offset, origin) == 0;
#endif
}

static int64_t flash_vfs_tell(void *context, OpenDataFile *file) {
    (void)context;
    FlashVfsFile *f = (FlashVfsFile *)file;
    if (f == NULL || f->fp == NULL) return -1;
#if defined(_WIN32) || defined(_WIN64)
    int64_t pos = (int64_t)_ftelli64(f->fp);
#else
    int64_t pos = (int64_t)ftello(f->fp);
#endif
    return pos + (int64_t)f->buffered_bytes;
}

static bool flash_vfs_sync(void *context, OpenDataFile *file) {
    (void)context;
    FlashVfsFile *f = (FlashVfsFile *)file;
    if (f == NULL || f->fp == NULL) return false;
    if (f->buffered_bytes > 0) {
        fwrite(f->block_buffer, 1, f->buffered_bytes, f->fp);
        f->buffered_bytes = 0;
    }
    return fflush(f->fp) == 0 &&
#if defined(_WIN32) || defined(_WIN64)
           FlushFileBuffers((HANDLE)_get_osfhandle(_fileno(f->fp))) != 0;
#else
           fsync(fileno(f->fp)) == 0;
#endif
}

static bool flash_vfs_close(void *context, OpenDataFile *file) {
    (void)context;
    FlashVfsFile *f = (FlashVfsFile *)file;
    if (f == NULL) return false;
    bool ok = true;
    if (f->fp != NULL) {
        if (f->buffered_bytes > 0) {
            fwrite(f->block_buffer, 1, f->buffered_bytes, f->fp);
            f->buffered_bytes = 0;
        }
        ok = (fclose(f->fp) == 0);
    }
    if (f->block_buffer != NULL) {
        free(f->block_buffer);
    }
    free(f);
    return ok;
}

static bool flash_vfs_remove(void *context, const char *path) {
    (void)context;
    return remove(path) == 0;
}

static bool flash_vfs_replace(void *context, const char *temporary, const char *destination) {
    (void)context;
    return db_replace_file(temporary, destination);
}

static bool flash_vfs_lock(void *context, const char *path, bool exclusive) {
    (void)context;
    (void)path;
    (void)exclusive;
    return true;
}

static bool flash_vfs_unlock(void *context, const char *path) {
    (void)context;
    (void)path;
    return true;
}

static OpenDataVfs g_flash_vfs_instance = {
    sizeof(OpenDataVfs),
    OPENDATACORE_VFS_ABI_VERSION,
    OPENDATA_VFS_RANDOM_ACCESS | OPENDATA_VFS_FILE_SYNC | OPENDATA_VFS_ATOMIC_REPLACE |
    OPENDATA_VFS_PROCESS_LOCK | OPENDATA_VFS_DIRECTORY_SYNC | OPENDATA_VFS_FLASH_AWARE,
    flash_vfs_open,
    flash_vfs_read,
    flash_vfs_write,
    flash_vfs_seek,
    flash_vfs_tell,
    flash_vfs_sync,
    flash_vfs_close,
    flash_vfs_remove,
    flash_vfs_replace,
    flash_vfs_lock,
    flash_vfs_unlock,
    NULL
};

const OpenDataVfs *opendata_flash_vfs(size_t block_size) {
    (void)block_size;
    return &g_flash_vfs_instance;
}
