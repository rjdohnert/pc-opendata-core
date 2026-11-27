#include "extensions.h"
typedef struct {
    bool (*register_function)(
        Database *, const char *,
        bool (*)(void *, const CellValue *, uint32_t, CellValue *),
        void *);
    bool (*register_collation)(
        Database *, const char *,
        int (*)(const char *, const char *, void *), void *);
    bool (*register_virtual_table)(
        Database *, const char *,
        bool (*)(Database *, const char *, void *), void *);
} OpenDataExtensionApi;

bool opendata_register_function(
    Database *db,
    const char *name,
    bool (*function)(void *, const CellValue *, uint32_t, CellValue *),
    void *context) {
    if (db == NULL || name == NULL || function == NULL ||
        !is_identifier(name) ||
        db->extension_function_count >= MAX_EXTENSION_ITEMS) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid function registration.");
        return false;
    }
    ExtensionFunction *entry =
        &db->extension_functions[db->extension_function_count++];
    safe_strncpy(entry->name, name, sizeof(entry->name));
    entry->invoke = function;
    entry->context = context;
    return true;
}

bool opendata_register_collation(
    Database *db,
    const char *name,
    int (*compare)(const char *, const char *, void *),
    void *context) {
    if (db == NULL || name == NULL || compare == NULL ||
        !is_identifier(name) ||
        db->extension_collation_count >= MAX_EXTENSION_ITEMS) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid collation registration.");
        return false;
    }
    ExtensionCollation *entry =
        &db->extension_collations[db->extension_collation_count++];
    safe_strncpy(entry->name, name, sizeof(entry->name));
    entry->compare = compare;
    entry->context = context;
    return true;
}

bool opendata_register_virtual_table(
    Database *db,
    const char *name,
    bool (*create)(Database *, const char *, void *),
    void *context) {
    if (db == NULL || name == NULL || create == NULL ||
        !is_identifier(name) ||
        db->extension_virtual_table_count >= MAX_EXTENSION_ITEMS) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid virtual table registration.");
        return false;
    }
    ExtensionVirtualTable *entry =
        &db->extension_virtual_tables[
            db->extension_virtual_table_count++];
    safe_strncpy(entry->name, name, sizeof(entry->name));
    entry->create = create;
    entry->context = context;
    return true;
}

ExtensionFunction *opendata_find_function(Database *db,
                                          const char *name) {
    if (db == NULL || name == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < db->extension_function_count; i++) {
        if (safe_strcasecmp(db->extension_functions[i].name, name) == 0) {
            return &db->extension_functions[i];
        }
    }
    return NULL;
}

bool opendata_call_function(Database *db,
                            const char *name,
                            const CellValue *arguments,
                            uint32_t argument_count,
                            CellValue *result) {
    if (db == NULL || name == NULL || result == NULL ||
        (argument_count > 0 && arguments == NULL)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid function call arguments.");
        return false;
    }
    bool json_function =
        name != NULL &&
        (safe_strncasecmp(name, "json", 4) == 0);
    if (json_function &&
        (db == NULL ||
         (db->features & OPENDATA_FEATURE_JSON) == 0)) {
        od_set_error(db, OD_ERROR_NOT_SUPPORTED,
                     "JSON functions are disabled.");
        return false;
    }
    if (name != NULL && safe_strcasecmp(name, "json_valid") == 0) {
        if (argument_count != 1 ||
            (arguments[0].type != VALUE_TEXT &&
             arguments[0].type != VALUE_JSON)) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "json_valid expects one text argument.");
            return false;
        }
        memset(result, 0, sizeof(*result));
        result->type = VALUE_INTEGER;
        result->data.int_val =
            opendata_json_valid(arguments[0].data.text_val) ? 1 : 0;
        return true;
    }
    if (name != NULL && safe_strcasecmp(name, "json") == 0) {
        if (argument_count != 1 ||
            arguments[0].type != VALUE_TEXT ||
            !opendata_json_valid(arguments[0].data.text_val)) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "json expects valid JSON text.");
            return false;
        }
        if (!cell_set_bytes(db, result, VALUE_JSON,
                            arguments[0].data.text_val,
                            arguments[0].length)) {
            return false;
        }
        return true;
    }
    if (name != NULL && safe_strcasecmp(name, "json_extract") == 0) {
        if (argument_count != 2 ||
            (arguments[0].type != VALUE_TEXT &&
             arguments[0].type != VALUE_JSON) ||
            arguments[1].type != VALUE_TEXT) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "json_extract expects JSON and a path.");
            return false;
        }
        memset(result, 0, sizeof(*result));
        char *extracted = od_calloc(db, MAX_VALUE_LEN + 1, 1);
        if (!opendata_json_extract(arguments[0].data.text_val,
                                   arguments[1].data.text_val,
                                   extracted,
                                   MAX_VALUE_LEN + 1) ||
            !cell_set_bytes(db, result, VALUE_TEXT, extracted,
                            strlen(extracted))) {
            od_free(db, extracted, MAX_VALUE_LEN + 1);
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "JSON path could not be extracted.");
            return false;
        }
        od_free(db, extracted, MAX_VALUE_LEN + 1);
        return true;
    }
    if (name != NULL && safe_strcasecmp(name, "jsonb") == 0) {
        if (argument_count != 1 ||
            arguments[0].type != VALUE_TEXT) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "jsonb expects one text argument.");
            return false;
        }
        size_t encoded_length = 0;
        memset(result, 0, sizeof(*result));
        unsigned char *encoded = od_malloc(db, MAX_VALUE_LEN + 1);
        if (!opendata_jsonb_encode(arguments[0].data.text_val,
                                   encoded, MAX_VALUE_LEN + 1,
                                   &encoded_length) ||
            !cell_set_bytes(db, result, VALUE_JSONB, encoded,
                            encoded_length)) {
            od_free(db, encoded, MAX_VALUE_LEN + 1);
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "JSONB encoding failed.");
            return false;
        }
        od_free(db, encoded, MAX_VALUE_LEN + 1);
        return true;
    }
    if (name != NULL && safe_strcasecmp(name, "json_set") == 0) {
        if (argument_count != 3 ||
            (arguments[0].type != VALUE_TEXT &&
             arguments[0].type != VALUE_JSON) ||
            arguments[1].type != VALUE_TEXT ||
            arguments[2].type != VALUE_TEXT) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "json_set expects JSON, a path, and a value.");
            return false;
        }
        memset(result, 0, sizeof(*result));
        char *updated = od_calloc(db, MAX_VALUE_LEN + 1, 1);
        if (!opendata_json_set(arguments[0].data.text_val,
                               arguments[1].data.text_val,
                               arguments[2].data.text_val,
                               updated, MAX_VALUE_LEN + 1) ||
            !cell_set_bytes(db, result, VALUE_JSON, updated,
                            strlen(updated))) {
            od_free(db, updated, MAX_VALUE_LEN + 1);
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "JSON value could not be updated.");
            return false;
        }
        od_free(db, updated, MAX_VALUE_LEN + 1);
        return true;
    }
    ExtensionFunction *function = opendata_find_function(db, name);
    if (function == NULL) {
        od_set_error(db, OD_ERROR_NOT_SUPPORTED,
                     "Function is not registered.");
        return false;
    }
    CellValue returned = {0};
    if (!function->invoke(function->context, arguments,
                          argument_count, &returned)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Extension function rejected its arguments.");
        return false;
    }
    if (returned.type == VALUE_TEXT || returned.type == VALUE_JSON ||
        returned.type == VALUE_BLOB || returned.type == VALUE_JSONB) {
        const void *returned_data = returned.data.blob_val;
        return returned.length <= MAX_VALUE_LEN &&
               returned_data != NULL &&
               cell_set_bytes(db, result, returned.type,
                              returned_data, returned.length);
    }
    *result = returned;
    return true;
}

bool opendata_load_extension(Database *db, const char *path) {
    if (db != NULL &&
        (db->features & OPENDATA_FEATURE_EXTENDED) == 0) {
        od_set_error(db, OD_ERROR_NOT_SUPPORTED,
                     "Runtime extensions are disabled.");
        return false;
    }
    if (db == NULL || path == NULL ||
        db->extension_count >= MAX_EXTENSIONS) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid extension load request.");
        return false;
    }
#if defined(__EMSCRIPTEN__)
    (void)db;
    (void)path;
    errno = ENOTSUP;
    od_set_error(db, OD_ERROR_NOT_SUPPORTED,
                 "Runtime extensions are unavailable.");
    return false;
#else
    typedef bool (*InitFunction)(
        Database *, const OpenDataExtensionApi *, bool (**)(void));
    void *library = NULL;
    InitFunction initialize = NULL;
#if defined(_WIN32) || defined(_WIN64)
    library = (void *)LoadLibraryA(path);
    if (library != NULL) {
        initialize = (InitFunction)GetProcAddress(
            (HMODULE)library, "opendata_extension_init");
    }
#else
    library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (library != NULL) {
        void *symbol = dlsym(library, "opendata_extension_init");
        memcpy(&initialize, &symbol, sizeof(initialize));
    }
#endif
    if (library == NULL || initialize == NULL) {
#if defined(_WIN32) || defined(_WIN64)
        if (library != NULL) {
            FreeLibrary((HMODULE)library);
        }
#else
        if (library != NULL) {
            dlclose(library);
        }
#endif
        od_set_error(db, OD_ERROR_IO,
                     "Extension could not be loaded.");
        return false;
    }
    OpenDataExtensionApi api = {
        opendata_register_function,
        opendata_register_collation,
        opendata_register_virtual_table
    };
    OpenDataExtension *extension =
        &db->extensions[db->extension_count];
    bool (*shutdown_function)(void) = NULL;
    if (!initialize(db, &api, &shutdown_function)) {
#if defined(_WIN32) || defined(_WIN64)
        FreeLibrary((HMODULE)library);
#else
        dlclose(library);
#endif
        od_set_error(db, OD_ERROR_NOT_SUPPORTED,
                     "Extension initialization failed.");
        return false;
    }
    extension->library_handle = library;
    safe_strncpy(extension->path, path, sizeof(extension->path));
    extension->shutdown = shutdown_function;
    db->extension_count++;
    return true;
#endif
}

/* ----------------------------------------------------------------------------
 */


