#include "fts.h"

/* -------------------------------------------------------------------------- */
static uint32_t fts_hash(const char *text) {
    uint32_t hash = UINT32_C(2166136261);
    while (*text != '\0') {
        hash ^= (unsigned char)*text++;
        hash *= UINT32_C(16777619);
    }
    return hash;
}

bool fts_normalize_token(const char *start, size_t length,
                         char out[MAX_IDENT_LEN]) {
    if (length == 0 || length >= MAX_IDENT_LEN) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        out[i] = isalnum((unsigned char)start[i]) ?
                 (char)tolower((unsigned char)start[i]) : '_';
    }
    out[length] = '\0';
    return true;
}

bool fts_add_term(FtsDocument *document, const char *term,
                  size_t term_length) {
    char normalized[MAX_IDENT_LEN];
    if (!fts_normalize_token(term, term_length, normalized)) {
        return true;
    }
    for (uint32_t i = 0; i < document->term_count; i++) {
        if (strcmp(document->terms[i].token, normalized) == 0) {
            document->terms[i].count++;
            return true;
        }
    }
    TermFrequency *terms = od_realloc(
        document->owner, document->terms,
        (size_t)document->term_count * sizeof(*terms),
        (size_t)(document->term_count + 1) * sizeof(*terms));
    if (terms == NULL) {
        return false;
    }
    document->terms = terms;
    TermFrequency *entry = &document->terms[document->term_count++];
    safe_strncpy(entry->token, normalized, sizeof(entry->token));
    entry->count = 1;
    return true;
}

bool fts_index_document(FtsDocument *document, const char *text) {
    const char *cursor = text;
    while (*cursor != '\0') {
        while (*cursor != '\0' && !isalnum((unsigned char)*cursor)) {
            cursor++;
        }
        const char *start = cursor;
        while (*cursor != '\0' && isalnum((unsigned char)*cursor)) {
            cursor++;
        }
        if (cursor > start &&
            !fts_add_term(document, start, (size_t)(cursor - start))) {
            return false;
        }
    }
    size_t normalized_length = strlen(text) + 1;
    char *normalized = od_malloc(document->owner, normalized_length);
    if (normalized == NULL) {
        return false;
    }
    size_t output = 0;
    cursor = text;
    while (*cursor != '\0') {
        while (*cursor != '\0' && !isalnum((unsigned char)*cursor)) {
            cursor++;
        }
        const char *start = cursor;
        while (*cursor != '\0' && isalnum((unsigned char)*cursor)) {
            cursor++;
        }
        if (cursor > start) {
            if (output > 0) {
                normalized[output++] = ' ';
            }
            for (const char *token = start; token < cursor; token++) {
                normalized[output++] =
                    (char)tolower((unsigned char)*token);
            }
        }
    }
    normalized[output] = '\0';
    od_free(document->owner, document->normalized_text,
            document->normalized_text == NULL ? 0 :
                strlen(document->normalized_text) + 1);
    document->normalized_text = normalized;
    return true;
}

static void fts_clear_postings(FtsIndex *index) {
    for (uint32_t i = 0; i < index->term_count; i++) {
        od_free(index->owner, index->terms[i].postings,
                (size_t)index->terms[i].posting_capacity *
                    sizeof(*index->terms[i].postings));
    }
    od_free(index->owner, index->terms,
            (size_t)index->term_capacity * sizeof(*index->terms));
    od_free(index->owner, index->hash_table,
            (size_t)index->hash_capacity * sizeof(*index->hash_table));
    index->terms = NULL;
    index->hash_table = NULL;
    index->term_count = 0;
    index->term_capacity = 0;
    index->hash_capacity = 0;
}

void fts_destroy_index(FtsIndex *index) {
    if (index == NULL) {
        return;
    }
    for (uint32_t i = 0; i < index->document_count; i++) {
        od_free(index->owner, index->documents[i].terms,
                (size_t)index->documents[i].term_count *
                    sizeof(*index->documents[i].terms));
        od_free(index->owner, index->documents[i].normalized_text,
                index->documents[i].normalized_text == NULL ? 0 :
                    strlen(index->documents[i].normalized_text) + 1);
    }
    fts_clear_postings(index);
    od_free(index->owner, index->documents,
            (size_t)index->document_capacity *
                sizeof(*index->documents));
    od_free(index->owner, index, sizeof(*index));
}

static bool fts_rehash(FtsIndex *index, uint32_t capacity) {
    uint32_t *table =
        od_calloc(index->owner, capacity, sizeof(*table));
    if (table == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < index->term_count; i++) {
        uint32_t slot = fts_hash(index->terms[i].token) % capacity;
        index->terms[i].next = table[slot];
        table[slot] = i + 1;
    }
    od_free(index->owner, index->hash_table,
            (size_t)index->hash_capacity * sizeof(*index->hash_table));
    index->hash_table = table;
    index->hash_capacity = capacity;
    return true;
}

static uint32_t fts_find_term(const FtsIndex *index, const char *token) {
    if (index->hash_capacity == 0) {
        return UINT32_MAX;
    }
    uint32_t entry = index->hash_table[fts_hash(token) % index->hash_capacity];
    while (entry != 0) {
        uint32_t position = entry - 1;
        if (strcmp(index->terms[position].token, token) == 0) {
            return position;
        }
        entry = index->terms[position].next;
    }
    return UINT32_MAX;
}

static bool fts_ensure_term_capacity(FtsIndex *index) {
    if (index->term_count < index->term_capacity) {
        return true;
    }
    uint32_t capacity = index->term_capacity == 0 ?
                        16u : index->term_capacity * 2u;
    if (capacity < index->term_capacity) {
        return false;
    }
    FtsTerm *terms = od_realloc(
        index->owner, index->terms,
        (size_t)index->term_capacity * sizeof(*terms),
        (size_t)capacity * sizeof(*terms));
    if (terms == NULL) {
        return false;
    }
    memset(terms + index->term_capacity, 0,
           (size_t)(capacity - index->term_capacity) * sizeof(*terms));
    index->terms = terms;
    index->term_capacity = capacity;
    return true;
}

static bool fts_append_posting(FtsIndex *index, uint32_t document) {
    FtsDocument *item = &index->documents[document];
    for (uint32_t d = 0; d < item->term_count; d++) {
        uint32_t position = fts_find_term(index, item->terms[d].token);
        if (position == UINT32_MAX) {
            if ((index->hash_capacity == 0 ||
                 index->term_count + 1 > index->hash_capacity * 3u / 4u) &&
                !fts_rehash(index, index->hash_capacity == 0 ?
                            16u : index->hash_capacity * 2u)) {
                return false;
            }
            if (!fts_ensure_term_capacity(index)) {
                return false;
            }
            position = index->term_count++;
            FtsTerm *term = &index->terms[position];
            safe_strncpy(term->token, item->terms[d].token,
                         sizeof(term->token));
            uint32_t slot = fts_hash(term->token) % index->hash_capacity;
            term->next = index->hash_table[slot];
            index->hash_table[slot] = position + 1;
        }
        FtsTerm *term = &index->terms[position];
        if (term->posting_count == term->posting_capacity) {
            uint32_t capacity = term->posting_capacity == 0 ?
                                4u : term->posting_capacity * 2u;
            FtsPosting *postings = od_realloc(
                index->owner, term->postings,
                (size_t)term->posting_capacity * sizeof(*postings),
                (size_t)capacity * sizeof(*postings));
            if (postings == NULL) {
                return false;
            }
            term->postings = postings;
            term->posting_capacity = capacity;
        }
        term->postings[term->posting_count++] =
            (FtsPosting){document, item->terms[d].count};
    }
    return true;
}

bool fts_rebuild_postings(FtsIndex *index) {
    if (index == NULL) {
        return false;
    }
    fts_clear_postings(index);
    for (uint32_t document = 0; document < index->document_count;
         document++) {
        if (!fts_append_posting(index, document)) {
            fts_clear_postings(index);
            return false;
        }
    }
    return true;
}

bool opendata_fts_rebuild(Table *table, uint32_t text_column) {
    if (table == NULL || text_column >= table->column_count) {
        return false;
    }
    FtsIndex *index = od_calloc(table->owner, 1, sizeof(*index));
    if (index == NULL) {
        return false;
    }
    index->owner = table->owner;
    index->text_column = text_column;
    index->document_capacity = table->row_count;
    index->documents = od_calloc(index->owner, table->row_count,
                                 sizeof(*index->documents));
    if (table->row_count > 0 && index->documents == NULL) {
        fts_destroy_index(index);
        return false;
    }
    for (uint32_t row = 0; row < table->row_count; row++) {
        index->document_count = row + 1;
        index->documents[row].owner = index->owner;
        CellValue value;
        if (!table_get_value(table, row, text_column, &value) ||
            (value.type != VALUE_TEXT && value.type != VALUE_JSON)) {
            fts_destroy_index(index);
            return false;
        }
        index->documents[row].row = row;
        if (!fts_index_document(&index->documents[row],
                                value.data.text_val)) {
            fts_destroy_index(index);
            return false;
        }
    }
    if (!fts_rebuild_postings(index)) {
        fts_destroy_index(index);
        return false;
    }
    fts_destroy_index(table->fts_index);
    table->fts_index = index;
    return true;
}

bool fts_index_append(Table *table, uint32_t row) {
    if (table->fts_index == NULL) {
        return opendata_fts_rebuild(table, 0);
    }
    FtsIndex *index = table->fts_index;
    CellValue value;
    if (!table_get_value(table, row, index->text_column, &value) ||
        (value.type != VALUE_TEXT && value.type != VALUE_JSON)) {
        return false;
    }
    if (index->document_count == index->document_capacity) {
        uint32_t capacity = index->document_capacity == 0 ?
                            16u : index->document_capacity * 2u;
        FtsDocument *documents = od_realloc(
            index->owner, index->documents,
            (size_t)index->document_capacity * sizeof(*documents),
            (size_t)capacity * sizeof(*documents));
        if (documents == NULL) {
            return false;
        }
        index->documents = documents;
        index->document_capacity = capacity;
    }
    FtsDocument *document = &index->documents[index->document_count];
    memset(document, 0, sizeof(*document));
    document->owner = index->owner;
    document->row = row;
    if (!fts_index_document(document, value.data.text_val) ||
        !fts_append_posting(index, index->document_count)) {
        bool restored = fts_rebuild_postings(index);
        od_free(document->owner, document->terms,
                (size_t)document->term_count * sizeof(*document->terms));
        od_free(document->owner, document->normalized_text,
                document->normalized_text == NULL ? 0 :
                    strlen(document->normalized_text) + 1);
        memset(document, 0, sizeof(*document));
        (void)restored;
        return false;
    }
    index->document_count++;
    return true;
}

uint32_t fts_term_frequency(const FtsDocument *document,
                            const char *term) {
    for (uint32_t i = 0; i < document->term_count; i++) {
        if (strcmp(document->terms[i].token, term) == 0) {
            return document->terms[i].count;
        }
    }
    return 0;
}

bool opendata_fts_search(const Table *table, const char *query,
                         uint32_t *row_ids, double *scores,
                         uint32_t capacity, uint32_t *match_count) {
    if (table == NULL || table->fts_index == NULL || query == NULL ||
        row_ids == NULL || scores == NULL || capacity == 0 ||
        match_count == NULL) {
        return false;
    }
    char terms[16][MAX_IDENT_LEN];
    uint32_t term_positions[16];
    uint32_t term_count = 0;
    const char *cursor = query;
    while (*cursor != '\0' && term_count < 16) {
        while (*cursor != '\0' && !isalnum((unsigned char)*cursor)) {
            cursor++;
        }
        const char *start = cursor;
        while (*cursor != '\0' && isalnum((unsigned char)*cursor)) {
            cursor++;
        }
        if (cursor > start &&
            fts_normalize_token(start, (size_t)(cursor - start),
                                terms[term_count])) {
            term_positions[term_count] =
                fts_find_term(table->fts_index, terms[term_count]);
            if (term_positions[term_count] == UINT32_MAX) {
                *match_count = 0;
                return true;
            }
            term_count++;
        }
    }
    if (term_count == 0) {
        *match_count = 0;
        return true;
    }
    bool phrase = query[0] == '"' && query[strlen(query) - 1] == '"';
    size_t normalized_capacity = strlen(query) + 1;
    char *normalized_phrase = od_calloc(table->owner,
                                        normalized_capacity, 1);
    if (normalized_phrase == NULL) {
        return false;
    }
    size_t phrase_length = 0;
    for (const char *part = query; *part != '\0'; part++) {
        if (isalnum((unsigned char)*part)) {
            if (phrase_length + 1 < normalized_capacity) {
                normalized_phrase[phrase_length++] =
                    (char)tolower((unsigned char)*part);
            }
        } else if (phrase_length > 0 &&
                   normalized_phrase[phrase_length - 1] != ' ' &&
                   phrase_length + 1 < normalized_capacity) {
            normalized_phrase[phrase_length++] = ' ';
        }
    }
    while (phrase_length > 0 &&
           normalized_phrase[phrase_length - 1] == ' ') {
        phrase_length--;
    }
    normalized_phrase[phrase_length] = '\0';

    uint32_t rarest = 0;
    for (uint32_t i = 1; i < term_count; i++) {
        if (table->fts_index->terms[term_positions[i]].posting_count <
            table->fts_index->terms[term_positions[rarest]].posting_count) {
            rarest = i;
        }
    }
    FtsTerm *seed = &table->fts_index->terms[term_positions[rarest]];
    uint32_t matches = 0;
    for (uint32_t p = 0;
         p < seed->posting_count && matches < capacity; p++) {
        uint32_t d = seed->postings[p].document;
        FtsDocument *document = &table->fts_index->documents[d];
        double score = 0.0;
        bool all_terms = true;
        for (uint32_t t = 0; t < term_count; t++) {
            uint32_t frequency = fts_term_frequency(document, terms[t]);
            if (frequency == 0) {
                all_terms = false;
                break;
            }
            uint32_t documents_with_term =
                table->fts_index->terms[term_positions[t]].posting_count;
            double idf = 1.0 +
                ((double)table->fts_index->document_count -
                 documents_with_term + 0.5) /
                (documents_with_term + 0.5);
            score += (double)frequency * idf / (frequency + 1.2);
        }
        if (all_terms &&
            (!phrase ||
             strstr(document->normalized_text, normalized_phrase) != NULL)) {
            row_ids[matches] = document->row;
            scores[matches] = score;
            matches++;
        }
    }
    od_free(table->owner, normalized_phrase, normalized_capacity);
    for (uint32_t i = 1; i < matches; i++) {
        uint32_t saved_row = row_ids[i];
        double saved_score = scores[i];
        uint32_t j = i;
        while (j > 0 && scores[j - 1] < saved_score) {
            row_ids[j] = row_ids[j - 1];
            scores[j] = scores[j - 1];
            j--;
        }
        row_ids[j] = saved_row;
        scores[j] = saved_score;
    }
    *match_count = matches;
    return true;
}

/* -------------------------------------------------------------------------- */
