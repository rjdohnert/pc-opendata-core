#include "json.h"
/* Module section */
void json_skip_space(JsonParser *parser) {
    while (parser->position < parser->length &&
           isspace((unsigned char)parser->text[parser->position])) {
        parser->position++;
    }
}


bool json_parse_string(JsonParser *parser) {
    if (parser->position >= parser->length ||
        parser->text[parser->position] != '"') {
        return false;
    }
    parser->position++;
    while (parser->position < parser->length) {
        unsigned char ch =
            (unsigned char)parser->text[parser->position++];
        if (ch == '"') {
            return true;
        }
        if (ch < 0x20) {
            return false;
        }
        if (ch == '\\') {
            if (parser->position >= parser->length) {
                return false;
            }
            ch = (unsigned char)parser->text[parser->position++];
            if (strchr("\"\\/bfnrt", ch) != NULL) {
                continue;
            }
            if (ch != 'u' || parser->length - parser->position < 4) {
                return false;
            }
            for (int i = 0; i < 4; i++) {
                if (!isxdigit((unsigned char)
                    parser->text[parser->position + i])) {
                    return false;
                }
            }
            parser->position += 4;
        }
    }
    return false;
}

bool json_match(JsonParser *parser, const char *word) {
    size_t length = strlen(word);
    if (length > parser->length - parser->position ||
        memcmp(parser->text + parser->position, word, length) != 0) {
        return false;
    }
    parser->position += length;
    return true;
}

bool json_parse_number(JsonParser *parser) {
    size_t start = parser->position;
    if (parser->text[parser->position] == '-') {
        parser->position++;
    }
    if (parser->position >= parser->length) {
        return false;
    }
    if (parser->text[parser->position] == '0') {
        parser->position++;
    } else if (parser->text[parser->position] >= '1' &&
               parser->text[parser->position] <= '9') {
        do {
            parser->position++;
        } while (parser->position < parser->length &&
                 isdigit((unsigned char)parser->text[parser->position]));
    } else {
        return false;
    }
    if (parser->position < parser->length &&
        parser->text[parser->position] == '.') {
        parser->position++;
        size_t fraction = parser->position;
        while (parser->position < parser->length &&
               isdigit((unsigned char)parser->text[parser->position])) {
            parser->position++;
        }
        if (parser->position == fraction) {
            return false;
        }
    }
    if (parser->position < parser->length &&
        (parser->text[parser->position] == 'e' ||
         parser->text[parser->position] == 'E')) {
        parser->position++;
        if (parser->position < parser->length &&
            (parser->text[parser->position] == '+' ||
             parser->text[parser->position] == '-')) {
            parser->position++;
        }
        size_t exponent = parser->position;
        while (parser->position < parser->length &&
               isdigit((unsigned char)parser->text[parser->position])) {
            parser->position++;
        }
        if (parser->position == exponent) {
            return false;
        }
    }
    return parser->position > start;
}

bool json_parse_value(JsonParser *parser) {
    json_skip_space(parser);
    if (parser->position >= parser->length) {
        return false;
    }
    char ch = parser->text[parser->position];
    if (ch == '"') {
        return json_parse_string(parser);
    }
    if (ch == 'n') {
        return json_match(parser, "null");
    }
    if (ch == 't') {
        return json_match(parser, "true");
    }
    if (ch == 'f') {
        return json_match(parser, "false");
    }
    if (ch == '-' || isdigit((unsigned char)ch)) {
        return json_parse_number(parser);
    }
    if (ch == '[') {
        parser->position++;
        json_skip_space(parser);
        if (parser->position < parser->length &&
            parser->text[parser->position] == ']') {
            parser->position++;
            return true;
        }
        for (;;) {
            if (!json_parse_value(parser)) {
                return false;
            }
            json_skip_space(parser);
            if (parser->position >= parser->length) {
                return false;
            }
            ch = parser->text[parser->position++];
            if (ch == ']') {
                return true;
            }
            if (ch != ',') {
                return false;
            }
        }
    }
    if (ch == '{') {
        parser->position++;
        json_skip_space(parser);
        if (parser->position < parser->length &&
            parser->text[parser->position] == '}') {
            parser->position++;
            return true;
        }
        for (;;) {
            json_skip_space(parser);
            if (!json_parse_string(parser)) {
                return false;
            }
            json_skip_space(parser);
            if (parser->position >= parser->length ||
                parser->text[parser->position++] != ':') {
                return false;
            }
            if (!json_parse_value(parser)) {
                return false;
            }
            json_skip_space(parser);
            if (parser->position >= parser->length) {
                return false;
            }
            ch = parser->text[parser->position++];
            if (ch == '}') {
                return true;
            }
            if (ch != ',') {
                return false;
            }
        }
    }
    return false;
}

bool opendata_json_valid(const char *json) {
    if (json == NULL) {
        return false;
    }
    JsonParser parser = {json, strlen(json), 0};
    if (!json_parse_value(&parser)) {
        return false;
    }
    json_skip_space(&parser);
    return parser.position == parser.length;
}

bool json_key_equals(const char *quoted, size_t length,
                            const char *key, size_t key_length) {
    return length >= 2 && length - 2 == key_length &&
           memcmp(quoted + 1, key, key_length) == 0;
}

bool json_path_from(const char *json,
                           size_t start,
                           const char *path,
                           const char **out_start,
                           const char **out_end) {
    JsonParser value = {json, strlen(json), start};
    json_skip_space(&value);
    size_t value_start = value.position;
    JsonParser parsed = value;
    if (!json_parse_value(&parsed)) {
        return false;
    }
    if (*path == '\0') {
        *out_start = json + value_start;
        *out_end = json + parsed.position;
        return true;
    }

    if (*path == '.') {
        const char *key = ++path;
        while (*path != '\0' && *path != '.' && *path != '[') {
            path++;
        }
        JsonParser object = {json, strlen(json), value_start};
        if (object.text[object.position++] != '{') {
            return false;
        }
        json_skip_space(&object);
        if (object.text[object.position] == '}') {
            return false;
        }
        for (;;) {
            size_t key_start = object.position;
            if (!json_parse_string(&object)) {
                return false;
            }
            bool matched = json_key_equals(json + key_start,
                                           object.position - key_start,
                                           key, (size_t)(path - key));
            json_skip_space(&object);
            if (object.position >= object.length ||
                object.text[object.position++] != ':') {
                return false;
            }
            json_skip_space(&object);
            size_t child_start = object.position;
            if (!json_parse_value(&object)) {
                return false;
            }
            if (matched) {
                return json_path_from(json, child_start, path,
                                      out_start, out_end);
            }
            json_skip_space(&object);
            if (object.text[object.position] == '}') {
                return false;
            }
            if (object.text[object.position++] != ',') {
                return false;
            }
            json_skip_space(&object);
        }
    }

    if (*path == '[') {
        char *end = NULL;
        errno = 0;
        unsigned long wanted = strtoul(path + 1, &end, 10);
        if (errno != 0 || end == path + 1 || *end != ']') {
            return false;
        }
        JsonParser array = {json, strlen(json), value_start};
        if (array.text[array.position++] != '[') {
            return false;
        }
        json_skip_space(&array);
        if (array.text[array.position] == ']') {
            return false;
        }
        unsigned long index = 0;
        for (;;) {
            json_skip_space(&array);
            size_t child_start = array.position;
            if (!json_parse_value(&array)) {
                return false;
            }
            if (index++ == wanted) {
                return json_path_from(json, child_start, end + 1,
                                      out_start, out_end);
            }
            json_skip_space(&array);
            if (array.text[array.position] == ']') {
                return false;
            }
            if (array.text[array.position++] != ',') {
                return false;
            }
        }
    }
    return false;
}

bool opendata_json_extract(const char *json,
                           const char *path,
                           char *output,
                           size_t output_size) {
    if (output == NULL || output_size == 0 || json == NULL ||
        path == NULL || path[0] != '$') {
        return false;
    }
    const char *start = NULL;
    const char *end = NULL;
    if (!json_path_from(json, 0, path + 1, &start, &end)) {
        return false;
    }
    size_t length = (size_t)(end - start);
    if (length >= output_size) {
        return false;
    }
    memcpy(output, start, length);
    output[length] = '\0';
    return true;
}

bool json_walk(JsonParser *parser,
                      uint32_t depth,
                      bool recursive,
                      ODataJsonVisitor visitor,
                      void *context) {
    json_skip_space(parser);
    char container = parser->text[parser->position];
    uint32_t array_index = 0;
    if (container != '{' && container != '[') {
        return true;
    }
    parser->position++;
    json_skip_space(parser);
    char close = container == '{' ? '}' : ']';
    if (parser->text[parser->position] == close) {
        parser->position++;
        return true;
    }
    for (;;) {
        const char *key = NULL;
        size_t key_length = 0;
        json_skip_space(parser);
        if (container == '{') {
            key = parser->text + parser->position + 1;
            size_t key_start = parser->position;
            if (!json_parse_string(parser)) {
                return false;
            }
            key_length = parser->position - key_start - 2;
            json_skip_space(parser);
            if (parser->text[parser->position++] != ':') {
                return false;
            }
            json_skip_space(parser);
        }
        size_t value_start = parser->position;
        JsonParser child = *parser;
        if (!json_parse_value(&child)) {
            return false;
        }
        if (!visitor(key, key_length, array_index,
                     parser->text + value_start,
                     child.position - value_start,
                     depth, context)) {
            return false;
        }
        if (recursive &&
            (parser->text[value_start] == '{' ||
             parser->text[value_start] == '[')) {
            JsonParser nested = {
                parser->text, parser->length, value_start
            };
            if (!json_walk(&nested, depth + 1, true, visitor, context)) {
                return false;
            }
        }
        parser->position = child.position;
        array_index++;
        json_skip_space(parser);
        if (parser->text[parser->position] == close) {
            parser->position++;
            return true;
        }
        if (parser->text[parser->position++] != ',') {
            return false;
        }
    }
}

bool opendata_json_each(const char *json,
                        const char *path,
                        ODataJsonVisitor visitor,
                        void *context) {
    const char *start = NULL;
    const char *end = NULL;
    if (json == NULL || visitor == NULL ||
        !json_path_from(json, 0, path == NULL ? "" : path + 1,
                        &start, &end)) {
        return false;
    }
    JsonParser parser = {start, (size_t)(end - start), 0};
    return json_walk(&parser, 0, false, visitor, context);
}

bool opendata_json_tree(const char *json,
                        const char *path,
                        ODataJsonVisitor visitor,
                        void *context) {
    const char *start = NULL;
    const char *end = NULL;
    if (json == NULL || visitor == NULL ||
        !json_path_from(json, 0, path == NULL ? "" : path + 1,
                        &start, &end)) {
        return false;
    }
    JsonParser parser = {start, (size_t)(end - start), 0};
    return json_walk(&parser, 0, true, visitor, context);
}

bool jsonb_put(JsonBEncoder *encoder, const void *data, size_t length) {
    if (length > encoder->output_size - encoder->output_position) {
        return false;
    }
    memcpy(encoder->output + encoder->output_position, data, length);
    encoder->output_position += length;
    return true;
}

bool jsonb_byte(JsonBEncoder *encoder, unsigned char value) {
    return jsonb_put(encoder, &value, 1);
}

bool jsonb_u16(JsonBEncoder *encoder, uint16_t value) {
    unsigned char bytes[2] = {(unsigned char)value, (unsigned char)(value >> 8)};
    return jsonb_put(encoder, bytes, sizeof(bytes));
}


bool jsonb_encode_string(JsonBEncoder *encoder, JsonParser *parser) {
    size_t start = parser->position;
    if (!json_parse_string(parser)) {
        return false;
    }
    size_t raw_length = parser->position - start - 2;
    return raw_length <= UINT16_MAX &&
           jsonb_byte(encoder, 4) &&
           jsonb_u16(encoder, (uint16_t)raw_length) &&
           jsonb_put(encoder, parser->text + start + 1, raw_length);
}

bool jsonb_value(JsonBEncoder *encoder, JsonParser *parser) {
    json_skip_space(parser);
    if (parser->position >= parser->length) {
        return false;
    }
    char ch = parser->text[parser->position];
    if (ch == '"') {
        return jsonb_encode_string(encoder, parser);
    }
    if (ch == 'n') {
        return json_match(parser, "null") && jsonb_byte(encoder, 0);
    }
    if (ch == 't') {
        return json_match(parser, "true") && jsonb_byte(encoder, 2);
    }
    if (ch == 'f') {
        return json_match(parser, "false") && jsonb_byte(encoder, 1);
    }
    if (ch == '-' || isdigit((unsigned char)ch)) {
        size_t number_start = parser->position;
        if (!json_parse_number(parser)) {
            return false;
        }
        char number[64];
        size_t length = parser->position - number_start;
        if (length >= sizeof(number)) {
            return false;
        }
        memcpy(number, parser->text + number_start, length);
        number[length] = '\0';
        double value = strtod(number, NULL);
        uint64_t bits;
        memcpy(&bits, &value, sizeof(bits));
        unsigned char bytes[8];
        for (size_t i = 0; i < 8; i++) {
            bytes[i] = (unsigned char)(bits >> (i * 8));
        }
        return jsonb_byte(encoder, 3) && jsonb_put(encoder, bytes, 8);
    }
    if (ch == '[') {
        parser->position++;
        size_t count_position = encoder->output_position;
        if (!jsonb_byte(encoder, 5) || !jsonb_u16(encoder, 0)) {
            return false;
        }
        uint16_t count = 0;
        json_skip_space(parser);
        if (parser->text[parser->position] == ']') {
            parser->position++;
            return true;
        }
        for (;;) {
            if (!jsonb_value(encoder, parser)) {
                return false;
            }
            count++;
            json_skip_space(parser);
            char separator = parser->text[parser->position++];
            if (separator == ']') {
                break;
            }
            if (separator != ',') {
                return false;
            }
        }
        encoder->output[count_position + 1] = (unsigned char)count;
        encoder->output[count_position + 2] = (unsigned char)(count >> 8);
        return true;
    }
    if (ch == '{') {
        parser->position++;
        size_t count_position = encoder->output_position;
        if (!jsonb_byte(encoder, 6) || !jsonb_u16(encoder, 0)) {
            return false;
        }
        uint16_t count = 0;
        json_skip_space(parser);
        if (parser->text[parser->position] == '}') {
            parser->position++;
            return true;
        }
        for (;;) {
            if (!jsonb_encode_string(encoder, parser)) {
                return false;
            }
            count++;
            json_skip_space(parser);
            if (parser->text[parser->position++] != ':' ||
                !jsonb_value(encoder, parser)) {
                return false;
            }
            json_skip_space(parser);
            char separator = parser->text[parser->position++];
            if (separator == '}') {
                break;
            }
            if (separator != ',') {
                return false;
            }
        }
        encoder->output[count_position + 1] = (unsigned char)count;
        encoder->output[count_position + 2] = (unsigned char)(count >> 8);
        return true;
    }
    return false;
}

bool opendata_jsonb_encode(const char *json,
                           unsigned char *output,
                           size_t output_size,
                           size_t *output_length) {
    if (json == NULL || output == NULL || output_length == NULL ||
        !opendata_json_valid(json) ||
        output_size < 5) {
        return false;
    }
    memcpy(output, "PODJ", 4);
    output[4] = 1;
    JsonParser parser = {json, strlen(json), 0};
    JsonBEncoder encoder = {&parser, output, output_size, 5};
    if (!jsonb_value(&encoder, &parser) ||
        parser.position != parser.length) {
        *output_length = 0;
        return false;
    }
    *output_length = encoder.output_position;
    return true;
}

bool opendata_json_set(const char *json,
                       const char *path,
                       const char *new_value,
                       char *output,
                       size_t output_size) {
    const char *start = NULL;
    const char *end = NULL;
    if (json == NULL || path == NULL || path[0] != '$' ||
        !opendata_json_valid(new_value) ||
        !json_path_from(json, 0, path + 1,
                        &start, &end)) {
        return false;
    }
    size_t prefix = (size_t)(start - json);
    size_t suffix = strlen(end);
    size_t value_length = strlen(new_value);
    if (prefix > output_size || value_length > output_size - prefix ||
        suffix >= output_size - prefix - value_length) {
        return false;
    }
    memcpy(output, json, prefix);
    memcpy(output + prefix, new_value, value_length);
    memcpy(output + prefix + value_length, end, suffix + 1);
    return true;
}

bool jsonb_append(char *output, size_t output_size, size_t *position,
                         const char *text, size_t length) {
    if (length >= output_size - *position) {
        return false;
    }
    memcpy(output + *position, text, length);
    *position += length;
    return true;
}

bool jsonb_decode_value(JsonBDecoder *decoder,
                               char *output,
                               size_t output_size,
                               size_t *position) {
    if (decoder->position >= decoder->length) {
        return false;
    }
    unsigned char tag = decoder->data[decoder->position++];
    if (tag == 0) {
        return jsonb_append(output, output_size, position, "null", 4);
    }
    if (tag == 1 || tag == 2) {
        return jsonb_append(output, output_size, position,
                            tag == 1 ? "false" : "true",
                            tag == 1 ? 5 : 4);
    }
    if (tag == 3) {
        if (decoder->length - decoder->position < 8) {
            return false;
        }
        uint64_t bits = 0;
        for (size_t i = 0; i < 8; i++) {
            bits |= (uint64_t)decoder->data[decoder->position++] << (i * 8);
        }
        double value;
        memcpy(&value, &bits, sizeof(value));
        char number[64];
        int length = snprintf(number, sizeof(number), "%.17g", value);
        return length > 0 &&
               jsonb_append(output, output_size, position,
                            number, (size_t)length);
    }
    if (tag == 4) {
        if (decoder->length - decoder->position < 2) {
            return false;
        }
        uint16_t length =
            (uint16_t)decoder->data[decoder->position] |
            ((uint16_t)decoder->data[decoder->position + 1] << 8);
        decoder->position += 2;
        if (length > decoder->length - decoder->position ||
            !jsonb_append(output, output_size, position, "\"", 1) ||
            !jsonb_append(output, output_size, position,
                          (const char *)decoder->data + decoder->position,
                          length) ||
            !jsonb_append(output, output_size, position, "\"", 1)) {
            return false;
        }
        decoder->position += length;
        return true;
    }
    if (tag == 5 || tag == 6) {
        bool object = tag == 6;
        if (decoder->length - decoder->position < 2 ||
            !jsonb_append(output, output_size, position,
                          object ? "{" : "[", 1)) {
            return false;
        }
        uint16_t count =
            (uint16_t)decoder->data[decoder->position] |
            ((uint16_t)decoder->data[decoder->position + 1] << 8);
        decoder->position += 2;
        for (uint16_t i = 0; i < count; i++) {
            if (i > 0 &&
                !jsonb_append(output, output_size, position, ",", 1)) {
                return false;
            }
            if (object &&
                (!jsonb_decode_value(decoder, output, output_size, position) ||
                 !jsonb_append(output, output_size, position, ":", 1))) {
                return false;
            }
            if (!jsonb_decode_value(decoder, output, output_size, position)) {
                return false;
            }
        }
        return jsonb_append(output, output_size, position,
                            object ? "}" : "]", 1);
    }
    return false;
}

bool opendata_jsonb_decode(const unsigned char *jsonb,
                           size_t jsonb_length,
                           char *output,
                           size_t output_size) {
    if (jsonb == NULL || output == NULL || output_size == 0 ||
        jsonb_length < 6 || memcmp(jsonb, "PODJ", 4) != 0 ||
        jsonb[4] != 1) {
        return false;
    }
    JsonBDecoder decoder = {jsonb, jsonb_length, 5};
    size_t position = 0;
    if (!jsonb_decode_value(&decoder, output, output_size, &position) ||
        decoder.position != decoder.length) {
        return false;
    }
    output[position] = '\0';
    return true;
}







