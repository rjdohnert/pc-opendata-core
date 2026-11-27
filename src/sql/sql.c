#include "sql.h"
/* ----------------------------------------------------------------------------
 */
void lexer_next(Lexer *lexer) {
    for (;;) {
        while (isspace((unsigned char)lexer->text[lexer->position])) {
            lexer->position++;
        }
        if (lexer->text[lexer->position] == '-' &&
            lexer->text[lexer->position + 1] == '-') {
            lexer->position += 2;
            while (lexer->text[lexer->position] != '\0' &&
                   lexer->text[lexer->position] != '\n') {
                lexer->position++;
            }
            continue;
        }
        if (lexer->text[lexer->position] == '/' &&
            lexer->text[lexer->position + 1] == '*') {
            lexer->position += 2;
            while (lexer->text[lexer->position] != '\0' &&
                   !(lexer->text[lexer->position] == '*' &&
                     lexer->text[lexer->position + 1] == '/')) {
                lexer->position++;
            }
            if (lexer->text[lexer->position] != '\0') {
                lexer->position += 2;
                continue;
            }
            lexer->current = (Token){TOKEN_INVALID,
                lexer->text + lexer->position, 0};
            return;
        }
        break;
    }

    const char *start = lexer->text + lexer->position;
    char ch = *start;
    if (ch == '\0') {
        lexer->current = (Token){TOKEN_END, start, 0};
        return;
    }

    if ((ch == 'x' || ch == 'X') &&
        lexer->text[lexer->position + 1] == '\'') {
        lexer->position += 2;
        while (isxdigit((unsigned char)lexer->text[lexer->position])) {
            lexer->position++;
        }
        if (lexer->text[lexer->position] != '\'') {
            lexer->current = (Token){TOKEN_INVALID, start, lexer->position -
                                     (size_t)(start - lexer->text)};
            return;
        }
        lexer->position++;
        lexer->current = (Token){
            TOKEN_BLOB, start, (size_t)(lexer->text + lexer->position - start)
        };
        return;
    }

    if (isalpha((unsigned char)ch) || ch == '_') {
        lexer->position++;
        while (isalnum((unsigned char)lexer->text[lexer->position]) ||
               lexer->text[lexer->position] == '_') {
            lexer->position++;
        }
        lexer->current = (Token){
            TOKEN_IDENTIFIER, start, (size_t)(lexer->text + lexer->position - start)
        };
        return;
    }

    if (isdigit((unsigned char)ch) ||
        (ch == '-' && isdigit((unsigned char)lexer->text[lexer->position + 1])) ||
        (ch == '.' && isdigit((unsigned char)lexer->text[lexer->position + 1]))) {
        bool real = ch == '.';
        lexer->position++;
        while (isdigit((unsigned char)lexer->text[lexer->position])) {
            lexer->position++;
        }
        if (lexer->text[lexer->position] == '.') {
            real = true;
            lexer->position++;
            while (isdigit((unsigned char)lexer->text[lexer->position])) {
                lexer->position++;
            }
        }
        if (lexer->text[lexer->position] == 'e' ||
            lexer->text[lexer->position] == 'E') {
            real = true;
            lexer->position++;
            if (lexer->text[lexer->position] == '+' ||
                lexer->text[lexer->position] == '-') {
                lexer->position++;
            }
            size_t exponent_start = lexer->position;
            while (isdigit((unsigned char)lexer->text[lexer->position])) {
                lexer->position++;
            }
            if (lexer->position == exponent_start) {
                lexer->current = (Token){TOKEN_INVALID, start,
                    (size_t)(lexer->text + lexer->position - start)};
                return;
            }
        }
        lexer->current = (Token){
            real ? TOKEN_REAL : TOKEN_NUMBER, start,
            (size_t)(lexer->text + lexer->position - start)
        };
        return;
    }

    if (ch == '\'' || ch == '"') {
        char quote = ch;
        lexer->position++;
        while (lexer->text[lexer->position] != '\0') {
            char current = lexer->text[lexer->position++];
            if (current == quote) {
                if (lexer->text[lexer->position] == quote) {
                    lexer->position++;
                    continue;
                }
                lexer->current = (Token){
                    TOKEN_STRING, start,
                    (size_t)(lexer->text + lexer->position - start)
                };
                return;
            }
        }
        lexer->current = (Token){TOKEN_INVALID, start, strlen(start)};
        return;
    }

    lexer->position++;
    switch (ch) {
        case '.':
            lexer->current = (Token){TOKEN_DOT, start, 1};
            break;
        case '*': lexer->current = (Token){TOKEN_STAR, start, 1}; break;
        case ',': lexer->current = (Token){TOKEN_COMMA, start, 1}; break;
        case '(': lexer->current = (Token){TOKEN_LPAREN, start, 1}; break;
        case ')': lexer->current = (Token){TOKEN_RPAREN, start, 1}; break;
        case '=': lexer->current = (Token){TOKEN_EQUAL, start, 1}; break;
        case '?': lexer->current = (Token){TOKEN_PARAMETER, start, 1}; break;
        case '+': lexer->current = (Token){TOKEN_PLUS, start, 1}; break;
        case '-': lexer->current = (Token){TOKEN_MINUS, start, 1}; break;
        case '/': lexer->current = (Token){TOKEN_SLASH, start, 1}; break;
        case ';': lexer->current = (Token){TOKEN_SEMICOLON, start, 1}; break;
        case '<':
            if (lexer->text[lexer->position] == '=') {
                lexer->position++;
                lexer->current = (Token){TOKEN_LESS_EQUAL, start, 2};
            } else if (lexer->text[lexer->position] == '>') {
                lexer->position++;
                lexer->current = (Token){TOKEN_NOT_EQUAL, start, 2};
            } else {
                lexer->current = (Token){TOKEN_LESS, start, 1};
            }
            break;
        case '>':
            if (lexer->text[lexer->position] == '=') {
                lexer->position++;
                lexer->current = (Token){TOKEN_GREATER_EQUAL, start, 2};
            } else {
                lexer->current = (Token){TOKEN_GREATER, start, 1};
            }
            break;
        case '!':
            if (lexer->text[lexer->position] == '=') {
                lexer->position++;
                lexer->current = (Token){TOKEN_NOT_EQUAL, start, 2};
            } else {
                lexer->current = (Token){TOKEN_INVALID, start, 1};
            }
            break;
        default: lexer->current = (Token){TOKEN_INVALID, start, 1}; break;
    }
}

void lexer_init(Lexer *lexer, const char *text) {
    memset(lexer, 0, sizeof(*lexer));
    lexer->text = text;
    lexer_next(lexer);
}

bool lexer_accept_type(Lexer *lexer, SqlTokenType type) {
    if (lexer->current.type != type) {
        return false;
    }
    lexer_next(lexer);
    return true;
}

bool lexer_accept_keyword(Lexer *lexer, const char *word) {
    if (lexer->current.type != TOKEN_IDENTIFIER ||
        !token_equals(lexer->current.start, lexer->current.length, word)) {
        return false;
    }
    lexer_next(lexer);
    return true;
}

bool lexer_expect_type(Lexer *lexer, SqlTokenType type, char *error, size_t error_size) {
    if (lexer->current.type == type) {
        lexer_next(lexer);
        return true;
    }
    snprintf(error, error_size, "Expected a valid SQL token.");
    return false;
}

bool lexer_expect_keyword(Lexer *lexer,
                                 const char *word,
                                 char *error,
                                 size_t error_size) {
    if (lexer_accept_keyword(lexer, word)) {
        return true;
    }
    snprintf(error, error_size, "Expected keyword %s.", word);
    return false;
}

bool token_to_identifier(const Token *token,
                                char out[MAX_IDENT_LEN],
                                char *error,
                                size_t error_size) {
    if (token->type != TOKEN_IDENTIFIER ||
        token->length == 0 || token->length >= MAX_IDENT_LEN) {
        snprintf(error, error_size, "Invalid or overlong identifier.");
        return false;
    }
    memcpy(out, token->start, token->length);
    out[token->length] = '\0';
    return is_identifier(out);
}

bool token_to_text(const Token *token,
                          char *out,
                          size_t output_capacity,
                          char *error,
                          size_t error_size) {
    if (token->type != TOKEN_STRING || token->length < 2) {
        snprintf(error, error_size, "Expected a quoted text value.");
        return false;
    }

    char quote = token->start[0];
    size_t output_length = 0;
    for (size_t i = 1; i + 1 < token->length; i++) {
        char ch = token->start[i];
        if (ch == quote && i + 2 < token->length &&
            token->start[i + 1] == quote) {
            i++;
        }
        if (output_length + 1 >= output_capacity) {
            snprintf(error, error_size, "Text value exceeds %d characters.",
                     (int)MAX_VALUE_LEN);
            return false;
        }
        out[output_length++] = ch;
    }
    out[output_length] = '\0';
    return true;
}

bool parser_finished(Lexer *lexer, char *error, size_t error_size) {
    lexer_accept_type(lexer, TOKEN_SEMICOLON);
    if (lexer->current.type == TOKEN_END) {
        return true;
    }
    snprintf(error, error_size, "Unexpected token after statement.");
    return false;
}

bool parse_literal(Lexer *lexer,
                          ColumnType type,
                          CellValue *value,
                          char *error,
                          size_t error_size) {
    memset(value, 0, sizeof(*value));
    Token token = lexer->current;
    if (token.type == TOKEN_PARAMETER) {
        uint32_t index = lexer->parameter_position++;
        if (index >= lexer->parameter_count) {
            snprintf(error, error_size, "Statement parameter count mismatch.");
            return false;
        }
        if (lexer->compile_only) {
            lexer->parameter_types[index] = type;
            lexer->parameter_strict[index] =
                lexer->parameter_strict_context;
            lexer_next(lexer);
            return true;
        }
        if (lexer->parameters == NULL || lexer->bound == NULL ||
            !lexer->bound[index]) {
            snprintf(error, error_size, "Statement contains an unbound parameter.");
            return false;
        }
        const OpenDataValue *parameter = &lexer->parameters[index];
        switch (parameter->type) {
            case OPENDATA_VALUE_NULL:
                value->type = VALUE_NULL;
                break;
            case OPENDATA_VALUE_INTEGER:
                value->type = VALUE_INTEGER;
                value->data.int_val = parameter->data.int_val;
                break;
            case OPENDATA_VALUE_REAL:
                value->type = VALUE_REAL;
                value->data.real_val = parameter->data.real_val;
                break;
            case OPENDATA_VALUE_TEXT:
                value->type = type == COL_TYPE_JSON ? VALUE_JSON : VALUE_TEXT;
                if (parameter->length > MAX_VALUE_LEN ||
                    parameter->data.text_val == NULL ||
                    !cell_set_bytes(lexer->db, value, value->type,
                                    parameter->data.text_val,
                                    parameter->length)) {
                    snprintf(error, error_size, "Text parameter is too long.");
                    return false;
                }
                if (value->type == VALUE_JSON &&
                    !opendata_json_valid(value->data.text_val)) {
                    snprintf(error, error_size, "Invalid JSON parameter.");
                    return false;
                }
                break;
            case OPENDATA_VALUE_BLOB:
            case OPENDATA_VALUE_JSONB:
                value->type = type == COL_TYPE_JSONB ?
                    VALUE_JSONB : VALUE_BLOB;
                if (parameter->length > MAX_VALUE_LEN ||
                    parameter->data.blob_val == NULL ||
                    !cell_set_bytes(lexer->db, value, value->type,
                                    parameter->data.blob_val,
                                    parameter->length)) {
                    return false;
                }
                if (value->type == VALUE_JSONB) {
                    char *decoded = od_calloc(lexer->db,
                                              MAX_VALUE_LEN + 1, 1);
                    bool valid = decoded != NULL &&
                        opendata_jsonb_decode(value->data.blob_val,
                                              value->length, decoded,
                                              MAX_VALUE_LEN + 1);
                    od_free(lexer->db, decoded, MAX_VALUE_LEN + 1);
                    if (!valid) {
                        snprintf(error, error_size,
                                 "Invalid JSONB parameter.");
                        return false;
                    }
                }
                break;
            case OPENDATA_VALUE_JSON:
                value->type = VALUE_JSON;
                if (!cell_set_bytes(lexer->db, value, VALUE_JSON,
                                    parameter->data.text_val,
                                    parameter->length)) {
                    return false;
                }
                break;
        }
        lexer_next(lexer);
        return true;
    } else if (token.type == TOKEN_IDENTIFIER &&
        token_equals(token.start, token.length, "NULL")) {
        value->type = VALUE_NULL;
    } else if (token.type == TOKEN_NUMBER) {
        value->type = VALUE_INTEGER;
        if (!parse_int32(token.start, token.length, &value->data.int_val)) {
            snprintf(error, error_size, "Expected a 32-bit integer value.");
            return false;
        }
    } else if (token.type == TOKEN_REAL) {
        char buffer[64];
        if (token.length >= sizeof(buffer)) {
            snprintf(error, error_size, "REAL literal is too long.");
            return false;
        }
        memcpy(buffer, token.start, token.length);
        buffer[token.length] = '\0';
        char *end = NULL;
        errno = 0;
        double parsed = strtod(buffer, &end);
        if (errno != 0 || end == buffer || *end != '\0') {
            snprintf(error, error_size, "Invalid REAL literal.");
            return false;
        }
        value->type = VALUE_REAL;
        value->data.real_val = parsed;
    } else if (token.type == TOKEN_STRING) {
        value->type = type == COL_TYPE_JSON ? VALUE_JSON : VALUE_TEXT;
        char *decoded = od_malloc(lexer->db, token.length + 1);
        bool decoded_ok = decoded != NULL &&
            token_to_text(&token, decoded, token.length + 1,
                          error, error_size);
        if (!decoded_ok ||
            !cell_set_bytes(lexer->db, value, value->type, decoded,
                            strlen(decoded))) {
            od_free(lexer->db, decoded, token.length + 1);
            return false;
        }
        od_free(lexer->db, decoded, token.length + 1);
        if (value->type == VALUE_JSON &&
            !opendata_json_valid(value->data.text_val)) {
            snprintf(error, error_size, "Invalid JSON value.");
            return false;
        }
    } else if (token.type == TOKEN_BLOB) {
        size_t hex_length = token.length - 3;
        if ((hex_length & 1u) != 0 || hex_length / 2 > MAX_VALUE_LEN) {
            snprintf(error, error_size,
                     "BLOB literal must contain an even number of at most %d hex bytes.",
                     MAX_VALUE_LEN);
            return false;
        }
        value->type = type == COL_TYPE_JSONB ? VALUE_JSONB : VALUE_BLOB;
        size_t blob_length = hex_length / 2;
        unsigned char *decoded = od_malloc(lexer->db, blob_length + 1);
        if (decoded == NULL) return false;
        for (size_t i = 0; i < blob_length; i++) {
            const char pair[3] = {token.start[2 + i * 2],
                                  token.start[3 + i * 2], '\0'};
            decoded[i] =
                (unsigned char)strtoul(pair, NULL, 16);
        }
        if (!cell_set_bytes(lexer->db, value, value->type,
                            decoded, blob_length)) {
            od_free(lexer->db, decoded, blob_length + 1);
            return false;
        }
        od_free(lexer->db, decoded, blob_length + 1);
        if (value->type == VALUE_JSONB) {
            char *json = od_calloc(lexer->db, MAX_VALUE_LEN + 1, 1);
            bool valid = json != NULL &&
                opendata_jsonb_decode(value->data.blob_val,
                                      value->length, json,
                                      MAX_VALUE_LEN + 1);
            od_free(lexer->db, json, MAX_VALUE_LEN + 1);
            if (!valid) {
                snprintf(error, error_size, "Invalid JSONB value.");
                return false;
            }
        }
    } else {
        snprintf(error, error_size,
                 "Expected NULL, INTEGER, REAL, TEXT, or BLOB literal.");
        return false;
    }
    lexer_next(lexer);
    return true;
}

bool cell_matches_affinity(ColumnType affinity, ValueType value_type) {
    if (value_type == VALUE_NULL || affinity == COL_TYPE_ANY) {
        return true;
    }
    return (affinity == COL_TYPE_INT && value_type == VALUE_INTEGER) ||
           (affinity == COL_TYPE_REAL && value_type == VALUE_REAL) ||
           (affinity == COL_TYPE_TEXT && value_type == VALUE_TEXT) ||
           (affinity == COL_TYPE_BLOB && value_type == VALUE_BLOB) ||
           (affinity == COL_TYPE_JSON && value_type == VALUE_JSON) ||
           (affinity == COL_TYPE_JSONB && value_type == VALUE_JSONB);
}

bool execute_create_virtual_table(Database *db,
                                         Lexer *lexer,
                                         char *error,
                                         size_t error_size) {
    if (!lexer_expect_keyword(lexer, "CREATE", error, error_size) ||
        !lexer_expect_keyword(lexer, "VIRTUAL", error, error_size) ||
        !lexer_expect_keyword(lexer, "TABLE", error, error_size)) {
        return false;
    }
    if (db->table_count >= MAX_TABLES) {
        snprintf(error, error_size, "Database catalog capacity exhausted.");
        return false;
    }
    char table_name[MAX_IDENT_LEN];
    char module_name[MAX_IDENT_LEN];
    if (!token_to_identifier(&lexer->current, table_name, error, error_size)) {
        return false;
    }
    lexer_next(lexer);
    if (!lexer_expect_keyword(lexer, "USING", error, error_size) ||
        !token_to_identifier(&lexer->current, module_name, error, error_size)) {
        return false;
    }
    lexer_next(lexer);
    if (db_find_table(db, table_name) != NULL) {
        snprintf(error, error_size, "Table '%s' already exists.", table_name);
        return false;
    }

    if (!lexer_expect_type(lexer, TOKEN_LPAREN, error, error_size)) {
        return false;
    }
    Table *table = od_calloc(db, 1, sizeof(*table));
    if (table == NULL) {
        snprintf(error, error_size, "Out of memory for virtual table.");
        return false;
    }
    table->owner = db;
    safe_strncpy(table->name, table_name, sizeof(table->name));
    if (safe_strcasecmp(module_name, "fts5") == 0) {
        if ((db->features & OPENDATA_FEATURE_FTS) == 0) {
            table_destroy(table);
            snprintf(error, error_size, "FTS5 is disabled by configuration.");
            return false;
        }
        table->virtual_type = VIRTUAL_TABLE_FTS5;
    } else if (safe_strcasecmp(module_name, "rtree") == 0) {
        if ((db->features & OPENDATA_FEATURE_RTREE) == 0) {
            table_destroy(table);
            snprintf(error, error_size, "R-tree is disabled by configuration.");
            return false;
        }
        table->virtual_type = VIRTUAL_TABLE_RTREE;
    } else {
        const char *raw_start = lexer->text + lexer->position;
        for (uint32_t i = 0; i < db->extension_virtual_table_count; i++) {
            ExtensionVirtualTable *module =
                &db->extension_virtual_tables[i];
            if (safe_strcasecmp(module->name, module_name) == 0) {
                table_destroy(table);
                return module->create(db, raw_start, module->context);
            }
        }
        table_destroy(table);
        snprintf(error, error_size, "Virtual table module '%s' is unavailable.",
                 module_name);
        return false;
    }

    do {
        if (table->column_count >= MAX_COLUMNS ||
            !token_to_identifier(&lexer->current,
                                 table->columns[table->column_count].name,
                                 error, error_size)) {
            table_destroy(table);
            return false;
        }
        table->columns[table->column_count].type =
            table->virtual_type == VIRTUAL_TABLE_FTS5 ?
            COL_TYPE_TEXT : COL_TYPE_REAL;
        table->column_count++;
        lexer_next(lexer);
    } while (lexer_accept_type(lexer, TOKEN_COMMA));
    if (!lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size) ||
        (table->virtual_type == VIRTUAL_TABLE_RTREE &&
         table->column_count != 4) ||
        !parser_finished(lexer, error, error_size) ||
        !table_configure_layout(table)) {
        snprintf(error, error_size,
                 "FTS5 requires columns; RTree requires minX,minY,maxX,maxY.");
        table_destroy(table);
        return false;
    }
    db->tables[db->table_count++] = table;
    if (!db_persist_mutation(db)) {
        db->table_count--;
        db->tables[db->table_count] = NULL;
        table_destroy(table);
        return false;
    }
    printf("Virtual table '%s' created using %s.\n",
           table->name, module_name);
    return true;
}

/* ----------------------------------------------------------------------------
 */
bool execute_create_table(Database *db, Lexer *lexer, char *error, size_t error_size) {
    Lexer probe = *lexer;
    lexer_next(&probe);
    if (probe.current.type == TOKEN_IDENTIFIER &&
        token_equals(probe.current.start, probe.current.length, "VIRTUAL")) {
        return execute_create_virtual_table(db, lexer, error, error_size);
    }
    if (db->table_count >= MAX_TABLES) {
        snprintf(error, error_size, "Database catalog capacity exhausted.");
        return false;
    }
    if (!lexer_expect_keyword(lexer, "CREATE", error, error_size) ||
        !lexer_expect_keyword(lexer, "TABLE", error, error_size)) {
        return false;
    }

    Table *table = od_calloc(db, 1, sizeof(*table));
    if (table == NULL) {
        snprintf(error, error_size, "Out of memory while creating table.");
        return false;
    }
    table->owner = db;
    if (!token_to_identifier(&lexer->current, table->name, error, error_size)) {
        table_destroy(table);
        return false;
    }
    lexer_next(lexer);

    if (db_find_table(db, table->name) != NULL) {
        snprintf(error, error_size, "Table '%s' already exists.", table->name);
        table_destroy(table);
        return false;
    }
    if (!lexer_expect_type(lexer, TOKEN_LPAREN, error, error_size)) {
        table_destroy(table);
        return false;
    }

    do {
        if (table->column_count >= MAX_COLUMNS) {
            snprintf(error, error_size, "Maximum column limit (%d) reached.",
                     MAX_COLUMNS);
            table_destroy(table);
            return false;
        }

        ColumnDef *column = &table->columns[table->column_count];
        if (!token_to_identifier(&lexer->current, column->name, error, error_size)) {
            table_destroy(table);
            return false;
        }
        lexer_next(lexer);
        if (table_find_column(table, column->name) >= 0) {
            snprintf(error, error_size, "Duplicate column '%s'.", column->name);
            table_destroy(table);
            return false;
        }

        column->type = COL_TYPE_ANY;
        if (lexer_accept_keyword(lexer, "INT") ||
            lexer_accept_keyword(lexer, "INTEGER")) {
            column->type = COL_TYPE_INT;
        } else if (lexer_accept_keyword(lexer, "REAL") ||
                   lexer_accept_keyword(lexer, "DOUBLE")) {
            column->type = COL_TYPE_REAL;
        } else if (lexer_accept_keyword(lexer, "TEXT") ||
                   lexer_accept_keyword(lexer, "VARCHAR")) {
            column->type = COL_TYPE_TEXT;
        } else if (lexer_accept_keyword(lexer, "BLOB")) {
            column->type = COL_TYPE_BLOB;
        } else if (lexer_accept_keyword(lexer, "JSON")) {
            column->type = COL_TYPE_JSON;
        } else if (lexer_accept_keyword(lexer, "JSONB")) {
            column->type = COL_TYPE_JSONB;
        } else if (lexer->current.type == TOKEN_IDENTIFIER &&
                   !token_equals(lexer->current.start,
                                 lexer->current.length,
                                 "GENERATED") &&
                   !token_equals(lexer->current.start,
                                 lexer->current.length,
                                 "AS") &&
                   !token_equals(lexer->current.start,
                                 lexer->current.length,
                                 "STRICT")) {
            snprintf(error, error_size, "Unsupported datatype for column '%s'.",
                     column->name);
            table_destroy(table);
            return false;
        }

        if (lexer_accept_keyword(lexer, "GENERATED")) {
            if (!lexer_expect_keyword(lexer, "ALWAYS", error, error_size)) {
                table_destroy(table);
                return false;
            }
        }
        if (lexer_accept_keyword(lexer, "AS")) {
            if (!lexer_expect_type(lexer, TOKEN_LPAREN, error, error_size) ||
                lexer->current.type != TOKEN_IDENTIFIER ||
                lexer->current.length >= MAX_IDENT_LEN) {
                snprintf(error, error_size,
                         "Generated column requires an identifier expression.");
                table_destroy(table);
                return false;
            }
            memcpy(column->expression_source,
                   lexer->current.start,
                   lexer->current.length);
            column->expression_source[lexer->current.length] = '\0';
            lexer_next(lexer);
            char expression_operator = '\0';
            if (lexer_accept_type(lexer, TOKEN_PLUS)) {
                expression_operator = '+';
            } else if (lexer_accept_type(lexer, TOKEN_MINUS)) {
                expression_operator = '-';
            } else if (lexer_accept_type(lexer, TOKEN_STAR)) {
                expression_operator = '*';
            } else if (lexer_accept_type(lexer, TOKEN_SLASH)) {
                expression_operator = '/';
            }
            column->expression_operator = expression_operator;
            if (expression_operator != '\0') {
                if (lexer->current.type == TOKEN_IDENTIFIER &&
                    lexer->current.length < MAX_IDENT_LEN) {
                    memcpy(column->expression_other,
                           lexer->current.start,
                           lexer->current.length);
                    column->expression_other[lexer->current.length] = '\0';
                } else if (lexer->current.type == TOKEN_NUMBER &&
                           parse_int32(lexer->current.start,
                                       lexer->current.length,
                                       &column->expression_literal)) {
                    column->expression_uses_literal = true;
                } else {
                    snprintf(error, error_size,
                             "Generated expression expects a column or integer.");
                    table_destroy(table);
                    return false;
                }
                lexer_next(lexer);
            }
            if (!lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size)) {
                table_destroy(table);
                return false;
            }
            if (lexer_accept_keyword(lexer, "STORED")) {
                column->generated = GENERATED_STORED;
            } else if (lexer_accept_keyword(lexer, "VIRTUAL")) {
                column->generated = GENERATED_VIRTUAL;
            } else {
                column->generated = GENERATED_VIRTUAL;
            }
        }
        table->column_count++;
    } while (lexer_accept_type(lexer, TOKEN_COMMA));

    if (!lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size)) {
        table_destroy(table);
        return false;
    }
    table->is_strict = lexer_accept_keyword(lexer, "STRICT");
    if (lexer_accept_keyword(lexer, "IMMUTABLE")) {
        table->is_immutable = true;
    }
    if (lexer_accept_keyword(lexer, "MAX_ROWS")) {
        (void)lexer_accept_type(lexer, TOKEN_EQUAL);
        if (lexer->current.type == TOKEN_NUMBER) {
            table->max_rows = (uint32_t)strtoul(lexer->current.start, NULL, 10);
            lexer_next(lexer);
        }
    }
    if (table->is_strict) {
        for (uint32_t i = 0; i < table->column_count; i++) {
            if (table->columns[i].type == COL_TYPE_ANY) {
                snprintf(error, error_size,
                         "STRICT table column '%s' requires a declared type.",
                         table->columns[i].name);
                table_destroy(table);
                return false;
            }
        }
        for (uint32_t i = 0; i < table->column_count; i++) {
            ColumnDef *column = &table->columns[i];
            if (column->generated == GENERATED_NONE) {
                continue;
            }
            int source = table_find_column(table, column->expression_source);
            int other = column->expression_uses_literal || column->expression_other[0] == '\0'
                        ? -1 : table_find_column(table, column->expression_other);
            if (source < 0 || source >= (int)i ||
                (!column->expression_uses_literal &&
                 column->expression_other[0] != '\0' &&
                 (other < 0 || other >= (int)i))) {
                snprintf(error, error_size,
                         "Generated column '%s' must reference prior columns.",
                         column->name);
                table_destroy(table);
                return false;
            }
        }
    }

    if (!table_validate_schema(table) ||
        !parser_finished(lexer, error, error_size) ||
        !table_configure_layout(table)) {
        table_destroy(table);
        return false;
    }

    db->tables[db->table_count] = table;
    db->table_count++;
    if (!db_persist_mutation(db)) {
        db->table_count--;
        db->tables[db->table_count] = NULL;
        table_destroy(table);
        snprintf(error, error_size, "Table creation could not be persisted.");
        return false;
    }

    printf("Table '%s' created successfully with %" PRIu32 " columns.\n",
           table->name, table->column_count);
    return true;
}

bool execute_insert(Database *db, Lexer *lexer, char *error, size_t error_size) {
    if (!lexer_expect_keyword(lexer, "INSERT", error, error_size) ||
        !lexer_expect_keyword(lexer, "INTO", error, error_size)) {
        return false;
    }

    char table_name[MAX_IDENT_LEN];
    if (!token_to_identifier(&lexer->current, table_name, error, error_size)) {
        return false;
    }
    lexer_next(lexer);
    Table *table = db_find_table(db, table_name);
    if (table == NULL) {
        snprintf(error, error_size, "Table '%s' does not exist.", table_name);
        return false;
    }
    if (table->is_immutable) {
        snprintf(error, error_size, "Table '%s' is IMMUTABLE and cannot be modified.", table_name);
        return false;
    }
    if (!lexer->compile_only && table->row_count >= MAX_ROWS) {
        snprintf(error, error_size, "Table capacity overflow (maximum %d rows).",
                 MAX_ROWS);
        return false;
    }
    if (!lexer_expect_keyword(lexer, "VALUES", error, error_size) ||
        !lexer_expect_type(lexer, TOKEN_LPAREN, error, error_size)) {
        return false;
    }
    if (!lexer->compile_only &&
        !table_reserve_rows(table, table->row_count + 1)) {
        snprintf(error, error_size, "Out of memory while adding row.");
        return false;
    }

    Row row = {0};
    uint32_t supplied_count = 0;
    uint32_t physical_columns = 0;
    for (uint32_t i = 0; i < table->column_count; i++) {
        if (table->columns[i].generated != GENERATED_STORED &&
            table->columns[i].generated != GENERATED_VIRTUAL) {
            physical_columns++;
        }
    }
    do {
        while (supplied_count < table->column_count &&
               table->columns[supplied_count].generated != GENERATED_NONE) {
            supplied_count++;
        }
        if (supplied_count >= table->column_count) {
            snprintf(error, error_size, "Too many supplied values.");
            row_release(db, &row);
            return false;
        }
        lexer->parameter_strict_context = table->is_strict;
        if (!parse_literal(lexer,
                           table->columns[supplied_count].type,
                           &row.cells[supplied_count],
                           error,
                           error_size)) {
            row_release(db, &row);
            return false;
        }
        if (table->is_strict &&
            !cell_matches_affinity(table->columns[supplied_count].type,
                                   row.cells[supplied_count].type)) {
            snprintf(error, error_size,
                     "STRICT table rejected value for column '%s'.",
                     table->columns[supplied_count].name);
            row_release(db, &row);
            return false;
        }
        supplied_count++;
    } while (lexer_accept_type(lexer, TOKEN_COMMA));

    while (supplied_count < table->column_count &&
           table->columns[supplied_count].generated != GENERATED_NONE) {
        supplied_count++;
    }
    if (supplied_count != table->column_count) {
        snprintf(error, error_size,
                 "Column count mismatch: expected %" PRIu32
                 " non-generated values.",
                 physical_columns);
        row_release(db, &row);
        return false;
    }
    if (!lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size) ||
        !parser_finished(lexer, error, error_size)) {
        row_release(db, &row);
        return false;
    }
    if (lexer->compile_only) {
        row_release(db, &row);
        return true;
    }

    uint32_t target_row = table->row_count;
    bool is_circular_overwrite = false;
    if (table->max_rows > 0 && table->row_count >= table->max_rows) {
        target_row = table->ring_head;
        is_circular_overwrite = true;
        table_clear_row(table, target_row);
    }

    if (!table_store_row(table, target_row, &row)) {
        row_release(db, &row);
        snprintf(error, error_size, "Out of memory while copy-on-write inserting row.");
        return false;
    }
    for (uint32_t i = 0; i < table->column_count; i++) {
        if (table->columns[i].generated != GENERATED_NONE &&
            (!evaluate_generated(table,
                                 target_row,
                                 &table->columns[i],
                                 &row.cells[i]) ||
             (table->is_strict &&
              !cell_matches_affinity(table->columns[i].type,
                                     row.cells[i].type)))) {
            table_clear_row(table, target_row);
            row_release(db, &row);
            snprintf(error, error_size,
                     "Unable to calculate generated column '%s'.",
                     table->columns[i].name);
            return false;
        }
        if (table->columns[i].generated != GENERATED_NONE) {
            cell_retain(&row.cells[i]);
        }
        if (table->columns[i].generated == GENERATED_STORED &&
            !table_store_row(table, target_row, &row)) {
            row_release(db, &row);
            table_clear_row(table, target_row);
            snprintf(error, error_size,
                     "Out of memory while persisting generated values.");
            return false;
        }
    }
    if (!table_store_row(table, target_row, &row)) {
        row_release(db, &row);
        table_clear_row(table, target_row);
        snprintf(error, error_size, "Out of memory while persisting generated values.");
        return false;
    }
    row_release(db, &row);
    if (!is_circular_overwrite) {
        table->row_count++;
    } else {
        table->ring_head = (table->ring_head + 1) % table->max_rows;
    }
    if ((table->virtual_type == VIRTUAL_TABLE_FTS5 &&
         !fts_index_append(table, table->row_count - 1)) ||
        (table->virtual_type == VIRTUAL_TABLE_RTREE &&
         !rtree_index_append(table, table->row_count - 1))) {
        snprintf(error, error_size, "Virtual table index rebuild failed.");
        table->row_count--;
        table_clear_row(table, table->row_count);
        if (table->virtual_type == VIRTUAL_TABLE_FTS5) {
            (void)opendata_fts_rebuild(table, 0);
        } else if (table->virtual_type == VIRTUAL_TABLE_RTREE) {
            (void)opendata_rtree_rebuild(table, 0, 1, 2, 3);
        }
        return false;
    }
    if (!db_persist_mutation(db)) {
        table->row_count--;
        table_clear_row(table, table->row_count);
        if (table->virtual_type == VIRTUAL_TABLE_FTS5) {
            (void)opendata_fts_rebuild(table, 0);
        } else if (table->virtual_type == VIRTUAL_TABLE_RTREE) {
            (void)opendata_rtree_rebuild(table, 0, 1, 2, 3);
        }
        snprintf(error, error_size, "Inserted row could not be persisted.");
        return false;
    }
    printf("1 record inserted successfully.\n");
    return true;
}

void where_clause_release(Database *db, WhereClause *clause) {
    if (clause == NULL) return;
    for (uint32_t i = 0; i < clause->count; i++) {
        if (clause->nodes[i].type == WHERE_NODE_PREDICATE) {
            cell_release(db, &clause->nodes[i].value);
        }
    }
    clause->count = 0;
    clause->root = -1;
}

static int where_allocate_node(WhereClause *clause, WhereNodeType type) {
    if (clause->count >= MAX_WHERE_NODES) {
        return -1;
    }
    int idx = (int)clause->count++;
    memset(&clause->nodes[idx], 0, sizeof(WhereNode));
    clause->nodes[idx].type = type;
    clause->nodes[idx].left = -1;
    clause->nodes[idx].right = -1;
    clause->nodes[idx].table_index = 0;
    clause->nodes[idx].column_index = -1;
    return idx;
}

static bool resolve_column_spec(Lexer *lexer,
                                const Table *table1,
                                const Table *table2,
                                int *out_table_index,
                                int *out_col_index,
                                char *error,
                                size_t error_size) {
    char first_ident[MAX_IDENT_LEN];
    if (!token_to_identifier(&lexer->current, first_ident, error, error_size)) {
        return false;
    }
    lexer_next(lexer);

    if (lexer_accept_type(lexer, TOKEN_DOT)) {
        char col_ident[MAX_IDENT_LEN];
        if (!token_to_identifier(&lexer->current, col_ident, error, error_size)) {
            return false;
        }
        lexer_next(lexer);

        if (table1 != NULL && safe_strcasecmp(first_ident, table1->name) == 0) {
            int c = table_find_column(table1, col_ident);
            if (c < 0) {
                snprintf(error, error_size, "Column '%s' not found in table '%s'.", col_ident, table1->name);
                return false;
            }
            *out_table_index = 0;
            *out_col_index = c;
            return true;
        } else if (table2 != NULL && safe_strcasecmp(first_ident, table2->name) == 0) {
            int c = table_find_column(table2, col_ident);
            if (c < 0) {
                snprintf(error, error_size, "Column '%s' not found in table '%s'.", col_ident, table2->name);
                return false;
            }
            *out_table_index = 1;
            *out_col_index = c;
            return true;
        } else {
            snprintf(error, error_size, "Table qualifier '%s' does not match any table in query.", first_ident);
            return false;
        }
    } else {
        int c1 = (table1 != NULL) ? table_find_column(table1, first_ident) : -1;
        int c2 = (table2 != NULL) ? table_find_column(table2, first_ident) : -1;

        if (c1 >= 0 && c2 >= 0) {
            snprintf(error, error_size, "Column '%s' is ambiguous (exists in both tables).", first_ident);
            return false;
        }
        if (c1 >= 0) {
            *out_table_index = 0;
            *out_col_index = c1;
            return true;
        }
        if (c2 >= 0) {
            *out_table_index = 1;
            *out_col_index = c2;
            return true;
        }
        snprintf(error, error_size, "Column '%s' not found.", first_ident);
        return false;
    }
}

static int parse_where_expr(Lexer *lexer, const Table *table1, const Table *table2, WhereClause *clause, char *error, size_t error_size);

static int parse_where_primary(Lexer *lexer, const Table *table1, const Table *table2, WhereClause *clause, char *error, size_t error_size) {
    if (lexer_accept_type(lexer, TOKEN_LPAREN)) {
        int node = parse_where_expr(lexer, table1, table2, clause, error, error_size);
        if (node < 0) return -1;
        if (!lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size)) {
            return -1;
        }
        return node;
    }

    if (lexer_accept_keyword(lexer, "NOT")) {
        int child = parse_where_primary(lexer, table1, table2, clause, error, error_size);
        if (child < 0) return -1;
        int node = where_allocate_node(clause, WHERE_NODE_NOT);
        if (node < 0) {
            snprintf(error, error_size, "WHERE clause capacity exceeded.");
            return -1;
        }
        clause->nodes[node].left = child;
        return node;
    }

    int t_idx = 0;
    int col_idx = -1;
    if (!resolve_column_spec(lexer, table1, table2, &t_idx, &col_idx, error, error_size)) {
        return -1;
    }

    WhereOperator op = WHERE_OP_EQ;
    if (lexer_accept_type(lexer, TOKEN_EQUAL)) {
        op = WHERE_OP_EQ;
    } else if (lexer_accept_type(lexer, TOKEN_NOT_EQUAL)) {
        op = WHERE_OP_NEQ;
    } else if (lexer_accept_type(lexer, TOKEN_LESS_EQUAL)) {
        op = WHERE_OP_LTE;
    } else if (lexer_accept_type(lexer, TOKEN_GREATER_EQUAL)) {
        op = WHERE_OP_GTE;
    } else if (lexer_accept_type(lexer, TOKEN_LESS)) {
        op = WHERE_OP_LT;
    } else if (lexer_accept_type(lexer, TOKEN_GREATER)) {
        op = WHERE_OP_GT;
    } else {
        snprintf(error, error_size, "Expected comparison operator (=, !=, <, <=, >, >=).");
        return -1;
    }

    const Table *target_table = (t_idx == 0) ? table1 : table2;
    ColumnType col_type = target_table->columns[col_idx].type;

    lexer->parameter_strict_context = false;
    CellValue val = {0};
    if (!parse_literal(lexer, col_type, &val, error, error_size)) {
        return -1;
    }

    int node = where_allocate_node(clause, WHERE_NODE_PREDICATE);
    if (node < 0) {
        cell_release(lexer->db, &val);
        snprintf(error, error_size, "WHERE clause capacity exceeded.");
        return -1;
    }
    clause->nodes[node].table_index = t_idx;
    clause->nodes[node].column_index = col_idx;
    clause->nodes[node].op = op;
    clause->nodes[node].value = val;
    return node;
}

static int parse_where_and(Lexer *lexer, const Table *table1, const Table *table2, WhereClause *clause, char *error, size_t error_size) {
    int left = parse_where_primary(lexer, table1, table2, clause, error, error_size);
    if (left < 0) return -1;

    while (lexer_accept_keyword(lexer, "AND")) {
        int right = parse_where_primary(lexer, table1, table2, clause, error, error_size);
        if (right < 0) return -1;
        int parent = where_allocate_node(clause, WHERE_NODE_AND);
        if (parent < 0) {
            snprintf(error, error_size, "WHERE clause capacity exceeded.");
            return -1;
        }
        clause->nodes[parent].left = left;
        clause->nodes[parent].right = right;
        left = parent;
    }
    return left;
}

static int parse_where_expr(Lexer *lexer, const Table *table1, const Table *table2, WhereClause *clause, char *error, size_t error_size) {
    int left = parse_where_and(lexer, table1, table2, clause, error, error_size);
    if (left < 0) return -1;

    while (lexer_accept_keyword(lexer, "OR")) {
        int right = parse_where_and(lexer, table1, table2, clause, error, error_size);
        if (right < 0) return -1;
        int parent = where_allocate_node(clause, WHERE_NODE_OR);
        if (parent < 0) {
            snprintf(error, error_size, "WHERE clause capacity exceeded.");
            return -1;
        }
        clause->nodes[parent].left = left;
        clause->nodes[parent].right = right;
        left = parent;
    }
    return left;
}

bool parse_where_clause(Lexer *lexer,
                        const Table *table1,
                        const Table *table2,
                        WhereClause *clause,
                        char *error,
                        size_t error_size) {
    clause->count = 0;
    clause->root = -1;
    if (!lexer_accept_keyword(lexer, "WHERE")) {
        return true;
    }
    int root = parse_where_expr(lexer, table1, table2, clause, error, error_size);
    if (root < 0) {
        return false;
    }
    clause->root = root;
    return true;
}

static bool eval_where_node(const Table *table1, uint32_t row1_index,
                            const Table *table2, uint32_t row2_index,
                            const WhereClause *clause, int node_index) {
    if (node_index < 0 || (uint32_t)node_index >= clause->count) return true;
    const WhereNode *node = &clause->nodes[node_index];

    if (node->type == WHERE_NODE_AND) {
        if (!eval_where_node(table1, row1_index, table2, row2_index, clause, node->left)) {
            return false;
        }
        return eval_where_node(table1, row1_index, table2, row2_index, clause, node->right);
    }
    if (node->type == WHERE_NODE_OR) {
        if (eval_where_node(table1, row1_index, table2, row2_index, clause, node->left)) {
            return true;
        }
        return eval_where_node(table1, row1_index, table2, row2_index, clause, node->right);
    }
    if (node->type == WHERE_NODE_NOT) {
        return !eval_where_node(table1, row1_index, table2, row2_index, clause, node->left);
    }

    /* Predicate */
    const Table *tbl = (node->table_index == 0) ? table1 : table2;
    uint32_t row = (node->table_index == 0) ? row1_index : row2_index;
    if (tbl == NULL || row == UINT32_MAX) {
        /* NULL row from unmatched LEFT JOIN */
        return (node->op == WHERE_OP_NEQ);
    }

    CellValue actual = {0};
    if (!table_get_value(tbl, row, (uint32_t)node->column_index, &actual)) {
        return false;
    }
    const CellValue *expected = &node->value;
    bool match = false;
    if (actual.type == VALUE_NULL && expected->type == VALUE_NULL) {
        match = (node->op == WHERE_OP_EQ || node->op == WHERE_OP_LTE || node->op == WHERE_OP_GTE);
    } else if (actual.type == VALUE_NULL || expected->type == VALUE_NULL) {
        match = (node->op == WHERE_OP_NEQ);
    } else if ((actual.type == VALUE_INTEGER || actual.type == VALUE_REAL) &&
               (expected->type == VALUE_INTEGER || expected->type == VALUE_REAL)) {
        double a = (actual.type == VALUE_INTEGER) ? (double)actual.data.int_val : actual.data.real_val;
        double e = (expected->type == VALUE_INTEGER) ? (double)expected->data.int_val : expected->data.real_val;
        switch (node->op) {
            case WHERE_OP_EQ: match = (a == e); break;
            case WHERE_OP_NEQ: match = (a != e); break;
            case WHERE_OP_LT: match = (a < e); break;
            case WHERE_OP_LTE: match = (a <= e); break;
            case WHERE_OP_GT: match = (a > e); break;
            case WHERE_OP_GTE: match = (a >= e); break;
        }
    } else if (actual.type == VALUE_TEXT && expected->type == VALUE_TEXT) {
        int cmp = strcmp(actual.data.text_val, expected->data.text_val);
        switch (node->op) {
            case WHERE_OP_EQ: match = (cmp == 0); break;
            case WHERE_OP_NEQ: match = (cmp != 0); break;
            case WHERE_OP_LT: match = (cmp < 0); break;
            case WHERE_OP_LTE: match = (cmp <= 0); break;
            case WHERE_OP_GT: match = (cmp > 0); break;
            case WHERE_OP_GTE: match = (cmp >= 0); break;
        }
    } else {
        if (actual.type != expected->type) {
            match = (node->op == WHERE_OP_NEQ);
        } else {
            size_t min_len = actual.length < expected->length ? actual.length : expected->length;
            int cmp = memcmp(actual.data.blob_val, expected->data.blob_val, min_len);
            if (cmp == 0 && actual.length != expected->length) {
                cmp = (actual.length < expected->length) ? -1 : 1;
            }
            switch (node->op) {
                case WHERE_OP_EQ: match = (cmp == 0); break;
                case WHERE_OP_NEQ: match = (cmp != 0); break;
                case WHERE_OP_LT: match = (cmp < 0); break;
                case WHERE_OP_LTE: match = (cmp <= 0); break;
                case WHERE_OP_GT: match = (cmp > 0); break;
                case WHERE_OP_GTE: match = (cmp >= 0); break;
            }
        }
    }
    return match;
}

bool joined_row_matches(const Table *table1, uint32_t row1_index,
                        const Table *table2, uint32_t row2_index,
                        const WhereClause *clause) {
    if (clause == NULL || clause->count == 0 || clause->root < 0) {
        return true;
    }
    return eval_where_node(table1, row1_index, table2, row2_index, clause, clause->root);
}

bool row_matches(const Table *table,
                 uint32_t row_index,
                 const WhereClause *clause) {
    return joined_row_matches(table, row_index, NULL, UINT32_MAX, clause);
}

void print_cell(const CellValue *value) {
    switch (value->type) {
        case VALUE_NULL:
            printf("%-18s", "NULL");
            break;
        case VALUE_INTEGER:
            printf("%-18" PRId32, value->data.int_val);
            break;
        case VALUE_REAL:
            printf("%-18g", value->data.real_val);
            break;
        case VALUE_TEXT:
            printf("%-18s", value->data.text_val);
            break;
        case VALUE_BLOB:
        case VALUE_JSONB:
            printf("X'");
            for (uint32_t i = 0; i < value->length; i++) {
                printf("%02X", value->data.blob_val[i]);
            }
            printf("'");
            if (value->length * 2 + 3 < 18) {
                printf("%*s", (int)(18 - value->length * 2 - 3), "");
            }
            break;
        case VALUE_JSON:
            printf("%-*.*s", 18, (int)value->length, value->data.text_val);
            break;
    }
}

typedef struct {
    uint32_t row1;
    uint32_t row2;
} QueryCandidate;

typedef enum {
    PROJ_BARE_COLUMN,
    PROJ_AGG_COUNT_STAR,
    PROJ_AGG_COUNT_COL,
    PROJ_AGG_SUM,
    PROJ_AGG_AVG,
    PROJ_AGG_MIN,
    PROJ_AGG_MAX
} ProjectionKind;

typedef struct {
    ProjectionKind kind;
    int table_index;
    int column_index;
    char output_name[MAX_IDENT_LEN];
} ProjectionItem;

static bool get_candidate_cell(const Table *table1, const Table *table2,
                               const QueryCandidate *cand,
                               int table_index, int column_index,
                               CellValue *out_cell) {
    const Table *tbl = (table_index == 0) ? table1 : table2;
    uint32_t row = (table_index == 0) ? cand->row1 : cand->row2;
    if (tbl == NULL || row == UINT32_MAX) {
        memset(out_cell, 0, sizeof(*out_cell));
        out_cell->type = VALUE_NULL;
        return true;
    }
    return table_get_value(tbl, row, (uint32_t)column_index, out_cell);
}

static int compare_candidates_by_column(const Table *table1, const Table *table2,
                                        const QueryCandidate *ca, const QueryCandidate *cb,
                                        int t_idx, int col_idx) {
    CellValue va = {0}, vb = {0};
    get_candidate_cell(table1, table2, ca, t_idx, col_idx, &va);
    get_candidate_cell(table1, table2, cb, t_idx, col_idx, &vb);

    if (va.type == VALUE_NULL && vb.type == VALUE_NULL) return 0;
    if (va.type == VALUE_NULL) return -1;
    if (vb.type == VALUE_NULL) return 1;
    if ((va.type == VALUE_INTEGER || va.type == VALUE_REAL) &&
        (vb.type == VALUE_INTEGER || vb.type == VALUE_REAL)) {
        double da = (va.type == VALUE_INTEGER) ? (double)va.data.int_val : va.data.real_val;
        double db_val = (vb.type == VALUE_INTEGER) ? (double)vb.data.int_val : vb.data.real_val;
        if (da < db_val) return -1;
        if (da > db_val) return 1;
        return 0;
    }
    if (va.type == VALUE_TEXT && vb.type == VALUE_TEXT) {
        return strcmp(va.data.text_val, vb.data.text_val);
    }
    if (va.type != vb.type) {
        return (va.type < vb.type) ? -1 : 1;
    }
    size_t min_len = va.length < vb.length ? va.length : vb.length;
    int cmp = memcmp(va.data.blob_val, vb.data.blob_val, min_len);
    if (cmp != 0) return cmp;
    if (va.length < vb.length) return -1;
    if (va.length > vb.length) return 1;
    return 0;
}

static void sort_candidates(const Table *table1, const Table *table2,
                            QueryCandidate *candidates, uint32_t count,
                            int t_idx, int col_idx, bool desc) {
    if (count <= 1 || col_idx < 0) return;
    for (int64_t i = (int64_t)count / 2 - 1; i >= 0; i--) {
        int64_t root = i;
        while (2 * root + 1 < (int64_t)count) {
            int64_t child = 2 * root + 1;
            if (child + 1 < (int64_t)count) {
                int cmp = compare_candidates_by_column(table1, table2, &candidates[child], &candidates[child + 1], t_idx, col_idx);
                if (desc ? (cmp > 0) : (cmp < 0)) child++;
            }
            int cmp = compare_candidates_by_column(table1, table2, &candidates[root], &candidates[child], t_idx, col_idx);
            if (desc ? (cmp > 0) : (cmp < 0)) {
                QueryCandidate tmp = candidates[root];
                candidates[root] = candidates[child];
                candidates[child] = tmp;
                root = child;
            } else {
                break;
            }
        }
    }
    for (int64_t i = (int64_t)count - 1; i > 0; i--) {
        QueryCandidate tmp = candidates[0];
        candidates[0] = candidates[i];
        candidates[i] = tmp;
        int64_t root = 0;
        while (2 * root + 1 < i) {
            int64_t child = 2 * root + 1;
            if (child + 1 < i) {
                int cmp = compare_candidates_by_column(table1, table2, &candidates[child], &candidates[child + 1], t_idx, col_idx);
                if (desc ? (cmp > 0) : (cmp < 0)) child++;
            }
            int cmp = compare_candidates_by_column(table1, table2, &candidates[root], &candidates[child], t_idx, col_idx);
            if (desc ? (cmp > 0) : (cmp < 0)) {
                QueryCandidate swap_tmp = candidates[root];
                candidates[root] = candidates[child];
                candidates[child] = swap_tmp;
                root = child;
            } else {
                break;
            }
        }
    }
}

static int compare_rows_by_cell(const CellValue *cells_a, const CellValue *cells_b, int col) {
    const CellValue *va = &cells_a[col];
    const CellValue *vb = &cells_b[col];
    if (va->type == VALUE_NULL && vb->type == VALUE_NULL) return 0;
    if (va->type == VALUE_NULL) return -1;
    if (vb->type == VALUE_NULL) return 1;
    if ((va->type == VALUE_INTEGER || va->type == VALUE_REAL) &&
        (vb->type == VALUE_INTEGER || vb->type == VALUE_REAL)) {
        double da = (va->type == VALUE_INTEGER) ? (double)va->data.int_val : va->data.real_val;
        double db_val = (vb->type == VALUE_INTEGER) ? (double)vb->data.int_val : vb->data.real_val;
        if (da < db_val) return -1;
        if (da > db_val) return 1;
        return 0;
    }
    if (va->type == VALUE_TEXT && vb->type == VALUE_TEXT) {
        return strcmp(va->data.text_val, vb->data.text_val);
    }
    if (va->type != vb->type) {
        return (va->type < vb->type) ? -1 : 1;
    }
    size_t min_len = va->length < vb->length ? va->length : vb->length;
    int cmp = memcmp(va->data.blob_val, vb->data.blob_val, min_len);
    if (cmp != 0) return cmp;
    if (va->length < vb->length) return -1;
    if (va->length > vb->length) return 1;
    return 0;
}

static void sort_result_cells(CellValue *cells, uint32_t row_count, uint32_t col_count, int sort_col, bool desc) {
    if (row_count <= 1 || sort_col < 0) return;
    CellValue *tmp_row = malloc(col_count * sizeof(CellValue));
    if (tmp_row == NULL) return;

    for (int64_t i = (int64_t)row_count / 2 - 1; i >= 0; i--) {
        int64_t root = i;
        while (2 * root + 1 < (int64_t)row_count) {
            int64_t child = 2 * root + 1;
            if (child + 1 < (int64_t)row_count) {
                int cmp = compare_rows_by_cell(&cells[child * col_count], &cells[(child + 1) * col_count], sort_col);
                if (desc ? (cmp > 0) : (cmp < 0)) child++;
            }
            int cmp = compare_rows_by_cell(&cells[root * col_count], &cells[child * col_count], sort_col);
            if (desc ? (cmp > 0) : (cmp < 0)) {
                memcpy(tmp_row, &cells[root * col_count], col_count * sizeof(CellValue));
                memcpy(&cells[root * col_count], &cells[child * col_count], col_count * sizeof(CellValue));
                memcpy(&cells[child * col_count], tmp_row, col_count * sizeof(CellValue));
                root = child;
            } else {
                break;
            }
        }
    }
    for (int64_t i = (int64_t)row_count - 1; i > 0; i--) {
        memcpy(tmp_row, &cells[0], col_count * sizeof(CellValue));
        memcpy(&cells[0], &cells[i * col_count], col_count * sizeof(CellValue));
        memcpy(&cells[i * col_count], tmp_row, col_count * sizeof(CellValue));
        int64_t root = 0;
        while (2 * root + 1 < i) {
            int64_t child = 2 * root + 1;
            if (child + 1 < i) {
                int cmp = compare_rows_by_cell(&cells[child * col_count], &cells[(child + 1) * col_count], sort_col);
                if (desc ? (cmp > 0) : (cmp < 0)) child++;
            }
            int cmp = compare_rows_by_cell(&cells[root * col_count], &cells[child * col_count], sort_col);
            if (desc ? (cmp > 0) : (cmp < 0)) {
                memcpy(tmp_row, &cells[root * col_count], col_count * sizeof(CellValue));
                memcpy(&cells[root * col_count], &cells[child * col_count], col_count * sizeof(CellValue));
                memcpy(&cells[child * col_count], tmp_row, col_count * sizeof(CellValue));
                root = child;
            } else {
                break;
            }
        }
    }
    free(tmp_row);
}

bool json_sql_visitor(const char *key,
                      size_t key_length,
                      uint32_t array_index,
                      const char *value,
                      size_t value_length,
                      uint32_t depth,
                      void *context) {
    (void)context;
    if (key != NULL) {
        printf("%-18.*s", (int)key_length, key);
    } else {
        printf("%-18" PRIu32, array_index);
    }
    printf("%-46.*s", (int)value_length, value);
    printf("%-18" PRIu32 "\n", depth);
    return true;
}

static void format_qualified_name(char *out, size_t out_size, const char *prefix, const char *suffix) {
    if (out_size == 0) return;
    size_t plen = strlen(prefix);
    if (plen >= out_size) plen = out_size - 1;
    memcpy(out, prefix, plen);
    out[plen] = '\0';
    if (plen + 1 < out_size) {
        out[plen] = '.';
        out[plen + 1] = '\0';
        size_t slen = strlen(suffix);
        size_t rem = out_size - plen - 2;
        if (slen > rem) slen = rem;
        memcpy(out + plen + 1, suffix, slen);
        out[plen + 1 + slen] = '\0';
    }
}

bool execute_select(Database *db, Lexer *lexer, char *error, size_t error_size) {
    if (!lexer_expect_keyword(lexer, "SELECT", error, error_size)) {
        return false;
    }

    if (lexer->current.type == TOKEN_IDENTIFIER) {
        char fn_name[MAX_IDENT_LEN];
        token_to_identifier(&lexer->current, fn_name, error, error_size);
        if (strcmp(fn_name, "json_each") == 0 || strcmp(fn_name, "json_tree") == 0) {
            lexer_next(lexer);
            if (!lexer_expect_type(lexer, TOKEN_LPAREN, error, error_size)) return false;
            CellValue json_arg = {0}, path_arg = {0};
            if (!parse_literal(lexer, COL_TYPE_TEXT, &json_arg, error, error_size) ||
                !lexer_expect_type(lexer, TOKEN_COMMA, error, error_size) ||
                !parse_literal(lexer, COL_TYPE_TEXT, &path_arg, error, error_size) ||
                !lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size) ||
                !parser_finished(lexer, error, error_size)) {
                cell_release(db, &json_arg);
                cell_release(db, &path_arg);
                return false;
            }
            if (lexer->compile_only) {
                cell_release(db, &json_arg);
                cell_release(db, &path_arg);
                return true;
            }
            printf("\n%-18s%-46s%-18s\n", "key", "value", "depth");
            uint32_t visit_count = 0;
            bool ok = false;
            if (strcmp(fn_name, "json_each") == 0) {
                ok = opendata_json_each(json_arg.data.text_val, path_arg.data.text_val, json_sql_visitor, &visit_count);
            } else {
                ok = opendata_json_tree(json_arg.data.text_val, path_arg.data.text_val, json_sql_visitor, &visit_count);
            }
            printf("\n");
            cell_release(db, &json_arg);
            cell_release(db, &path_arg);
            return ok;
        }
        if (token_equals(fn_name, strlen(fn_name), "json_valid") ||
            token_equals(fn_name, strlen(fn_name), "json_extract") ||
            token_equals(fn_name, strlen(fn_name), "json") ||
            token_equals(fn_name, strlen(fn_name), "jsonb") ||
            token_equals(fn_name, strlen(fn_name), "json_set") ||
            opendata_find_function(db, fn_name) != NULL) {
            lexer_next(lexer);
            if (lexer_accept_type(lexer, TOKEN_LPAREN)) {
                CellValue args[MAX_COLUMNS] = {0};
                uint32_t arg_count = 0;
                if (!lexer_accept_type(lexer, TOKEN_RPAREN)) {
                    do {
                        if (arg_count >= MAX_COLUMNS) {
                            snprintf(error, error_size, "Too many function arguments.");
                            return false;
                        }
                        if (!parse_literal(lexer, COL_TYPE_ANY, &args[arg_count], error, error_size)) {
                            for (uint32_t a = 0; a < arg_count; a++) cell_release(db, &args[a]);
                            return false;
                        }
                        arg_count++;
                    } while (lexer_accept_type(lexer, TOKEN_COMMA));
                    if (!lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size)) {
                        for (uint32_t a = 0; a < arg_count; a++) cell_release(db, &args[a]);
                        return false;
                    }
                }
                if (!parser_finished(lexer, error, error_size)) {
                    for (uint32_t a = 0; a < arg_count; a++) cell_release(db, &args[a]);
                    return false;
                }
                if (lexer->compile_only) {
                    for (uint32_t a = 0; a < arg_count; a++) cell_release(db, &args[a]);
                    return true;
                }
                CellValue result = {0};
                bool call_ok = opendata_call_function(db, fn_name, args, arg_count, &result);
                for (uint32_t a = 0; a < arg_count; a++) cell_release(db, &args[a]);
                if (!call_ok) {
                    snprintf(error, error_size, "Function '%s' call failed.", fn_name);
                    return false;
                }
                printf("\n%-18s\n", fn_name);
                printf("------------------\n");
                print_cell(&result);
                printf("\n(1 row(s) returned)\n\n");
                cell_release(db, &result);
                return true;
            }
        }
    }

    /* Parse Select Projection items */
    typedef struct {
        bool is_star;
        bool is_agg;
        char agg_fn[32];
        bool agg_star;
        char table_qualifier[MAX_IDENT_LEN];
        char col_name[MAX_IDENT_LEN];
    } RawProjection;

    RawProjection raw_proj[MAX_COLUMNS];
    uint32_t raw_proj_count = 0;
    bool has_any_agg = false;
    bool has_any_bare = false;

    if (lexer_accept_type(lexer, TOKEN_STAR)) {
        raw_proj[raw_proj_count].is_star = true;
        raw_proj[raw_proj_count].is_agg = false;
        raw_proj_count++;
        has_any_bare = true;
    } else {
        do {
            if (raw_proj_count >= MAX_COLUMNS) {
                snprintf(error, error_size, "Too many projected columns.");
                return false;
            }
            memset(&raw_proj[raw_proj_count], 0, sizeof(RawProjection));
            if (lexer->current.type != TOKEN_IDENTIFIER) {
                snprintf(error, error_size, "Expected column or aggregate function in projection.");
                return false;
            }
            char ident[MAX_IDENT_LEN];
            token_to_identifier(&lexer->current, ident, error, error_size);
            lexer_next(lexer);

            if (lexer_accept_type(lexer, TOKEN_LPAREN)) {
                /* Aggregate function: COUNT, SUM, AVG, MIN, MAX */
                raw_proj[raw_proj_count].is_agg = true;
                safe_strncpy(raw_proj[raw_proj_count].agg_fn, ident, sizeof(raw_proj[raw_proj_count].agg_fn));
                has_any_agg = true;
                if (lexer_accept_type(lexer, TOKEN_STAR)) {
                    raw_proj[raw_proj_count].agg_star = true;
                } else {
                    char arg_first[MAX_IDENT_LEN];
                    if (!token_to_identifier(&lexer->current, arg_first, error, error_size)) {
                        return false;
                    }
                    lexer_next(lexer);
                    if (lexer_accept_type(lexer, TOKEN_DOT)) {
                        safe_strncpy(raw_proj[raw_proj_count].table_qualifier, arg_first, MAX_IDENT_LEN);
                        if (!token_to_identifier(&lexer->current, raw_proj[raw_proj_count].col_name, error, error_size)) {
                            return false;
                        }
                        lexer_next(lexer);
                    } else {
                        safe_strncpy(raw_proj[raw_proj_count].col_name, arg_first, MAX_IDENT_LEN);
                    }
                }
                if (!lexer_expect_type(lexer, TOKEN_RPAREN, error, error_size)) {
                    return false;
                }
            } else if (lexer_accept_type(lexer, TOKEN_DOT)) {
                /* table.col */
                safe_strncpy(raw_proj[raw_proj_count].table_qualifier, ident, MAX_IDENT_LEN);
                if (!token_to_identifier(&lexer->current, raw_proj[raw_proj_count].col_name, error, error_size)) {
                    return false;
                }
                lexer_next(lexer);
                has_any_bare = true;
            } else {
                /* bare col */
                safe_strncpy(raw_proj[raw_proj_count].col_name, ident, MAX_IDENT_LEN);
                has_any_bare = true;
            }
            raw_proj_count++;
        } while (lexer_accept_type(lexer, TOKEN_COMMA));
    }

    if (!lexer_expect_keyword(lexer, "FROM", error, error_size)) {
        return false;
    }

    /* Table 1 */
    char table1_name[MAX_IDENT_LEN];
    if (!token_to_identifier(&lexer->current, table1_name, error, error_size)) {
        return false;
    }
    lexer_next(lexer);
    Table *table1 = db_find_table(db, table1_name);
    if (table1 == NULL) {
        snprintf(error, error_size, "Table '%s' does not exist.", table1_name);
        return false;
    }

    /* Optional JOIN Table 2 */
    bool is_join = false;
    bool is_left_join = false;
    Table *table2 = NULL;
    int join_on_t1_col = -1;
    int join_on_t2_col = -1;

    if (lexer_accept_keyword(lexer, "LEFT")) {
        if (!lexer_expect_keyword(lexer, "JOIN", error, error_size)) {
            return false;
        }
        is_join = true;
        is_left_join = true;
    } else if (lexer_accept_keyword(lexer, "INNER")) {
        if (!lexer_expect_keyword(lexer, "JOIN", error, error_size)) {
            return false;
        }
        is_join = true;
        is_left_join = false;
    } else if (lexer_accept_keyword(lexer, "JOIN")) {
        is_join = true;
        is_left_join = false;
    }

    if (is_join) {
        char table2_name[MAX_IDENT_LEN];
        if (!token_to_identifier(&lexer->current, table2_name, error, error_size)) {
            return false;
        }
        lexer_next(lexer);
        table2 = db_find_table(db, table2_name);
        if (table2 == NULL) {
            snprintf(error, error_size, "Join table '%s' does not exist.", table2_name);
            return false;
        }
        if (!lexer_expect_keyword(lexer, "ON", error, error_size)) {
            return false;
        }
        int on_t1 = 0, on_c1 = -1;
        if (!resolve_column_spec(lexer, table1, table2, &on_t1, &on_c1, error, error_size)) {
            return false;
        }
        if (!lexer_expect_type(lexer, TOKEN_EQUAL, error, error_size)) {
            return false;
        }
        int on_t2 = 0, on_c2 = -1;
        if (!resolve_column_spec(lexer, table1, table2, &on_t2, &on_c2, error, error_size)) {
            return false;
        }
        if (on_t1 == on_t2) {
            snprintf(error, error_size, "JOIN ON predicate must compare columns from different tables.");
            return false;
        }
        if (on_t1 == 0) {
            join_on_t1_col = on_c1;
            join_on_t2_col = on_c2;
        } else {
            join_on_t1_col = on_c2;
            join_on_t2_col = on_c1;
        }
    }

    /* Resolve Projection Items */
    ProjectionItem projections[MAX_COLUMNS];
    uint32_t projection_count = 0;

    for (uint32_t i = 0; i < raw_proj_count; i++) {
        if (raw_proj[i].is_star) {
            for (uint32_t c = 0; c < table1->column_count; c++) {
                if (projection_count >= MAX_COLUMNS) break;
                projections[projection_count].kind = PROJ_BARE_COLUMN;
                projections[projection_count].table_index = 0;
                projections[projection_count].column_index = (int)c;
                if (is_join) {
                    format_qualified_name(projections[projection_count].output_name, MAX_IDENT_LEN, table1->name, table1->columns[c].name);
                } else {
                    safe_strncpy(projections[projection_count].output_name, table1->columns[c].name, MAX_IDENT_LEN);
                }
                projection_count++;
            }
            if (is_join && table2 != NULL) {
                for (uint32_t c = 0; c < table2->column_count; c++) {
                    if (projection_count >= MAX_COLUMNS) break;
                    projections[projection_count].kind = PROJ_BARE_COLUMN;
                    projections[projection_count].table_index = 1;
                    projections[projection_count].column_index = (int)c;
                    format_qualified_name(projections[projection_count].output_name, MAX_IDENT_LEN, table2->name, table2->columns[c].name);
                    projection_count++;
                }
            }
        } else if (raw_proj[i].is_agg) {
            if (projection_count >= MAX_COLUMNS) {
                snprintf(error, error_size, "Too many projected columns.");
                return false;
            }
            ProjectionItem *p = &projections[projection_count++];
            if (safe_strcasecmp(raw_proj[i].agg_fn, "COUNT") == 0) {
                if (raw_proj[i].agg_star) {
                    p->kind = PROJ_AGG_COUNT_STAR;
                    p->table_index = 0;
                    p->column_index = -1;
                    safe_strncpy(p->output_name, "COUNT(*)", MAX_IDENT_LEN);
                } else {
                    p->kind = PROJ_AGG_COUNT_COL;
                    /* resolve column */
                    if (raw_proj[i].table_qualifier[0] != '\0') {
                        if (safe_strcasecmp(raw_proj[i].table_qualifier, table1->name) == 0) {
                            p->table_index = 0;
                            p->column_index = table_find_column(table1, raw_proj[i].col_name);
                        } else if (table2 != NULL && safe_strcasecmp(raw_proj[i].table_qualifier, table2->name) == 0) {
                            p->table_index = 1;
                            p->column_index = table_find_column(table2, raw_proj[i].col_name);
                        }
                    } else {
                        int c1 = table_find_column(table1, raw_proj[i].col_name);
                        int c2 = (table2 != NULL) ? table_find_column(table2, raw_proj[i].col_name) : -1;
                        if (c1 >= 0) { p->table_index = 0; p->column_index = c1; }
                        else if (c2 >= 0) { p->table_index = 1; p->column_index = c2; }
                    }
                    if (p->column_index < 0) {
                        snprintf(error, error_size, "Column '%s' in COUNT() not found.", raw_proj[i].col_name);
                        return false;
                    }
                    snprintf(p->output_name, MAX_IDENT_LEN, "COUNT(%.50s)", raw_proj[i].col_name);
                }
            } else {
                if (safe_strcasecmp(raw_proj[i].agg_fn, "SUM") == 0) p->kind = PROJ_AGG_SUM;
                else if (safe_strcasecmp(raw_proj[i].agg_fn, "AVG") == 0) p->kind = PROJ_AGG_AVG;
                else if (safe_strcasecmp(raw_proj[i].agg_fn, "MIN") == 0) p->kind = PROJ_AGG_MIN;
                else if (safe_strcasecmp(raw_proj[i].agg_fn, "MAX") == 0) p->kind = PROJ_AGG_MAX;
                else {
                    snprintf(error, error_size, "Unknown aggregate function '%s'.", raw_proj[i].agg_fn);
                    return false;
                }

                if (raw_proj[i].table_qualifier[0] != '\0') {
                    if (safe_strcasecmp(raw_proj[i].table_qualifier, table1->name) == 0) {
                        p->table_index = 0;
                        p->column_index = table_find_column(table1, raw_proj[i].col_name);
                    } else if (table2 != NULL && safe_strcasecmp(raw_proj[i].table_qualifier, table2->name) == 0) {
                        p->table_index = 1;
                        p->column_index = table_find_column(table2, raw_proj[i].col_name);
                    }
                } else {
                    int c1 = table_find_column(table1, raw_proj[i].col_name);
                    int c2 = (table2 != NULL) ? table_find_column(table2, raw_proj[i].col_name) : -1;
                    if (c1 >= 0) { p->table_index = 0; p->column_index = c1; }
                    else if (c2 >= 0) { p->table_index = 1; p->column_index = c2; }
                }
                if (p->column_index < 0) {
                    snprintf(error, error_size, "Column '%s' in %s() not found.", raw_proj[i].col_name, raw_proj[i].agg_fn);
                    return false;
                }
                snprintf(p->output_name, MAX_IDENT_LEN, "%.10s(%.50s)", raw_proj[i].agg_fn, raw_proj[i].col_name);
            }
        } else {
            /* Bare column */
            if (projection_count >= MAX_COLUMNS) {
                snprintf(error, error_size, "Too many projected columns.");
                return false;
            }
            ProjectionItem *p = &projections[projection_count++];
            p->kind = PROJ_BARE_COLUMN;
            if (raw_proj[i].table_qualifier[0] != '\0') {
                if (safe_strcasecmp(raw_proj[i].table_qualifier, table1->name) == 0) {
                    p->table_index = 0;
                    p->column_index = table_find_column(table1, raw_proj[i].col_name);
                } else if (table2 != NULL && safe_strcasecmp(raw_proj[i].table_qualifier, table2->name) == 0) {
                    p->table_index = 1;
                    p->column_index = table_find_column(table2, raw_proj[i].col_name);
                }
                format_qualified_name(p->output_name, MAX_IDENT_LEN, raw_proj[i].table_qualifier, raw_proj[i].col_name);
            } else {
                int c1 = table_find_column(table1, raw_proj[i].col_name);
                int c2 = (table2 != NULL) ? table_find_column(table2, raw_proj[i].col_name) : -1;
                if (c1 >= 0 && c2 >= 0) {
                    snprintf(error, error_size, "Column '%s' is ambiguous.", raw_proj[i].col_name);
                    return false;
                }
                if (c1 >= 0) { p->table_index = 0; p->column_index = c1; }
                else if (c2 >= 0) { p->table_index = 1; p->column_index = c2; }
                safe_strncpy(p->output_name, raw_proj[i].col_name, MAX_IDENT_LEN);
            }
            if (p->column_index < 0) {
                snprintf(error, error_size, "Projected column '%s' does not exist.", raw_proj[i].col_name);
                return false;
            }
        }
    }

    /* WHERE clause */
    WhereClause where = {0};
    if (!parse_where_clause(lexer, table1, table2, &where, error, error_size)) {
        where_clause_release(lexer->db, &where);
        return false;
    }

    /* Optional GROUP BY */
    bool has_group_by = false;
    int group_by_table = 0;
    int group_by_col = -1;
    if (lexer_accept_keyword(lexer, "GROUP")) {
        if (!lexer_expect_keyword(lexer, "BY", error, error_size)) {
            where_clause_release(lexer->db, &where);
            return false;
        }
        if (!resolve_column_spec(lexer, table1, table2, &group_by_table, &group_by_col, error, error_size)) {
            where_clause_release(lexer->db, &where);
            return false;
        }
        has_group_by = true;
    }

    if (has_any_agg && has_any_bare && !has_group_by) {
        /* If query mixes aggregate functions and bare columns without GROUP BY,
           embedded SQL standard requires GROUP BY, but if it has no bare columns it's a global aggregate */
        snprintf(error, error_size, "Mixing aggregate functions and bare columns requires GROUP BY.");
        where_clause_release(lexer->db, &where);
        return false;
    }

    /* Optional ORDER BY */
    int order_by_proj_idx = -1;
    int order_by_t_idx = 0;
    int order_by_col = -1;
    bool order_desc = false;
    if (lexer_accept_keyword(lexer, "ORDER")) {
        if (!lexer_expect_keyword(lexer, "BY", error, error_size)) {
            where_clause_release(lexer->db, &where);
            return false;
        }
        /* Check if it matches an output column name or a table column */
        char order_ident[MAX_IDENT_LEN];
        if (!token_to_identifier(&lexer->current, order_ident, error, error_size)) {
            where_clause_release(lexer->db, &where);
            return false;
        }
        lexer_next(lexer);
        if (lexer_accept_type(lexer, TOKEN_DOT)) {
            char order_col_name[MAX_IDENT_LEN];
            if (!token_to_identifier(&lexer->current, order_col_name, error, error_size)) {
                where_clause_release(lexer->db, &where);
                return false;
            }
            lexer_next(lexer);
            if (safe_strcasecmp(order_ident, table1->name) == 0) {
                order_by_t_idx = 0;
                order_by_col = table_find_column(table1, order_col_name);
            } else if (table2 != NULL && safe_strcasecmp(order_ident, table2->name) == 0) {
                order_by_t_idx = 1;
                order_by_col = table_find_column(table2, order_col_name);
            }
        } else {
            /* Check projections first */
            for (uint32_t p = 0; p < projection_count; p++) {
                if (safe_strcasecmp(projections[p].output_name, order_ident) == 0) {
                    order_by_proj_idx = (int)p;
                    break;
                }
            }
            if (order_by_proj_idx < 0) {
                int c1 = table_find_column(table1, order_ident);
                int c2 = (table2 != NULL) ? table_find_column(table2, order_ident) : -1;
                if (c1 >= 0) { order_by_t_idx = 0; order_by_col = c1; }
                else if (c2 >= 0) { order_by_t_idx = 1; order_by_col = c2; }
            }
        }
        if (order_by_proj_idx < 0 && order_by_col < 0) {
            snprintf(error, error_size, "ORDER BY column '%s' not found.", order_ident);
            where_clause_release(lexer->db, &where);
            return false;
        }
        if (lexer_accept_keyword(lexer, "DESC")) {
            order_desc = true;
        } else {
            (void)lexer_accept_keyword(lexer, "ASC");
        }
    }

    /* LIMIT and OFFSET */
    int64_t limit_val = -1;
    int64_t offset_val = 0;
    if (lexer_accept_keyword(lexer, "LIMIT")) {
        if (lexer->current.type != TOKEN_NUMBER) {
            snprintf(error, error_size, "Expected integer for LIMIT.");
            where_clause_release(lexer->db, &where);
            return false;
        }
        limit_val = (int64_t)strtoll(lexer->current.start, NULL, 10);
        lexer_next(lexer);
        if (lexer_accept_keyword(lexer, "OFFSET")) {
            if (lexer->current.type != TOKEN_NUMBER) {
                snprintf(error, error_size, "Expected integer for OFFSET.");
                where_clause_release(lexer->db, &where);
                return false;
            }
            offset_val = (int64_t)strtoll(lexer->current.start, NULL, 10);
            lexer_next(lexer);
        }
    }

    if (!parser_finished(lexer, error, error_size)) {
        where_clause_release(lexer->db, &where);
        return false;
    }

    if (lexer->compile_only) {
        where_clause_release(lexer->db, &where);
        if (lexer->statement != NULL) {
            lexer->statement->result_column_count = projection_count;
            for (uint32_t i = 0; i < projection_count; i++) {
                safe_strncpy(lexer->statement->result_names[i], projections[i].output_name, MAX_IDENT_LEN);
            }
        }
        return true;
    }

    /* Generate Candidates from FROM and JOIN */
    uint32_t cand_count = 0;
    uint32_t cand_cap = 64;
    QueryCandidate *candidates = od_malloc(db, cand_cap * sizeof(QueryCandidate));
    if (candidates == NULL) {
        where_clause_release(db, &where);
        snprintf(error, error_size, "Out of memory allocating query candidates.");
        return false;
    }

    for (uint32_t r1 = 0; r1 < table1->row_count; r1++) {
        if (!is_join) {
            if (joined_row_matches(table1, r1, NULL, UINT32_MAX, &where)) {
                if (cand_count >= cand_cap) {
                    uint32_t new_cap = cand_cap * 2;
                    QueryCandidate *next_cands = od_malloc(db, new_cap * sizeof(QueryCandidate));
                    if (next_cands == NULL) {
                        od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                        where_clause_release(db, &where);
                        snprintf(error, error_size, "Out of memory expanding query candidates.");
                        return false;
                    }
                    memcpy(next_cands, candidates, cand_count * sizeof(QueryCandidate));
                    od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                    candidates = next_cands;
                    cand_cap = new_cap;
                }
                candidates[cand_count].row1 = r1;
                candidates[cand_count].row2 = UINT32_MAX;
                cand_count++;
            }
        } else {
            /* Join table1 and table2 */
            CellValue val1 = {0};
            table_get_value(table1, r1, (uint32_t)join_on_t1_col, &val1);
            bool matched_any_t2 = false;

            for (uint32_t r2 = 0; r2 < table2->row_count; r2++) {
                CellValue val2 = {0};
                table_get_value(table2, r2, (uint32_t)join_on_t2_col, &val2);

                bool on_equal = false;
                if (val1.type != VALUE_NULL && val2.type != VALUE_NULL) {
                    if ((val1.type == VALUE_INTEGER || val1.type == VALUE_REAL) &&
                        (val2.type == VALUE_INTEGER || val2.type == VALUE_REAL)) {
                        double d1 = (val1.type == VALUE_INTEGER) ? (double)val1.data.int_val : val1.data.real_val;
                        double d2 = (val2.type == VALUE_INTEGER) ? (double)val2.data.int_val : val2.data.real_val;
                        on_equal = (d1 == d2);
                    } else if (val1.type == VALUE_TEXT && val2.type == VALUE_TEXT) {
                        on_equal = (strcmp(val1.data.text_val, val2.data.text_val) == 0);
                    } else if (val1.type == val2.type && val1.length == val2.length) {
                        on_equal = (memcmp(val1.data.blob_val, val2.data.blob_val, val1.length) == 0);
                    }
                }

                if (on_equal) {
                    if (joined_row_matches(table1, r1, table2, r2, &where)) {
                        if (cand_count >= cand_cap) {
                            uint32_t new_cap = cand_cap * 2;
                            QueryCandidate *next_cands = od_malloc(db, new_cap * sizeof(QueryCandidate));
                            if (next_cands == NULL) {
                                od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                                where_clause_release(db, &where);
                                snprintf(error, error_size, "Out of memory expanding query candidates.");
                                return false;
                            }
                            memcpy(next_cands, candidates, cand_count * sizeof(QueryCandidate));
                            od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                            candidates = next_cands;
                            cand_cap = new_cap;
                        }
                        candidates[cand_count].row1 = r1;
                        candidates[cand_count].row2 = r2;
                        cand_count++;
                    }
                    matched_any_t2 = true;
                }
            }

            if (!matched_any_t2 && is_left_join) {
                if (joined_row_matches(table1, r1, table2, UINT32_MAX, &where)) {
                    if (cand_count >= cand_cap) {
                        uint32_t new_cap = cand_cap * 2;
                        QueryCandidate *next_cands = od_malloc(db, new_cap * sizeof(QueryCandidate));
                        if (next_cands == NULL) {
                            od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                            where_clause_release(db, &where);
                            snprintf(error, error_size, "Out of memory expanding query candidates.");
                            return false;
                        }
                        memcpy(next_cands, candidates, cand_count * sizeof(QueryCandidate));
                        od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                        candidates = next_cands;
                        cand_cap = new_cap;
                    }
                    candidates[cand_count].row1 = r1;
                    candidates[cand_count].row2 = UINT32_MAX;
                    cand_count++;
                }
            }
        }
    }
    where_clause_release(db, &where);

    /* Evaluation Phase: Compute Result Table (CellValue rows) */
    CellValue *result_cells = NULL;
    uint32_t result_row_count = 0;
    uint32_t result_row_cap = 16;

    if (!has_any_agg && !has_group_by) {
        /* Standard row-by-row projection */
        if (order_by_proj_idx >= 0 && projections[order_by_proj_idx].kind == PROJ_BARE_COLUMN) {
            sort_candidates(table1, table2, candidates, cand_count,
                            projections[order_by_proj_idx].table_index,
                            projections[order_by_proj_idx].column_index,
                            order_desc);
        } else if (order_by_col >= 0) {
            sort_candidates(table1, table2, candidates, cand_count, order_by_t_idx, order_by_col, order_desc);
        }

        uint32_t start_idx = (offset_val > 0 && (uint32_t)offset_val < cand_count) ? (uint32_t)offset_val : ((offset_val > 0) ? cand_count : 0);
        uint32_t final_count = (cand_count > start_idx) ? (cand_count - start_idx) : 0;
        if (limit_val >= 0 && (uint32_t)limit_val < final_count) {
            final_count = (uint32_t)limit_val;
        }

        size_t total_cells = (size_t)final_count * projection_count;
        if (total_cells > 0) {
            result_cells = od_malloc(db, total_cells * sizeof(CellValue));
            if (result_cells == NULL) {
                od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                snprintf(error, error_size, "Out of memory allocating query results.");
                return false;
            }
            for (uint32_t r = 0; r < final_count; r++) {
                const QueryCandidate *c = &candidates[start_idx + r];
                for (uint32_t p = 0; p < projection_count; p++) {
                    CellValue v = {0};
                    get_candidate_cell(table1, table2, c, projections[p].table_index, projections[p].column_index, &v);
                    cell_retain(&v);
                    result_cells[r * projection_count + p] = v;
                }
            }
        }
        result_row_count = final_count;
    } else {
        /* Aggregation and Group By */
        if (has_group_by) {
            sort_candidates(table1, table2, candidates, cand_count, group_by_table, group_by_col, false);
        }

        result_cells = od_malloc(db, result_row_cap * projection_count * sizeof(CellValue));
        if (result_cells == NULL && result_row_cap > 0) {
            od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
            snprintf(error, error_size, "Out of memory allocating aggregate results.");
            return false;
        }

        uint32_t c_idx = 0;
        if (cand_count == 0 && !has_group_by) {
            /* Global aggregate over 0 rows produces 1 row */
            result_row_count = 1;
            for (uint32_t p = 0; p < projection_count; p++) {
                CellValue res = {0};
                if (projections[p].kind == PROJ_AGG_COUNT_STAR || projections[p].kind == PROJ_AGG_COUNT_COL) {
                    res.type = VALUE_INTEGER;
                    res.data.int_val = 0;
                } else {
                    res.type = VALUE_NULL;
                }
                result_cells[p] = res;
            }
        } else {
            while (c_idx < cand_count || (cand_count == 0 && has_group_by && false)) {
                uint32_t grp_start = c_idx;
                uint32_t grp_end = c_idx + 1;

                if (has_group_by) {
                    while (grp_end < cand_count) {
                        int cmp = compare_candidates_by_column(table1, table2, &candidates[grp_start], &candidates[grp_end], group_by_table, group_by_col);
                        if (cmp != 0) break;
                        grp_end++;
                    }
                } else {
                    grp_end = cand_count;
                }

                if (result_row_count >= result_row_cap) {
                    uint32_t new_cap = result_row_cap * 2;
                    CellValue *next_cells = od_malloc(db, new_cap * projection_count * sizeof(CellValue));
                    if (next_cells == NULL) {
                        for (size_t i = 0; i < (size_t)result_row_count * projection_count; i++) cell_release(db, &result_cells[i]);
                        od_free(db, result_cells, result_row_cap * projection_count * sizeof(CellValue));
                        od_free(db, candidates, cand_cap * sizeof(QueryCandidate));
                        snprintf(error, error_size, "Out of memory expanding aggregate result.");
                        return false;
                    }
                    memcpy(next_cells, result_cells, result_row_count * projection_count * sizeof(CellValue));
                    od_free(db, result_cells, result_row_cap * projection_count * sizeof(CellValue));
                    result_cells = next_cells;
                    result_row_cap = new_cap;
                }

                /* Compute projection columns for this group */
                for (uint32_t p = 0; p < projection_count; p++) {
                    CellValue res = {0};
                    switch (projections[p].kind) {
                        case PROJ_BARE_COLUMN: {
                            get_candidate_cell(table1, table2, &candidates[grp_start], projections[p].table_index, projections[p].column_index, &res);
                            cell_retain(&res);
                            break;
                        }
                        case PROJ_AGG_COUNT_STAR: {
                            res.type = VALUE_INTEGER;
                            res.data.int_val = (int32_t)(grp_end - grp_start);
                            break;
                        }
                        case PROJ_AGG_COUNT_COL: {
                            int32_t non_null = 0;
                            for (uint32_t k = grp_start; k < grp_end; k++) {
                                CellValue cv = {0};
                                get_candidate_cell(table1, table2, &candidates[k], projections[p].table_index, projections[p].column_index, &cv);
                                if (cv.type != VALUE_NULL) non_null++;
                            }
                            res.type = VALUE_INTEGER;
                            res.data.int_val = non_null;
                            break;
                        }
                        case PROJ_AGG_SUM: {
                            double sum = 0.0;
                            bool any_val = false;
                            bool is_all_int = true;
                            int64_t int_sum = 0;
                            for (uint32_t k = grp_start; k < grp_end; k++) {
                                CellValue cv = {0};
                                get_candidate_cell(table1, table2, &candidates[k], projections[p].table_index, projections[p].column_index, &cv);
                                if (cv.type == VALUE_INTEGER) {
                                    any_val = true;
                                    int_sum += cv.data.int_val;
                                    sum += (double)cv.data.int_val;
                                } else if (cv.type == VALUE_REAL) {
                                    any_val = true;
                                    is_all_int = false;
                                    sum += cv.data.real_val;
                                }
                            }
                            if (!any_val) {
                                res.type = VALUE_NULL;
                            } else if (is_all_int) {
                                res.type = VALUE_INTEGER;
                                res.data.int_val = (int32_t)int_sum;
                            } else {
                                res.type = VALUE_REAL;
                                res.data.real_val = sum;
                            }
                            break;
                        }
                        case PROJ_AGG_AVG: {
                            double sum = 0.0;
                            uint32_t cnt = 0;
                            for (uint32_t k = grp_start; k < grp_end; k++) {
                                CellValue cv = {0};
                                get_candidate_cell(table1, table2, &candidates[k], projections[p].table_index, projections[p].column_index, &cv);
                                if (cv.type == VALUE_INTEGER) {
                                    cnt++;
                                    sum += (double)cv.data.int_val;
                                } else if (cv.type == VALUE_REAL) {
                                    cnt++;
                                    sum += cv.data.real_val;
                                }
                            }
                            if (cnt == 0) {
                                res.type = VALUE_NULL;
                            } else {
                                res.type = VALUE_REAL;
                                res.data.real_val = sum / (double)cnt;
                            }
                            break;
                        }
                        case PROJ_AGG_MIN: {
                            CellValue min_v = {0};
                            min_v.type = VALUE_NULL;
                            bool has_min = false;
                            for (uint32_t k = grp_start; k < grp_end; k++) {
                                CellValue cv = {0};
                                get_candidate_cell(table1, table2, &candidates[k], projections[p].table_index, projections[p].column_index, &cv);
                                if (cv.type == VALUE_NULL) continue;
                                if (!has_min) {
                                    min_v = cv;
                                    has_min = true;
                                } else {
                                    if (compare_rows_by_cell(&cv, &min_v, 0) < 0) {
                                        min_v = cv;
                                    }
                                }
                            }
                            res = min_v;
                            cell_retain(&res);
                            break;
                        }
                        case PROJ_AGG_MAX: {
                            CellValue max_v = {0};
                            max_v.type = VALUE_NULL;
                            bool has_max = false;
                            for (uint32_t k = grp_start; k < grp_end; k++) {
                                CellValue cv = {0};
                                get_candidate_cell(table1, table2, &candidates[k], projections[p].table_index, projections[p].column_index, &cv);
                                if (cv.type == VALUE_NULL) continue;
                                if (!has_max) {
                                    max_v = cv;
                                    has_max = true;
                                } else {
                                    if (compare_rows_by_cell(&cv, &max_v, 0) > 0) {
                                        max_v = cv;
                                    }
                                }
                            }
                            res = max_v;
                            cell_retain(&res);
                            break;
                        }
                    }
                    result_cells[result_row_count * projection_count + p] = res;
                }
                result_row_count++;
                c_idx = grp_end;
            }
        }

        /* Sort aggregate result rows if ORDER BY requested */
        if (order_by_proj_idx >= 0) {
            sort_result_cells(result_cells, result_row_count, projection_count, order_by_proj_idx, order_desc);
        } else if (order_by_col >= 0) {
            /* Try to match order_by_col with a projected column */
            for (uint32_t p = 0; p < projection_count; p++) {
                if (projections[p].kind == PROJ_BARE_COLUMN &&
                    projections[p].table_index == order_by_t_idx &&
                    projections[p].column_index == order_by_col) {
                    sort_result_cells(result_cells, result_row_count, projection_count, (int)p, order_desc);
                    break;
                }
            }
        }

        /* Apply LIMIT / OFFSET on aggregate result */
        uint32_t start_idx = (offset_val > 0 && (uint32_t)offset_val < result_row_count) ? (uint32_t)offset_val : ((offset_val > 0) ? result_row_count : 0);
        uint32_t paginated = (result_row_count > start_idx) ? (result_row_count - start_idx) : 0;
        if (limit_val >= 0 && (uint32_t)limit_val < paginated) {
            paginated = (uint32_t)limit_val;
        }

        if (start_idx > 0 || paginated < result_row_count) {
            CellValue *sliced_cells = paginated > 0 ? od_malloc(db, (size_t)paginated * projection_count * sizeof(CellValue)) : NULL;
            for (uint32_t r = 0; r < result_row_count; r++) {
                if (r >= start_idx && r < start_idx + paginated) {
                    for (uint32_t p = 0; p < projection_count; p++) {
                        sliced_cells[(r - start_idx) * projection_count + p] = result_cells[r * projection_count + p];
                    }
                } else {
                    for (uint32_t p = 0; p < projection_count; p++) {
                        cell_release(db, &result_cells[r * projection_count + p]);
                    }
                }
            }
            od_free(db, result_cells, result_row_cap * projection_count * sizeof(CellValue));
            result_cells = sliced_cells;
            result_row_count = paginated;
        }
    }

    od_free(db, candidates, cand_cap * sizeof(QueryCandidate));

    /* Deliver to statement or console */
    if (lexer->statement != NULL) {
        lexer->statement->result_column_count = projection_count;
        for (uint32_t i = 0; i < projection_count; i++) {
            safe_strncpy(lexer->statement->result_names[i], projections[i].output_name, MAX_IDENT_LEN);
        }
        lexer->statement->result_cells = result_cells;
        lexer->statement->result_row_count = result_row_count;
        lexer->statement->result_row = 0;
        lexer->statement->returns_rows = true;
        return true;
    }

    printf("\n");
    for (uint32_t i = 0; i < projection_count; i++) {
        printf("%-18s", projections[i].output_name);
    }
    printf("\n");
    for (uint32_t i = 0; i < projection_count; i++) {
        printf("------------------");
    }
    printf("\n");

    for (uint32_t r = 0; r < result_row_count; r++) {
        for (uint32_t p = 0; p < projection_count; p++) {
            print_cell(&result_cells[r * projection_count + p]);
            cell_release(db, &result_cells[r * projection_count + p]);
        }
        printf("\n");
    }
    if (result_cells != NULL) {
        od_free(db, result_cells, (size_t)result_row_count * projection_count * sizeof(CellValue));
    }
    printf("(%" PRIu32 " row(s) returned)\n\n", result_row_count);
    return true;
}
typedef struct {
    int column_index;
    CellValue value;
} UpdateAssignment;

static bool table_rebuild_indexes(Table *table) {
    if (table->virtual_type == VIRTUAL_TABLE_FTS5) {
        return opendata_fts_rebuild(table, 0);
    }
    if (table->virtual_type == VIRTUAL_TABLE_RTREE) {
        return opendata_rtree_rebuild(table, 0, 1, 2, 3);
    }
    return true;
}

bool execute_update(Database *db, Lexer *lexer, char *error, size_t error_size) {
    if (!lexer_expect_keyword(lexer, "UPDATE", error, error_size)) {
        return false;
    }
    char table_name[MAX_IDENT_LEN];
    if (!token_to_identifier(&lexer->current, table_name, error, error_size)) {
        return false;
    }
    lexer_next(lexer);
    Table *table = db_find_table(db, table_name);
    if (table == NULL) {
        snprintf(error, error_size, "Table '%s' does not exist.", table_name);
        return false;
    }
    if (table->is_immutable) {
        snprintf(error, error_size, "Table '%s' is IMMUTABLE and cannot be modified.", table_name);
        return false;
    }
    if (!lexer_expect_keyword(lexer, "SET", error, error_size)) {
        return false;
    }
    UpdateAssignment assignments[MAX_COLUMNS];
    uint32_t assignment_count = 0;
    do {
        if (assignment_count >= MAX_COLUMNS) {
            snprintf(error, error_size, "Too many column assignments.");
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            return false;
        }
        char col_name[MAX_IDENT_LEN];
        if (!token_to_identifier(&lexer->current, col_name, error, error_size)) {
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            return false;
        }
        lexer_next(lexer);
        int col_idx = table_find_column(table, col_name);
        if (col_idx < 0) {
            snprintf(error, error_size, "Column '%s' does not exist in table '%s'.", col_name, table_name);
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            return false;
        }
        if (table->columns[col_idx].generated != GENERATED_NONE) {
            snprintf(error, error_size, "Cannot update generated column '%s'.", col_name);
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            return false;
        }
        if (!lexer_expect_type(lexer, TOKEN_EQUAL, error, error_size)) {
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            return false;
        }
        CellValue val = {0};
        lexer->parameter_strict_context = table->is_strict;
        if (!parse_literal(lexer, table->columns[col_idx].type, &val, error, error_size)) {
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            return false;
        }
        if (table->is_strict && !cell_matches_affinity(table->columns[col_idx].type, val.type)) {
            snprintf(error, error_size, "Type mismatch for STRICT column '%s'.", col_name);
            cell_release(db, &val);
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            return false;
        }
        assignments[assignment_count].column_index = col_idx;
        assignments[assignment_count].value = val;
        assignment_count++;
    } while (lexer_accept_type(lexer, TOKEN_COMMA));

    WhereClause where = {0};
    if (!parse_where_clause(lexer, table, NULL, &where, error, error_size) ||
        !parser_finished(lexer, error, error_size)) {
        where_clause_release(db, &where);
        for (uint32_t i = 0; i < assignment_count; i++) {
            cell_release(db, &assignments[i].value);
        }
        return false;
    }
    if (lexer->compile_only) {
        where_clause_release(db, &where);
        for (uint32_t i = 0; i < assignment_count; i++) {
            cell_release(db, &assignments[i].value);
        }
        return true;
    }

    uint32_t updated_count = 0;
    for (uint32_t row_idx = 0; row_idx < table->row_count; row_idx++) {
        if (!row_matches(table, row_idx, &where)) {
            continue;
        }
        Row row = {0};
        for (uint32_t col = 0; col < table->column_count; col++) {
            if (!table_get_value(table, row_idx, col, &row.cells[col])) {
                row_release(db, &row);
                where_clause_release(db, &where);
                for (uint32_t i = 0; i < assignment_count; i++) {
                    cell_release(db, &assignments[i].value);
                }
                snprintf(error, error_size, "Failed to read row during UPDATE.");
                return false;
            }
            cell_retain(&row.cells[col]);
        }
        for (uint32_t a = 0; a < assignment_count; a++) {
            int col = assignments[a].column_index;
            cell_release(db, &row.cells[col]);
            row.cells[col] = assignments[a].value;
            cell_retain(&row.cells[col]);
        }
        if (!table_store_row(table, row_idx, &row)) {
            row_release(db, &row);
            where_clause_release(db, &where);
            for (uint32_t i = 0; i < assignment_count; i++) {
                cell_release(db, &assignments[i].value);
            }
            snprintf(error, error_size, "Out of memory during UPDATE.");
            return false;
        }
        for (uint32_t col = 0; col < table->column_count; col++) {
            if (table->columns[col].generated != GENERATED_NONE) {
                CellValue gen_val = {0};
                if (!evaluate_generated(table, row_idx, &table->columns[col], &gen_val)) {
                    row_release(db, &row);
                    where_clause_release(db, &where);
                    for (uint32_t i = 0; i < assignment_count; i++) {
                        cell_release(db, &assignments[i].value);
                    }
                    snprintf(error, error_size, "Failed to evaluate generated column '%s'.", table->columns[col].name);
                    return false;
                }
                if (table->columns[col].generated == GENERATED_STORED) {
                    cell_release(db, &row.cells[col]);
                    row.cells[col] = gen_val;
                    if (!table_store_row(table, row_idx, &row)) {
                        row_release(db, &row);
                        where_clause_release(db, &where);
                        for (uint32_t i = 0; i < assignment_count; i++) {
                            cell_release(db, &assignments[i].value);
                        }
                        snprintf(error, error_size, "Out of memory storing generated value.");
                        return false;
                    }
                } else {
                    cell_release(db, &gen_val);
                }
            }
        }
        row_release(db, &row);
        updated_count++;
    }

    where_clause_release(db, &where);
    for (uint32_t i = 0; i < assignment_count; i++) {
        cell_release(db, &assignments[i].value);
    }

    if (updated_count > 0) {
        if (!table_rebuild_indexes(table)) {
            snprintf(error, error_size, "Failed to rebuild index after UPDATE.");
            return false;
        }
        if (!db_persist_mutation(db)) {
            snprintf(error, error_size, "Failed to persist UPDATE.");
            return false;
        }
    }
    printf("Updated %" PRIu32 " record(s).\n", updated_count);
    return true;
}

bool execute_delete(Database *db, Lexer *lexer, char *error, size_t error_size) {
    if (!lexer_expect_keyword(lexer, "DELETE", error, error_size) ||
        !lexer_expect_keyword(lexer, "FROM", error, error_size)) {
        return false;
    }

    char table_name[MAX_IDENT_LEN];
    if (!token_to_identifier(&lexer->current, table_name, error, error_size)) {
        return false;
    }
    lexer_next(lexer);
    Table *table = db_find_table(db, table_name);
    if (table == NULL) {
        snprintf(error, error_size, "Table '%s' does not exist.", table_name);
        return false;
    }
    if (table->is_immutable) {
        snprintf(error, error_size, "Table '%s' is IMMUTABLE and cannot be modified.", table_name);
        return false;
    }

    WhereClause where = {0};
    if (!parse_where_clause(lexer, table, NULL, &where, error, error_size) ||
        !parser_finished(lexer, error, error_size)) {
        where_clause_release(lexer->db, &where);
        return false;
    }
    if (lexer->compile_only) {
        where_clause_release(lexer->db, &where);
        return true;
    }

    uint32_t old_count = table->row_count;
    Table replacement = *table;
    replacement.chunk_count = 0;
    replacement.chunk_capacity = 0;
    replacement.row_chunks = NULL;
    replacement.row_count = 0;
    uint32_t surviving_count = 0;
    for (uint32_t i = 0; i < old_count; i++) {
        if (!row_matches(table, i, &where)) {
            surviving_count++;
        }
    }
    if (!table_reserve_rows(&replacement, surviving_count)) {
        snprintf(error, error_size, "Out of memory while deleting rows.");
        table_release_rows(&replacement);
        where_clause_release(lexer->db, &where);
        return false;
    }
    uint32_t new_count = 0;
    for (uint32_t i = 0; i < old_count; i++) {
        if (!row_matches(table, i, &where)) {
            memcpy(table_row_data(&replacement, new_count++),
                   table_row_data_const(table, i),
                   table->row_size);
            CellValue *cells =
                (CellValue *)table_row_data(&replacement, new_count - 1);
            for (uint32_t column = 0;
                 column < replacement.column_count; column++) {
                if (replacement.columns[column].generated !=
                    GENERATED_VIRTUAL) {
                    cell_retain(cells +
                        replacement.columns[column].offset /
                            sizeof(CellValue));
                }
            }
        }
    }

    RowChunk **old_chunks = table->row_chunks;
    uint32_t old_chunk_count = table->chunk_count;
    uint32_t old_chunk_capacity = table->chunk_capacity;
    table->row_chunks = replacement.row_chunks;
    table->chunk_count = replacement.chunk_count;
    table->chunk_capacity = replacement.chunk_capacity;
    table->row_count = new_count;
    if (!db_persist_mutation(db)) {
        for (uint32_t i = 0; i < table->chunk_count; i++) {
            RowChunk *chunk = table->row_chunks[i];
            if (--chunk->references == 0) {
                for (uint32_t row = 0; row < ROWS_PER_CHUNK; row++) {
                    CellValue *cells = (CellValue *)(chunk->data +
                        (size_t)row * table->row_size);
                    for (uint32_t column = 0;
                         column < table->column_count; column++) {
                        if (table->columns[column].generated !=
                            GENERATED_VIRTUAL) {
                            cell_release(table->owner, cells +
                                table->columns[column].offset /
                                    sizeof(CellValue));
                        }
                    }
                }
                od_free(table->owner, chunk->data,
                        (size_t)ROWS_PER_CHUNK * table->row_size);
                od_free(table->owner, chunk, sizeof(*chunk));
            }
        }
        od_free(table->owner, table->row_chunks,
                (size_t)table->chunk_capacity * sizeof(*table->row_chunks));
        table->row_chunks = old_chunks;
        table->chunk_count = old_chunk_count;
        table->chunk_capacity = old_chunk_capacity;
        table->row_count = old_count;
        where_clause_release(lexer->db, &where);
        snprintf(error, error_size, "Deletion could not be persisted.");
        return false;
    }
    for (uint32_t i = 0; i < old_chunk_count; i++) {
        RowChunk *chunk = old_chunks[i];
        if (chunk != NULL && --chunk->references == 0) {
            for (uint32_t row = 0; row < ROWS_PER_CHUNK; row++) {
                CellValue *cells = (CellValue *)(chunk->data +
                    (size_t)row * table->row_size);
                for (uint32_t column = 0;
                     column < table->column_count; column++) {
                    if (table->columns[column].generated !=
                        GENERATED_VIRTUAL) {
                        cell_release(table->owner, cells +
                            table->columns[column].offset /
                                sizeof(CellValue));
                    }
                }
            }
            od_free(table->owner, chunk->data,
                    (size_t)ROWS_PER_CHUNK * table->row_size);
            od_free(table->owner, chunk, sizeof(*chunk));
        }
    }
    od_free(table->owner, old_chunks,
            (size_t)old_chunk_capacity * sizeof(*old_chunks));
    table_rebuild_indexes(table);
    where_clause_release(lexer->db, &where);
    uint32_t deleted_count = old_count - new_count;
    printf("Deleted %" PRIu32 " record(s).\n", deleted_count);
    return true;
}

static bool execute_core_with_context(Database *db, const char *sql,
                                      OpenDataStatement *statement,
                                      bool compile_only) {
    Lexer lexer;
    lexer_init(&lexer, sql);
    lexer.db = db;
    if (statement != NULL) {
        lexer.statement = statement;
        lexer.compile_only = compile_only;
        lexer.parameters = statement->parameters;
        lexer.bound = statement->bound;
        lexer.parameter_types = statement->parameter_types;
        lexer.parameter_strict = statement->parameter_strict;
        lexer.parameter_count = statement->parameter_count;
    }
    if (lexer.current.type == TOKEN_END) {
        return true;
    }

    char error[256] = {0};
    bool ok = false;
    if (lexer.current.type == TOKEN_IDENTIFIER &&
        token_equals(lexer.current.start, lexer.current.length, "CREATE")) {
        ok = execute_create_table(db, &lexer, error, sizeof(error));
    } else if (lexer.current.type == TOKEN_IDENTIFIER &&
               token_equals(lexer.current.start, lexer.current.length, "INSERT")) {
        ok = execute_insert(db, &lexer, error, sizeof(error));
    } else if (lexer.current.type == TOKEN_IDENTIFIER &&
               token_equals(lexer.current.start, lexer.current.length, "SELECT")) {
        ok = execute_select(db, &lexer, error, sizeof(error));
    } else if (lexer.current.type == TOKEN_IDENTIFIER &&
               token_equals(lexer.current.start, lexer.current.length, "UPDATE")) {
        ok = execute_update(db, &lexer, error, sizeof(error));
    } else if (lexer.current.type == TOKEN_IDENTIFIER &&
               token_equals(lexer.current.start, lexer.current.length, "DELETE")) {
        ok = execute_delete(db, &lexer, error, sizeof(error));
    } else {
        snprintf(error, sizeof(error), "Unrecognized statement keyword.");
    }

    if (ok && statement != NULL &&
        lexer.parameter_position != statement->parameter_count) {
        snprintf(error, sizeof(error),
                 "Statement parameter count mismatch.");
        ok = false;
    }
    if (!ok) {
        if (db->last_error == OD_ERROR_OK) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT, error);
        }
    }
    return ok;
}

bool execute_core(Database *db, const char *sql) {
    return execute_core_with_context(db, sql, NULL, false);
}

/* ----------------------------------------------------------------------------
 */
bool db_suffix_path(char out[MAX_FILENAME_LEN],
                           const char *filename,
                           const char *suffix) {
    int length = snprintf(out, MAX_FILENAME_LEN, "%s%s", filename, suffix);
    return length >= 0 && (size_t)length < MAX_FILENAME_LEN;
}

void transaction_release_operations(Transaction *transaction) {
    for (size_t i = 0; i < transaction->operation_count; i++) {
        od_free(transaction->owner, transaction->operations[i],
                strlen(transaction->operations[i]) + 1);
    }
    od_free(transaction->owner, transaction->operations,
            transaction->operation_capacity *
                sizeof(*transaction->operations));
    transaction->operations = NULL;
    transaction->operation_count = 0;
    transaction->operation_capacity = 0;
}

void savepoint_destroy(Savepoint *savepoint) {
    while (savepoint != NULL) {
        Savepoint *next = savepoint->next;
        db_destroy(&savepoint->snapshot);
        Database *owner = savepoint->owner;
        od_free(owner, savepoint, sizeof(*savepoint));
        savepoint = next;
    }
}

void transaction_destroy(Transaction *transaction) {
    if (transaction == NULL) {
        return;
    }
    savepoint_destroy(transaction->savepoints);
    transaction_release_operations(transaction);
    db_destroy(&transaction->working);
    od_free(transaction->owner, transaction, sizeof(*transaction));
}

bool transaction_owned_by_current(const Transaction *transaction) {
#if defined(_WIN32) || defined(_WIN64)
    return transaction != NULL && transaction->owner_thread == GetCurrentThreadId();
#elif OPENDATA_THREADSAFE
    return transaction != NULL &&
           pthread_equal(transaction->owner_thread, pthread_self()) != 0;
#endif
    return transaction != NULL;
}

bool transaction_write_wal(Database *db, bool committed) {
    Transaction *transaction = db->transaction;
    char wal_path[MAX_FILENAME_LEN];
    char temporary[MAX_FILENAME_LEN];
    if (transaction == NULL ||
        !db_suffix_path(wal_path, db->filename, ".wal") ||
        !db_suffix_path(temporary, db->filename, ".wal.tmp")) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Unable to form WAL path.");
        return false;
    }

    uint64_t wal_size = (uint64_t)(sizeof(WAL_MAGIC) - 1) +
                        sizeof(uint32_t) + sizeof(uint64_t) +
                        sizeof(uint8_t) + sizeof(uint32_t) +
                        sizeof(uint32_t);
    for (size_t i = 0; i < transaction->operation_count; i++) {
        size_t length = strlen(transaction->operations[i]);
        if (length > UINT32_MAX ||
            wal_size > UINT64_MAX - sizeof(uint32_t) - (uint64_t)length) {
            od_set_error(db, OD_ERROR_TRANSACTION,
                         "WAL size calculation overflow.");
            return false;
        }
        wal_size += sizeof(uint32_t) + (uint64_t)length;
    }
    if (db->wal_limit_bytes > 0 && wal_size > db->wal_limit_bytes) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Transaction exceeds configured WAL limit.");
        return false;
    }

    OpenDataFile *file = od_file_open(db, temporary, "wb");
    if (file == NULL) {
        od_set_error(db, OD_ERROR_IO, "Unable to create WAL.");
        return false;
    }

    Writer writer = {db, file,
                     UINT32_C(0x811C9DC5), 0, true};
    writer_bytes(&writer, WAL_MAGIC, sizeof(WAL_MAGIC) - 1);
    writer_u32(&writer, 1);
    uint64_t target_generation =
        transaction->working.generation > db->generation ?
        transaction->working.generation : db->generation + 1;
    writer_u64(&writer, committed ? target_generation : db->generation);
    writer_u8(&writer, committed ? 1 : 0);
    writer_u32(&writer, (uint32_t)transaction->operation_count);
    for (size_t i = 0; writer.ok && i < transaction->operation_count; i++) {
        size_t length = strlen(transaction->operations[i]);
        writer_u32(&writer, (uint32_t)length);
        writer_bytes(&writer, transaction->operations[i], length);
    }
    if (writer.bytes_written + sizeof(uint32_t) != wal_size) {
        writer.ok = false;
    }
    if (writer.ok) {
        uint32_t checksum = writer.checksum;
        uint8_t bytes[4] = {
            (uint8_t)checksum,
            (uint8_t)(checksum >> 8),
            (uint8_t)(checksum >> 16),
            (uint8_t)(checksum >> 24)
        };
        writer.ok = od_file_write(db, file, bytes, sizeof(bytes)) ==
                    sizeof(bytes);
    }
    if (!db_sync_file(db, file)) {
        writer.ok = false;
    }
    if (!od_file_close(db, file)) {
        writer.ok = false;
    }
    if (db->fault_point == 3u) {
        db->fault_point = 0;
        od_file_remove(db, temporary);
        od_set_error(db, OD_ERROR_IO, "Injected post-WAL failure.");
        return false;
    }
    if (!writer.ok || !od_file_replace(db, temporary, wal_path) ||
        !db_sync_directory(db, wal_path)) {
        od_file_remove(db, temporary);
        od_set_error(db, OD_ERROR_IO,
                     "WAL was not durably written.");
        return false;
    }
    db->wal_bytes = wal_size;
    return true;
}

bool transaction_queue_operation(Transaction *transaction,
                                        const char *sql) {
    if (transaction->operation_count == transaction->operation_capacity) {
        size_t new_capacity = transaction->operation_capacity == 0 ?
                              16 : transaction->operation_capacity * 2;
        char **operations = od_realloc(
            transaction->owner, transaction->operations,
            transaction->operation_capacity * sizeof(*operations),
            new_capacity * sizeof(*operations));
        if (operations == NULL) {
            return false;
        }
        transaction->operations = operations;
        transaction->operation_capacity = new_capacity;
    }

    size_t length = strlen(sql);
    char *copy = od_malloc(transaction->owner, length + 1);
    if (copy == NULL) {
        return false;
    }
    memcpy(copy, sql, length + 1);
    transaction->operations[transaction->operation_count++] = copy;
    return true;
}

bool transaction_begin(Database *db) {
    if (db->transaction != NULL) {
        if (!transaction_owned_by_current(db->transaction)) {
            od_set_error(db, OD_ERROR_TRANSACTION,
                         "Another thread owns the active transaction.");
            return false;
        }
        db->transaction->depth++;
        char name[MAX_IDENT_LEN];
        snprintf(name, sizeof(name), "__nested_%u", db->transaction->depth);
        if (savepoint_create(db, name)) {
            return true;
        }
        db->transaction->depth--;
        return false;
    }

    Transaction *transaction = od_calloc(db, 1, sizeof(*transaction));
    if (transaction != NULL) {
        transaction->owner = db;
    }
    if (transaction == NULL ||
        !db_clone_cow(db, &transaction->working)) {
        od_free(db, transaction, sizeof(*transaction));
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Unable to begin transaction.");
        return false;
    }
    transaction->depth = 1;
#if defined(_WIN32) || defined(_WIN64)
    transaction->owner_thread = GetCurrentThreadId();
#elif OPENDATA_THREADSAFE
    transaction->owner_thread = pthread_self();
#endif
    db->transaction = transaction;
    if (!transaction_write_wal(db, false)) {
        db->transaction = NULL;
        transaction_destroy(transaction);
        return false;
    }
    printf("Transaction started.\n");
    return true;
}

bool savepoint_create(Database *db, const char *name) {
    Transaction *transaction = db->transaction;
    if (transaction != NULL && !transaction_owned_by_current(transaction)) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Savepoint belongs to another thread.");
        return false;
    }
    if (transaction == NULL) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "SAVEPOINT requires an active transaction.");
        return false;
    }
    Savepoint *savepoint = od_calloc(db, 1, sizeof(*savepoint));
    if (savepoint != NULL) {
        savepoint->owner = db;
    }
    if (savepoint == NULL ||
        !is_identifier(name) ||
        !db_clone_cow(&transaction->working, &savepoint->snapshot)) {
        od_free(db, savepoint, sizeof(*savepoint));
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Unable to create savepoint.");
        return false;
    }
    safe_strncpy(savepoint->name, name, sizeof(savepoint->name));
    savepoint->operation_count = transaction->operation_count;
    savepoint->next = transaction->savepoints;
    transaction->savepoints = savepoint;
    printf("Savepoint '%s' created.\n", name);
    return true;
}

bool savepoint_rollback(Database *db, const char *name) {
    Transaction *transaction = db->transaction;
    if (transaction != NULL && !transaction_owned_by_current(transaction)) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Transaction belongs to another thread.");
        return false;
    }
    Savepoint *savepoint = transaction == NULL ? NULL : transaction->savepoints;
    while (savepoint != NULL &&
           safe_strcasecmp(savepoint->name, name) != 0) {
        savepoint = savepoint->next;
    }
    if (savepoint == NULL) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Savepoint does not exist.");
        return false;
    }

    Database replacement = {0};
    if (!db_clone_cow(&savepoint->snapshot, &replacement)) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Unable to restore savepoint.");
        return false;
    }
    db_destroy(&transaction->working);
    transaction->working = replacement;
    while (transaction->operation_count > savepoint->operation_count) {
        size_t index = --transaction->operation_count;
        od_free(transaction->owner, transaction->operations[index],
                strlen(transaction->operations[index]) + 1);
    }
    if (!transaction_write_wal(db, false)) {
        od_set_error(db, OD_ERROR_IO,
                     "Savepoint restore could not be made durable.");
        return false;
    }
    printf("Rolled back to savepoint '%s'.\n", name);
    return true;
}

bool savepoint_release(Database *db, const char *name) {
    Transaction *transaction = db->transaction;
    if (transaction != NULL && !transaction_owned_by_current(transaction)) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Transaction belongs to another thread.");
        return false;
    }
    Savepoint **link = transaction == NULL ? NULL : &transaction->savepoints;
    while (link != NULL && *link != NULL &&
           safe_strcasecmp((*link)->name, name) != 0) {
        link = &(*link)->next;
    }
    if (link == NULL || *link == NULL) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Savepoint does not exist.");
        return false;
    }
    Savepoint *released = *link;
    *link = released->next;
    released->next = NULL;
    savepoint_destroy(released);
    printf("Savepoint '%s' released.\n", name);
    return true;
}

bool transaction_commit(Database *db) {
    Transaction *transaction = db->transaction;
    if (transaction == NULL) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "COMMIT requires an active transaction.");
        return false;
    }
    if (!transaction_owned_by_current(transaction)) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Transaction belongs to another thread.");
        return false;
    }
    if (transaction->depth > 1) {
        char name[MAX_IDENT_LEN];
        snprintf(name, sizeof(name), "__nested_%u", transaction->depth);
        Savepoint **link = &transaction->savepoints;
        while (*link != NULL &&
               safe_strcasecmp((*link)->name, name) != 0) {
            link = &(*link)->next;
        }
        if (*link != NULL) {
            Savepoint *released = *link;
            *link = released->next;
            released->next = NULL;
            savepoint_destroy(released);
        }
        transaction->depth--;
        printf("Nested transaction committed; outer transaction remains active.\n");
        return true;
    }
    if (!transaction_write_wal(db, true)) {
        return false;
    }

    if (transaction->working.generation <= db->generation) {
        transaction->working.generation = db->generation + 1;
    }
    transaction->working.suppress_save = false;
    if (!db_save(&transaction->working)) {
        od_set_error(db, OD_ERROR_IO,
                     "Commit failed before checkpoint; WAL remains recoverable.");
        return false;
    }

    for (uint32_t i = 0; i < MAX_TABLES; i++) {
        if (db->tables[i] != NULL) {
            table_destroy(db->tables[i]);
            db->tables[i] = NULL;
        }
    }
    db->table_count = transaction->working.table_count;
    db->generation = transaction->working.generation;
    for (uint32_t i = 0; i < db->table_count; i++) {
        db->tables[i] = transaction->working.tables[i];
        if (db->tables[i] != NULL) {
            db->tables[i]->owner = db;
            if (db->tables[i]->fts_index != NULL) {
                db->tables[i]->fts_index->owner = db;
                for (uint32_t d = 0;
                     d < db->tables[i]->fts_index->document_count; d++) {
                    db->tables[i]->fts_index->documents[d].owner = db;
                }
            }
            if (db->tables[i]->rtree_index != NULL) {
                db->tables[i]->rtree_index->owner = db;
            }
        }
        transaction->working.tables[i] = NULL;
    }
    db->transaction = NULL;
    transaction_destroy(transaction);

    char wal_path[MAX_FILENAME_LEN];
    if (db_suffix_path(wal_path, db->filename, ".wal")) {
        if (!od_file_remove(db, wal_path) ||
            !db_sync_directory(db, wal_path)) {
            od_set_error(db, OD_ERROR_IO,
                         "Unable to durably remove committed WAL.");
            return false;
        }
        db->wal_bytes = 0;
    }
    printf("Transaction committed.\n");
    return true;
}

bool transaction_rollback(Database *db) {
    if (db->transaction == NULL) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "ROLLBACK requires an active transaction.");
        return false;
    }
    Transaction *transaction = db->transaction;
    if (!transaction_owned_by_current(transaction)) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Transaction belongs to another thread.");
        return false;
    }
    if (transaction->depth > 1) {
        char name[MAX_IDENT_LEN];
        snprintf(name, sizeof(name), "__nested_%u", transaction->depth);
        bool restored = savepoint_rollback(db, name);
        if (restored) {
            transaction->depth--;
        }
        return restored;
    }
    db->transaction = NULL;
    transaction_destroy(transaction);
    char wal_path[MAX_FILENAME_LEN];
    if (db_suffix_path(wal_path, db->filename, ".wal")) {
        if (!od_file_remove(db, wal_path) ||
            !db_sync_directory(db, wal_path)) {
            od_set_error(db, OD_ERROR_IO,
                         "Unable to durably remove rolled-back WAL.");
            return false;
        }
        db->wal_bytes = 0;
    }
    printf("Transaction rolled back.\n");
    return true;
}

bool db_recover_wal(Database *db) {
    char wal_path[MAX_FILENAME_LEN];
    if (!db_suffix_path(wal_path, db->filename, ".wal")) {
        return false;
    }
    OpenDataFile *file = od_file_open(db, wal_path, "rb");
    if (file == NULL) {
        return errno == ENOENT;
    }
    bool positioned = od_file_seek(db, file, 0, SEEK_END);
    int64_t signed_size = positioned ? od_file_tell(db, file) : -1;
    if (!positioned ||
        (db->wal_limit_bytes > 0 && (uint64_t)signed_size > db->wal_limit_bytes) ||
        !od_file_seek(db, file, 0, SEEK_SET)) {
        od_set_error(db, OD_ERROR_RECOVERY,
                     "WAL size is invalid or exceeds the configured limit.");
        od_file_close(db, file);
        return false;
    }
    /* If WAL is torn/incomplete (smaller than a minimal WAL header), brownout recovery discards it */
    if (signed_size < (int64_t)(sizeof(WAL_MAGIC) - 1 + 4 + 8 + 1 + 4 + 4)) {
        od_file_close(db, file);
        od_file_remove(db, wal_path);
        return true;
    }

    Reader reader = {db, file, (uint64_t)signed_size - 4,
                     UINT32_C(0x811C9DC5)};
    unsigned char magic[sizeof(WAL_MAGIC) - 1];
    uint32_t version;
    uint64_t target_generation;
    uint8_t committed;
    uint32_t operation_count = 0;
    char **operations = NULL;
    bool valid =
        reader_take(&reader, magic, sizeof(magic)) &&
        memcmp(magic, WAL_MAGIC, sizeof(magic)) == 0 &&
        reader_u32(&reader, &version) && version == 1 &&
        reader_u64(&reader, &target_generation) &&
        reader_u8(&reader, &committed) && committed <= 1 &&
        reader_u32(&reader, &operation_count) &&
        (db->wal_limit_bytes == 0 ||
         operation_count <= db->wal_limit_bytes / 5);
    if (valid && operation_count > 0) {
        operations = od_calloc(db, operation_count, sizeof(*operations));
        valid = operations != NULL;
    }
    for (uint32_t i = 0; valid && i < operation_count; i++) {
        uint32_t length;
        valid = reader_u32(&reader, &length) &&
                length > 0 && length <= MAX_SQL_STATEMENT;
        if (valid) {
            operations[i] = od_malloc(db, (size_t)length + 1);
            valid = operations[i] != NULL &&
                    reader_take(&reader,
                                (unsigned char *)operations[i],
                                length);
            if (valid) {
                operations[i][length] = '\0';
            }
        }
    }
    valid = valid && reader.remaining == 0;
    uint8_t checksum_bytes[4];
    if (valid) {
        valid = od_file_read(db, file, checksum_bytes,
                             sizeof(checksum_bytes)) ==
                sizeof(checksum_bytes);
    }
    if (!od_file_close(db, file)) {
        valid = false;
    }
    if (valid) {
        uint32_t stored_checksum =
            (uint32_t)checksum_bytes[0] |
            ((uint32_t)checksum_bytes[1] << 8) |
            ((uint32_t)checksum_bytes[2] << 16) |
            ((uint32_t)checksum_bytes[3] << 24);
        valid = stored_checksum == reader.checksum;
    }
    if (!valid) {
        od_set_error(db, OD_ERROR_RECOVERY,
                     "WAL checksum or structure is invalid.");
        for (uint32_t i = 0; i < operation_count; i++) {
            od_free(db, operations == NULL ? NULL : operations[i],
                    operations == NULL || operations[i] == NULL ? 0 :
                        strlen(operations[i]) + 1);
        }
        od_free(db, operations,
                (size_t)operation_count * sizeof(*operations));
        return false;
    }

    bool recovered = true;
    if (committed && target_generation > db->generation) {
        db->suppress_save = true;
        for (uint32_t i = 0; recovered && i < operation_count; i++) {
            recovered = execute_core(db, operations[i]);
        }
        db->suppress_save = false;
        if (recovered) {
            db->generation = target_generation;
            recovered = db_save(db);
        }
        if (recovered) {
            printf("[Recovery] Replayed %" PRIu32
                   " WAL operation(s).\n", operation_count);
        }
    }
    for (uint32_t i = 0; i < operation_count; i++) {
        od_free(db, operations[i], operations[i] == NULL ? 0 :
                    strlen(operations[i]) + 1);
    }
    od_free(db, operations,
            (size_t)operation_count * sizeof(*operations));
    if (!recovered) {
        od_set_error(db, OD_ERROR_RECOVERY,
                     "Committed WAL could not be replayed.");
        return false;
    }
    if (!od_file_remove(db, wal_path)) {
        od_set_error(db, OD_ERROR_RECOVERY,
                     "Unable to remove recovered WAL.");
        return false;
    }
    db->wal_bytes = 0;
    return db_sync_directory(db, wal_path);
}

bool execute_transactional_statement(Database *db, const char *sql) {
    if (db->transaction == NULL) {
        return execute_core(db, sql);
    }

    Lexer lexer;
    lexer_init(&lexer, sql);
    bool is_mutation =
        lexer.current.type == TOKEN_IDENTIFIER &&
        (token_equals(lexer.current.start, lexer.current.length, "CREATE") ||
         token_equals(lexer.current.start, lexer.current.length, "INSERT") ||
         token_equals(lexer.current.start, lexer.current.length, "UPDATE") ||
         token_equals(lexer.current.start, lexer.current.length, "DELETE"));
    bool transaction_owner = transaction_owned_by_current(db->transaction);
    if (!is_mutation) {
        Database *read_database =
            transaction_owner ? &db->transaction->working : db;
        return execute_core(read_database, sql);
    }
    if (!transaction_owner) {
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Another thread owns the active write transaction.");
        return false;
    }

    Transaction *transaction = db->transaction;
    size_t previous_count = transaction->operation_count;
    if (!transaction_queue_operation(transaction, sql) ||
        !transaction_write_wal(db, false) ||
        !execute_core(&transaction->working, sql)) {
        while (transaction->operation_count > previous_count) {
            size_t index = --transaction->operation_count;
            od_free(transaction->owner, transaction->operations[index],
                    strlen(transaction->operations[index]) + 1);
        }
        od_set_error(db, OD_ERROR_TRANSACTION,
                     "Statement failed; transaction was rolled back.");
        transaction_rollback(db);
        return false;
    }
    return true;
}

bool execute_statement_unlocked(Database *db, const char *sql) {
    Lexer lexer;
    lexer_init(&lexer, sql);
    if (lexer.current.type != TOKEN_IDENTIFIER) {
        return execute_transactional_statement(db, sql);
    }

    if (token_equals(lexer.current.start, lexer.current.length, "VACUUM")) {
        lexer_next(&lexer);
        lexer_accept_type(&lexer, TOKEN_SEMICOLON);
        if (lexer.current.type != TOKEN_END) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Malformed VACUUM statement.");
            return false;
        }
        return opendata_vacuum(db);
    }
    if (token_equals(lexer.current.start, lexer.current.length, "BEGIN")) {
        lexer_next(&lexer);
        if (!lexer_accept_keyword(&lexer, "TRANSACTION")) {
            (void)lexer_accept_keyword(&lexer, "WORK");
        }
        lexer_accept_type(&lexer, TOKEN_SEMICOLON);
        if (lexer.current.type != TOKEN_END) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Malformed BEGIN statement.");
            return false;
        }
        return transaction_begin(db);
    }
    if (token_equals(lexer.current.start, lexer.current.length, "COMMIT") ||
        token_equals(lexer.current.start, lexer.current.length, "END")) {
        lexer_next(&lexer);
        lexer_accept_keyword(&lexer, "TRANSACTION");
        lexer_accept_type(&lexer, TOKEN_SEMICOLON);
        if (lexer.current.type != TOKEN_END) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Malformed COMMIT statement.");
            return false;
        }
        return transaction_commit(db);
    }
    if (token_equals(lexer.current.start, lexer.current.length, "ROLLBACK")) {
        lexer_next(&lexer);
        if (lexer_accept_keyword(&lexer, "TO")) {
            lexer_accept_keyword(&lexer, "SAVEPOINT");
            char name[MAX_IDENT_LEN];
            char error[256];
            if (!token_to_identifier(&lexer.current, name, error, sizeof(error))) {
                od_set_error(db, OD_ERROR_INVALID_ARGUMENT, error);
                return false;
            }
            lexer_next(&lexer);
            lexer_accept_type(&lexer, TOKEN_SEMICOLON);
            if (lexer.current.type != TOKEN_END) {
                od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                             "Malformed ROLLBACK TO statement.");
                return false;
            }
            return savepoint_rollback(db, name);
        }
        lexer_accept_type(&lexer, TOKEN_SEMICOLON);
        if (lexer.current.type != TOKEN_END) {
                od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                             "Malformed ROLLBACK statement.");
            return false;
        }
        return transaction_rollback(db);
    }
    if (token_equals(lexer.current.start, lexer.current.length, "SAVEPOINT")) {
        lexer_next(&lexer);
        char name[MAX_IDENT_LEN];
        char error[256];
        if (!token_to_identifier(&lexer.current, name, error, sizeof(error))) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT, error);
            return false;
        }
        lexer_next(&lexer);
        lexer_accept_type(&lexer, TOKEN_SEMICOLON);
        if (lexer.current.type != TOKEN_END) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Malformed SAVEPOINT statement.");
            return false;
        }
        return savepoint_create(db, name);
    }
    if (token_equals(lexer.current.start, lexer.current.length, "RELEASE")) {
        lexer_next(&lexer);
        lexer_accept_keyword(&lexer, "SAVEPOINT");
        char name[MAX_IDENT_LEN];
        char error[256];
        if (!token_to_identifier(&lexer.current, name, error, sizeof(error))) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT, error);
            return false;
        }
        lexer_next(&lexer);
        lexer_accept_type(&lexer, TOKEN_SEMICOLON);
        if (lexer.current.type != TOKEN_END) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Malformed RELEASE statement.");
            return false;
        }
        return savepoint_release(db, name);
    }
    return execute_transactional_statement(db, sql);
}

bool opendata_execute(Database *db, const char *sql) {
    if (db == NULL) {
        return false;
    }
    if (!db->synchronization_initialized || sql == NULL) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Database is not open or SQL is required.");
        return false;
    }
    Lexer lexer;
    lexer_init(&lexer, sql);
    bool read_only =
        lexer.current.type == TOKEN_IDENTIFIER &&
        token_equals(lexer.current.start, lexer.current.length, "SELECT");
    if (!read_only && db->open_flags & 3u) {
        od_set_error(db, OD_ERROR_READONLY,
                     "Mutation rejected on a read-only database.");
        return false;
    }
    if (read_only) {
        if (!db_read_lock(db)) {
            od_set_error(db, OD_ERROR_LOCKED,
                         "Unable to acquire database read lock.");
            return false;
        }
        bool ok = execute_statement_unlocked(db, sql);
        db_unlock_read(db);
        return ok;
    }
    if (!db_write_lock(db)) {
        od_set_error(db, OD_ERROR_LOCKED,
                     "Unable to acquire database write lock.");
        return false;
    }
    bool ok = execute_statement_unlocked(db, sql);
    db_unlock_write(db);
    return ok;
}

static void statement_release_result(OpenDataStatement *statement) {
    if (statement->result_cells != NULL) {
        size_t cells = (size_t)statement->result_row_count *
                       statement->result_column_count;
        for (size_t i = 0; i < cells; i++) {
            cell_release(statement->db, &statement->result_cells[i]);
        }
        od_free(statement->db, statement->result_cells,
                cells * sizeof(*statement->result_cells));
    }
    statement->result_cells = NULL;
    statement->result_row_count = 0;
    statement->result_row = 0;
}

OpenDataStatement *opendata_prepare(Database *db, const char *sql) {
    if (db == NULL) {
        return NULL;
    }
    if (!db->synchronization_initialized ||
        sql == NULL || strlen(sql) >= MAX_BUFFER_SIZE) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid or overlong prepared SQL.");
        return NULL;
    }
    uint32_t count = 0;
    Lexer scanner;
    lexer_init(&scanner, sql);
    bool is_create =
        scanner.current.type == TOKEN_IDENTIFIER &&
        token_equals(scanner.current.start, scanner.current.length, "CREATE");
    while (scanner.current.type != TOKEN_END) {
        if (scanner.current.type == TOKEN_INVALID) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Invalid token in prepared SQL.");
            return NULL;
        }
        if (scanner.current.type == TOKEN_PARAMETER) {
            count++;
        }
        if (count > MAX_COLUMNS) {
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Too many statement parameters.");
            return NULL;
        }
        lexer_next(&scanner);
    }
    OpenDataStatement *statement = od_calloc(db, 1, sizeof(*statement));
    if (statement == NULL) return NULL;
    statement->db = db;
    statement->parameter_count = count;
    statement->sql = od_malloc(db, strlen(sql) + 1);
    statement->parameters =
        count == 0 ? NULL :
        od_calloc(db, count, sizeof(*statement->parameters));
    statement->bound =
        count == 0 ? NULL :
        od_calloc(db, count, sizeof(*statement->bound));
    statement->parameter_types =
        count == 0 ? NULL :
        od_malloc(db, count * sizeof(*statement->parameter_types));
    statement->parameter_strict =
        count == 0 ? NULL :
        od_calloc(db, count, sizeof(*statement->parameter_strict));
    if (statement->sql == NULL ||
        (count > 0 &&
         (statement->parameters == NULL || statement->bound == NULL ||
          statement->parameter_types == NULL ||
          statement->parameter_strict == NULL))) {
        opendata_finalize(statement);
        return NULL;
    }
    strcpy(statement->sql, sql);
    for (uint32_t i = 0; i < count; i++) {
        statement->parameter_types[i] = COL_TYPE_ANY;
    }
    if (!db_read_lock(db)) {
        od_set_error(db, OD_ERROR_LOCKED,
                     "Unable to acquire database read lock.");
        opendata_finalize(statement);
        return NULL;
    }
    if (is_create && count != 0) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "CREATE statements do not accept parameters.");
    }
    bool valid = is_create && count == 0 ? true :
        (!is_create && execute_core_with_context(db, sql, statement, true));
    db_unlock_read(db);
    if (!valid) {
        opendata_finalize(statement);
        return NULL;
    }
    return statement;
}

static bool statement_bind(OpenDataStatement *statement,
                           uint32_t parameter,
                           OpenDataValueType type) {
    if (statement == NULL || parameter == 0 ||
        parameter > statement->parameter_count) {
        if (statement != NULL) {
            od_set_error(statement->db, OD_ERROR_INVALID_ARGUMENT,
                         "Invalid statement parameter.");
        }
        return false;
    }
    if (statement->started) {
        od_set_error(statement->db, OD_ERROR_INVALID_ARGUMENT,
                     "Reset the statement before rebinding it.");
        return false;
    }
    ColumnType expected = statement->parameter_types[parameter - 1];
    bool compatible = !statement->parameter_strict[parameter - 1] ||
                      type == OPENDATA_VALUE_NULL ||
                      expected == COL_TYPE_ANY ||
                      (expected == COL_TYPE_INT &&
                       type == OPENDATA_VALUE_INTEGER) ||
                      (expected == COL_TYPE_REAL &&
                       type == OPENDATA_VALUE_REAL) ||
                      (expected == COL_TYPE_TEXT &&
                       type == OPENDATA_VALUE_TEXT) ||
                      (expected == COL_TYPE_BLOB &&
                       type == OPENDATA_VALUE_BLOB) ||
                      (expected == COL_TYPE_JSON &&
                       type == OPENDATA_VALUE_TEXT) ||
                      (expected == COL_TYPE_JSONB &&
                       type == OPENDATA_VALUE_BLOB);
    if (!compatible) {
        od_set_error(statement->db, OD_ERROR_CONSTRAINT,
                     "Parameter type does not match the target column.");
        return false;
    }
    statement->bound[parameter - 1] = true;
    cell_release(statement->db,
                 (CellValue *)&statement->parameters[parameter - 1]);
    memset(&statement->parameters[parameter - 1], 0,
           sizeof(*statement->parameters));
    statement->parameters[parameter - 1].type = type;
    statement->done = false;
    return true;
}

bool opendata_bind_null(OpenDataStatement *statement, uint32_t parameter) {
    return statement_bind(statement, parameter, OPENDATA_VALUE_NULL);
}

bool opendata_bind_integer(OpenDataStatement *statement, uint32_t parameter,
                           int64_t value) {
    if (value < INT32_MIN || value > INT32_MAX ||
        !statement_bind(statement, parameter, OPENDATA_VALUE_INTEGER)) {
        if (statement != NULL) {
            od_set_error(statement->db, OD_ERROR_INVALID_ARGUMENT,
                         "Integer parameter is outside the supported range.");
        }
        return false;
    }
    statement->parameters[parameter - 1].data.int_val = (int32_t)value;
    return true;
}

bool opendata_bind_double(OpenDataStatement *statement, uint32_t parameter,
                          double value) {
    if (!statement_bind(statement, parameter, OPENDATA_VALUE_REAL)) {
        return false;
    }
    statement->parameters[parameter - 1].data.real_val = value;
    return true;
}

bool opendata_bind_text(OpenDataStatement *statement, uint32_t parameter,
                        const char *value) {
    if (value == NULL || strlen(value) > MAX_VALUE_LEN ||
        !statement_bind(statement, parameter, OPENDATA_VALUE_TEXT)) {
        if (statement != NULL) {
            od_set_error(statement->db, OD_ERROR_INVALID_ARGUMENT,
                         "Invalid text parameter.");
        }
        return false;
    }
    OpenDataValue *bound = &statement->parameters[parameter - 1];
    CellValue owned = {0};
    if (!cell_set_bytes(statement->db, &owned, VALUE_TEXT,
                        value, strlen(value))) {
        statement->bound[parameter - 1] = false;
        return false;
    }
    bound->length = owned.length;
    bound->data.text_val = owned.data.text_val;
    return true;
}

bool opendata_bind_blob(OpenDataStatement *statement, uint32_t parameter,
                        const unsigned char *value, size_t length) {
    if (value == NULL || length > MAX_VALUE_LEN ||
        !statement_bind(statement, parameter, OPENDATA_VALUE_BLOB)) {
        if (statement != NULL) {
            od_set_error(statement->db, OD_ERROR_INVALID_ARGUMENT,
                         "Invalid BLOB parameter.");
        }
        return false;
    }
    OpenDataValue *bound = &statement->parameters[parameter - 1];
    CellValue owned = {0};
    if (!cell_set_bytes(statement->db, &owned, VALUE_BLOB, value, length)) {
        statement->bound[parameter - 1] = false;
        return false;
    }
    bound->length = owned.length;
    bound->data.blob_val = owned.data.blob_val;
    return true;
}

OpenDataStep opendata_step(OpenDataStatement *statement) {
    if (statement == NULL) return OPENDATA_STEP_ERROR;
    if (statement->done) {
        return OPENDATA_STEP_DONE;
    }
    if (statement->started) {
        if (statement->result_row + 1 < statement->result_row_count) {
            statement->result_row++;
            return OPENDATA_STEP_ROW;
        }
        statement->done = true;
        return OPENDATA_STEP_DONE;
    }
    for (uint32_t i = 0; i < statement->parameter_count; i++) {
        if (!statement->bound[i]) {
            od_set_error(statement->db, OD_ERROR_CONSTRAINT,
                         "Statement contains an unbound parameter.");
            return OPENDATA_STEP_ERROR;
        }
    }
    if (statement->db->transaction != NULL) {
        od_set_error(statement->db, OD_ERROR_INVALID_ARGUMENT,
                     "Prepared statements cannot execute inside a transaction.");
        return OPENDATA_STEP_ERROR;
    }
    Lexer lexer;
    lexer_init(&lexer, statement->sql);
    bool read_only =
        lexer.current.type == TOKEN_IDENTIFIER &&
        token_equals(lexer.current.start, lexer.current.length, "SELECT");
    if (!read_only && statement->db->open_flags & 3u) {
        od_set_error(statement->db, OD_ERROR_READONLY,
                     "Mutation rejected on a read-only database.");
        return OPENDATA_STEP_ERROR;
    }
    bool locked = read_only ? db_read_lock(statement->db) :
                              db_write_lock(statement->db);
    if (!locked) {
        od_set_error(statement->db, OD_ERROR_LOCKED,
                     "Unable to acquire database lock.");
        return OPENDATA_STEP_ERROR;
    }
    bool ok = execute_core_with_context(statement->db, statement->sql,
                                        statement, false);
    if (read_only) db_unlock_read(statement->db);
    else db_unlock_write(statement->db);
    if (!ok) {
        statement_release_result(statement);
        statement->started = true;
        statement->done = true;
        return OPENDATA_STEP_ERROR;
    }
    statement->started = true;
    statement->returns_rows = read_only;
    if (statement->result_row_count == 0) {
        statement->done = true;
        return OPENDATA_STEP_DONE;
    }
    statement->result_row = 0;
    return OPENDATA_STEP_ROW;
}

void opendata_reset(OpenDataStatement *statement) {
    if (statement == NULL) return;
    statement_release_result(statement);
    statement->started = false;
    statement->done = false;
    statement->returns_rows = false;
}

void opendata_finalize(OpenDataStatement *statement) {
    if (statement == NULL) return;
    Database *db = statement->db;
    statement_release_result(statement);
    od_free(db, statement->sql,
            statement->sql == NULL ? 0 : strlen(statement->sql) + 1);
    for (uint32_t i = 0; i < statement->parameter_count; i++) {
        cell_release(db, (CellValue *)&statement->parameters[i]);
    }
    od_free(db, statement->parameters,
            statement->parameter_count *
                sizeof(*statement->parameters));
    od_free(db, statement->bound,
            statement->parameter_count * sizeof(*statement->bound));
    od_free(db, statement->parameter_types,
            statement->parameter_count * sizeof(*statement->parameter_types));
    od_free(db, statement->parameter_strict,
            statement->parameter_count * sizeof(*statement->parameter_strict));
    od_free(db, statement, sizeof(*statement));
}

static const CellValue *statement_column(OpenDataStatement *statement,
                                         uint32_t column) {
    if (statement == NULL) return NULL;
    if (!statement->started || statement->done ||
        !statement->returns_rows ||
        column >= statement->result_column_count ||
        statement->result_row >= statement->result_row_count) {
        od_set_error(statement->db, OD_ERROR_INVALID_ARGUMENT,
                     "Statement column is unavailable.");
        return NULL;
    }
    return &statement->result_cells[
        (size_t)statement->result_row *
            statement->result_column_count + column];
}

uint32_t opendata_column_count(const OpenDataStatement *statement) {
    return statement == NULL ? 0 : statement->result_column_count;
}

const char *opendata_column_name(const OpenDataStatement *statement,
                                 uint32_t column) {
    if (statement == NULL ||
        column >= statement->result_column_count) {
        return NULL;
    }
    return statement->result_names[column];
}

OpenDataValueType opendata_column_type(const OpenDataStatement *statement,
                                      uint32_t column) {
    const CellValue *value =
        statement_column((OpenDataStatement *)statement, column);
    return value == NULL ? OPENDATA_VALUE_NULL :
        (OpenDataValueType)value->type;
}

int64_t opendata_column_int64(const OpenDataStatement *statement,
                              uint32_t column) {
    const CellValue *value =
        statement_column((OpenDataStatement *)statement, column);
    if (value == NULL || value->type != VALUE_INTEGER) return 0;
    return value->data.int_val;
}

double opendata_column_double(const OpenDataStatement *statement,
                              uint32_t column) {
    const CellValue *value =
        statement_column((OpenDataStatement *)statement, column);
    if (value == NULL || value->type != VALUE_REAL) return 0.0;
    return value->data.real_val;
}

const char *opendata_column_text(const OpenDataStatement *statement,
                                 uint32_t column) {
    const CellValue *value =
        statement_column((OpenDataStatement *)statement, column);
    if (value == NULL ||
        (value->type != VALUE_TEXT && value->type != VALUE_JSON)) {
        return NULL;
    }
    return value->data.text_val;
}

size_t opendata_column_text_length(const OpenDataStatement *statement,
                                   uint32_t column) {
    const CellValue *value =
        statement_column((OpenDataStatement *)statement, column);
    if (value == NULL ||
        (value->type != VALUE_TEXT && value->type != VALUE_JSON)) {
        return 0;
    }
    return value->length;
}

const void *opendata_column_blob(const OpenDataStatement *statement,
                                 uint32_t column) {
    const CellValue *value =
        statement_column((OpenDataStatement *)statement, column);
    if (value == NULL ||
        (value->type != VALUE_BLOB && value->type != VALUE_JSONB)) {
        return NULL;
    }
    return value->data.blob_val;
}

size_t opendata_column_bytes(const OpenDataStatement *statement,
                             uint32_t column) {
    const CellValue *value =
        statement_column((OpenDataStatement *)statement, column);
    return value == NULL ? 0 : value->length;
}

static bool bulk_write_literal(char *output, size_t output_capacity,
                               const OpenDataValue *value,
                               size_t *written) {
    if (output == NULL || value == NULL || written == NULL ||
        ((value->type == OPENDATA_VALUE_TEXT ||
          value->type == OPENDATA_VALUE_JSON ||
          value->type == OPENDATA_VALUE_BLOB ||
          value->type == OPENDATA_VALUE_JSONB) &&
         (value->length > MAX_VALUE_LEN ||
          (value->type == OPENDATA_VALUE_TEXT ||
           value->type == OPENDATA_VALUE_JSON ?
           value->data.text_val == NULL :
           value->data.blob_val == NULL)))) {
        return false;
    }
    switch (value->type) {
        case OPENDATA_VALUE_NULL:
            if (output_capacity < 5) return false;
            memcpy(output, "NULL", 5);
            *written = 4;
            return true;
        case OPENDATA_VALUE_INTEGER: {
            int length = snprintf(output, output_capacity, "%" PRId32,
                                  value->data.int_val);
            if (length < 0 || (size_t)length >= output_capacity) return false;
            *written = (size_t)length;
            return true;
        }
        case OPENDATA_VALUE_REAL: {
            int length = snprintf(output, output_capacity, "%.17g",
                                  value->data.real_val);
            if (length < 0 || (size_t)length >= output_capacity) return false;
            *written = (size_t)length;
            return true;
        }
        case OPENDATA_VALUE_TEXT:
        case OPENDATA_VALUE_JSON: {
            char *cursor = output;
            if (output_capacity < (size_t)value->length * 2 + 3) return false;
            *cursor++ = '\'';
            for (uint32_t i = 0; i < value->length; i++) {
                char ch = value->data.text_val[i];
                *cursor++ = ch;
                if (ch == '\'') *cursor++ = ch;
            }
            *cursor++ = '\'';
            *cursor = '\0';
            *written = (size_t)(cursor - output);
            return true;
        }
        case OPENDATA_VALUE_BLOB:
        case OPENDATA_VALUE_JSONB: {
            if (output_capacity < (size_t)value->length * 2 + 4) return false;
            char *cursor = output;
            *cursor++ = 'X';
            *cursor++ = '\'';
            for (uint16_t i = 0; i < value->length; i++) {
                cursor += snprintf(cursor, 3, "%02X",
                                   value->data.blob_val[i]);
            }
            *cursor++ = '\'';
            *cursor = '\0';
            *written = (size_t)(cursor - output);
            return true;
        }
    }
    return false;
}

bool opendata_insert_many(Database *db,
                          const char *table,
                          const OpenDataValue *rows,
                          uint32_t row_count,
                          uint32_t column_count) {
    if (db == NULL || table == NULL || rows == NULL ||
        !is_identifier(table) ||
        row_count == 0 || column_count == 0 ||
        row_count > UINT32_MAX / column_count ||
        !transaction_begin(db)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid bulk insert arguments.");
        return false;
    }
    for (uint32_t row = 0; row < row_count; row++) {
        size_t sql_capacity = 128;
        for (uint32_t column = 0; column < column_count; column++) {
            const OpenDataValue *value =
                &rows[(size_t)row * column_count + column];
            if ((value->type == OPENDATA_VALUE_TEXT ||
                 value->type == OPENDATA_VALUE_JSON) &&
                value->data.text_val == NULL) {
                transaction_rollback(db);
                return false;
            }
            if (value->length > MAX_VALUE_LEN) {
                transaction_rollback(db);
                return false;
            }
            if ((size_t)value->length > (SIZE_MAX - sql_capacity) / 2) {
                transaction_rollback(db);
                return false;
            }
            sql_capacity += (size_t)value->length * 2 + 64;
        }
        char *sql = od_malloc(db, sql_capacity);
        if (sql == NULL) {
            transaction_rollback(db);
            return false;
        }
        int used = snprintf(sql, sql_capacity, "INSERT INTO %s VALUES (", table);
        bool ok = used > 0 && (size_t)used < sql_capacity;
        for (uint32_t column = 0; ok && column < column_count; column++) {
            size_t length = 0;
            if (!bulk_write_literal(
                    sql + used, sql_capacity - (size_t)used,
                    &rows[(size_t)row * column_count + column], &length)) {
                ok = false;
            }
            if (ok) {
                memmove(sql + used + (column == 0 ? 0 : 1),
                        sql + used, length + 1);
                if (column != 0) sql[used] = ',';
                used += (int)length + (column == 0 ? 0 : 1);
            }
        }
        if (!ok || (size_t)used + 2 >= sql_capacity ||
            snprintf(sql + used, sql_capacity - (size_t)used, ");") != 2 ||
            !opendata_execute(db, sql)) {
            od_free(db, sql, sql_capacity);
            transaction_rollback(db);
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Bulk insert value could not be encoded.");
            return false;
        }
        od_free(db, sql, sql_capacity);
    }
    return transaction_commit(db);
}

bool opendata_delete_many(Database *db,
                          const char *table,
                          const char *column,
                          const OpenDataValue *values,
                          uint32_t value_count) {
    if (db == NULL || table == NULL || column == NULL ||
        values == NULL || value_count == 0 ||
        !is_identifier(table) || !is_identifier(column) ||
        !transaction_begin(db)) {
        od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                     "Invalid bulk delete arguments.");
        return false;
    }
    for (uint32_t i = 0; i < value_count; i++) {
        if (values[i].length > MAX_VALUE_LEN) {
            transaction_rollback(db);
            return false;
        }
        size_t sql_capacity = (size_t)values[i].length * 2 + 256;
        char *sql = od_malloc(db, sql_capacity);
        if (sql == NULL) {
            transaction_rollback(db);
            return false;
        }
        size_t length = 0;
        if (!bulk_write_literal(
                sql, sql_capacity, &values[i], &length)) {
            od_free(db, sql, sql_capacity);
            transaction_rollback(db);
            od_set_error(db, OD_ERROR_INVALID_ARGUMENT,
                         "Bulk delete value could not be encoded.");
            return false;
        }
        size_t statement_capacity =
            strlen(table) + strlen(column) + sql_capacity + 32;
        char *statement = od_malloc(db, statement_capacity);
        if (statement == NULL) {
            od_free(db, sql, sql_capacity);
            transaction_rollback(db);
            return false;
        }
        int written = snprintf(statement, statement_capacity,
                               "DELETE FROM %s WHERE %s = %s;",
                               table, column, sql);
        if (written < 0 ||
            (size_t)written >= statement_capacity) {
            od_free(db, statement, statement_capacity);
            od_free(db, sql, sql_capacity);
            transaction_rollback(db);
            return false;
        }
        if (!opendata_execute(db, statement)) {
            od_free(db, statement, statement_capacity);
            od_free(db, sql, sql_capacity);
            transaction_rollback(db);
            return false;
        }
        od_free(db, statement, statement_capacity);
        od_free(db, sql, sql_capacity);
    }
    return transaction_commit(db);
}

bool execute_statement(Database *db, const char *sql) {
    return opendata_execute(db, sql);
}






