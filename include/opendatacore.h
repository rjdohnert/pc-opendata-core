#ifndef PC_OPENDATA_CORE_H
#define PC_OPENDATA_CORE_H

#include "opendatacore_version.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Database Database;

typedef enum {
    OPENDATA_OK = 0,
    OPENDATA_ERROR_INVALID_ARGUMENT,
    OPENDATA_ERROR_OUT_OF_MEMORY,
    OPENDATA_ERROR_IO,
    OPENDATA_ERROR_CORRUPT,
    OPENDATA_ERROR_LOCKED,
    OPENDATA_ERROR_READONLY,
    OPENDATA_ERROR_TRANSACTION,
    OPENDATA_ERROR_CONSTRAINT,
    OPENDATA_ERROR_NOT_SUPPORTED,
    OPENDATA_ERROR_MIGRATION,
    OPENDATA_ERROR_RECOVERY
} OpenDataError;

typedef struct {
    void *(*allocate)(size_t size, void *context);
    void *(*resize)(void *pointer, size_t size, void *context);
    void (*release)(void *pointer, void *context);
    void *context;
} OpenDataAllocator;

typedef struct OpenDataVfs OpenDataVfs;
typedef struct OpenDataFile OpenDataFile;

struct OpenDataVfs {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t capabilities;
    OpenDataFile *(*open)(void *context, const char *path, const char *mode);
    size_t (*read)(void *context, OpenDataFile *file, void *buffer, size_t size);
    size_t (*write)(void *context, OpenDataFile *file,
                    const void *buffer, size_t size);
    bool (*seek)(void *context, OpenDataFile *file,
                 int64_t offset, int origin);
    int64_t (*tell)(void *context, OpenDataFile *file);
    bool (*sync)(void *context, OpenDataFile *file);
    bool (*close)(void *context, OpenDataFile *file);
    bool (*remove)(void *context, const char *path);
    bool (*replace)(void *context, const char *temporary,
                    const char *destination);
    bool (*lock)(void *context, const char *path, bool exclusive);
    bool (*unlock)(void *context, const char *path);
    void *context;
};

enum {
    OPENDATA_VFS_RANDOM_ACCESS = 1u << 0,
    OPENDATA_VFS_FILE_SYNC = 1u << 1,
    OPENDATA_VFS_ATOMIC_REPLACE = 1u << 2,
    OPENDATA_VFS_PROCESS_LOCK = 1u << 3,
    OPENDATA_VFS_DIRECTORY_SYNC = 1u << 4,
    OPENDATA_VFS_FLASH_AWARE = 1u << 5
};

typedef bool (*OpenDataCryptoTransform)(
    void *context,
    uint64_t page_number,
    const unsigned char *input,
    size_t input_length,
    unsigned char *output,
    size_t output_capacity,
    size_t *output_length);

typedef uint64_t (*OpenDataTimeSource)(void *context);

typedef struct {
    uint8_t *buffer;
    size_t capacity;
    size_t offset;
    size_t peak_offset;
    uint32_t allocation_count;
} OpenDataStaticArena;

typedef struct {
    OpenDataCryptoTransform encrypt;
    OpenDataCryptoTransform decrypt;
    bool (*authenticate)(void *context,
                         const unsigned char *data,
                         size_t data_length,
                         const unsigned char *tag,
                         size_t tag_length);
    void *context;
    uint32_t page_size;
} OpenDataCrypto;

typedef struct {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t flags;
    uint32_t features;
    uint32_t memory_budget_bytes;
    uint32_t wal_limit_bytes;
    uint32_t checkpoint_budget_rows;
    OpenDataAllocator allocator;
    const OpenDataVfs *vfs;
    OpenDataCrypto crypto;
    uint32_t page_size;
} OpenDataConfig;

enum {
    OPENDATA_OPEN_READONLY = 1u << 0,
    OPENDATA_OPEN_IMMUTABLE = 1u << 1
};

typedef enum {
    OPENDATA_SYNC_FULL = 0,
    OPENDATA_SYNC_NORMAL = 1,
    OPENDATA_SYNC_OFF = 2
} OpenDataSyncMode;

typedef enum {
    OPENDATA_FAULT_NONE = 0,
    OPENDATA_FAULT_BEFORE_REPLACE,
    OPENDATA_FAULT_BEFORE_SYNC,
    OPENDATA_FAULT_AFTER_WAL_WRITE
} OpenDataFaultPoint;

typedef struct {
    uint64_t allocated_bytes;
    uint64_t peak_allocated_bytes;
    uint64_t database_bytes;
    uint64_t wal_bytes;
    uint64_t checkpointed_rows;
    uint64_t transaction_count;
    uint64_t recovery_count;
} OpenDataMetrics;

typedef struct {
    uint64_t completed_rows;
    uint64_t total_rows;
    bool complete;
} OpenDataCheckpointProgress;

typedef struct OpenDataStatement OpenDataStatement;

typedef enum {
    OPENDATA_STEP_ERROR = 0,
    OPENDATA_STEP_ROW = 1,
    OPENDATA_STEP_DONE = 2
} OpenDataStep;

typedef void (*OpenDataLogCallback)(
    void *context, int level, OpenDataError error, const char *message);

typedef size_t (*OpenDataReadCallback)(
    void *context, void *buffer, size_t capacity);
typedef size_t (*OpenDataWriteCallback)(
    void *context, const void *buffer, size_t length);

typedef enum {
    OPENDATA_VALUE_NULL = 0,
    OPENDATA_VALUE_INTEGER = 1,
    OPENDATA_VALUE_REAL = 2,
    OPENDATA_VALUE_TEXT = 3,
    OPENDATA_VALUE_BLOB = 4,
    OPENDATA_VALUE_JSON = 5,
    OPENDATA_VALUE_JSONB = 6
} OpenDataValueType;

enum {
    OPENDATA_MAX_SCALAR_LENGTH = 65535u,
    OPENDATA_MAX_COLUMNS = 64u,
    OPENDATA_MAX_TABLES = 256u
};

typedef struct {
    OpenDataValueType type;
    uint32_t length;
    union {
        int32_t int_val;
        double real_val;
        const char *text_val;
        const unsigned char *blob_val;
    } data;
} OpenDataValue;

Database *opendata_create(void);
Database *opendata_create_ex(const OpenDataConfig *config);
void opendata_destroy(Database *db);
void opendata_config_init(OpenDataConfig *config);
bool opendata_open(Database *db, const char *filename);
bool opendata_open_ex(Database *db, const char *filename, uint32_t flags);
bool opendata_close(Database *db);
bool opendata_execute(Database *db, const char *sql);
OpenDataError opendata_last_error(const Database *db);
const char *opendata_error_name(OpenDataError error);
bool opendata_set_log_callback(Database *db,
                               OpenDataLogCallback callback,
                               void *context);
bool opendata_metrics(const Database *db, OpenDataMetrics *metrics);
bool opendata_checkpoint(Database *db);
bool opendata_checkpoint_step(Database *db,
                              uint32_t row_budget,
                              OpenDataCheckpointProgress *progress);
bool opendata_index_step(Database *db,
                         uint32_t work_budget,
                         uint32_t *completed_tables);
void opendata_set_sync_mode(Database *db, OpenDataSyncMode mode);
void opendata_inject_fault(Database *db, OpenDataFaultPoint point);
uint32_t opendata_vfs_capabilities(const Database *db);
uint32_t opendata_vfs_degradation(const Database *db);

OpenDataStatement *opendata_prepare(Database *db, const char *sql);
bool opendata_bind_null(OpenDataStatement *statement, uint32_t parameter);
bool opendata_bind_integer(OpenDataStatement *statement, uint32_t parameter,
                           int64_t value);
bool opendata_bind_double(OpenDataStatement *statement, uint32_t parameter,
                          double value);
bool opendata_bind_text(OpenDataStatement *statement, uint32_t parameter,
                        const char *value);
bool opendata_bind_blob(OpenDataStatement *statement, uint32_t parameter,
                        const unsigned char *value, size_t length);
OpenDataStep opendata_step(OpenDataStatement *statement);
void opendata_reset(OpenDataStatement *statement);
void opendata_finalize(OpenDataStatement *statement);
uint32_t opendata_column_count(const OpenDataStatement *statement);
const char *opendata_column_name(const OpenDataStatement *statement,
                                 uint32_t column);
OpenDataValueType opendata_column_type(const OpenDataStatement *statement,
                                      uint32_t column);
int64_t opendata_column_int64(const OpenDataStatement *statement,
                              uint32_t column);
double opendata_column_double(const OpenDataStatement *statement,
                              uint32_t column);
const char *opendata_column_text(const OpenDataStatement *statement,
                                 uint32_t column);
size_t opendata_column_text_length(const OpenDataStatement *statement,
                                   uint32_t column);
const void *opendata_column_blob(const OpenDataStatement *statement,
                                 uint32_t column);
size_t opendata_column_bytes(const OpenDataStatement *statement,
                             uint32_t column);
bool opendata_insert_many(Database *db,
                          const char *table,
                          const OpenDataValue *rows,
                          uint32_t row_count,
                          uint32_t column_count);
bool opendata_delete_many(Database *db,
                          const char *table,
                          const char *column,
                          const OpenDataValue *values,
                          uint32_t value_count);

bool opendata_json_valid(const char *json);
bool opendata_json_extract(const char *json, const char *path,
                           char *output, size_t output_size);
bool opendata_json_set(const char *json, const char *path,
                       const char *new_value, char *output,
                       size_t output_size);
bool opendata_jsonb_encode(const char *json, unsigned char *output,
                           size_t output_size, size_t *output_length);
bool opendata_jsonb_decode(const unsigned char *jsonb, size_t jsonb_length,
                           char *output, size_t output_size);

bool opendata_import_stream(Database *db,
                            OpenDataReadCallback read_callback,
                            void *context);
bool opendata_export_stream(Database *db,
                            OpenDataWriteCallback write_callback,
                            void *context);
bool opendata_export_snapshot(Database *db,
                              OpenDataWriteCallback write_callback,
                              void *context);
uint32_t opendata_schema_version(const Database *db);
bool opendata_migrate(Database *db,
                      uint32_t from_version,
                      uint32_t to_version,
                      bool (*migration)(Database *db,
                                        uint32_t version,
                                        void *context),
                      void *context);
bool opendata_vacuum(Database *db);

/* Embedded extensions */
void opendata_set_time_source(Database *db, OpenDataTimeSource time_source, void *context);
uint64_t opendata_current_time(const Database *db);
bool opendata_static_arena_init(OpenDataStaticArena *arena, void *buffer, size_t capacity);
OpenDataAllocator opendata_static_allocator(OpenDataStaticArena *arena);
const OpenDataVfs *opendata_flash_vfs(size_t block_size);


#ifdef __cplusplus
}
#endif

#endif
