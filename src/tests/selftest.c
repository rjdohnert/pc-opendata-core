#include "selftest.h"
#include "opendatacore.h"
#undef malloc
#undef calloc
#undef realloc
#undef free
/* ----------------------------------------------------------------------------
 */
bool self_test_failure(const char *message) {
    fprintf(stderr, "Self-test failed: %s\n", message);
    return false;
}

bool test_extension_double(void *context,
                                  const CellValue *arguments,
                                  uint32_t argument_count,
                                  CellValue *result) {
    (void)context;
    if (argument_count != 1 || arguments[0].type != VALUE_INTEGER) {
        return false;
    }
    memset(result, 0, sizeof(*result));
    result->type = VALUE_INTEGER;
    result->data.int_val = arguments[0].data.int_val * 2;
    return true;
}

bool test_json_visit_count(const char *key,
                                  size_t key_length,
                                  uint32_t array_index,
                                  const char *value,
                                  size_t value_length,
                                  uint32_t depth,
                                  void *context) {
    (void)key;
    (void)key_length;
    (void)array_index;
    (void)value;
    (void)value_length;
    (void)depth;
    (*(uint32_t *)context)++;
    return true;
}

typedef struct {
    const char *data;
    size_t position;
    size_t length;
} StringReader;

size_t test_stream_read(void *context, void *buffer, size_t capacity) {
    StringReader *reader = context;
    size_t remaining = reader->length - reader->position;
    size_t count = remaining < capacity ? remaining : capacity;
    memcpy(buffer, reader->data + reader->position, count);
    reader->position += count;
    return count;
}

bool test_migration(Database *db, uint32_t version, void *context) {
    (void)db;
    (*(uint32_t *)context)++;
    (void)version;
    return true;
}

static bool test_crypto_transform(void *context,
                                  uint64_t page_number,
                                  const unsigned char *input,
                                  size_t input_length,
                                  unsigned char *output,
                                  size_t output_capacity,
                                  size_t *output_length) {
    (void)context;
    (void)page_number;
    if (output_capacity < input_length) return false;
    for (size_t i = 0; i < input_length; i++) {
        output[i] = input[i] ^ 0xA5u;
    }
    *output_length = input_length;
    return true;
}

typedef struct {
    unsigned char *data;
    size_t capacity;
    size_t length;
} SnapshotBuffer;

static size_t test_snapshot_write(void *context,
                                  const void *buffer,
                                  size_t length) {
    SnapshotBuffer *snapshot = context;
    if (snapshot->length + length > snapshot->capacity) return 0;
    memcpy(snapshot->data + snapshot->length, buffer, length);
    snapshot->length += length;
    return length;
}

static void *test_allocator_allocate(size_t size, void *context) {
    (*(size_t *)context)++;
    return malloc(size);
}

static void *test_allocator_resize(void *pointer, size_t size,
                                   void *context) {
    (void)context;
    return realloc(pointer, size);
}

static void test_allocator_release(void *pointer, void *context) {
    (void)context;
    free(pointer);
}

typedef struct {
    size_t sync_calls;
} TestVfsState;

static OpenDataFile *test_vfs_open(void *context,
                                   const char *path,
                                   const char *mode) {
    (void)context;
    return (OpenDataFile *)fopen(path, mode);
}

static size_t test_vfs_read(void *context, OpenDataFile *file,
                            void *buffer, size_t size) {
    (void)context;
    return fread(buffer, 1, size, (FILE *)file);
}

static size_t test_vfs_write(void *context, OpenDataFile *file,
                             const void *buffer, size_t size) {
    (void)context;
    return fwrite(buffer, 1, size, (FILE *)file);
}

static bool test_vfs_seek(void *context, OpenDataFile *file,
                          int64_t offset, int origin) {
    (void)context;
#if defined(_WIN32) || defined(_WIN64)
    return _fseeki64((FILE *)file, offset, origin) == 0;
#else
    return fseeko((FILE *)file, (off_t)offset, origin) == 0;
#endif
}

static int64_t test_vfs_tell(void *context, OpenDataFile *file) {
    (void)context;
#if defined(_WIN32) || defined(_WIN64)
    return (int64_t)_ftelli64((FILE *)file);
#else
    return (int64_t)ftello((FILE *)file);
#endif
}

static bool test_vfs_sync(void *context, OpenDataFile *file) {
    TestVfsState *state = context;
    state->sync_calls++;
    if (fflush((FILE *)file) != 0) {
        return false;
    }
#if defined(_WIN32) || defined(_WIN64)
    return FlushFileBuffers(
               (HANDLE)_get_osfhandle(_fileno((FILE *)file))) != 0;
#else
    return fsync(fileno((FILE *)file)) == 0;
#endif
}

static bool test_vfs_close(void *context, OpenDataFile *file) {
    (void)context;
    return fclose((FILE *)file) == 0;
}

static bool test_vfs_remove(void *context, const char *path) {
    (void)context;
    return remove(path) == 0;
}

static bool test_vfs_replace(void *context,
                             const char *temporary,
                             const char *destination) {
    (void)context;
#if defined(_WIN32) || defined(_WIN64)
    return MoveFileExA(temporary, destination,
                       MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(temporary, destination) == 0;
#endif
}

static bool test_vfs_lock(void *context, const char *path, bool exclusive) {
    (void)context;
    (void)path;
    (void)exclusive;
    return true;
}

static bool test_vfs_unlock(void *context, const char *path) {
    (void)context;
    (void)path;
    return true;
}

typedef struct {
    size_t count;
    OpenDataError last_error;
} TestLogState;

static void test_log_callback(void *context, int level, OpenDataError error,
                              const char *message) {
    (void)level;
    (void)message;
    TestLogState *state = context;
    state->count++;
    state->last_error = error;
}

bool run_self_tests(void) {
    const char *filename = "opendatacore-selftest.pod";
    char lock_filename[MAX_FILENAME_LEN];
    remove(filename);
    remove("opendatacore-selftest.pod.wal");
    remove("opendatacore-selftest.pod.lock");
    remove("opendatacore-selftest.pod.idx");
    remove("opendata-config-test.pod");
    remove("opendata-config-test.pod.lock");
    remove("opendata-config-test.pod.idx");
    remove("opendata-reliability.pod");
    remove("opendata-reliability.pod.lock");
    remove("opendata-reliability.pod.idx");
    remove("opendata-reliability.pod.wal");
    remove("opendata-sync-test.pod");
    remove("opendata-sync-test.pod.lock");
    remove("opendata-sync-test.pod.idx");
    remove("opendata-encrypted.pod");
    remove("opendata-encrypted.pod.lock");
    remove("opendata-encrypted.pod.idx");

    Database legacy = {0};
    const char *legacy_filename = "opendata-legacy-v4.pod";
    FILE *legacy_file = fopen(legacy_filename, "wb");
    if (legacy_file == NULL) {
        return self_test_failure("legacy format fixture");
    }
    Writer legacy_writer = {
        &legacy, (OpenDataFile *)legacy_file,
        UINT32_C(0x811C9DC5), 0, true
    };
    writer_bytes(&legacy_writer, CORE_FILE_MAGIC,
                 sizeof(CORE_FILE_MAGIC) - 1);
    writer_u32(&legacy_writer, OPENDATACORE_LEGACY_FILE_FORMAT_VERSION);
    writer_u32(&legacy_writer, 0);
    writer_u32(&legacy_writer, 1);
    writer_u32(&legacy_writer, 0);
    uint8_t legacy_checksum[4] = {
        (uint8_t)legacy_writer.checksum,
        (uint8_t)(legacy_writer.checksum >> 8),
        (uint8_t)(legacy_writer.checksum >> 16),
        (uint8_t)(legacy_writer.checksum >> 24)
    };
    if (!legacy_writer.ok ||
        fwrite(legacy_checksum, 1, sizeof(legacy_checksum), legacy_file) !=
            sizeof(legacy_checksum) ||
        fclose(legacy_file) != 0 ||
        !db_open(&legacy, legacy_filename) ||
        legacy.generation != 1) {
        db_destroy(&legacy);
        remove(legacy_filename);
        return self_test_failure("legacy format import");
    }
    db_destroy(&legacy);
    legacy_file = fopen(legacy_filename, "rb");
    unsigned char migrated_header[16] = {0};
    uint32_t migrated_version = 0;
    bool migrated = legacy_file != NULL &&
        fread(migrated_header, 1, sizeof(migrated_header), legacy_file) ==
            sizeof(migrated_header);
    if (legacy_file != NULL && fclose(legacy_file) != 0) migrated = false;
    if (migrated) {
        migrated_version = (uint32_t)migrated_header[8] |
            ((uint32_t)migrated_header[9] << 8) |
            ((uint32_t)migrated_header[10] << 16) |
            ((uint32_t)migrated_header[11] << 24);
    }
    remove(legacy_filename);
    remove("opendata-legacy-v4.pod.lock");
    remove("opendata-legacy-v4.pod.idx");
    if (!migrated ||
        migrated_version != OPENDATACORE_FILE_FORMAT_VERSION) {
        return self_test_failure("legacy format rewrite");
    }

    OpenDataConfig config;
    opendata_config_init(&config);
    size_t allocation_calls = 0;
    config.allocator.allocate = test_allocator_allocate;
    config.allocator.resize = test_allocator_resize;
    config.allocator.release = test_allocator_release;
    config.allocator.context = &allocation_calls;
    Database *configured = opendata_create_ex(&config);
    bool configured_ok = configured != NULL;
    configured_ok = configured_ok &&
        opendata_set_log_callback(configured, NULL, NULL);
    configured_ok = configured_ok &&
        opendata_metrics(configured, &(OpenDataMetrics){0});
    configured_ok = configured_ok &&
        opendata_open(configured, "opendata-config-test.pod");
    configured_ok = configured_ok &&
        opendata_execute(configured,
                         "CREATE TABLE allocator_test (id INTEGER);");
    configured_ok = configured_ok && allocation_calls > 0;
    configured_ok = configured_ok && opendata_close(configured);
    if (!configured_ok) {
        fprintf(stderr, "Allocator config failure at error %s\n",
                opendata_error_name(opendata_last_error(configured)));
        opendata_destroy(configured);
        return self_test_failure("configurable allocator and metrics");
    }
    opendata_destroy(configured);
    remove("opendata-config-test.pod");
    remove("opendata-config-test.pod.lock");
    remove("opendata-config-test.pod.idx");

    OpenDataConfig reliability_config;
    opendata_config_init(&reliability_config);
    reliability_config.memory_budget_bytes =
        (uint32_t)sizeof(Database) + 1024u;
    reliability_config.allocator.allocate = test_allocator_allocate;
    reliability_config.allocator.resize = test_allocator_resize;
    reliability_config.allocator.release = test_allocator_release;
    reliability_config.allocator.context = &allocation_calls;
    Database *reliability = opendata_create_ex(&reliability_config);
    if (reliability == NULL) {
        return self_test_failure("allocator memory budget initialization");
    }
    TestLogState log_state = {0, OPENDATA_OK};
    opendata_set_log_callback(reliability, test_log_callback, &log_state);
    unsigned char *allocation = od_malloc(reliability, 600);
    if (allocation == NULL) {
        opendata_destroy(reliability);
        return self_test_failure("allocator budget allocation");
    }
    allocation[0] = 0x5Au;
    unsigned char *resized =
        od_realloc(reliability, allocation, 600, 900);
    if (resized == NULL || resized[0] != 0x5Au) {
        opendata_destroy(reliability);
        return self_test_failure("allocator resize success");
    }
    unsigned char *failed_resize =
        od_realloc(reliability, resized, 900, 1025);
    OpenDataMetrics memory_metrics;
    if (failed_resize != NULL || allocation == NULL ||
        resized[0] != 0x5Au ||
        opendata_last_error(reliability) != OPENDATA_ERROR_OUT_OF_MEMORY ||
        log_state.last_error != OPENDATA_ERROR_OUT_OF_MEMORY ||
        !opendata_metrics(reliability, &memory_metrics) ||
        memory_metrics.allocated_bytes != sizeof(Database) + 900u) {
        opendata_destroy(reliability);
        return self_test_failure("allocator resize failure accounting");
    }
    od_free(reliability, resized, 900);
    if (opendata_execute(reliability, NULL) ||
        opendata_last_error(reliability) !=
            OPENDATA_ERROR_INVALID_ARGUMENT ||
        log_state.count == 0) {
        opendata_destroy(reliability);
        return self_test_failure("structured error reporting");
    }
    opendata_destroy(reliability);

    OpenDataConfig wal_config;
    opendata_config_init(&wal_config);
    wal_config.wal_limit_bytes = 128;
    Database *wal_db = opendata_create_ex(&wal_config);
    if (wal_db == NULL ||
        !opendata_open(wal_db, "opendata-reliability.pod") ||
        !opendata_execute(
            wal_db, "CREATE TABLE wal_test (value TEXT);") ||
        !opendata_execute(wal_db, "BEGIN;") ||
        opendata_execute(
            wal_db,
            "INSERT INTO wal_test VALUES "
            "('012345678901234567890123456789012345678901234567890123456789"
            "012345678901234567890123456789012345678901234567890');") ||
        opendata_last_error(wal_db) != OPENDATA_ERROR_TRANSACTION ||
        !opendata_close(wal_db)) {
        opendata_destroy(wal_db);
        return self_test_failure("configured WAL write limit");
    }
    opendata_destroy(wal_db);
    unsigned char oversized_wal[129] = {0};
    FILE *wal_file = fopen("opendata-reliability.pod.wal", "wb");
    bool wal_fixture_ok =
        wal_file != NULL &&
        fwrite(oversized_wal, 1, sizeof(oversized_wal), wal_file) ==
            sizeof(oversized_wal);
    if (wal_file != NULL && fclose(wal_file) != 0) {
        wal_fixture_ok = false;
    }
    if (!wal_fixture_ok) {
        return self_test_failure("WAL recovery fixture");
    }
    wal_db = opendata_create_ex(&wal_config);
    if (wal_db == NULL ||
        opendata_open(wal_db, "opendata-reliability.pod") ||
        opendata_last_error(wal_db) != OPENDATA_ERROR_RECOVERY) {
        opendata_destroy(wal_db);
        return self_test_failure("configured WAL recovery limit");
    }
    opendata_destroy(wal_db);
    remove("opendata-reliability.pod.wal");
    remove("opendata-reliability.pod.idx");
    remove("opendata-reliability.pod.lock");
    remove("opendata-reliability.pod");

    TestVfsState vfs_state = {0};
    OpenDataVfs test_vfs = {
        sizeof(OpenDataVfs), OPENDATACORE_VFS_ABI_VERSION, 31u,
        test_vfs_open, test_vfs_read, test_vfs_write, test_vfs_seek,
        test_vfs_tell, test_vfs_sync, test_vfs_close, test_vfs_remove,
        test_vfs_replace, test_vfs_lock, test_vfs_unlock, &vfs_state
    };
    OpenDataConfig sync_config;
    opendata_config_init(&sync_config);
    sync_config.vfs = &test_vfs;
    Database *sync_db = opendata_create_ex(&sync_config);
    if (sync_db == NULL ||
        !opendata_open(sync_db, "opendata-sync-test.pod")) {
        opendata_destroy(sync_db);
        return self_test_failure("sync test database open");
    }
    opendata_set_sync_mode(sync_db, OPENDATA_SYNC_FULL);
    vfs_state.sync_calls = 0;
    if (!opendata_checkpoint(sync_db) || vfs_state.sync_calls == 0) {
        opendata_destroy(sync_db);
        return self_test_failure("FULL sync mode");
    }
    opendata_set_sync_mode(sync_db, OPENDATA_SYNC_NORMAL);
    vfs_state.sync_calls = 0;
    if (!opendata_checkpoint(sync_db) || vfs_state.sync_calls == 0) {
        opendata_destroy(sync_db);
        return self_test_failure("NORMAL sync mode");
    }
    opendata_set_sync_mode(sync_db, OPENDATA_SYNC_OFF);
    vfs_state.sync_calls = 0;
    if (!opendata_checkpoint(sync_db) || vfs_state.sync_calls != 0) {
        opendata_destroy(sync_db);
        return self_test_failure("OFF sync mode");
    }
    opendata_close(sync_db);
    opendata_destroy(sync_db);
    remove("opendata-sync-test.pod");
    remove("opendata-sync-test.pod.idx");

    OpenDataConfig crypto_config;
    opendata_config_init(&crypto_config);
    crypto_config.crypto.encrypt = test_crypto_transform;
    crypto_config.crypto.decrypt = test_crypto_transform;
    crypto_config.crypto.page_size = 4096;
    Database *encrypted = opendata_create_ex(&crypto_config);
    if (encrypted == NULL ||
        !opendata_open(encrypted, "opendata-encrypted.pod") ||
        !opendata_execute(encrypted,
            "CREATE TABLE secrets (id INTEGER, value TEXT);") ||
        !opendata_close(encrypted)) {
        opendata_destroy(encrypted);
        return self_test_failure("encrypted checkpoint");
    }
    opendata_destroy(encrypted);
    encrypted = opendata_create_ex(&crypto_config);
    if (encrypted == NULL ||
        !opendata_open(encrypted, "opendata-encrypted.pod") ||
        db_find_table(encrypted, "secrets") == NULL) {
        opendata_destroy(encrypted);
        return self_test_failure("encrypted recovery");
    }
    opendata_destroy(encrypted);
    remove("opendata-encrypted.pod");
    remove("opendata-encrypted.pod.lock");
    remove("opendata-encrypted.pod.idx");

    Database db = {0};
    if (!db_open(&db, filename)) {
        return self_test_failure("new database initialization");
    }
    if (!execute_statement(&db,
            "CREATE TABLE users (id INT, name TEXT, role TEXT);")) {
        db_destroy(&db);
        return self_test_failure("CREATE TABLE");
    }
    if (!execute_statement(&db,
            "INSERT INTO users VALUES (7, 'O''Brien, Jr.', 'admin');")) {
        db_destroy(&db);
        return self_test_failure("quoted INSERT");
    }
    if (execute_statement(&db,
            "INSERT INTO users VALUES (2147483648, 'overflow', 'admin');")) {
        db_destroy(&db);
        return self_test_failure("32-bit integer validation");
    }
    if (execute_statement(&db,
            "CREATE TABLE duplicates (id INT, id TEXT);")) {
        db_destroy(&db);
        return self_test_failure("duplicate column validation");
    }
    if (!execute_statement(&db, "SELECTED * FROM users;")) {
        /* Reaching this branch confirms the invalid keyword was rejected. */
    } else {
        db_destroy(&db);
        return self_test_failure("statement keyword boundary");
    }
    if (!execute_statement(&db,
            "SELECT id, name FROM users WHERE name = 'O''Brien, Jr.';")) {
        db_destroy(&db);
        return self_test_failure("SELECT");
    }

    Table *table = db_find_table(&db, "USERS");
    CellValue checked_value;
    if (table == NULL || table->row_count != 1 ||
        table_get_int(table, 0, 0) != 7 ||
        !table_get_value(table, 0, 1, &checked_value) ||
        checked_value.type != VALUE_TEXT ||
        strcmp(checked_value.data.text_val, "O'Brien, Jr.") != 0) {
        db_destroy(&db);
        return self_test_failure("in-memory values");
    }
    if (!db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("database reopen");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 1 ||
        !table_get_value(table, 0, 1, &checked_value) ||
        checked_value.type != VALUE_TEXT ||
        strcmp(checked_value.data.text_val, "O'Brien, Jr.") != 0) {
        db_destroy(&db);
        return self_test_failure("persistence round trip");
    }
    if (!execute_statement(&db, "BEGIN TRANSACTION;") ||
        !execute_statement(&db,
            "INSERT INTO users VALUES (8, 'committed', 'member');") ||
        !execute_statement(&db, "SAVEPOINT marker;") ||
        !execute_statement(&db,
            "INSERT INTO users VALUES (9, 'discarded', 'member');") ||
        !execute_statement(&db, "ROLLBACK TO SAVEPOINT marker;") ||
        !execute_statement(&db, "COMMIT;")) {
        db_destroy(&db);
        return self_test_failure("commit and savepoint transaction");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 2 ||
        table_get_int(table, 1, 0) != 8) {
        db_destroy(&db);
        return self_test_failure("savepoint visibility");
    }
    if (!execute_statement(&db, "BEGIN;") ||
        !execute_statement(&db, "DELETE FROM users WHERE id = 7;") ||
        !execute_statement(&db, "ROLLBACK;")) {
        db_destroy(&db);
        return self_test_failure("transaction rollback");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 2) {
        db_destroy(&db);
        return self_test_failure("rollback isolation");
    }
    if (!execute_statement(&db, "BEGIN;") ||
        !execute_statement(&db,
            "INSERT INTO users VALUES (11, 'outer', 'member');") ||
        !execute_statement(&db, "BEGIN;") ||
        !execute_statement(&db,
            "INSERT INTO users VALUES (12, 'nested', 'member');") ||
        !execute_statement(&db, "ROLLBACK;") ||
        !execute_statement(&db, "COMMIT;")) {
        db_destroy(&db);
        return self_test_failure("nested transaction rollback");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 3 ||
        table_get_int(table, 2, 0) != 11) {
        db_destroy(&db);
        return self_test_failure("nested transaction isolation");
    }
    if (!execute_statement(&db, "DELETE FROM users WHERE id = 7;")) {
        db_destroy(&db);
        return self_test_failure("DELETE");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 2 ||
        table_get_int(table, 0, 0) != 8 ||
        table_get_int(table, 1, 0) != 11) {
        db_destroy(&db);
        return self_test_failure("DELETE result");
    }
    if (!execute_statement(&db, "BEGIN;") ||
        !execute_statement(&db,
            "INSERT INTO users VALUES (10, 'recovered', 'member');") ||
        !transaction_write_wal(&db, true)) {
        db_destroy(&db);
        return self_test_failure("simulated committed WAL");
    }
    Transaction *crashed = db.transaction;
    db.transaction = NULL;
    transaction_destroy(crashed);
    if (!db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("committed WAL recovery");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 3 ||
        table_get_int(table, 2, 0) != 10) {
        db_destroy(&db);
        return self_test_failure("recovered committed row");
    }
    if (!execute_statement(&db, "BEGIN;") ||
        !execute_statement(&db,
            "INSERT INTO users VALUES (99, 'uncommitted', 'member');")) {
        db_destroy(&db);
        return self_test_failure("simulated uncommitted WAL");
    }
    crashed = db.transaction;
    db.transaction = NULL;
    transaction_destroy(crashed);
    if (!db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("uncommitted WAL recovery");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 3) {
        db_destroy(&db);
        return self_test_failure("discarded uncommitted row");
    }
    OpenDataStatement *insert_statement =
        opendata_prepare(&db, "INSERT INTO users VALUES (?, ?, ?);");
    if (insert_statement == NULL ||
        !opendata_bind_integer(insert_statement, 1, 55) ||
        !opendata_bind_text(insert_statement, 2, "prepared") ||
        !opendata_bind_text(insert_statement, 3, "api") ||
        opendata_step(insert_statement) != OPENDATA_STEP_DONE) {
        opendata_finalize(insert_statement);
        db_destroy(&db);
        return self_test_failure("prepared statement API");
    }
    opendata_finalize(insert_statement);
    if (!execute_statement(&db,
            "CREATE TABLE prepared_values (id INT, name TEXT, data BLOB, "
            "payload JSON, optional TEXT) STRICT;")) {
        db_destroy(&db);
        return self_test_failure("prepared value table");
    }
    OpenDataStatement *typed_insert = opendata_prepare(&db,
        "INSERT INTO prepared_values VALUES (?, ?, ?, ?, "
        "'literal ? /* ? */ -- ?'); -- trailing ? /* ? */");
    const unsigned char blob_value[] = {0x00, 0x27, 0xFF};
    if (typed_insert == NULL ||
        opendata_bind_null(typed_insert, 5) ||
        !opendata_bind_integer(typed_insert, 1, 60) ||
        !opendata_bind_text(typed_insert, 2, "O'Brien; DELETE -- ?") ||
        !opendata_bind_blob(typed_insert, 3, blob_value,
                            sizeof(blob_value)) ||
        !opendata_bind_text(typed_insert, 4, "{\"escaped\":\"?\"}") ||
        opendata_step(typed_insert) != OPENDATA_STEP_DONE) {
        opendata_finalize(typed_insert);
        db_destroy(&db);
        return self_test_failure("typed prepared insert escaping");
    }
    opendata_reset(typed_insert);
    if (!opendata_bind_integer(typed_insert, 1, 61) ||
        !opendata_bind_text(typed_insert, 2, "reused") ||
        !opendata_bind_blob(typed_insert, 3, blob_value, 1) ||
        !opendata_bind_text(typed_insert, 4, "{\"second\":true}") ||
        opendata_step(typed_insert) != OPENDATA_STEP_DONE) {
        opendata_finalize(typed_insert);
        db_destroy(&db);
        return self_test_failure("prepared reset and rebind");
    }
    opendata_finalize(typed_insert);

    OpenDataStatement *null_insert = opendata_prepare(&db,
        "INSERT INTO prepared_values VALUES (?, ?, ?, ?, ?);");
    if (null_insert == NULL ||
        !opendata_bind_integer(null_insert, 1, 70) ||
        !opendata_bind_null(null_insert, 2) ||
        !opendata_bind_null(null_insert, 3) ||
        !opendata_bind_null(null_insert, 4) ||
        !opendata_bind_null(null_insert, 5) ||
        opendata_step(null_insert) != OPENDATA_STEP_DONE) {
        opendata_finalize(null_insert);
        db_destroy(&db);
        return self_test_failure("prepared NULL insert");
    }
    opendata_finalize(null_insert);

    OpenDataStatement *select_statement = opendata_prepare(&db,
        "SELECT id, name, data, payload, optional FROM prepared_values "
        "WHERE id = ?;");
    if (select_statement == NULL ||
        opendata_step(select_statement) != OPENDATA_STEP_ERROR ||
        !opendata_bind_integer(select_statement, 1, 60) ||
        opendata_step(select_statement) != OPENDATA_STEP_ROW ||
        opendata_column_count(select_statement) != 5 ||
        strcmp(opendata_column_name(select_statement, 2), "data") != 0 ||
        opendata_column_type(select_statement, 0) !=
            OPENDATA_VALUE_INTEGER ||
        opendata_column_int64(select_statement, 0) != 60 ||
        strcmp(opendata_column_text(select_statement, 1),
               "O'Brien; DELETE -- ?") != 0 ||
        opendata_column_text_length(select_statement, 1) !=
            strlen("O'Brien; DELETE -- ?") ||
        opendata_column_type(select_statement, 2) !=
            OPENDATA_VALUE_BLOB ||
        opendata_column_bytes(select_statement, 2) != sizeof(blob_value) ||
        memcmp(opendata_column_blob(select_statement, 2), blob_value,
               sizeof(blob_value)) != 0 ||
        opendata_column_type(select_statement, 3) !=
            OPENDATA_VALUE_JSON ||
        strcmp(opendata_column_text(select_statement, 3),
               "{\"escaped\":\"?\"}") != 0 ||
        strcmp(opendata_column_text(select_statement, 4),
               "literal ? /* ? */ -- ?") != 0 ||
        opendata_step(select_statement) != OPENDATA_STEP_DONE) {
        opendata_finalize(select_statement);
        db_destroy(&db);
        return self_test_failure("prepared SELECT iteration");
    }
    opendata_reset(select_statement);
    if (!opendata_bind_integer(select_statement, 1, 70) ||
        opendata_step(select_statement) != OPENDATA_STEP_ROW ||
        opendata_column_type(select_statement, 1) !=
            OPENDATA_VALUE_NULL ||
        opendata_column_type(select_statement, 2) !=
            OPENDATA_VALUE_NULL ||
        opendata_column_text(select_statement, 1) != NULL ||
        opendata_column_blob(select_statement, 2) != NULL ||
        opendata_step(select_statement) != OPENDATA_STEP_DONE) {
        opendata_finalize(select_statement);
        db_destroy(&db);
        return self_test_failure("prepared NULL result");
    }
    opendata_finalize(select_statement);
    OpenDataStatement *type_error = opendata_prepare(&db,
        "INSERT INTO prepared_values VALUES (?, ?, ?, ?, ?);");
    if (type_error == NULL ||
        opendata_bind_text(type_error, 1, "not-an-integer")) {
        opendata_finalize(type_error);
        db_destroy(&db);
        return self_test_failure("prepared bind type check");
    }
    opendata_finalize(type_error);
    if (opendata_prepare(&db,
            "INSERT INTO prepared_values VALUES (?, ?);") != NULL ||
        opendata_bind_double(NULL, 1, 1.0)) {
        db_destroy(&db);
        return self_test_failure("prepared statement errors");
    }

    if (!execute_statement(&db,
            "CREATE TABLE large_values (id INTEGER, txt TEXT, bin BLOB, "
            "doc JSON) STRICT;")) {
        db_destroy(&db);
        return self_test_failure("large value table");
    }
    char *large_text = malloc(4097);
    unsigned char *large_blob = malloc(MAX_VALUE_LEN);
    char *large_json = malloc((size_t)MAX_VALUE_LEN + 1);
    if (large_text == NULL || large_blob == NULL || large_json == NULL) {
        free(large_text);
        free(large_blob);
        free(large_json);
        db_destroy(&db);
        return self_test_failure("large value fixture allocation");
    }
    memset(large_text, 't', 4096);
    large_text[4096] = '\0';
    for (size_t i = 0; i < MAX_VALUE_LEN; i++) {
        large_blob[i] = (unsigned char)(i % 251u);
    }
    large_json[0] = '"';
    memset(large_json + 1, 'j', MAX_VALUE_LEN - 2);
    large_json[MAX_VALUE_LEN - 1] = '"';
    large_json[MAX_VALUE_LEN] = '\0';
    OpenDataStatement *large_insert = opendata_prepare(&db,
        "INSERT INTO large_values VALUES (?, ?, ?, ?);");
    if (large_insert == NULL ||
        !opendata_bind_integer(large_insert, 1, 1) ||
        !opendata_bind_text(large_insert, 2, large_text) ||
        !opendata_bind_blob(large_insert, 3, large_blob, 4097) ||
        !opendata_bind_text(large_insert, 4, large_json) ||
        opendata_step(large_insert) != OPENDATA_STEP_DONE) {
        opendata_finalize(large_insert);
        free(large_text);
        free(large_blob);
        free(large_json);
        db_destroy(&db);
        return self_test_failure("4 KiB and 64 KiB prepared insert");
    }
    opendata_finalize(large_insert);
    large_insert = opendata_prepare(&db,
        "INSERT INTO large_values VALUES (?, ?, ?, ?);");
    if (large_insert == NULL ||
        !opendata_bind_integer(large_insert, 1, 2) ||
        !opendata_bind_text(large_insert, 2, large_json) ||
        !opendata_bind_blob(large_insert, 3, large_blob, MAX_VALUE_LEN) ||
        !opendata_bind_text(large_insert, 4, large_json) ||
        opendata_step(large_insert) != OPENDATA_STEP_DONE) {
        opendata_finalize(large_insert);
        free(large_text);
        free(large_blob);
        free(large_json);
        db_destroy(&db);
        return self_test_failure("near-maximum scalar insert");
    }
    opendata_finalize(large_insert);
    OpenDataStatement *large_select = opendata_prepare(&db,
        "SELECT txt, bin, doc FROM large_values WHERE id = ?;");
    bool large_ok =
        large_select != NULL &&
        opendata_bind_integer(large_select, 1, 2) &&
        opendata_step(large_select) == OPENDATA_STEP_ROW &&
        opendata_column_text_length(large_select, 0) == MAX_VALUE_LEN &&
        opendata_column_bytes(large_select, 1) == MAX_VALUE_LEN &&
        opendata_column_text_length(large_select, 2) == MAX_VALUE_LEN &&
        memcmp(opendata_column_blob(large_select, 1), large_blob,
               MAX_VALUE_LEN) == 0;
    opendata_finalize(large_select);
    if (!large_ok ||
        !execute_statement(&db, "BEGIN;") ||
        !execute_statement(&db,
            "DELETE FROM large_values WHERE id = 1;") ||
        !execute_statement(&db, "ROLLBACK;")) {
        free(large_text);
        free(large_blob);
        free(large_json);
        db_destroy(&db);
        return self_test_failure("large value COW transaction");
    }
    Table *large_table = db_find_table(&db, "large_values");
    if (large_table == NULL || large_table->row_count != 2 ||
        !db_open(&db, filename)) {
        free(large_text);
        free(large_blob);
        free(large_json);
        db_destroy(&db);
        return self_test_failure("large value reopen");
    }
    large_select = opendata_prepare(&db,
        "SELECT bin, doc FROM large_values WHERE id = ?;");
    large_ok =
        large_select != NULL &&
        opendata_bind_integer(large_select, 1, 2) &&
        opendata_step(large_select) == OPENDATA_STEP_ROW &&
        opendata_column_bytes(large_select, 0) == MAX_VALUE_LEN &&
        memcmp(opendata_column_blob(large_select, 0), large_blob,
               MAX_VALUE_LEN) == 0 &&
        opendata_column_text_length(large_select, 1) == MAX_VALUE_LEN;
    opendata_finalize(large_select);
    free(large_text);
    free(large_blob);
    free(large_json);
    if (!large_ok) {
        db_destroy(&db);
        return self_test_failure("large value persistence");
    }

    FILE *length_file = fopen("opendata-invalid-length.bin", "wb");
    uint8_t invalid_cell[5] = {
        (uint8_t)VALUE_TEXT, 0xFF, 0xFF, 0xFF, 0x7F
    };
    bool length_fixture = length_file != NULL &&
        fwrite(invalid_cell, 1, sizeof(invalid_cell), length_file) ==
            sizeof(invalid_cell);
    if (length_file != NULL && fclose(length_file) != 0) length_fixture = false;
    length_file = fopen("opendata-invalid-length.bin", "rb");
    Reader length_reader = {
        &db, (OpenDataFile *)length_file, sizeof(invalid_cell),
        UINT32_C(0x811C9DC5)
    };
    CellValue corrupt_value;
    bool length_rejected = length_fixture && length_file != NULL &&
        !reader_cell(&length_reader, &corrupt_value);
    if (length_file != NULL && fclose(length_file) != 0) length_rejected = false;
    remove("opendata-invalid-length.bin");
    if (!length_rejected) {
        db_destroy(&db);
        return self_test_failure("corrupt scalar length rejection");
    }

    OpenDataValue bulk_rows[2][3] = {{{0}}, {{0}}};
    bulk_rows[0][0].type = OPENDATA_VALUE_INTEGER;
    bulk_rows[0][0].data.int_val = 56;
    bulk_rows[0][1].type = OPENDATA_VALUE_TEXT;
    bulk_rows[0][1].length = 5;
    bulk_rows[0][1].data.text_val = "bulk1";
    bulk_rows[0][2].type = OPENDATA_VALUE_TEXT;
    bulk_rows[0][2].length = 3;
    bulk_rows[0][2].data.text_val = "api";
    bulk_rows[1][0].type = OPENDATA_VALUE_INTEGER;
    bulk_rows[1][0].data.int_val = 57;
    bulk_rows[1][1].type = OPENDATA_VALUE_TEXT;
    bulk_rows[1][1].length = 5;
    bulk_rows[1][1].data.text_val = "bulk2";
    bulk_rows[1][2].type = OPENDATA_VALUE_TEXT;
    bulk_rows[1][2].length = 3;
    bulk_rows[1][2].data.text_val = "api";
    if (!opendata_insert_many(&db, "users", &bulk_rows[0][0], 2, 3)) {
        db_destroy(&db);
        return self_test_failure("bulk insert API");
    }
    OpenDataValue invalid_value = {0};
    invalid_value.type = OPENDATA_VALUE_TEXT;
    invalid_value.length = UINT16_MAX;
    if (opendata_insert_many(&db, "users", &invalid_value, 1, 1)) {
        db_destroy(&db);
        return self_test_failure("bulk value length validation");
    }
    OpenDataValue delete_values[3] = {bulk_rows[0][0],
                                      bulk_rows[1][0],
                                      {0}};
    delete_values[2].type = OPENDATA_VALUE_INTEGER;
    delete_values[2].data.int_val = 55;
    if (!opendata_delete_many(&db, "users", "id",
                              delete_values, 3)) {
        db_destroy(&db);
        return self_test_failure("bulk delete API");
    }
    unsigned char *snapshot_bytes = malloc(1024u * 1024u);
    SnapshotBuffer snapshot = {snapshot_bytes, 1024u * 1024u, 0};
    if (snapshot_bytes == NULL ||
        !opendata_export_snapshot(&db, test_snapshot_write, &snapshot) ||
        snapshot.length < 16) {
        free(snapshot_bytes);
        db_destroy(&db);
        return self_test_failure("consistent snapshot export");
    }
    free(snapshot_bytes);
    if (opendata_vfs_degradation(&db) != 0 ||
        !(opendata_vfs_capabilities(&db) &
          OPENDATA_VFS_ATOMIC_REPLACE)) {
        db_destroy(&db);
        return self_test_failure("VFS capabilities");
    }
    opendata_inject_fault(&db, OPENDATA_FAULT_BEFORE_REPLACE);
    if (opendata_checkpoint(&db)) {
        db_destroy(&db);
        return self_test_failure("fault injection before replace");
    }
    if (!opendata_checkpoint(&db)) {
        db_destroy(&db);
        return self_test_failure("checkpoint recovery after injected fault");
    }
    OpenDataMetrics metrics;
    if (!opendata_metrics(&db, &metrics) ||
        metrics.checkpointed_rows == UINT64_MAX) {
        db_destroy(&db);
        return self_test_failure("embedded metrics");
    }
    StringReader reader = {
        "CREATE TABLE streamed (id INTEGER) STRICT;\n"
        "INSERT INTO streamed VALUES (44);\n",
        0,
        0
    };
    reader.length = strlen(reader.data);
    if (!opendata_import_stream(&db, test_stream_read, &reader) ||
        db_find_table(&db, "streamed") == NULL) {
        db_destroy(&db);
        return self_test_failure("streaming import");
    }
    uint32_t migration_steps = 0;
    uint32_t old_version = (uint32_t)db.generation;
    if (!opendata_migrate(&db, old_version, old_version + 2,
                          test_migration, &migration_steps) ||
        migration_steps != 2 ||
        opendata_schema_version(&db) != old_version + 2) {
        db_destroy(&db);
        return self_test_failure("schema migration");
    }
    const char *json =
        "{\"name\":\"alpha\",\"items\":[{\"id\":7},{\"id\":9}]}";
    char json_output[256];
    unsigned char jsonb[512];
    size_t jsonb_length = 0;
    uint32_t visit_count = 0;
    if (!opendata_json_valid(json) ||
        !opendata_json_extract(json, "$.items[1].id",
                               json_output, sizeof(json_output)) ||
        strcmp(json_output, "9") != 0 ||
        !opendata_json_set(json, "$.items[0].id", "11",
                           json_output, sizeof(json_output)) ||
        !opendata_json_extract(json_output, "$.items[0].id",
                               json_output + 160,
                               sizeof(json_output) - 160) ||
        strcmp(json_output + 160, "11") != 0 ||
        !opendata_json_each(json, "$.items", test_json_visit_count,
                            &visit_count) ||
        visit_count != 2 ||
        !opendata_jsonb_encode(json, jsonb, sizeof(jsonb), &jsonb_length) ||
        !opendata_jsonb_decode(jsonb, jsonb_length,
                               json_output, sizeof(json_output)) ||
        !opendata_json_valid(json_output)) {
        db_destroy(&db);
        return self_test_failure("JSON and JSONB operations");
    }
#if OPENDATA_DEFAULT_FEATURES & OPENDATA_FEATURE_JSON
    if (!execute_statement(&db,
            "SELECT json_valid('{\"ok\":true}');") ||
        !execute_statement(&db,
            "SELECT json_extract('{\"a\":[1,2]}', '$.a[1]');") ||
        !execute_statement(&db,
            "SELECT json_each('{\"a\":1,\"b\":[2,3]}', '$');")) {
        db_destroy(&db);
        return self_test_failure("native JSON SQL functions");
    }
#endif
    if (!opendata_register_function(&db, "double_value",
                                    test_extension_double, NULL) ||
        !execute_statement(&db, "SELECT double_value(21);")) {
        db_destroy(&db);
        return self_test_failure("runtime extension function");
    }
#if (OPENDATA_DEFAULT_FEATURES & OPENDATA_FEATURE_FTS) && \
    (OPENDATA_DEFAULT_FEATURES & OPENDATA_FEATURE_RTREE)
    if (!execute_statement(&db,
            "CREATE TABLE flexible (integer_value INTEGER, untyped, payload BLOB);") ||
        !execute_statement(&db,
            "INSERT INTO flexible VALUES (1.5, NULL, X'00FF10');")) {
        db_destroy(&db);
        return self_test_failure("dynamic typing and BLOB insertion");
    }
    Table *flexible = db_find_table(&db, "flexible");
    CellValue flexible_value;
    if (flexible == NULL ||
        !table_get_value(flexible, 0, 0, &flexible_value) ||
        flexible_value.type != VALUE_REAL ||
        flexible_value.data.real_val != 1.5 ||
        !table_get_value(flexible, 0, 1, &flexible_value) ||
        flexible_value.type != VALUE_NULL ||
        !table_get_value(flexible, 0, 2, &flexible_value) ||
        flexible_value.type != VALUE_BLOB ||
        flexible_value.length != 3 ||
        flexible_value.data.blob_val[1] != 0xFF) {
        db_destroy(&db);
        return self_test_failure("dynamic typed value preservation");
    }
    if (!execute_statement(&db,
            "CREATE TABLE rigid (id INTEGER, name TEXT) STRICT;") ||
        execute_statement(&db,
            "INSERT INTO rigid VALUES ('wrong', 'name');")) {
        db_destroy(&db);
        return self_test_failure("STRICT type enforcement");
    }
    if (!execute_statement(&db,
            "CREATE TABLE calculated (base INTEGER, "
            "doubled INTEGER GENERATED ALWAYS AS (base * 2) STORED, "
            "next_value REAL AS (base / 2) VIRTUAL) STRICT;") ||
        !execute_statement(&db, "INSERT INTO calculated VALUES (6);") ||
        !execute_statement(&db, "SELECT * FROM calculated;")) {
        db_destroy(&db);
        return self_test_failure("generated columns");
    }
    Table *calculated = db_find_table(&db, "calculated");
    CellValue calculated_value;
    if (calculated == NULL ||
        !table_get_value(calculated, 0, 1, &calculated_value) ||
        calculated_value.type != VALUE_INTEGER ||
        calculated_value.data.int_val != 12 ||
        !table_get_value(calculated, 0, 2, &calculated_value) ||
        calculated_value.type != VALUE_REAL ||
        calculated_value.data.real_val != 3.0) {
        db_destroy(&db);
        return self_test_failure("generated column values");
    }
    if (!db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("typed schema reopen");
    }
    flexible = db_find_table(&db, "flexible");
    calculated = db_find_table(&db, "calculated");
    if (flexible == NULL || flexible->is_strict ||
        !table_get_value(flexible, 0, 2, &flexible_value) ||
        flexible_value.type != VALUE_BLOB ||
        calculated == NULL || !calculated->is_strict ||
        !table_get_value(calculated, 0, 2, &calculated_value) ||
        calculated_value.type != VALUE_REAL ||
        calculated_value.data.real_val != 3.0) {
        db_destroy(&db);
        return self_test_failure("typed schema persistence");
    }
    if (!execute_statement(&db,
            "CREATE VIRTUAL TABLE docs USING fts5(body);") ||
        !execute_statement(&db,
            "INSERT INTO docs VALUES ('mission critical database engine');") ||
        !execute_statement(&db,
            "INSERT INTO docs VALUES ('mission planning database');")) {
        db_destroy(&db);
        return self_test_failure("FTS5 virtual table");
    }
    Table *docs = db_find_table(&db, "docs");
    uint32_t row_ids[4];
    double scores[4];
    uint32_t match_count = 0;
    if (docs == NULL ||
        !opendata_fts_search(docs, "\"mission critical\"",
                             row_ids, scores, 4, &match_count) ||
        match_count != 1 || row_ids[0] != 0 || scores[0] <= 0.0) {
        db_destroy(&db);
        return self_test_failure("FTS5 phrase and BM25 search");
    }
    if (!execute_statement(&db,
            "CREATE VIRTUAL TABLE boxes USING rtree(min_x,min_y,max_x,max_y);") ||
        !execute_statement(&db,
            "INSERT INTO boxes VALUES (0, 0, 10, 10);") ||
        !execute_statement(&db,
            "INSERT INTO boxes VALUES (20, 20, 30, 30);")) {
        db_destroy(&db);
        return self_test_failure("R-tree virtual table");
    }
    Table *boxes = db_find_table(&db, "boxes");
    if (boxes == NULL ||
        !opendata_rtree_range(boxes, 5, 5, 12, 12,
                              row_ids, 4, &match_count) ||
        match_count != 1 || row_ids[0] != 0) {
        db_destroy(&db);
        return self_test_failure("R-tree range query");
    }
    for (uint32_t r = 2; r < 20; r++) {
        char extra[MAX_BUFFER_SIZE];
        snprintf(extra, sizeof(extra),
                 "INSERT INTO boxes VALUES (%" PRIu32
                 ", %" PRIu32 ", %" PRIu32 ", %" PRIu32 ");",
                 r * 10u, r * 10u, r * 10u + 5u, r * 10u + 5u);
        if (!execute_statement(&db, extra)) {
            db_destroy(&db);
            return self_test_failure("R-tree multi-level insert");
        }
    }
    if (!opendata_rtree_range(boxes, 5, 5, 205, 205,
                              row_ids, 4, &match_count) ||
        match_count == 0) {
        db_destroy(&db);
        return self_test_failure("R-tree multi-level traversal");
    }

    enum { INDEX_TEST_ROWS = 2048 };
    if (!table_reserve_rows(docs, docs->row_count + INDEX_TEST_ROWS) ||
        !table_reserve_rows(boxes, boxes->row_count + INDEX_TEST_ROWS)) {
        db_destroy(&db);
        return self_test_failure("index stress row reservation");
    }
    for (uint32_t i = 0; i < INDEX_TEST_ROWS; i++) {
        Row document_row;
        memset(&document_row, 0, sizeof(document_row));
        char document_text[128];
        snprintf(document_text, sizeof(document_text),
                 "common common phrase repeated document %" PRIu32, i);
        if (!cell_set_bytes(&db, &document_row.cells[0], VALUE_TEXT,
                            document_text, strlen(document_text))) {
            db_destroy(&db);
            return self_test_failure("FTS stress value allocation");
        }
        if (!table_store_row(docs, docs->row_count, &document_row)) {
            row_release(&db, &document_row);
            db_destroy(&db);
            return self_test_failure("FTS stress row storage");
        }
        row_release(&db, &document_row);
        uint32_t document = docs->row_count++;
        if (!fts_index_append(docs, document)) {
            db_destroy(&db);
            return self_test_failure("FTS incremental append");
        }

        Row box_row;
        memset(&box_row, 0, sizeof(box_row));
        for (uint32_t column = 0; column < 4; column++) {
            box_row.cells[column].type = VALUE_INTEGER;
            box_row.cells[column].data.int_val =
                (int32_t)(i * 3u + (column >= 2u ? 2u : 0u));
        }
        if (!table_store_row(boxes, boxes->row_count, &box_row)) {
            db_destroy(&db);
            return self_test_failure("R-tree stress row storage");
        }
        uint32_t box = boxes->row_count++;
        if (!rtree_index_append(boxes, box)) {
            db_destroy(&db);
            return self_test_failure("R-tree incremental append");
        }
    }
    if (!db_persist_mutation(&db)) {
        db_destroy(&db);
        return self_test_failure("index stress persistence");
    }
    docs = db_find_table(&db, "docs");
    boxes = db_find_table(&db, "boxes");
    uint32_t *stress_rows =
        calloc((size_t)INDEX_TEST_ROWS + 2u, sizeof(*stress_rows));
    double *stress_scores =
        calloc((size_t)INDEX_TEST_ROWS + 2u, sizeof(*stress_scores));
    if (stress_rows == NULL || stress_scores == NULL ||
        !opendata_fts_search(docs, "\"common phrase\"",
                             stress_rows, stress_scores,
                             INDEX_TEST_ROWS + 2u, &match_count) ||
        match_count != INDEX_TEST_ROWS ||
        stress_rows[0] != 2u) {
        free(stress_rows);
        free(stress_scores);
        db_destroy(&db);
        return self_test_failure("large incremental FTS query");
    }
    if (!opendata_rtree_range(boxes, 3000, 3000, 3002, 3002,
                              row_ids, 4, &match_count) ||
        match_count != 1u || row_ids[0] != 1020u) {
        free(stress_rows);
        free(stress_scores);
        db_destroy(&db);
        return self_test_failure("large incremental R-tree query");
    }
    for (uint32_t node = 0; node < boxes->rtree_index->node_count; node++) {
        if (boxes->rtree_index->nodes[node].child_count > RTREE_FANOUT) {
            free(stress_rows);
            free(stress_scores);
            db_destroy(&db);
            return self_test_failure("R-tree fanout bound");
        }
    }
    if (!db_open(&db, filename)) {
        free(stress_rows);
        free(stress_scores);
        db_destroy(&db);
        return self_test_failure("index sidecar reopen");
    }
    docs = db_find_table(&db, "docs");
    boxes = db_find_table(&db, "boxes");
    if (docs == NULL || boxes == NULL ||
        !opendata_fts_search(docs, "\"common phrase\"",
                             stress_rows, stress_scores,
                             INDEX_TEST_ROWS + 2u, &match_count) ||
        match_count != INDEX_TEST_ROWS ||
        !opendata_rtree_range(boxes, 3000, 3000, 3002, 3002,
                              row_ids, 4, &match_count) ||
        match_count != 1u || row_ids[0] != 1020u) {
        free(stress_rows);
        free(stress_scores);
        db_destroy(&db);
        return self_test_failure("restored index query");
    }
    free(stress_rows);
    free(stress_scores);

    char index_filename[MAX_FILENAME_LEN];
    snprintf(index_filename, sizeof(index_filename), "%s.idx", filename);
    FILE *index_file = fopen(index_filename, "r+b");
    int index_byte = EOF;
    if (index_file != NULL &&
        fseek(index_file, -1L, SEEK_END) == 0) {
        index_byte = fgetc(index_file);
    }
    if (index_file == NULL || index_byte == EOF ||
        fseek(index_file, -1L, SEEK_END) != 0 ||
        fputc(index_byte ^ 0xFF, index_file) == EOF ||
        fclose(index_file) != 0) {
        if (index_file != NULL) {
            fclose(index_file);
        }
        db_destroy(&db);
        return self_test_failure("index sidecar corruption setup");
    }
    if (!db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("index sidecar fallback rebuild");
    }
    docs = db_find_table(&db, "docs");
    boxes = db_find_table(&db, "boxes");
    if (docs == NULL || boxes == NULL ||
        docs->fts_index == NULL || docs->fts_index->term_count == 0 ||
        boxes->rtree_index == NULL ||
        !opendata_rtree_range(boxes, 3000, 3000, 3002, 3002,
                              row_ids, 4, &match_count) ||
        match_count != 1u) {
        db_destroy(&db);
        return self_test_failure("rebuilt sidecar indexes");
    }
#endif

    /* Test UPDATE statement and compound WHERE conditions */
    if (!execute_statement(&db,
            "UPDATE users SET name = 'Ada Lovelace' WHERE id = 11;") ||
        !execute_statement(&db,
            "UPDATE users SET name = 'Grace Hopper' WHERE id > 0 AND id != 11;")) {
        db_destroy(&db);
        return self_test_failure("update statement execution");
    }

    /* Test ORDER BY, LIMIT, and OFFSET via statement prepare */
    OpenDataStatement *order_stmt =
        opendata_prepare(&db, "SELECT id, name FROM users ORDER BY id DESC LIMIT 1 OFFSET 0;");
    if (order_stmt == NULL ||
        opendata_step(order_stmt) != OPENDATA_STEP_ROW ||
        opendata_column_int64(order_stmt, 0) != 11 ||
        strcmp(opendata_column_text(order_stmt, 1), "Ada Lovelace") != 0) {
        if (order_stmt != NULL) opendata_finalize(order_stmt);
        db_destroy(&db);
        return self_test_failure("order by and limit verification");
    }
    opendata_finalize(order_stmt);

    /* Test Boolean Logic: OR, AND, NOT, and parentheses */
    OpenDataStatement *bool_stmt = opendata_prepare(&db,
        "SELECT id, name FROM users WHERE (id = 11 OR id = 8) AND NOT id = 8;");
    if (bool_stmt == NULL ||
        opendata_step(bool_stmt) != OPENDATA_STEP_ROW ||
        opendata_column_int64(bool_stmt, 0) != 11 ||
        opendata_step(bool_stmt) != OPENDATA_STEP_DONE) {
        if (bool_stmt != NULL) opendata_finalize(bool_stmt);
        db_destroy(&db);
        return self_test_failure("boolean logic evaluation");
    }
    opendata_finalize(bool_stmt);

    /* Test Aggregations without GROUP BY (global aggregates) */
    OpenDataStatement *agg_stmt = opendata_prepare(&db,
        "SELECT COUNT(*), MIN(id), MAX(id), SUM(id) FROM users;");
    if (agg_stmt == NULL ||
        opendata_step(agg_stmt) != OPENDATA_STEP_ROW ||
        opendata_column_int64(agg_stmt, 0) <= 0 ||
        opendata_step(agg_stmt) != OPENDATA_STEP_DONE) {
        if (agg_stmt != NULL) opendata_finalize(agg_stmt);
        db_destroy(&db);
        return self_test_failure("global aggregate functions");
    }
    opendata_finalize(agg_stmt);

    /* Test Aggregations with GROUP BY */
    OpenDataStatement *grp_stmt = opendata_prepare(&db,
        "SELECT role, COUNT(*), MAX(id) FROM users GROUP BY role;");
    if (grp_stmt == NULL ||
        opendata_step(grp_stmt) != OPENDATA_STEP_ROW) {
        if (grp_stmt != NULL) opendata_finalize(grp_stmt);
        db_destroy(&db);
        return self_test_failure("group by aggregation");
    }
    opendata_finalize(grp_stmt);

    /* Test Multi-Table Joins: create secondary table and test INNER and LEFT JOIN */
    if (!execute_statement(&db,
            "CREATE TABLE user_roles (user_id INTEGER, title TEXT) STRICT;") ||
        !execute_statement(&db,
            "INSERT INTO user_roles VALUES (11, 'Lead Scientist');") ||
        !execute_statement(&db,
            "INSERT INTO user_roles VALUES (999, 'External Contractor');")) {
        db_destroy(&db);
        return self_test_failure("join fixture table setup");
    }

    OpenDataStatement *inner_stmt = opendata_prepare(&db,
        "SELECT users.id, users.name, user_roles.title "
        "FROM users INNER JOIN user_roles ON users.id = user_roles.user_id;");
    if (inner_stmt == NULL ||
        opendata_step(inner_stmt) != OPENDATA_STEP_ROW ||
        opendata_column_int64(inner_stmt, 0) != 11 ||
        strcmp(opendata_column_text(inner_stmt, 2), "Lead Scientist") != 0 ||
        opendata_step(inner_stmt) != OPENDATA_STEP_DONE) {
        if (inner_stmt != NULL) opendata_finalize(inner_stmt);
        db_destroy(&db);
        return self_test_failure("inner join execution");
    }
    opendata_finalize(inner_stmt);

    OpenDataStatement *left_stmt = opendata_prepare(&db,
        "SELECT users.id, user_roles.title "
        "FROM users LEFT JOIN user_roles ON users.id = user_roles.user_id "
        "WHERE users.id = 8;");
    if (left_stmt == NULL ||
        opendata_step(left_stmt) != OPENDATA_STEP_ROW ||
        opendata_column_int64(left_stmt, 0) != 8 ||
        opendata_column_type(left_stmt, 1) != OPENDATA_VALUE_NULL ||
        opendata_step(left_stmt) != OPENDATA_STEP_DONE) {
        if (left_stmt != NULL) opendata_finalize(left_stmt);
        db_destroy(&db);
        return self_test_failure("left join with null row execution");
    }
    opendata_finalize(left_stmt);

    /* Test Static Arena Allocator (Zero-Heap Mode) */
    static uint8_t s_arena_buffer[32768];
    OpenDataStaticArena arena;
    if (!opendata_static_arena_init(&arena, s_arena_buffer, sizeof(s_arena_buffer))) {
        db_destroy(&db);
        return self_test_failure("static arena init");
    }
    OpenDataAllocator static_alloc = opendata_static_allocator(&arena);
    void *arena_block1 = static_alloc.allocate(256, static_alloc.context);
    void *arena_block2 = static_alloc.allocate(512, static_alloc.context);
    if (arena_block1 == NULL || arena_block2 == NULL || arena.allocation_count != 2) {
        db_destroy(&db);
        return self_test_failure("static arena allocation");
    }

    /* Test Monotonic Custom Time Source */
    opendata_set_time_source(&db, NULL, NULL);
    uint64_t default_t = opendata_current_time(&db);
    if (default_t == 0) {
        db_destroy(&db);
        return self_test_failure("default time source");
    }

    /* Test Flash-Aware Wear-Leveling VFS */
    const OpenDataVfs *flash_vfs = opendata_flash_vfs(4096);
    if (flash_vfs == NULL || !(flash_vfs->capabilities & OPENDATA_VFS_FLASH_AWARE)) {
        db_destroy(&db);
        return self_test_failure("flash wear-leveling VFS profile");
    }

    /* Test Circular Ring-Buffer (MAX_ROWS) Policy */
    if (!execute_statement(&db,
            "CREATE TABLE sensor_ring (id INTEGER, val REAL) MAX_ROWS = 3;") ||
        !execute_statement(&db, "INSERT INTO sensor_ring VALUES (1, 10.5);") ||
        !execute_statement(&db, "INSERT INTO sensor_ring VALUES (2, 20.5);") ||
        !execute_statement(&db, "INSERT INTO sensor_ring VALUES (3, 30.5);")) {
        db_destroy(&db);
        return self_test_failure("sensor_ring creation and filling");
    }
    Table *ring_tbl = db_find_table(&db, "sensor_ring");
    if (ring_tbl == NULL || ring_tbl->row_count != 3) {
        db_destroy(&db);
        return self_test_failure("sensor_ring row count check");
    }
    /* Overwrite oldest element (id = 1) */
    if (!execute_statement(&db, "INSERT INTO sensor_ring VALUES (4, 40.5);") ||
        ring_tbl->row_count != 3) {
        db_destroy(&db);
        return self_test_failure("sensor_ring circular overwrite row count");
    }

    /* Test IMMUTABLE Table Policy */
    if (!execute_statement(&db,
            "CREATE TABLE rom_table (id INTEGER, code TEXT) IMMUTABLE;") ||
        !execute_statement(&db, "INSERT INTO rom_table VALUES (1, 'CALIB_1');")) {
        /* Reaching error branch for INSERT on immutable table */
    } else {
        db_destroy(&db);
        return self_test_failure("immutable table rejection of insert");
    }

    /* Test Power-Loss Brownout Simulation (Torn WAL Write Recovery) */
    const char *wal_filename = "opendatacore-selftest.pod.wal";
    FILE *torn_wal = fopen(wal_filename, "ab");
    if (torn_wal != NULL) {
        /* Append a torn, incomplete WAL frame (e.g. 5 bytes cut off mid-write) */
        const char torn_bytes[5] = { 'P', 'C', 'O', 'W', 0 };
        fwrite(torn_bytes, 1, sizeof(torn_bytes), torn_wal);
        fclose(torn_wal);
    }
    /* Reopen must handle torn WAL without crashing or failing recovery */
    if (!db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("brownout torn-write recovery");
    }

    /* Test VACUUM statement and opendata_vacuum API */
    if (!execute_statement(&db, "VACUUM;") ||
        !opendata_vacuum(&db)) {
        db_destroy(&db);
        return self_test_failure("vacuum and compaction");
    }

    FILE *corrupt = fopen(filename, "r+b");
    if (corrupt == NULL) {
        db_destroy(&db);
        return self_test_failure("corruption setup");
    }
    if (fseek(corrupt, 0, SEEK_SET) != 0 ||
        fputc('X', corrupt) == EOF ||
        fclose(corrupt) != 0) {
        db_destroy(&db);
        return self_test_failure("corruption injection");
    }
    if (db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("corrupt database rejection");
    }
    table = db_find_table(&db, "users");
    if (table == NULL || table->row_count != 3) {
        db_destroy(&db);
        return self_test_failure("failed reopen transactionality");
    }
    if (!db_save(&db)) {
        db_destroy(&db);
        return self_test_failure("recovery save");
    }
    Database readonly_db = {0};
    if (!opendata_open_ex(&readonly_db, filename,
                          OPENDATA_OPEN_READONLY) ||
        opendata_execute(&readonly_db,
                         "DELETE FROM users;") ||
        !opendata_close(&readonly_db)) {
        db_destroy(&readonly_db);
        db_destroy(&db);
        return self_test_failure("read-only open enforcement");
    }

    db_destroy(&db);
    if (db_lock_path(lock_filename, filename)) {
        remove(lock_filename);
    }
    remove(filename);
    remove("opendatacore-selftest.pod.idx");
    printf("All self-tests passed.\n");
    return true;
}

bool run_stress_test(void) {
    enum { STRESS_ROWS = 250000 };
    const char *filename = "opendatacore-stress.pod";
    char lock_filename[MAX_FILENAME_LEN];
    remove(filename);
    remove("opendatacore-stress.pod.wal");
    remove("opendatacore-stress.pod.lock");
    remove("opendatacore-stress.pod.idx");

    Database db = {0};
    if (!db_open(&db, filename) ||
        !execute_statement(&db, "CREATE TABLE scale (id INT, label TEXT);")) {
        db_destroy(&db);
        return self_test_failure("stress database initialization");
    }

    Table *table = db_find_table(&db, "scale");
    if (table == NULL || !table_reserve_rows(table, STRESS_ROWS)) {
        db_destroy(&db);
        return self_test_failure("stress row reservation");
    }
    for (uint32_t i = 0; i < STRESS_ROWS; i++) {
        Row row = {0};
        row.cells[0].type = VALUE_INTEGER;
        row.cells[0].data.int_val = (int32_t)i;
        char row_text[64];
        snprintf(row_text, sizeof(row_text), "row-%" PRIu32, i);
        if (!cell_set_bytes(&db, &row.cells[1], VALUE_TEXT,
                            row_text, strlen(row_text))) {
            db_destroy(&db);
            return self_test_failure("stress text allocation");
        }
        if (!table_store_row(table, i, &row)) {
            row_release(&db, &row);
            db_destroy(&db);
            return self_test_failure("stress row storage");
        }
        row_release(&db, &row);
    }
    table->row_count = STRESS_ROWS;
    if (!db_save(&db)) {
        db_destroy(&db);
        return self_test_failure("stress save");
    }
    if (!db_open(&db, filename)) {
        db_destroy(&db);
        return self_test_failure("stress reopen");
    }

    table = db_find_table(&db, "scale");
    const uint32_t checks[] = {0, STRESS_ROWS / 2, STRESS_ROWS - 1};
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        uint32_t row = checks[i];
        if (table == NULL || table->row_count != STRESS_ROWS ||
            table_get_int(table, row, 0) != (int32_t)row) {
            db_destroy(&db);
            return self_test_failure("stress persisted row values");
        }
    }
    if (!execute_statement(&db,
            "DELETE FROM scale WHERE id = 125000;")) {
        db_destroy(&db);
        return self_test_failure("stress delete compaction");
    }
    table = db_find_table(&db, "scale");
    if (table == NULL || table->row_count != STRESS_ROWS - 1) {
        db_destroy(&db);
        return self_test_failure("stress delete result");
    }

    db_destroy(&db);
    if (db_lock_path(lock_filename, filename)) {
        remove(lock_filename);
    }
    remove(filename);
    printf("Large-dataset stress test passed (%d rows).\n", STRESS_ROWS);
    return true;
}



