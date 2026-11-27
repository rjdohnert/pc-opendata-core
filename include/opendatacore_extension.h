#ifndef PC_OPENDATA_EXTENSION_H
#define PC_OPENDATA_EXTENSION_H

#include "opendatacore.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef bool (*OpenDataScalarFunction)(
    void *context,
    const OpenDataValue *arguments,
    uint32_t argument_count,
    OpenDataValue *result);

typedef int (*OpenDataCollation)(
    const char *left, const char *right, void *context);

typedef bool (*OpenDataVirtualTableFactory)(
    Database *database, const char *arguments, void *context);

typedef struct {
    bool (*register_function)(Database *, const char *,
                              OpenDataScalarFunction, void *);
    bool (*register_collation)(Database *, const char *,
                               OpenDataCollation, void *);
    bool (*register_virtual_table)(Database *, const char *,
                                   OpenDataVirtualTableFactory, void *);
} OpenDataExtensionApi;

typedef bool (*OpenDataExtensionInit)(
    Database *database,
    const OpenDataExtensionApi *api,
    bool (**shutdown)(void));

#ifdef _WIN32
#define OPENDATA_EXTENSION_EXPORT __declspec(dllexport)
#else
#define OPENDATA_EXTENSION_EXPORT __attribute__((visibility("default")))
#endif

OPENDATA_EXTENSION_EXPORT bool opendata_extension_init(
    Database *database,
    const OpenDataExtensionApi *api,
    bool (**shutdown)(void));

#ifdef __cplusplus
}
#endif

#endif
