#include "opendatacore_internal.h"
#if !defined(_WIN32) && !defined(_WIN64)
#include <sys/wait.h>
#endif

#if defined(_WIN32) || defined(_WIN64)
typedef struct {
    Database *db;
    unsigned base;
    bool ok;
    OpenDataError error;
} ThreadContext;

static DWORD WINAPI insert_worker(LPVOID context) {
    ThreadContext *worker = context;
    worker->ok = true;
    for (unsigned i = 0; i < 40; i++) {
        char sql[96];
        snprintf(sql, sizeof(sql), "INSERT INTO threads VALUES (%u);",
                 worker->base + i);
        if (!opendata_execute(worker->db, sql)) {
            worker->ok = false;
            worker->error = opendata_last_error(worker->db);
            break;
        }
    }
    return 0;
}
#else
typedef struct {
    Database *db;
    unsigned base;
    bool ok;
    OpenDataError error;
} ThreadContext;

static void *insert_worker(void *context) {
    ThreadContext *worker = context;
    worker->ok = true;
    for (unsigned i = 0; i < 40; i++) {
        char sql[96];
        snprintf(sql, sizeof(sql), "INSERT INTO threads VALUES (%u);",
                 worker->base + i);
        if (!opendata_execute(worker->db, sql)) {
            worker->ok = false;
            worker->error = opendata_last_error(worker->db);
            break;
        }
    }
    return NULL;
}
#endif

static void concurrency_log(void *context, int level,
                            OpenDataError error, const char *message) {
    (void)context;
    (void)level;
    if (error != OPENDATA_OK) {
        fprintf(stderr, "Concurrency error %s: %s\n",
                opendata_error_name(error), message);
    }
}

static bool test_threads(void) {
    const char *path = "concurrency-threads.pod";
    remove(path);
    remove("concurrency-threads.pod.idx");
    remove("concurrency-threads.pod.lock");
    Database *db = opendata_create();
    bool ok = db != NULL && opendata_open(db, path) &&
        opendata_execute(db, "CREATE TABLE threads (id INTEGER);");
    ok = ok && opendata_set_log_callback(db, concurrency_log, NULL);
    ThreadContext contexts[4];
#if defined(_WIN32) || defined(_WIN64)
    HANDLE threads[4];
    unsigned started = 0;
    for (unsigned i = 0; ok && i < 4; i++) {
        contexts[i] = (ThreadContext){db, i * 1000u, false, OPENDATA_OK};
        threads[i] = CreateThread(NULL, 0, insert_worker, &contexts[i],
                                  0, NULL);
        ok = threads[i] != NULL;
        if (ok) started++;
    }
    for (unsigned i = 0; i < started; i++) {
        bool joined =
            WaitForSingleObject(threads[i], INFINITE) == WAIT_OBJECT_0;
        CloseHandle(threads[i]);
        ok = (joined && contexts[i].ok) && ok;
        if (!contexts[i].ok) {
            fprintf(stderr, "Worker %u failed: %s\n", i,
                    opendata_error_name(contexts[i].error));
        }
    }
#else
    pthread_t threads[4];
    unsigned started = 0;
    for (unsigned i = 0; ok && i < 4; i++) {
        contexts[i] = (ThreadContext){db, i * 1000u, false, OPENDATA_OK};
        ok = pthread_create(&threads[i], NULL, insert_worker, &contexts[i]) ==
             0;
        if (ok) started++;
    }
    for (unsigned i = 0; i < started; i++) {
        bool joined = pthread_join(threads[i], NULL) == 0;
        ok = (joined && contexts[i].ok) && ok;
        if (!contexts[i].ok) {
            fprintf(stderr, "Worker %u failed: %s\n", i,
                    opendata_error_name(contexts[i].error));
        }
    }
#endif
    Table *table = db_find_table(db, "threads");
    ok = ok && table != NULL && table->row_count == 160;
    ok = ok && opendata_checkpoint(db);
    opendata_destroy(db);
    remove(path);
    remove("concurrency-threads.pod.idx");
    remove("concurrency-threads.pod.lock");
    return ok;
}

#if !defined(_WIN32) && !defined(_WIN64)
static bool test_process_lock(void) {
    const char *path = "concurrency-process.pod";
    remove(path);
    remove("concurrency-process.pod.idx");
    remove("concurrency-process.pod.lock");
    int ready[2];
    int release[2];
    if (pipe(ready) != 0 || pipe(release) != 0) return false;
    pid_t child = fork();
    if (child == 0) {
        close(ready[0]);
        close(release[1]);
        Database *held = opendata_create();
        bool ok = held != NULL && opendata_open(held, path);
        char marker = ok ? 1 : 0;
        if (write(ready[1], &marker, 1) != 1) ok = false;
        char ignored = 0;
        if (read(release[0], &ignored, 1) < 0) {
            /* ignore read errors during child termination */
        }
        opendata_destroy(held);
        close(ready[1]);
        close(release[0]);
        _exit(ok ? 0 : 1);
    }
    close(ready[1]);
    close(release[0]);
    char marker = 0;
    bool ok = child > 0 && read(ready[0], &marker, 1) == 1 && marker == 1;
    Database *contender = opendata_create();
    ok = ok && contender != NULL && !opendata_open(contender, path) &&
        opendata_last_error(contender) == OPENDATA_ERROR_LOCKED;
    opendata_destroy(contender);
    if (write(release[1], &marker, 1) < 0) {
        /* ignore error when signaling child release */
    }
    close(release[1]);
    close(ready[0]);
    int status = 0;
    ok = ok && waitpid(child, &status, 0) == child &&
        WIFEXITED(status) && WEXITSTATUS(status) == 0;
    remove(path);
    remove("concurrency-process.pod.idx");
    remove("concurrency-process.pod.lock");
    return ok;
}
#endif

int main(void) {
    bool ok = test_threads();
#if !defined(_WIN32) && !defined(_WIN64)
    ok = test_process_lock() && ok;
#endif
    if (!ok) {
        fprintf(stderr, "concurrency test failed\n");
        return EXIT_FAILURE;
    }
    puts("Thread and process-lock checks passed.");
    return EXIT_SUCCESS;
}
