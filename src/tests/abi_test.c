#include "opendatacore.h"
#include <stddef.h>
#include <stdio.h>

#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(OpenDataAllocator) == 32, "allocator ABI size changed");
_Static_assert(offsetof(OpenDataAllocator, resize) == 8,
               "allocator resize ABI offset changed");
_Static_assert(offsetof(OpenDataAllocator, context) == 24,
               "allocator context ABI offset changed");
_Static_assert(sizeof(OpenDataVfs) == 112, "VFS ABI size changed");
_Static_assert(offsetof(OpenDataVfs, open) == 16,
               "VFS open ABI offset changed");
_Static_assert(offsetof(OpenDataVfs, sync) == 56,
               "VFS sync ABI offset changed");
_Static_assert(offsetof(OpenDataVfs, replace) == 80,
               "VFS replace ABI offset changed");
_Static_assert(offsetof(OpenDataVfs, context) == 104,
               "VFS context ABI offset changed");
_Static_assert(sizeof(OpenDataCrypto) == 40, "crypto ABI size changed");
_Static_assert(sizeof(OpenDataConfig) == 120, "config ABI size changed");
_Static_assert(offsetof(OpenDataConfig, allocator) == 32,
               "config allocator ABI offset changed");
_Static_assert(offsetof(OpenDataConfig, vfs) == 64,
               "config VFS ABI offset changed");
_Static_assert(offsetof(OpenDataConfig, crypto) == 72,
               "config crypto ABI offset changed");
_Static_assert(offsetof(OpenDataConfig, page_size) == 112,
               "config page-size ABI offset changed");
_Static_assert(sizeof(OpenDataMetrics) == 56, "metrics ABI size changed");
_Static_assert(sizeof(OpenDataCheckpointProgress) == 24,
               "checkpoint progress ABI size changed");
#endif
_Static_assert(sizeof(OpenDataValue) == 16,
               "OpenDataValue ABI 3 must retain its pointer-based layout");
_Static_assert(offsetof(OpenDataValue, type) == 0,
               "value type ABI offset changed");
_Static_assert(offsetof(OpenDataValue, length) == 4,
               "value length ABI offset changed");
_Static_assert(offsetof(OpenDataValue, data) == 8,
               "value payload ABI offset changed");
_Static_assert(OPENDATACORE_ABI_VERSION == 3u,
               "public ABI version is not 3");
_Static_assert(OPENDATACORE_FILE_FORMAT_VERSION == 5u,
               "current file format is not 5");
_Static_assert(OPENDATACORE_LEGACY_FILE_FORMAT_VERSION == 4u,
               "legacy file format is not 4");

typedef struct {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t flags;
    uint32_t features;
    uint32_t memory_budget_bytes;
    uint32_t wal_limit_bytes;
    OpenDataAllocator allocator;
} OpenDataConfigAbi2Fixture;

int main(void) {
    OpenDataConfig config;
    opendata_config_init(&config);
    if (config.struct_size != sizeof(config) ||
        config.abi_version != OPENDATACORE_ABI_VERSION ||
        config.page_size == 0) {
        return 1;
    }
    Database *db = opendata_create_ex(&config);
    if (db == NULL ||
        opendata_last_error(db) != OPENDATA_OK) {
        opendata_destroy(db);
        return 2;
    }
    if (opendata_column_count(NULL) != 0 ||
        opendata_step(NULL) != OPENDATA_STEP_ERROR ||
        opendata_column_type(NULL, 0) != OPENDATA_VALUE_NULL) {
        opendata_destroy(db);
        return 3;
    }

    Database *(*create_ex_symbol)(const OpenDataConfig *) =
        opendata_create_ex;
    OpenDataStatement *(*prepare_symbol)(Database *, const char *) =
        opendata_prepare;
    bool (*bind_integer_symbol)(OpenDataStatement *, uint32_t, int64_t) =
        opendata_bind_integer;
    bool (*bind_text_symbol)(OpenDataStatement *, uint32_t, const char *) =
        opendata_bind_text;
    bool (*bind_blob_symbol)(OpenDataStatement *, uint32_t,
                             const unsigned char *, size_t) =
        opendata_bind_blob;
    OpenDataStep (*step_symbol)(OpenDataStatement *) = opendata_step;
    size_t (*text_length_symbol)(const OpenDataStatement *, uint32_t) =
        opendata_column_text_length;
    bool (*insert_many_symbol)(Database *, const char *, const OpenDataValue *,
                               uint32_t, uint32_t) = opendata_insert_many;
    bool (*delete_many_symbol)(Database *, const char *, const char *,
                               const OpenDataValue *, uint32_t) =
        opendata_delete_many;
    bool (*snapshot_symbol)(Database *, OpenDataWriteCallback, void *) =
        opendata_export_snapshot;
    bool (*checkpoint_step_symbol)(Database *, uint32_t,
                                    OpenDataCheckpointProgress *) =
        opendata_checkpoint_step;
    bool (*index_step_symbol)(Database *, uint32_t, uint32_t *) =
        opendata_index_step;
    bool (*vacuum_symbol)(Database *) = opendata_vacuum;
    (void)create_ex_symbol;
    (void)prepare_symbol;
    (void)bind_integer_symbol;
    (void)bind_text_symbol;
    (void)bind_blob_symbol;
    (void)step_symbol;
    (void)text_length_symbol;
    (void)insert_many_symbol;
    (void)delete_many_symbol;
    (void)snapshot_symbol;
    (void)checkpoint_step_symbol;
    (void)index_step_symbol;
    (void)vacuum_symbol;

    OpenDataConfigAbi2Fixture previous = {0};
    previous.struct_size = (uint32_t)sizeof(previous);
    previous.abi_version = 2;
    if (opendata_create_ex((const OpenDataConfig *)(void *)&previous) !=
        NULL) {
        opendata_destroy(db);
        return 5;
    }
    opendata_destroy(db);
    puts("Public ABI check passed.");
    return 0;
}
