#include "util.h"
#undef malloc
#undef calloc
#undef realloc
#undef free

static InternalAllocator default_allocator = {0};
static const InternalVfs *default_vfs = NULL;

static Database *allocation_owner(Database *db) {
    return db != NULL && db->allocation_owner != NULL ?
           db->allocation_owner : db;
}

void *od_default_malloc(size_t size) {
    return malloc(size);
}

void *od_default_calloc(size_t count, size_t size) {
    if (count != 0 && size > SIZE_MAX / count) {
        return NULL;
    }
    void *pointer = od_default_malloc(count * size);
    if (pointer != NULL) {
        memset(pointer, 0, count * size);
    }
    return pointer;
}

void *od_default_realloc(void *pointer, size_t size) {
    return realloc(pointer, size);
}

void od_default_free(void *pointer) {
    free(pointer);
}

static void *portable_allocate(size_t size, void *context) {
    (void)context;
    return malloc(size);
}

static void *portable_resize(void *pointer, size_t size, void *context) {
    (void)context;
    return realloc(pointer, size);
}

static void portable_release(void *pointer, void *context) {
    (void)context;
    free(pointer);
}

void od_set_allocator(Database *db, const InternalAllocator *allocator) {
    if (db == NULL) {
        return;
    }
    if (allocator != NULL && allocator->allocate != NULL &&
        allocator->resize != NULL && allocator->release != NULL) {
        db->allocator = *allocator;
    } else {
        db->allocator.allocate = portable_allocate;
        db->allocator.resize = portable_resize;
        db->allocator.release = portable_release;
        db->allocator.context = NULL;
    }
}

void od_set_vfs(Database *db, const InternalVfs *vfs) {
    if (db != NULL) {
        if (vfs != NULL &&
            vfs->struct_size == sizeof(*vfs) &&
            vfs->abi_version == OPENDATACORE_VFS_ABI_VERSION &&
            vfs->open != NULL && vfs->read != NULL &&
            vfs->write != NULL && vfs->seek != NULL &&
            vfs->tell != NULL && vfs->sync != NULL &&
            vfs->close != NULL && vfs->remove != NULL &&
            vfs->replace != NULL) {
            db->vfs = vfs;
        } else {
            db->vfs = default_vfs;
            if (vfs != NULL) {
                od_set_error(db, OD_ERROR_NOT_SUPPORTED,
                             "Invalid VFS ABI or missing mandatory callbacks.");
            }
        }
    }
}

void *od_malloc(Database *db, size_t size) {
    db = allocation_owner(db);
    InternalAllocator *allocator =
        db != NULL ? &db->allocator : &default_allocator;
    if (allocator->allocate == NULL) {
        od_set_allocator(db, NULL);
        allocator = db != NULL ? &db->allocator : &default_allocator;
        if (allocator->allocate == NULL) {
            return malloc(size);
        }
    }
    if (size == 0) {
        size = 1;
    }
    if (db != NULL) {
        if ((uintmax_t)size > UINT64_MAX - db->allocated_bytes) {
            od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                         "Allocation accounting overflow.");
            return NULL;
        }
        if (db->memory_budget_bytes > 0 &&
            (size > db->memory_budget_bytes ||
             db->allocated_bytes > db->memory_budget_bytes - size)) {
            od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                         "Database memory budget exhausted.");
            return NULL;
        }
    }
    void *pointer = allocator->allocate(size, allocator->context);
    if (pointer == NULL) {
        od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                     "Configured allocator failed.");
        return NULL;
    }
    if (db != NULL) {
        db->allocated_bytes += (uint64_t)size;
        if (db->allocated_bytes > db->peak_allocated_bytes) {
            db->peak_allocated_bytes = db->allocated_bytes;
        }
    }
    return pointer;
}

void *od_calloc(Database *db, size_t count, size_t size) {
    if (count == 0 || size == 0) {
        return NULL;
    }
    if (count != 0 && size > SIZE_MAX / count) {
        od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                     "Allocation size overflow.");
        return NULL;
    }
    size_t total = count * size;
    void *pointer = od_malloc(db, total);
    if (pointer != NULL) {
        memset(pointer, 0, total);
    }
    return pointer;
}

void *od_realloc(Database *db, void *pointer, size_t old_size, size_t new_size) {
    db = allocation_owner(db);
    InternalAllocator *allocator =
        db != NULL ? &db->allocator : &default_allocator;
    if (allocator->resize == NULL) {
        od_set_allocator(db, NULL);
        allocator = db != NULL ? &db->allocator : &default_allocator;
    }
    if (new_size == 0) {
        if (pointer != NULL) {
            allocator->release(pointer, allocator->context);
        }
        if (db != NULL && db->allocated_bytes >= old_size) {
            db->allocated_bytes -= (uint64_t)old_size;
        }
        return NULL;
    }
    if (db != NULL && old_size > db->allocated_bytes) {
        od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                     "Allocation accounting is inconsistent.");
        return NULL;
    }
    if (db != NULL && new_size > old_size &&
        db->memory_budget_bytes > 0) {
        size_t growth = new_size - old_size;
        if (growth > db->memory_budget_bytes ||
            db->allocated_bytes >
                db->memory_budget_bytes - growth) {
            od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                         "Database memory budget exhausted.");
            return NULL;
        }
        if (db != NULL &&
            (uintmax_t)new_size >
                UINT64_MAX - (db->allocated_bytes - (uint64_t)old_size)) {
            od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                         "Allocation accounting overflow.");
            return NULL;
        }
    }
    void *result = allocator->resize(pointer, new_size, allocator->context);
    if (result == NULL) {
        od_set_error(db, OD_ERROR_OUT_OF_MEMORY,
                     "Configured allocator failed to resize memory.");
        return NULL;
    }
    if (db != NULL) {
        db->allocated_bytes -= (uint64_t)old_size;
        db->allocated_bytes += (uint64_t)new_size;
        if (db->allocated_bytes > db->peak_allocated_bytes) {
            db->peak_allocated_bytes = db->allocated_bytes;
        }
    }
    return result;
}

void od_free(Database *db, void *pointer, size_t size) {
    db = allocation_owner(db);
    if (pointer == NULL) {
        return;
    }
    InternalAllocator *allocator =
        db != NULL ? &db->allocator : &default_allocator;
    if (allocator->release == NULL) {
        free(pointer);
    } else {
        allocator->release(pointer, allocator->context);
    }
    if (db != NULL && db->allocated_bytes >= size) {
        db->allocated_bytes -= size;
    }
}

void od_set_error(Database *db, InternalError error, const char *message) {
    db = allocation_owner(db);
    if (db == NULL) {
        return;
    }
    db->last_error = error;
    if (db->log_callback != NULL) {
        db->log_callback(db->log_context, (int)error,
                         (OpenDataError)error, message);
    }
}

void safe_trim(char *str) {
    if (str == NULL) {
        return;
    }

    char *start = str;
    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }

    char *end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';

    if (start != str) {
        memmove(str, start, (size_t)(end - start) + 1);
    }
}

void safe_strncpy(char *dest, const char *src, size_t max_len) {
    if (dest == NULL || max_len == 0) {
        return;
    }
    if (src == NULL) {
        dest[0] = '\0';
        return;
    }

    size_t length = strlen(src);
    if (length >= max_len) {
        length = max_len - 1;
    }
    memcpy(dest, src, length);
    dest[length] = '\0';
}

int safe_strcasecmp(const char *s1, const char *s2) {
    while (*s1 != '\0' && *s2 != '\0') {
        int diff = tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
        if (diff != 0) {
            return diff;
        }
        s1++;
        s2++;
    }
    return tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
}

int safe_strncasecmp(const char *s1, const char *s2, size_t length) {
    while (length > 0 && *s1 != '\0' && *s2 != '\0') {
        int diff = tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
        if (diff != 0) {
            return diff;
        }
        s1++;
        s2++;
        length--;
    }
    if (length == 0) {
        return 0;
    }
    return tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
}

bool token_equals(const char *start, size_t length, const char *word) {
    return strlen(word) == length && safe_strncasecmp(start, word, length) == 0;
}

bool is_identifier(const char *text) {
    if (text == NULL || (!isalpha((unsigned char)text[0]) && text[0] != '_')) {
        return false;
    }

    for (const char *cursor = text + 1; *cursor != '\0'; cursor++) {
        if (!isalnum((unsigned char)*cursor) && *cursor != '_') {
            return false;
        }
    }
    return strlen(text) < MAX_IDENT_LEN;
}

bool parse_int32(const char *text, size_t length, int32_t *out) {
    if (length == 0 || length >= 32) {
        return false;
    }

    char buffer[32];
    memcpy(buffer, text, length);
    buffer[length] = '\0';

    char *end = NULL;
    errno = 0;
    intmax_t value = strtoimax(buffer, &end, 10);
    if (errno != 0 || end == buffer || *end != '\0' ||
        value < INT32_MIN || value > INT32_MAX) {
        return false;
    }

    *out = (int32_t)value;
    return true;
}

#define malloc(size) od_default_malloc(size)
#define calloc(count, size) od_default_calloc((count), (size))
#define realloc(pointer, size) od_default_realloc((pointer), (size))
#define free(pointer) od_default_free(pointer)




/* ============================================================================
 * Embedded Static Arena Allocator & Monotonic Time Source
 * ============================================================================ */

bool opendata_static_arena_init(OpenDataStaticArena *arena, void *buffer, size_t capacity) {
    if (arena == NULL || buffer == NULL || capacity < 64) {
        return false;
    }
    arena->buffer = (uint8_t *)buffer;
    arena->capacity = capacity;
    arena->offset = 0;
    arena->peak_offset = 0;
    arena->allocation_count = 0;
    return true;
}

static void *arena_allocate(size_t size, void *context) {
    OpenDataStaticArena *arena = (OpenDataStaticArena *)context;
    if (arena == NULL || size == 0) return NULL;
    /* 8-byte alignment */
    size_t aligned_size = (size + 7u) & ~((size_t)7u);
    if (aligned_size > arena->capacity || arena->offset > arena->capacity - aligned_size) {
        return NULL;
    }
    void *ptr = arena->buffer + arena->offset;
    arena->offset += aligned_size;
    if (arena->offset > arena->peak_offset) {
        arena->peak_offset = arena->offset;
    }
    arena->allocation_count++;
    return ptr;
}

static void *arena_resize(void *pointer, size_t size, void *context) {
    OpenDataStaticArena *arena = (OpenDataStaticArena *)context;
    if (arena == NULL) return NULL;
    if (pointer == NULL) {
        return arena_allocate(size, context);
    }
    if (size == 0) {
        return NULL;
    }
    /* Simple linear allocator realloc: allocate new block and copy */
    void *new_ptr = arena_allocate(size, context);
    if (new_ptr != NULL) {
        memcpy(new_ptr, pointer, size);
    }
    return new_ptr;
}

static void arena_release(void *pointer, void *context) {
    (void)pointer;
    (void)context;
    /* Static arena does not free individual blocks; reset occurs on arena wipe */
}

OpenDataAllocator opendata_static_allocator(OpenDataStaticArena *arena) {
    OpenDataAllocator alloc = {0};
    alloc.allocate = arena_allocate;
    alloc.resize = arena_resize;
    alloc.release = arena_release;
    alloc.context = arena;
    return alloc;
}

void opendata_set_time_source(Database *db, OpenDataTimeSource time_source, void *context) {
    if (db == NULL) return;
    db->time_source = time_source;
    db->time_context = context;
}

uint64_t opendata_current_time(const Database *db) {
    if (db != NULL && db->time_source != NULL) {
        return db->time_source(db->time_context);
    }
#if defined(_WIN32) || defined(_WIN64)
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER ul;
    ul.LowPart = ft.dwLowDateTime;
    ul.HighPart = ft.dwHighDateTime;
    return (uint64_t)((ul.QuadPart - 116444736000000000ULL) / 10000000ULL);
#else
    return (uint64_t)time(NULL);
#endif
}
