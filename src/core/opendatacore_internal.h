#ifndef OPENDATACORE_INTERNAL_H
#define OPENDATACORE_INTERNAL_H
/* ============================================================================
 * PC/OpenData SQL Server Core - Embedded Relational Database Engine
 * Copyright (c) 2022-2026, PC/OpenSystems LLC
 * All rights reserved.
 * Licensed under the terms of the BSD 3-Clause License
 * ============================================================================ */

#define _CRT_SECURE_NO_WARNINGS 1
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#ifndef OPENDATA_THREADSAFE
#define OPENDATA_THREADSAFE 1
#endif

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "opendatacore.h"

#if defined(__EMSCRIPTEN__)
    #include <emscripten/emscripten.h>
#endif

#if defined(_WIN32) || defined(_WIN64)
    #include <io.h>
    #include <windows.h>
    #define PLATFORM_NAME "Windows"
#else
    #include <fcntl.h>
#if !defined(__EMSCRIPTEN__)
    #include <dlfcn.h>
#endif
#if OPENDATA_THREADSAFE
    #include <pthread.h>
#endif
    #include <sys/file.h>
    #include <sys/stat.h>
    #include <sys/types.h>
    #include <unistd.h>
    #define PLATFORM_NAME "Linux/POSIX"
#endif

#define CORE_VERSION          OPENDATACORE_VERSION
#define CORE_FILE_MAGIC       "PCODAT02"
#define CORE_FILE_VERSION     OPENDATACORE_FILE_FORMAT_VERSION
#define CORE_FILE_VERSION_LEGACY OPENDATACORE_LEGACY_FILE_FORMAT_VERSION
#define MAX_BUFFER_SIZE       4096
#define MAX_FILENAME_LEN      512
#define MAX_IDENT_LEN         64
#define MAX_VALUE_LEN         65535u
#define MAX_SQL_STATEMENT     (1u + 2u * MAX_VALUE_LEN * MAX_COLUMNS)
#define MAX_COLUMNS           64
#define MAX_TABLES            256
#define MAX_ROWS              16777216u
#define MAX_DATABASE_SIZE     (UINT64_C(1024) * UINT64_C(1024) * UINT64_C(1024))
#define ROWS_PER_CHUNK        256u
#define WAL_MAGIC             "PCOWAL01"
#define MAX_EXTENSIONS        16
#define MAX_EXTENSION_ITEMS   64
#ifndef OPENDATA_FEATURES_ALL
#define OPENDATA_FEATURES_ALL 1
#endif
#define OPENDATA_FEATURE_JSON     1u
#define OPENDATA_FEATURE_FTS      2u
#define OPENDATA_FEATURE_RTREE    4u
#define OPENDATA_FEATURE_EXTENDED 8u
#if defined(OPENDATA_PROFILE_MINIMAL)
#define OPENDATA_DEFAULT_FEATURES 0u
#elif defined(OPENDATA_PROFILE_STANDARD)
#define OPENDATA_DEFAULT_FEATURES OPENDATA_FEATURE_JSON
#else
#define OPENDATA_DEFAULT_FEATURES UINT32_MAX
#endif

typedef enum {
    OD_ERROR_OK = 0,
    OD_ERROR_INVALID_ARGUMENT = 1,
    OD_ERROR_OUT_OF_MEMORY = 2,
    OD_ERROR_IO = 3,
    OD_ERROR_CORRUPT = 4,
    OD_ERROR_LOCKED = 5,
    OD_ERROR_READONLY = 6,
    OD_ERROR_TRANSACTION = 7,
    OD_ERROR_CONSTRAINT = 8,
    OD_ERROR_NOT_SUPPORTED = 9,
    OD_ERROR_MIGRATION = 10,
    OD_ERROR_RECOVERY = 11
} InternalError;

typedef struct {
    void *(*allocate)(size_t, void *);
    void *(*resize)(void *, size_t, void *);
    void (*release)(void *, void *);
    void *context;
} InternalAllocator;

struct OpenDataFile;
typedef struct OpenDataFile OpenDataFile;
typedef struct {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t capabilities;
    OpenDataFile *(*open)(void *, const char *, const char *);
    size_t (*read)(void *, OpenDataFile *, void *, size_t);
    size_t (*write)(void *, OpenDataFile *, const void *, size_t);
    bool (*seek)(void *, OpenDataFile *, int64_t, int);
    int64_t (*tell)(void *, OpenDataFile *);
    bool (*sync)(void *, OpenDataFile *);
    bool (*close)(void *, OpenDataFile *);
    bool (*remove)(void *, const char *);
    bool (*replace)(void *, const char *, const char *);
    bool (*lock)(void *, const char *, bool);
    bool (*unlock)(void *, const char *);
    void *context;
} InternalVfs;

typedef struct {
    bool (*encrypt)(void *, uint64_t, const unsigned char *, size_t,
                    unsigned char *, size_t, size_t *);
    bool (*decrypt)(void *, uint64_t, const unsigned char *, size_t,
                    unsigned char *, size_t, size_t *);
    bool (*authenticate)(void *, const unsigned char *, size_t,
                         const unsigned char *, size_t);
    void *context;
    uint32_t page_size;
} InternalCrypto;

typedef enum {
    COL_TYPE_ANY = 0,
    COL_TYPE_INT = 1,
    COL_TYPE_REAL = 2,
    COL_TYPE_TEXT = 3,
    COL_TYPE_BLOB = 4,
    COL_TYPE_JSON = 5,
    COL_TYPE_JSONB = 6
} ColumnType;

typedef enum {
    VALUE_NULL = 0,
    VALUE_INTEGER = 1,
    VALUE_REAL = 2,
    VALUE_TEXT = 3,
    VALUE_BLOB = 4,
    VALUE_JSON = 5,
    VALUE_JSONB = 6
} ValueType;

typedef enum {
    GENERATED_NONE = 0,
    GENERATED_STORED = 1,
    GENERATED_VIRTUAL = 2
} GeneratedMode;

typedef struct {
    unsigned char *data;
    uint32_t references;
} RowChunk;

typedef struct {
    char name[MAX_IDENT_LEN];
    ColumnType type;
    uint16_t offset;
    GeneratedMode generated;
    char expression_source[MAX_IDENT_LEN];
    char expression_other[MAX_IDENT_LEN];
    char expression_operator;
    bool expression_uses_literal;
    int32_t expression_literal;
} ColumnDef;

typedef struct {
    ValueType type;
    uint32_t length;
    union {
        int32_t int_val;
        double real_val;
        char *text_val;
        unsigned char *blob_val;
    } data;
} CellValue;

typedef struct {
    uint32_t references;
    uint32_t allocation_size;
    size_t payload_size;
    unsigned char bytes[];
} ValuePayload;

typedef struct {
    CellValue cells[MAX_COLUMNS];
} Row;

typedef struct FtsIndex FtsIndex;
typedef struct RTreeIndex RTreeIndex;

typedef enum {
    VIRTUAL_TABLE_NONE = 0,
    VIRTUAL_TABLE_FTS5 = 1,
    VIRTUAL_TABLE_RTREE = 2
} VirtualTableType;

typedef struct {
    char name[MAX_IDENT_LEN];
    Database *owner;
    bool is_strict;
    VirtualTableType virtual_type;
    uint32_t column_count;
    ColumnDef columns[MAX_COLUMNS];
    uint32_t row_count;
    uint32_t chunk_count;
    uint32_t chunk_capacity;
    uint32_t row_size;
    uint32_t max_rows; /* 0 = unlimited, >0 = ring-buffer capacity */
    uint32_t ring_head; /* index where next insert overwrites */
    bool is_immutable; /* true if mounted read-only ROM/flash */
    RowChunk **row_chunks;
    FtsIndex *fts_index;
    RTreeIndex *rtree_index;
} Table;

typedef struct Transaction Transaction;
typedef struct Savepoint Savepoint;
typedef struct OpenDataExtension OpenDataExtension;
typedef struct Database Database;
typedef struct {
    char name[MAX_IDENT_LEN];
    bool (*invoke)(void *context, const CellValue *arguments,
                   uint32_t argument_count, CellValue *result);
    void *context;
} ExtensionFunction;

typedef struct {
    char name[MAX_IDENT_LEN];
    int (*compare)(const char *left, const char *right, void *context);
    void *context;
} ExtensionCollation;

typedef struct {
    char name[MAX_IDENT_LEN];
    bool (*create)(Database *db, const char *arguments, void *context);
    void *context;
} ExtensionVirtualTable;

struct OpenDataExtension {
    void *library_handle;
    char path[MAX_FILENAME_LEN];
    bool (*shutdown)(void);
};

struct Database {
    Database *allocation_owner;
    char filename[MAX_FILENAME_LEN];
    bool is_open;
    bool lock_held;
    bool suppress_save;
    uint64_t generation;
    bool synchronization_initialized;
    uint32_t open_flags;
    InternalError last_error;
    InternalAllocator allocator;
    bool database_allocation_accounted;
    const InternalVfs *vfs;
    uint32_t features;
    uint64_t memory_budget_bytes;
    uint64_t allocated_bytes;
    uint64_t peak_allocated_bytes;
    uint64_t database_bytes;
    uint64_t wal_bytes;
    uint64_t wal_limit_bytes;
    uint64_t checkpointed_rows;
    uint64_t transaction_count;
    uint64_t recovery_count;
    unsigned int sync_mode;
    unsigned int fault_point;
    uint32_t checkpoint_budget_rows;
    uint32_t page_size;
    uint32_t checkpoint_cursor_table;
    uint32_t checkpoint_cursor_row;
    bool checkpoint_in_progress;
    bool loaded_legacy;
    InternalCrypto crypto;
    OpenDataLogCallback log_callback;
    void *log_context;
    OpenDataTimeSource time_source;
    void *time_context;
#if defined(_WIN32) || defined(_WIN64)
    HANDLE lock_handle;
    SRWLOCK read_write_lock;
#else
    int lock_fd;
#if OPENDATA_THREADSAFE
    pthread_rwlock_t read_write_lock;
#endif
#endif
    Transaction *transaction;
    OpenDataExtension extensions[MAX_EXTENSIONS];
    uint32_t extension_count;
    ExtensionFunction extension_functions[MAX_EXTENSION_ITEMS];
    uint32_t extension_function_count;
    ExtensionCollation extension_collations[MAX_EXTENSION_ITEMS];
    uint32_t extension_collation_count;
    ExtensionVirtualTable extension_virtual_tables[MAX_EXTENSION_ITEMS];
    uint32_t extension_virtual_table_count;
    uint32_t table_count;
    Table *tables[MAX_TABLES];
};

struct Savepoint {
    Database *owner;
    char name[MAX_IDENT_LEN];
    size_t operation_count;
    Database snapshot;
    Savepoint *next;
};

struct Transaction {
    Database *owner;
    Database working;
#if defined(_WIN32) || defined(_WIN64)
    DWORD owner_thread;
#elif OPENDATA_THREADSAFE
    pthread_t owner_thread;
#endif
    char **operations;
    size_t operation_count;
    size_t operation_capacity;
    unsigned int depth;
    Savepoint *savepoints;
};

/* Shared implementation types required by the private module interfaces. */
typedef struct { const char *text; size_t length; size_t position; } JsonParser;
typedef bool (*ODataJsonVisitor)(const char *, size_t, uint32_t, const char *, size_t, uint32_t, void *);
typedef struct { const JsonParser *parser; unsigned char *output; size_t output_size; size_t output_position; } JsonBEncoder;
typedef struct { const unsigned char *data; size_t length; size_t position; } JsonBDecoder;
typedef struct { char token[MAX_IDENT_LEN]; uint32_t count; } TermFrequency;
typedef struct { Database *owner; uint32_t row; uint32_t term_count; TermFrequency *terms; char *normalized_text; } FtsDocument;
typedef struct { uint32_t document; uint32_t frequency; } FtsPosting;
typedef struct { char token[MAX_IDENT_LEN]; uint32_t posting_count; uint32_t posting_capacity; uint32_t next; FtsPosting *postings; } FtsTerm;
struct FtsIndex { Database *owner; uint32_t text_column; uint32_t document_count; uint32_t document_capacity; FtsDocument *documents; uint32_t term_count; uint32_t term_capacity; FtsTerm *terms; uint32_t hash_capacity; uint32_t *hash_table; };
typedef struct { uint32_t row; double min_x; double min_y; double max_x; double max_y; } RTreeEntry;
#define RTREE_FANOUT 16u
typedef struct { double min_x; double min_y; double max_x; double max_y; uint32_t children[RTREE_FANOUT]; uint32_t child_count; uint32_t parent; bool leaf; } RTreeNode;
struct RTreeIndex { Database *owner; uint32_t columns[4]; uint32_t entry_count; uint32_t entry_capacity; RTreeEntry *entries; uint32_t node_count; uint32_t node_capacity; uint32_t root; RTreeNode *nodes; };
typedef struct { Database *db; OpenDataFile *file; uint64_t remaining; uint32_t checksum; } Reader;
typedef struct { Database *db; OpenDataFile *file; uint32_t checksum; uint64_t bytes_written; bool ok; } Writer;
typedef enum {
    TOKEN_END,
    TOKEN_IDENTIFIER,
    TOKEN_NUMBER,
    TOKEN_REAL,
    TOKEN_STRING,
    TOKEN_BLOB,
    TOKEN_PARAMETER,
    TOKEN_STAR,
    TOKEN_COMMA,
    TOKEN_LPAREN,
    TOKEN_RPAREN,
    TOKEN_DOT,
    TOKEN_EQUAL,
    TOKEN_PLUS,
    TOKEN_MINUS,
    TOKEN_SLASH,
    TOKEN_SEMICOLON,
    TOKEN_LESS,
    TOKEN_GREATER,
    TOKEN_LESS_EQUAL,
    TOKEN_GREATER_EQUAL,
    TOKEN_NOT_EQUAL,
    TOKEN_INVALID
} SqlTokenType;

typedef enum {
    WHERE_OP_EQ,
    WHERE_OP_NEQ,
    WHERE_OP_LT,
    WHERE_OP_LTE,
    WHERE_OP_GT,
    WHERE_OP_GTE
} WhereOperator;

#define MAX_WHERE_NODES 32

typedef enum {
    WHERE_NODE_PREDICATE,
    WHERE_NODE_AND,
    WHERE_NODE_OR,
    WHERE_NODE_NOT
} WhereNodeType;

typedef struct {
    WhereNodeType type;
    int table_index;
    int column_index;
    WhereOperator op;
    CellValue value;
    int left;
    int right;
} WhereNode;

typedef struct {
    WhereNode nodes[MAX_WHERE_NODES];
    uint32_t count;
    int root;
} WhereClause;
typedef struct { SqlTokenType type; const char *start; size_t length; } Token;
typedef struct Lexer Lexer;
struct Lexer {
    Database *db;
    const char *text;
    size_t position;
    Token current;
    const OpenDataValue *parameters;
    const bool *bound;
    ColumnType *parameter_types;
    bool *parameter_strict;
    uint32_t parameter_count;
    uint32_t parameter_position;
    bool parameter_strict_context;
    bool compile_only;
    OpenDataStatement *statement;
};
struct OpenDataStatement {
    Database *db;
    char *sql;
    uint32_t parameter_count;
    OpenDataValue *parameters;
    bool *bound;
    ColumnType *parameter_types;
    bool *parameter_strict;
    bool started;
    bool done;
    bool returns_rows;
    uint32_t result_column_count;
    char result_names[MAX_COLUMNS][MAX_IDENT_LEN];
    CellValue *result_cells;
    uint32_t result_row_count;
    uint32_t result_row;
};
/* Cross-module declarations. */
void od_set_allocator(Database *db, const InternalAllocator *allocator);
void od_set_vfs(Database *db, const InternalVfs *vfs);
void *od_malloc(Database *db, size_t size);
void *od_calloc(Database *db, size_t count, size_t size);
void *od_realloc(Database *db, void *pointer, size_t old_size, size_t new_size);
void od_free(Database *db, void *pointer, size_t size);
void od_set_error(Database *db, InternalError error, const char *message);
OpenDataFile *od_file_open(Database *db, const char *path, const char *mode);
size_t od_file_read(Database *db, OpenDataFile *file, void *buffer, size_t size);
size_t od_file_write(Database *db, OpenDataFile *file,
                      const void *buffer, size_t size);
bool od_file_sync(Database *db, OpenDataFile *file);
bool db_sync_file(Database *db, OpenDataFile *file);
bool od_file_close(Database *db, OpenDataFile *file);
bool od_file_seek(Database *db, OpenDataFile *file, int64_t offset, int origin);
int64_t od_file_tell(Database *db, OpenDataFile *file);
bool od_file_remove(Database *db, const char *path);
bool od_file_replace(Database *db, const char *temporary, const char *destination);
void safe_trim(char *str);
void safe_strncpy(char *dest, const char *src, size_t max_len);
int safe_strcasecmp(const char *s1, const char *s2);
int safe_strncasecmp(const char *s1, const char *s2, size_t length);
bool token_equals(const char *start, size_t length, const char *word);
bool is_identifier(const char *text);
bool parse_int32(const char *text, size_t length, int32_t *out);
void json_skip_space(JsonParser *parser);
bool json_parse_string(JsonParser *parser);
bool json_match(JsonParser *parser, const char *word);
bool json_parse_number(JsonParser *parser);
bool json_parse_value(JsonParser *parser);
bool json_key_equals(const char *quoted, size_t length,
                            const char *key, size_t key_length);
bool json_path_from(const char *json,
                           size_t start,
                           const char *path,
                           const char **out_start,
                           const char **out_end);
bool json_walk(JsonParser *parser,
                      uint32_t depth,
                      bool recursive,
                      ODataJsonVisitor visitor,
                      void *context);
bool jsonb_put(JsonBEncoder *encoder, const void *data, size_t length);
bool jsonb_byte(JsonBEncoder *encoder, unsigned char value);
bool jsonb_u16(JsonBEncoder *encoder, uint16_t value);
bool jsonb_encode_string(JsonBEncoder *encoder, JsonParser *parser);
bool jsonb_value(JsonBEncoder *encoder, JsonParser *parser);
bool jsonb_append(char *output, size_t output_size, size_t *position,
                         const char *text, size_t length);
bool jsonb_decode_value(JsonBDecoder *decoder,
                               char *output,
                               size_t output_size,
                               size_t *position);
bool fts_normalize_token(const char *start, size_t length,
                                char out[MAX_IDENT_LEN]);
bool fts_add_term(FtsDocument *document,
                         const char *term,
                         size_t term_length);
bool fts_index_document(FtsDocument *document, const char *text);
void fts_destroy_index(FtsIndex *index);
bool fts_index_append(Table *table, uint32_t row);
bool fts_rebuild_postings(FtsIndex *index);
uint32_t fts_term_frequency(const FtsDocument *document,
                                   const char *term);
void rtree_destroy_index(RTreeIndex *index);
bool rtree_index_append(Table *table, uint32_t row);
bool db_lock_path(char out[MAX_FILENAME_LEN], const char *filename);
bool db_acquire_lock(Database *db);
void db_release_lock(Database *db);
void table_release_rows(Table *table);
void table_destroy(Table *table);
void db_destroy(Database *db);
bool db_init_synchronization(Database *db);
bool db_read_lock(Database *db);
bool db_write_lock(Database *db);
void db_unlock_read(Database *db);
void db_unlock_write(Database *db);
Table *db_find_table(Database *db, const char *name);
int table_find_column(const Table *table, const char *name);
bool table_configure_layout(Table *table);
bool table_reserve_rows(Table *table, uint32_t minimum_capacity);
unsigned char *table_row_data(Table *table, uint32_t index);
const unsigned char *table_row_data_const(const Table *table,
                                                 uint32_t index);
void table_clear_row(Table *table, uint32_t index);
bool cell_is_number(const CellValue *value);
double cell_number(const CellValue *value);
bool evaluate_generated(const Table *table,
                               uint32_t row,
                               const ColumnDef *column,
                               CellValue *out);
bool cell_set_bytes(Database *db, CellValue *value, ValueType type,
                    const void *data, size_t length);
void cell_retain(CellValue *value);
void cell_release(Database *db, CellValue *value);
void row_release(Database *db, Row *row);
bool table_get_value(const Table *table,
                            uint32_t row,
                            uint32_t column,
                            CellValue *out);
int32_t table_get_int(const Table *table, uint32_t row, uint32_t column);
Table *table_clone_cow(const Table *source);
bool db_clone_cow(const Database *source, Database *destination);
bool table_store_row(Table *table, uint32_t index, const Row *row);
bool table_validate_schema(const Table *table);
bool reader_take(Reader *reader, unsigned char *out, size_t length);
bool reader_u8(Reader *reader, uint8_t *out);
bool reader_u16(Reader *reader, uint16_t *out);
bool reader_u32(Reader *reader, uint32_t *out);
bool reader_i32(Reader *reader, int32_t *out);
bool reader_u64(Reader *reader, uint64_t *out);
void writer_bytes(Writer *writer, const void *data, size_t length);
void writer_u8(Writer *writer, uint8_t value);
void writer_u16(Writer *writer, uint16_t value);
void writer_u32(Writer *writer, uint32_t value);
void writer_i32(Writer *writer, int32_t value);
void writer_u64(Writer *writer, uint64_t value);
bool reader_double(Reader *reader, double *out);
void writer_double(Writer *writer, double value);
bool reader_cell(Reader *reader, CellValue *value);
void writer_cell(Writer *writer, const CellValue *value);
bool reader_identifier(Reader *reader, char out[MAX_IDENT_LEN]);
bool reader_short_string(Reader *reader, char out[MAX_IDENT_LEN]);
bool load_database_stream(Database *candidate,
                                 OpenDataFile *file,
                                 uint64_t file_size);
bool db_load_file(Database *candidate, const char *filename);
bool file_sync(FILE *file);
bool sync_parent_directory(const char *path);
bool db_sync_directory(Database *db, const char *path);
bool db_replace_file(const char *temporary, const char *destination);
bool db_save(Database *db);
bool db_persist_mutation(Database *db);
bool db_open(Database *db, const char *filename);
void lexer_next(Lexer *lexer);
void lexer_init(Lexer *lexer, const char *text);
bool lexer_accept_type(Lexer *lexer, SqlTokenType type);
bool lexer_accept_keyword(Lexer *lexer, const char *word);
bool lexer_expect_type(Lexer *lexer, SqlTokenType type, char *error, size_t error_size);
bool lexer_expect_keyword(Lexer *lexer,
                                 const char *word,
                                 char *error,
                                 size_t error_size);
bool token_to_identifier(const Token *token,
                                char out[MAX_IDENT_LEN],
                                char *error,
                                size_t error_size);
bool token_to_text(const Token *token,
                          char *out,
                          size_t output_capacity,
                          char *error,
                          size_t error_size);
bool parser_finished(Lexer *lexer, char *error, size_t error_size);
bool parse_literal(Lexer *lexer,
                          ColumnType type,
                          CellValue *value,
                          char *error,
                          size_t error_size);
bool cell_matches_affinity(ColumnType affinity, ValueType value_type);
bool execute_create_virtual_table(Database *db,
                                         Lexer *lexer,
                                         char *error,
                                         size_t error_size);
bool execute_create_table(Database *db, Lexer *lexer, char *error, size_t error_size);
bool execute_insert(Database *db, Lexer *lexer, char *error, size_t error_size);
bool parse_where_clause(Lexer *lexer,
                        const Table *table1,
                        const Table *table2,
                        WhereClause *clause,
                        char *error,
                        size_t error_size);
void where_clause_release(Database *db, WhereClause *clause);
bool row_matches(const Table *table,
                 uint32_t row_index,
                 const WhereClause *clause);
bool joined_row_matches(const Table *table1,
                        uint32_t row1_index,
                        const Table *table2,
                        uint32_t row2_index,
                        const WhereClause *clause);
bool execute_update(Database *db, Lexer *lexer, char *error, size_t error_size);
bool opendata_vacuum(Database *db);
void opendata_set_time_source(Database *db, OpenDataTimeSource time_source, void *context);
uint64_t opendata_current_time(const Database *db);
bool opendata_static_arena_init(OpenDataStaticArena *arena, void *buffer, size_t capacity);
OpenDataAllocator opendata_static_allocator(OpenDataStaticArena *arena);
const OpenDataVfs *opendata_flash_vfs(size_t block_size);
void print_cell(const CellValue *value);
bool json_sql_visitor(const char *key,
                             size_t key_length,
                             uint32_t array_index,
                             const char *value,
                             size_t value_length,
                             uint32_t depth,
                             void *context);
bool execute_select(Database *db, Lexer *lexer, char *error, size_t error_size);
bool execute_delete(Database *db, Lexer *lexer, char *error, size_t error_size);
bool execute_core(Database *db, const char *sql);
bool db_suffix_path(char out[MAX_FILENAME_LEN],
                           const char *filename,
                           const char *suffix);
void transaction_release_operations(Transaction *transaction);
void savepoint_destroy(Savepoint *savepoint);
void transaction_destroy(Transaction *transaction);
bool transaction_owned_by_current(const Transaction *transaction);
bool transaction_write_wal(Database *db, bool committed);
bool transaction_queue_operation(Transaction *transaction,
                                        const char *sql);
bool transaction_begin(Database *db);
bool savepoint_create(Database *db, const char *name);
bool savepoint_rollback(Database *db, const char *name);
bool savepoint_release(Database *db, const char *name);
bool transaction_commit(Database *db);
bool transaction_rollback(Database *db);
bool db_recover_wal(Database *db);
bool execute_transactional_statement(Database *db, const char *sql);
bool execute_statement_unlocked(Database *db, const char *sql);
bool execute_statement(Database *db, const char *sql);
void print_help(void);
bool handle_schema_command(Database *db, const char *argument);
bool command_has_argument(const char *command, const char *keyword);
bool handle_dot_command(Database *db, char *command);
int read_input(char *buffer, size_t max_size);
bool self_test_failure(const char *message);
bool test_extension_double(void *context,
                                  const CellValue *arguments,
                                  uint32_t argument_count,
                                  CellValue *result);
bool test_json_visit_count(const char *key,
                                  size_t key_length,
                                  uint32_t array_index,
                                  const char *value,
                                  size_t value_length,
                                  uint32_t depth,
                                  void *context);
bool run_self_tests(void);
bool run_stress_test(void);
/* Public API and feature entry points. */
bool opendata_open(Database *db, const char *filename);
Database *opendata_create(void);
void opendata_destroy(Database *db);
bool opendata_close(Database *db);
bool opendata_execute(Database *db, const char *sql);
bool opendata_json_valid(const char *json);
bool opendata_json_extract(const char *json, const char *path, char *output, size_t output_size);
bool opendata_json_each(const char *json, const char *path, ODataJsonVisitor visitor, void *context);
bool opendata_json_tree(const char *json, const char *path, ODataJsonVisitor visitor, void *context);
bool opendata_jsonb_encode(const char *json, unsigned char *output, size_t output_size, size_t *output_length);
bool opendata_json_set(const char *json, const char *path, const char *new_value, char *output, size_t output_size);
bool opendata_jsonb_decode(const unsigned char *jsonb, size_t jsonb_length, char *output, size_t output_size);
bool opendata_fts_rebuild(Table *table, uint32_t text_column);
bool opendata_fts_search(const Table *table, const char *query, uint32_t *row_ids, double *scores, uint32_t capacity, uint32_t *match_count);
bool opendata_rtree_rebuild(Table *table, uint32_t min_x_column, uint32_t min_y_column, uint32_t max_x_column, uint32_t max_y_column);
bool opendata_rtree_range(const Table *table, double min_x, double min_y, double max_x, double max_y, uint32_t *row_ids, uint32_t capacity, uint32_t *match_count);
bool opendata_register_function(Database *db, const char *name, bool (*function)(void *, const CellValue *, uint32_t, CellValue *), void *context);
bool opendata_register_collation(Database *db, const char *name, int (*compare)(const char *, const char *, void *), void *context);
bool opendata_register_virtual_table(Database *db, const char *name, bool (*create)(Database *, const char *, void *), void *context);
ExtensionFunction *opendata_find_function(Database *db, const char *name);
bool opendata_call_function(Database *db, const char *name, const CellValue *arguments, uint32_t argument_count, CellValue *result);
bool opendata_load_extension(Database *db, const char *path);

void *od_default_malloc(size_t size);
void *od_default_calloc(size_t count, size_t size);
void *od_default_realloc(void *pointer, size_t size);
void od_default_free(void *pointer);
#define malloc(size) od_default_malloc(size)
#define calloc(count, size) od_default_calloc((count), (size))
#define realloc(pointer, size) od_default_realloc((pointer), (size))
#define free(pointer) od_default_free(pointer)
#endif

