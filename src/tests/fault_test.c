#include "opendatacore_internal.h"

typedef enum {
    FAULT_NONE,
    FAULT_SHORT_READ,
    FAULT_SHORT_WRITE,
    FAULT_SYNC,
    FAULT_REPLACE,
    FAULT_LOCK
} VfsFault;

typedef struct {
    VfsFault fault;
    size_t sync_calls;
    size_t replace_calls;
    size_t lock_calls;
    OpenDataVfs vfs;
} FaultState;

static OpenDataFile *fault_open(void *context, const char *path,
                                const char *mode) {
    (void)context;
    return (OpenDataFile *)fopen(path, mode);
}

static size_t fault_read(void *context, OpenDataFile *file, void *buffer,
                         size_t size) {
    FaultState *state = context;
    if (state->fault == FAULT_SHORT_READ && size > 1) {
        size = 1;
    }
    return fread(buffer, 1, size, (FILE *)file);
}

static size_t fault_write(void *context, OpenDataFile *file,
                          const void *buffer, size_t size) {
    FaultState *state = context;
    if (state->fault == FAULT_SHORT_WRITE && size > 1) {
        size = 1;
    }
    return fwrite(buffer, 1, size, (FILE *)file);
}

static bool fault_seek(void *context, OpenDataFile *file, int64_t offset,
                       int origin) {
    (void)context;
#if defined(_WIN32) || defined(_WIN64)
    return _fseeki64((FILE *)file, offset, origin) == 0;
#else
    return fseeko((FILE *)file, (off_t)offset, origin) == 0;
#endif
}

static int64_t fault_tell(void *context, OpenDataFile *file) {
    (void)context;
#if defined(_WIN32) || defined(_WIN64)
    return _ftelli64((FILE *)file);
#else
    return ftello((FILE *)file);
#endif
}

static bool fault_sync(void *context, OpenDataFile *file) {
    FaultState *state = context;
    state->sync_calls++;
    if (state->fault == FAULT_SYNC) {
        return false;
    }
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

static bool fault_close(void *context, OpenDataFile *file) {
    (void)context;
    return fclose((FILE *)file) == 0;
}

static bool fault_remove(void *context, const char *path) {
    (void)context;
    return remove(path) == 0;
}

static bool fault_replace(void *context, const char *temporary,
                          const char *destination) {
    FaultState *state = context;
    state->replace_calls++;
    if (state->fault == FAULT_REPLACE) {
        return false;
    }
#if defined(_WIN32) || defined(_WIN64)
    return MoveFileExA(temporary, destination,
                       MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(temporary, destination) == 0;
#endif
}

static bool fault_lock(void *context, const char *path, bool exclusive) {
    FaultState *state = context;
    (void)path;
    (void)exclusive;
    state->lock_calls++;
    return state->fault != FAULT_LOCK;
}

static bool fault_unlock(void *context, const char *path) {
    (void)context;
    (void)path;
    return true;
}

typedef struct {
    bool fail_allocate;
    bool fail_resize;
    size_t allocations;
    size_t releases;
} AllocatorState;

static void *fault_allocate(size_t size, void *context) {
    AllocatorState *state = context;
    state->allocations++;
    return state->fail_allocate ? NULL : malloc(size);
}

static void *fault_resize(void *pointer, size_t size, void *context) {
    AllocatorState *state = context;
    return state->fail_resize ? NULL : realloc(pointer, size);
}

static void fault_release(void *pointer, void *context) {
    AllocatorState *state = context;
    state->releases++;
    free(pointer);
}

static bool create_database(FaultState *fault, Database **db,
                            const char *filename) {
    fault->vfs = (OpenDataVfs){
        sizeof(fault->vfs), 1, 31u, fault_open, fault_read, fault_write,
        fault_seek, fault_tell, fault_sync, fault_close, fault_remove,
        fault_replace, fault_lock, fault_unlock, fault
    };
    OpenDataConfig config;
    opendata_config_init(&config);
    config.vfs = &fault->vfs;
    *db = opendata_create_ex(&config);
    bool ok = *db != NULL && opendata_open(*db, filename);
    if (!ok) {
        opendata_destroy(*db);
        *db = NULL;
    }
    return ok;
}

static bool test_vfs_failures(void) {
    const char *filename = "fault-vfs.pod";
    FaultState state = {FAULT_SHORT_WRITE, 0, 0, 0, {0}};
    Database *db = NULL;
    if (!create_database(&state, &db, filename) ||
        opendata_checkpoint(db) ||
        opendata_last_error(db) != OPENDATA_ERROR_IO) {
        opendata_destroy(db);
        return false;
    }
    opendata_destroy(db);
    remove(filename);
    remove("fault-vfs.pod.idx");
    remove("fault-vfs.pod.lock");

    state.fault = FAULT_SYNC;
    if (!create_database(&state, &db, filename) ||
        opendata_checkpoint(db) ||
        state.sync_calls == 0) {
        opendata_destroy(db);
        return false;
    }
    opendata_destroy(db);
    remove(filename);
    remove("fault-vfs.pod.idx");
    remove("fault-vfs.pod.lock");

    state.fault = FAULT_REPLACE;
    if (!create_database(&state, &db, filename) ||
        opendata_checkpoint(db) ||
        state.replace_calls == 0) {
        opendata_destroy(db);
        return false;
    }
    opendata_destroy(db);
    remove(filename);
    remove("fault-vfs.pod.idx");
    remove("fault-vfs.pod.lock");

    state.fault = FAULT_LOCK;
    if (create_database(&state, &db, filename) || state.lock_calls == 0) {
        opendata_destroy(db);
        return false;
    }
    remove(filename);
    remove("fault-vfs.pod.idx");
    remove("fault-vfs.pod.lock");

    state.fault = FAULT_NONE;
    if (!create_database(&state, &db, filename) ||
        !opendata_execute(db, "CREATE TABLE t (id INTEGER);") ||
        !opendata_close(db)) {
        opendata_destroy(db);
        return false;
    }
    opendata_destroy(db);
    state.fault = FAULT_SHORT_READ;
    if (create_database(&state, &db, filename)) {
        opendata_destroy(db);
        return false;
    }
    remove(filename);
    remove("fault-vfs.pod.idx");
    remove("fault-vfs.pod.lock");
    return true;
}

static bool test_allocator_failures(void) {
    AllocatorState state = {0};
    OpenDataConfig config;
    opendata_config_init(&config);
    config.memory_budget_bytes = (uint32_t)sizeof(Database) + 512u;
    config.allocator.allocate = fault_allocate;
    config.allocator.resize = fault_resize;
    config.allocator.release = fault_release;
    config.allocator.context = &state;
    Database *db = opendata_create_ex(&config);
    if (db == NULL) {
        return false;
    }
    unsigned char *block = od_malloc(db, 256);
    if (block == NULL) {
        opendata_destroy(db);
        return false;
    }
    memset(block, 0x5A, 256);
    state.fail_resize = true;
    unsigned char *resized = od_realloc(db, block, 256, 257);
    OpenDataMetrics metrics;
    bool preserved = resized == NULL && block[0] == 0x5A &&
        opendata_metrics(db, &metrics) &&
        metrics.allocated_bytes == sizeof(Database) + 256u &&
        opendata_last_error(db) == OPENDATA_ERROR_OUT_OF_MEMORY;
    od_free(db, block, 256);
    state.fail_resize = false;
    preserved = preserved && od_malloc(db, 513) == NULL &&
        opendata_metrics(db, &metrics) &&
        metrics.allocated_bytes == sizeof(Database);
    state.fail_allocate = true;
    preserved = preserved && od_malloc(db, 1) == NULL;
    opendata_destroy(db);
    return preserved && state.allocations > 0 && state.releases > 0;
}

static size_t overrun_reader(void *context, void *buffer, size_t capacity) {
    (void)context;
    (void)buffer;
    return capacity + 1;
}

static size_t short_writer(void *context, const void *buffer, size_t length) {
    (void)context;
    (void)buffer;
    return length == 0 ? 0 : length - 1;
}

static bool test_callback_bounds(void) {
    Database *db = opendata_create();
    bool ok = db != NULL && opendata_open(db, "fault-callback.pod") &&
        !opendata_import_stream(db, overrun_reader, NULL) &&
        opendata_last_error(db) == OPENDATA_ERROR_INVALID_ARGUMENT &&
        !opendata_export_stream(db, short_writer, NULL) &&
        opendata_last_error(db) == OPENDATA_ERROR_IO;
    opendata_destroy(db);
    remove("fault-callback.pod");
    remove("fault-callback.pod.idx");
    remove("fault-callback.pod.lock");
    return ok;
}

static bool test_wal_budget(void) {
    const char *path = "fault-wal-budget.pod";
    OpenDataConfig config;
    opendata_config_init(&config);
    config.wal_limit_bytes = 64;
    Database *db = opendata_create_ex(&config);
    bool ok = db != NULL && opendata_open(db, path) &&
        opendata_execute(db, "CREATE TABLE wal (value TEXT);") &&
        opendata_execute(db, "BEGIN;") &&
        !opendata_execute(db,
            "INSERT INTO wal VALUES "
            "('012345678901234567890123456789012345678901234567890');") &&
        opendata_last_error(db) == OPENDATA_ERROR_TRANSACTION;
    opendata_destroy(db);
    remove(path);
    remove("fault-wal-budget.pod.idx");
    remove("fault-wal-budget.pod.wal");
    remove("fault-wal-budget.pod.lock");
    return ok;
}

int main(void) {
    bool ok = test_vfs_failures();
    ok = test_allocator_failures() && ok;
    ok = test_callback_bounds() && ok;
    ok = test_wal_budget() && ok;
    if (!ok) {
        fprintf(stderr, "fault test failed\n");
        return EXIT_FAILURE;
    }
    puts("Fault-injection and budget checks passed.");
    return EXIT_SUCCESS;
}
