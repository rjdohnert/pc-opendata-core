#include "shell.h"
/* ----------------------------------------------------------------------------
 */
void print_help(void) {
    printf("\n===============================================================================\n");
    printf("                  PC/OpenData SQL Server Core - User Guide                    \n");
    printf("===============================================================================\n\n");
    printf("DOT COMMANDS:\n");
    printf("  .help                   Display this reference.\n");
    printf("  .open <filename>        Save and switch databases transactionally.\n");
    printf("  .tables                 List active tables.\n");
    printf("  .schema [table]         Display CREATE TABLE definitions.\n");
    printf("  .save                   Atomically save the active database.\n");
    printf("  .load <library>         Load a runtime C extension.\n");
    printf("  .clear                  Clear the terminal display.\n");
    printf("  .exit / .quit           Save and exit.\n\n");
    printf("SQL:\n");
    printf("  BEGIN [TRANSACTION];\n");
    printf("  COMMIT | ROLLBACK;\n");
    printf("  SAVEPOINT <name>;\n");
    printf("  ROLLBACK TO SAVEPOINT <name>;\n");
    printf("  RELEASE SAVEPOINT <name>;\n");
    printf("  Nested BEGIN/COMMIT/ROLLBACK blocks are supported.\n");
    printf("  CREATE TABLE <name> (<column> [INTEGER | REAL | TEXT | BLOB], ...) [STRICT];\n");
    printf("    Generated: <name> [type] AS (<column> [+|-|*|/] <column|integer>) STORED|VIRTUAL\n");
    printf("  INSERT INTO <name> VALUES (<NULL|integer|real|text|BLOB>, ...);\n");
    printf("  SELECT * | <column>, ... FROM <name> [WHERE <column> = <value>];\n");
    printf("  DELETE FROM <name> [WHERE <column> = <value>];\n\n");
    printf("  CREATE VIRTUAL TABLE <name> USING fts5(<text_column>);\n");
    printf("  CREATE VIRTUAL TABLE <name> USING rtree(min_x,min_y,max_x,max_y);\n");
    printf("JSON values use JSON columns and JSONB columns use binary JSONB blobs.\n");
    printf("JSON SQL functions: json(), json_valid(), json_extract(), json_set(),\n");
    printf("                    json_each(), json_tree(), jsonb().\n");
    printf("Technical: %s | version %s | ABI %u | file format %u (reads %u)\n",
           PLATFORM_NAME, CORE_VERSION, OPENDATACORE_ABI_VERSION,
           OPENDATACORE_FILE_FORMAT_VERSION,
           OPENDATACORE_LEGACY_FILE_FORMAT_VERSION);
    printf("Limits: %d tables | %d columns/table | %u-byte scalars | "
           "%u rows/table\n",
           MAX_TABLES, MAX_COLUMNS, MAX_VALUE_LEN, MAX_ROWS);
    printf("===============================================================================\n\n");
}

bool handle_schema_command(Database *db, const char *argument) {
    bool found = false;
    for (uint32_t table_index = 0; table_index < db->table_count; table_index++) {
        Table *table = db->tables[table_index];
        if (argument[0] != '\0' &&
            safe_strcasecmp(table->name, argument) != 0) {
            continue;
        }

        found = true;
        printf("CREATE TABLE %s (\n", table->name);
        for (uint32_t column_index = 0;
             column_index < table->column_count;
             column_index++) {
            ColumnDef *column = &table->columns[column_index];
            const char *type = column->type == COL_TYPE_INT ? "INTEGER" :
                               column->type == COL_TYPE_REAL ? "REAL" :
                               column->type == COL_TYPE_TEXT ? "TEXT" :
                               column->type == COL_TYPE_BLOB ? "BLOB" :
                               column->type == COL_TYPE_JSON ? "JSON" :
                               column->type == COL_TYPE_JSONB ? "JSONB" : "";
            printf("    %s %s", column->name, type);
            if (column->generated != GENERATED_NONE) {
                printf(" AS (%s", column->expression_source);
                if (column->expression_operator != '\0') {
                    printf(" %c ", column->expression_operator);
                    if (column->expression_uses_literal) {
                        printf("%" PRId32, column->expression_literal);
                    } else {
                        printf("%s", column->expression_other);
                    }
                }
                printf(")");
                printf(" %s",
                       column->generated == GENERATED_STORED ?
                       "STORED" : "VIRTUAL");
            }
            printf("%s\n",
                   column_index + 1 < table->column_count ? "," : "");
        }
        printf(")%s;\n\n", table->is_strict ? " STRICT" : "");
    }
    if (!found) {
        printf("No matching table schema located.\n");
    }
    return true;
}

bool command_has_argument(const char *command, const char *keyword) {
    size_t length = strlen(keyword);
    return safe_strncasecmp(command, keyword, length) == 0 &&
           (command[length] == '\0' ||
            isspace((unsigned char)command[length]));
}

bool handle_dot_command(Database *db, char *command) {
    safe_trim(command);
    if (safe_strcasecmp(command, ".help") == 0) {
        print_help();
    } else if (safe_strcasecmp(command, ".tables") == 0) {
        printf("\n--- Database Tables ---\n");
        if (db->table_count == 0) {
            printf("  (No tables defined)\n");
        } else {
            for (uint32_t i = 0; i < db->table_count; i++) {
                printf("  -> %s (%" PRIu32 " rows)\n",
                       db->tables[i]->name, db->tables[i]->row_count);
            }
        }
        printf("\n");
    } else if (safe_strcasecmp(command, ".save") == 0) {
        if (db->transaction != NULL) {
            printf("[Error] Cannot checkpoint during an active transaction.\n");
            return true;
        }
        if (db_save(db)) {
            printf("Database changes committed to disk: %s\n", db->filename);
        }
    } else if (safe_strcasecmp(command, ".clear") == 0) {
        fputs("\033[2J\033[H", stdout);
        fflush(stdout);
    } else if (command_has_argument(command, ".load")) {
        char *library = command + strlen(".load");
        safe_trim(library);
        if (library[0] == '\0') {
            printf("[Error] Usage: .load <library>\n");
        } else if (opendata_load_extension(db, library)) {
            printf("Extension loaded: %s\n", library);
        } else {
            printf("[Error] Unable to load extension: %s\n", library);
        }
    } else if (command_has_argument(command, ".schema")) {
        char *argument = command + strlen(".schema");
        safe_trim(argument);
        handle_schema_command(db, argument);
    } else if (command_has_argument(command, ".open")) {
        char *filename = command + strlen(".open");
        safe_trim(filename);
        if (db->transaction != NULL) {
            printf("[Error] Commit or roll back before switching databases.\n");
        } else if (filename[0] == '\0') {
            printf("[Error] Usage: .open <filename>\n");
        } else if (!db_save(db)) {
            printf("[Error] Current database was not saved; switch cancelled.\n");
        } else if (!db_open(db, filename)) {
            printf("[Error] Database switch failed; previous database remains active.\n");
        }
    } else if (safe_strcasecmp(command, ".exit") == 0 ||
               safe_strcasecmp(command, ".quit") == 0) {
        if (db->transaction != NULL) {
            printf("[Error] Commit or roll back before exiting.\n");
            return true;
        }
        if (!db_save(db)) {
            printf("[Error] Database could not be saved; exit cancelled.\n");
            return true;
        }
        printf("Shutting down PC/OpenData SQL Server Core. Goodbye.\n");
        return false;
    } else {
        printf("[Error] Unrecognized dot directive '%s'. Type .help for syntax.\n",
               command);
    }
    return true;
}

int read_input(char *buffer, size_t max_size) {
    if (fgets(buffer, (int)max_size, stdin) == NULL) {
        return 0;
    }
    size_t length = strlen(buffer);
    bool ended_with_newline =
        length > 0 && (buffer[length - 1] == '\n' || buffer[length - 1] == '\r');
    while (length > 0 &&
           (buffer[length - 1] == '\n' || buffer[length - 1] == '\r')) {
        buffer[--length] = '\0';
    }

    if (!ended_with_newline && length == max_size - 1) {
        int next = fgetc(stdin);
        if (next != EOF) {
            while (next != '\n' && next != EOF) {
                next = fgetc(stdin);
            }
            return -1;
        }
    }
    return 1;
}



