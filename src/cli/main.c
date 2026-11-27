#include "opendatacore_internal.h"
int main(int argc, char *argv[]) {
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("%s\nABI %u\nFile format %u (reads %u)\n",
               CORE_VERSION,
               OPENDATACORE_ABI_VERSION,
               OPENDATACORE_FILE_FORMAT_VERSION,
               OPENDATACORE_LEGACY_FILE_FORMAT_VERSION);
        return EXIT_SUCCESS;
    }
    if (argc == 2 && strcmp(argv[1], "--self-test") == 0) {
        return run_self_tests() ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (argc == 2 && strcmp(argv[1], "--stress-test") == 0) {
        return run_stress_test() ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    Database db = {0};
    const char *db_file = argc > 1 ? argv[1] : "master.pod";

    printf("PC/OpenData SQL Server Core [Version %s]\n", CORE_VERSION);
    printf("Platform: %s | Dependency-Free Embedded Relational Database Engine\n",
           PLATFORM_NAME);
    printf("Enter '.help' for instructions or '.exit' to close.\n\n");

    if (!db_open(&db, db_file)) {
        return EXIT_FAILURE;
    }

    char input_buffer[MAX_BUFFER_SIZE];
    bool running = true;
    while (running) {
        printf("pc-sql> ");
        fflush(stdout);

        int input_status = read_input(input_buffer, sizeof(input_buffer));
        if (input_status == 0) {
            running = false;
            break;
        }
        if (input_status < 0) {
            printf("[Error] Input exceeds the %d-byte line limit.\n",
                   MAX_BUFFER_SIZE - 1);
            continue;
        }
        safe_trim(input_buffer);
        if (input_buffer[0] == '\0') {
            continue;
        }

        if (input_buffer[0] == '.') {
            running = handle_dot_command(&db, input_buffer);
        } else {
            execute_statement(&db, input_buffer);
        }
    }

    if (!db_save(&db)) {
        db_destroy(&db);
        return EXIT_FAILURE;
    }
    db_destroy(&db);
    return EXIT_SUCCESS;
}


