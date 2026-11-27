#include "opendatacore_internal.h"

static void cleanup(const char *path) {
    char suffix[MAX_FILENAME_LEN];
    remove(path);
    if (db_suffix_path(suffix, path, ".lock")) remove(suffix);
    if (db_suffix_path(suffix, path, ".wal")) remove(suffix);
    if (db_suffix_path(suffix, path, ".idx")) remove(suffix);
    if (db_suffix_path(suffix, path, ".tmp")) remove(suffix);
    if (db_suffix_path(suffix, path, ".page")) remove(suffix);
    if (db_suffix_path(suffix, path, ".decrypt")) remove(suffix);
    if (db_suffix_path(suffix, path, ".unpage")) remove(suffix);
}

static bool truncate_file(const char *path, int64_t length) {
#if defined(_WIN32) || defined(_WIN64)
    FILE *file = fopen(path, "r+b");
    bool ok = file != NULL &&
        _chsize_s(_fileno(file), length) == 0;
    if (file != NULL && fclose(file) != 0) ok = false;
    return ok;
#else
    return truncate(path, (off_t)length) == 0;
#endif
}

static bool write_zero_table_v4(const char *path) {
    Database db = {0};
    FILE *file = fopen(path, "wb");
    if (file == NULL) return false;
    Writer writer = {
        &db, (OpenDataFile *)file, UINT32_C(0x811C9DC5), 0, true
    };
    writer_bytes(&writer, CORE_FILE_MAGIC, sizeof(CORE_FILE_MAGIC) - 1);
    writer_u32(&writer, OPENDATACORE_LEGACY_FILE_FORMAT_VERSION);
    writer_u32(&writer, 0);
    writer_u32(&writer, 7);
    writer_u32(&writer, 0);
    uint8_t checksum[4] = {
        (uint8_t)writer.checksum,
        (uint8_t)(writer.checksum >> 8),
        (uint8_t)(writer.checksum >> 16),
        (uint8_t)(writer.checksum >> 24)
    };
    bool ok = writer.ok &&
        fwrite(checksum, 1, sizeof(checksum), file) == sizeof(checksum);
    if (fclose(file) != 0) ok = false;
    return ok;
}

static bool test_legacy_and_layout(void) {
    const char *path = "format-v4.pod";
    cleanup(path);
    Database db = {0};
    bool ok = write_zero_table_v4(path) &&
        db_open(&db, path) && db.generation == 7 &&
        db_find_table(&db, "anything") == NULL;
    db_destroy(&db);
    FILE *file = fopen(path, "rb");
    unsigned char header[12] = {0};
    ok = ok && file != NULL &&
        fread(header, 1, sizeof(header), file) == sizeof(header) &&
        ((uint32_t)header[8] | ((uint32_t)header[9] << 8) |
         ((uint32_t)header[10] << 16) |
         ((uint32_t)header[11] << 24)) == CORE_FILE_VERSION;
    if (file != NULL) fclose(file);
    cleanup(path);

    uint8_t invalid_cell[5] = {
        (uint8_t)VALUE_TEXT, 0x01, 0x00, 0x01, 0x00
    };
    const char *length_path = "format-length.bin";
    file = fopen(length_path, "wb");
    ok = ok && file != NULL &&
        fwrite(invalid_cell, 1, sizeof(invalid_cell), file) ==
            sizeof(invalid_cell);
    if (file != NULL) fclose(file);
    file = fopen(length_path, "rb");
    Reader reader = {&db, (OpenDataFile *)file, sizeof(invalid_cell),
                     UINT32_C(0x811C9DC5)};
    CellValue value;
    ok = ok && file != NULL && !reader_cell(&reader, &value);
    if (file != NULL) fclose(file);
    remove(length_path);
    return ok;
}

static bool test_wal_recovery(void) {
    const char *path = "format-wal.pod";
    cleanup(path);
    Database db = {0};
    bool ok = db_open(&db, path) &&
        opendata_execute(&db, "CREATE TABLE wal (id INTEGER);") &&
        opendata_execute(&db, "BEGIN;") &&
        opendata_execute(&db, "INSERT INTO wal VALUES (41);") &&
        transaction_write_wal(&db, true);
    Transaction *crashed = db.transaction;
    db.transaction = NULL;
    transaction_destroy(crashed);
    ok = ok && db_open(&db, path);
    Table *table = db_find_table(&db, "wal");
    ok = ok && table != NULL && table->row_count == 1 &&
        table_get_int(table, 0, 0) == 41;

    ok = ok && opendata_execute(&db, "BEGIN;") &&
        opendata_execute(&db, "INSERT INTO wal VALUES (99);");
    crashed = db.transaction;
    db.transaction = NULL;
    transaction_destroy(crashed);
    ok = ok && db_open(&db, path);
    table = db_find_table(&db, "wal");
    ok = ok && table != NULL && table->row_count == 1;
    db_destroy(&db);
    cleanup(path);
    return ok;
}

static bool test_corruption(void) {
    const char *path = "format-corrupt.pod";
    cleanup(path);
    Database db = {0};
    db.page_size = 4096;
    bool ok = db_open(&db, path) &&
        opendata_execute(&db, "CREATE TABLE data (id INTEGER);") &&
        opendata_execute(&db, "INSERT INTO data VALUES (8);") &&
        opendata_checkpoint(&db);
    if (!ok) fprintf(stderr, "corruption phase: fixture\n");
    db_destroy(&db);

    unsigned char magic[8] = {0};
    FILE *file = fopen(path, "rb");
    ok = ok && file != NULL &&
        fread(magic, 1, sizeof(magic), file) == sizeof(magic) &&
        memcmp(magic, "PODPAGE1", sizeof(magic)) == 0;
    if (!ok) fprintf(stderr, "corruption phase: page magic\n");
    if (file != NULL) fclose(file);
    file = fopen(path, "r+b");
    ok = ok && file != NULL && fseek(file, 20L, SEEK_SET) == 0;
    int byte = ok ? fgetc(file) : EOF;
    ok = ok && byte != EOF && fseek(file, -1L, SEEK_CUR) == 0 &&
        fputc(byte ^ 1, file) != EOF;
    if (file != NULL && fclose(file) != 0) ok = false;
    if (!ok) fprintf(stderr, "corruption phase: page mutation\n");

    if (!db_open(&db, path)) {
        db_destroy(&db);
    } else {
        ok = false;
        db_destroy(&db);
    }
    if (!ok) fprintf(stderr, "corruption phase: page rejection\n");
    cleanup(path);

    db.page_size = 4096;
    ok = ok && db_open(&db, path) &&
        opendata_execute(&db, "CREATE TABLE data (id INTEGER);") &&
        opendata_checkpoint(&db);
    if (!ok) fprintf(stderr, "corruption phase: truncate fixture\n");
    db_destroy(&db);
    ok = ok && truncate_file(path, 12);
    if (!ok) fprintf(stderr, "corruption phase: truncation\n");
    Database truncated = {0};
    ok = ok && !db_open(&truncated, path);
    if (!ok) fprintf(stderr, "corruption phase: truncated rejection\n");
    db_destroy(&truncated);
    cleanup(path);

    Database raw = {0};
    ok = ok && db_open(&raw, path) &&
        opendata_execute(&raw, "CREATE TABLE raw (id INTEGER);") &&
        opendata_checkpoint(&raw);
    db_destroy(&raw);
    file = fopen(path, "r+b");
    ok = ok && file != NULL && fseek(file, -1L, SEEK_END) == 0;
    byte = ok ? fgetc(file) : EOF;
    ok = ok && byte != EOF && fseek(file, -1L, SEEK_CUR) == 0 &&
        fputc(byte ^ 1, file) != EOF;
    if (file != NULL && fclose(file) != 0) ok = false;
    Database bad_checksum = {0};
    ok = ok && !db_open(&bad_checksum, path);
    db_destroy(&bad_checksum);
    cleanup(path);
    return ok;
}

static bool crypto_xor(void *context, uint64_t page_number,
                       const unsigned char *input, size_t input_length,
                       unsigned char *output, size_t output_capacity,
                       size_t *output_length) {
    (void)context;
    (void)page_number;
    if (output_capacity < input_length) return false;
    for (size_t i = 0; i < input_length; i++) output[i] = input[i] ^ 0xA5u;
    *output_length = input_length;
    return true;
}

static bool test_encrypted_and_sidecars(void) {
    const char *path = "format-encrypted.pod";
    cleanup(path);
    OpenDataConfig config;
    opendata_config_init(&config);
    config.crypto.encrypt = crypto_xor;
    config.crypto.decrypt = crypto_xor;
    config.crypto.page_size = 1024;
    Database *db = opendata_create_ex(&config);
    bool ok = db != NULL && opendata_open(db, path) &&
        opendata_execute(db, "CREATE TABLE secret (id INTEGER);") &&
        opendata_close(db);
    if (!ok) {
        fprintf(stderr, "encrypted checkpoint fixture failed\n");
    }
    opendata_destroy(db);
    FILE *file = fopen(path, "rb");
    unsigned char magic[7] = {0};
    ok = ok && file != NULL &&
        fread(magic, 1, sizeof(magic), file) == sizeof(magic) &&
        memcmp(magic, "PODENC1", sizeof(magic)) == 0;
    if (!ok) {
        fprintf(stderr, "encrypted checkpoint header failed\n");
    }
    if (file != NULL) fclose(file);
    ok = ok && truncate_file(path, 8);
    if (!ok) {
        fprintf(stderr, "encrypted checkpoint truncation failed\n");
    }
    db = opendata_create_ex(&config);
    ok = ok && db != NULL && !opendata_open(db, path);
    if (!ok) {
        fprintf(stderr, "truncated encrypted checkpoint was accepted\n");
    }
    opendata_destroy(db);
    cleanup(path);

#if OPENDATA_DEFAULT_FEATURES & OPENDATA_FEATURE_FTS
    const char *sidecar_path = "format-sidecar.pod";
    Database sidecar = {0};
    ok = ok && db_open(&sidecar, sidecar_path) &&
        opendata_execute(&sidecar,
                         "CREATE VIRTUAL TABLE f USING fts5(body);") &&
        opendata_execute(&sidecar, "INSERT INTO f VALUES ('recover me');") &&
        opendata_checkpoint(&sidecar);
    db_destroy(&sidecar);
    char index_path[MAX_FILENAME_LEN];
    ok = ok && db_suffix_path(index_path, sidecar_path, ".idx");
    file = fopen(index_path, "wb");
    ok = ok && file != NULL && fputc('X', file) != EOF;
    if (file != NULL && fclose(file) != 0) ok = false;
    ok = ok && db_open(&sidecar, sidecar_path);
    Table *table = db_find_table(&sidecar, "f");
    ok = ok && table != NULL && table->fts_index != NULL &&
        table->fts_index->document_count == 1;
    db_destroy(&sidecar);
    cleanup(sidecar_path);
#endif
    return ok;
}

int main(void) {
    bool ok = true;
    if (!test_legacy_and_layout()) {
        fprintf(stderr, "format subsystem failed: legacy/layout\n");
        ok = false;
    }
    if (!test_wal_recovery()) {
        fprintf(stderr, "format subsystem failed: WAL\n");
        ok = false;
    }
    if (!test_corruption()) {
        fprintf(stderr, "format subsystem failed: corruption\n");
        ok = false;
    }
    if (!test_encrypted_and_sidecars()) {
        fprintf(stderr, "format subsystem failed: encrypted/sidecars\n");
        ok = false;
    }
    if (!ok) {
        fprintf(stderr, "format/recovery test failed\n");
        return EXIT_FAILURE;
    }
    puts("Format, corruption, and recovery checks passed.");
    return EXIT_SUCCESS;
}
