#include "rtree.h"

void rtree_destroy_index(RTreeIndex *index) {
    if (index != NULL) {
        od_free(index->owner, index->entries,
                (size_t)index->entry_capacity * sizeof(*index->entries));
        od_free(index->owner, index->nodes,
                (size_t)index->node_capacity * sizeof(*index->nodes));
        od_free(index->owner, index, sizeof(*index));
    }
}

static bool rtree_ensure_entries(RTreeIndex *index) {
    if (index->entry_count < index->entry_capacity) {
        return true;
    }
    uint32_t capacity = index->entry_capacity == 0 ?
                        16u : index->entry_capacity * 2u;
    RTreeEntry *entries = od_realloc(
        index->owner, index->entries,
        (size_t)index->entry_capacity * sizeof(*entries),
        (size_t)capacity * sizeof(*entries));
    if (entries == NULL) {
        return false;
    }
    index->entries = entries;
    index->entry_capacity = capacity;
    return true;
}

static bool rtree_ensure_nodes(RTreeIndex *index) {
    if (index->node_count < index->node_capacity) {
        return true;
    }
    uint32_t capacity = index->node_capacity == 0 ?
                        16u : index->node_capacity * 2u;
    RTreeNode *nodes = od_realloc(
        index->owner, index->nodes,
        (size_t)index->node_capacity * sizeof(*nodes),
        (size_t)capacity * sizeof(*nodes));
    if (nodes == NULL) {
        return false;
    }
    index->nodes = nodes;
    index->node_capacity = capacity;
    return true;
}

static bool rtree_reserve_nodes(RTreeIndex *index, uint32_t count) {
    if (count <= index->node_capacity) {
        return true;
    }
    uint32_t capacity = index->node_capacity == 0 ? 32u :
                        index->node_capacity;
    while (capacity < count) {
        if (capacity > UINT32_MAX / 2u) {
            capacity = count;
            break;
        }
        capacity *= 2u;
    }
    RTreeNode *nodes = od_realloc(
        index->owner, index->nodes,
        (size_t)index->node_capacity * sizeof(*nodes),
        (size_t)capacity * sizeof(*nodes));
    if (nodes == NULL) {
        return false;
    }
    index->nodes = nodes;
    index->node_capacity = capacity;
    return true;
}

static double rtree_area(double min_x, double min_y,
                         double max_x, double max_y) {
    return (max_x - min_x) * (max_y - min_y);
}

static void rtree_entry_box(const RTreeIndex *index, uint32_t entry_index,
                            double *min_x, double *min_y,
                            double *max_x, double *max_y) {
    const RTreeEntry *entry = &index->entries[entry_index];
    *min_x = entry->min_x;
    *min_y = entry->min_y;
    *max_x = entry->max_x;
    *max_y = entry->max_y;
}

static void rtree_child_box(const RTreeIndex *index,
                            const RTreeNode *parent, uint32_t position,
                            double *min_x, double *min_y,
                            double *max_x, double *max_y) {
    if (parent->leaf) {
        rtree_entry_box(index, parent->children[position],
                        min_x, min_y, max_x, max_y);
    } else {
        const RTreeNode *child = &index->nodes[parent->children[position]];
        *min_x = child->min_x;
        *min_y = child->min_y;
        *max_x = child->max_x;
        *max_y = child->max_y;
    }
}

static void rtree_recompute(RTreeIndex *index, uint32_t node_index) {
    RTreeNode *node = &index->nodes[node_index];
    if (node->child_count == 0) {
        node->min_x = node->max_x = 0.0;
        node->min_y = node->max_y = 0.0;
        return;
    }
    rtree_child_box(index, node, 0, &node->min_x, &node->min_y,
                    &node->max_x, &node->max_y);
    for (uint32_t i = 1; i < node->child_count; i++) {
        double min_x;
        double min_y;
        double max_x;
        double max_y;
        rtree_child_box(index, node, i, &min_x, &min_y, &max_x, &max_y);
        if (min_x < node->min_x) node->min_x = min_x;
        if (min_y < node->min_y) node->min_y = min_y;
        if (max_x > node->max_x) node->max_x = max_x;
        if (max_y > node->max_y) node->max_y = max_y;
    }
}

static bool rtree_new_node(RTreeIndex *index, bool leaf, uint32_t *out) {
    if (!rtree_ensure_nodes(index)) {
        return false;
    }
    *out = index->node_count++;
    memset(&index->nodes[*out], 0, sizeof(index->nodes[*out]));
    index->nodes[*out].leaf = leaf;
    index->nodes[*out].parent = UINT32_MAX;
    return true;
}

static int rtree_compare_children(const RTreeIndex *index, bool leaf,
                                  uint32_t a, uint32_t b) {
    double a_min_x;
    double a_min_y;
    double a_max_x;
    double a_max_y;
    double b_min_x;
    double b_min_y;
    double b_max_x;
    double b_max_y;
    RTreeNode temporary = {0};
    temporary.leaf = leaf;
    temporary.children[0] = a;
    temporary.children[1] = b;
    rtree_child_box(index, &temporary, 0,
                    &a_min_x, &a_min_y, &a_max_x, &a_max_y);
    rtree_child_box(index, &temporary, 1,
                    &b_min_x, &b_min_y, &b_max_x, &b_max_y);
    double a_center = (a_min_x + a_max_x) / 2.0;
    double b_center = (b_min_x + b_max_x) / 2.0;
    if (a_center < b_center) return -1;
    if (a_center > b_center) return 1;
    a_center = (a_min_y + a_max_y) / 2.0;
    b_center = (b_min_y + b_max_y) / 2.0;
    if (a_center < b_center) return -1;
    if (a_center > b_center) return 1;
    return a < b ? -1 : a > b ? 1 : 0;
}

static bool rtree_make_sibling(RTreeIndex *index, uint32_t node_index,
                               uint32_t extra, uint32_t *sibling_index) {
    uint32_t ordered[RTREE_FANOUT + 1u];
    bool leaf = index->nodes[node_index].leaf;
    for (uint32_t i = 0; i < RTREE_FANOUT; i++) {
        ordered[i] = index->nodes[node_index].children[i];
    }
    ordered[RTREE_FANOUT] = extra;
    for (uint32_t i = 1; i <= RTREE_FANOUT; i++) {
        uint32_t value = ordered[i];
        uint32_t j = i;
        while (j > 0 &&
               rtree_compare_children(index, leaf, value,
                                      ordered[j - 1]) < 0) {
            ordered[j] = ordered[j - 1];
            j--;
        }
        ordered[j] = value;
    }
    if (!rtree_new_node(index, leaf, sibling_index)) {
        return false;
    }
    uint32_t parent = index->nodes[node_index].parent;
    index->nodes[node_index].child_count = 0;
    index->nodes[*sibling_index].parent = parent;
    for (uint32_t i = 0; i < RTREE_FANOUT / 2u; i++) {
        uint32_t child = ordered[i];
        index->nodes[node_index].children[
            index->nodes[node_index].child_count++] = child;
        if (!leaf) {
            index->nodes[child].parent = node_index;
        }
    }
    for (uint32_t i = RTREE_FANOUT / 2u;
         i <= RTREE_FANOUT; i++) {
        uint32_t child = ordered[i];
        index->nodes[*sibling_index].children[
            index->nodes[*sibling_index].child_count++] = child;
        if (!leaf) {
            index->nodes[child].parent = *sibling_index;
        }
    }
    rtree_recompute(index, node_index);
    rtree_recompute(index, *sibling_index);
    return true;
}

static bool rtree_adjust_or_insert(RTreeIndex *index,
                                    uint32_t node_index) {
    rtree_recompute(index, node_index);
    uint32_t parent = index->nodes[node_index].parent;
    if (parent == UINT32_MAX) {
        return true;
    }
    rtree_recompute(index, parent);
    return rtree_adjust_or_insert(index, parent);
}

static bool rtree_insert_into_node(RTreeIndex *index, uint32_t node_index,
                                   uint32_t child, bool child_is_node);

static bool rtree_split_node(RTreeIndex *index, uint32_t node_index,
                             uint32_t extra) {
    uint32_t sibling;
    if (!rtree_make_sibling(index, node_index, extra, &sibling)) {
        return false;
    }
    uint32_t parent = index->nodes[node_index].parent;
    if (parent == UINT32_MAX) {
        uint32_t root;
        if (!rtree_new_node(index, false, &root)) {
            return false;
        }
        index->nodes[root].children[0] = node_index;
        index->nodes[root].children[1] = sibling;
        index->nodes[root].child_count = 2;
        index->nodes[node_index].parent = root;
        index->nodes[sibling].parent = root;
        index->root = root;
        rtree_recompute(index, root);
        return true;
    }
    return rtree_insert_into_node(index, parent, sibling, true);
}

static bool rtree_insert_into_node(RTreeIndex *index, uint32_t node_index,
                                   uint32_t child, bool child_is_node) {
    if (index->nodes[node_index].leaf == child_is_node) {
        return false;
    }
    if (index->nodes[node_index].child_count == RTREE_FANOUT) {
        return rtree_split_node(index, node_index, child);
    }
    uint32_t position = index->nodes[node_index].child_count++;
    index->nodes[node_index].children[position] = child;
    if (child_is_node) {
        index->nodes[child].parent = node_index;
    }
    return rtree_adjust_or_insert(index, node_index);
}

static uint32_t rtree_choose_leaf(RTreeIndex *index, uint32_t entry) {
    uint32_t node_index = index->root;
    const RTreeEntry *entry_data = &index->entries[entry];
    while (!index->nodes[node_index].leaf) {
        RTreeNode *node = &index->nodes[node_index];
        uint32_t best = 0;
        double best_growth = 0.0;
        for (uint32_t i = 0; i < node->child_count; i++) {
            RTreeNode *child = &index->nodes[node->children[i]];
            double min_x = child->min_x < entry_data->min_x ?
                           child->min_x : entry_data->min_x;
            double min_y = child->min_y < entry_data->min_y ?
                           child->min_y : entry_data->min_y;
            double max_x = child->max_x > entry_data->max_x ?
                           child->max_x : entry_data->max_x;
            double max_y = child->max_y > entry_data->max_y ?
                           child->max_y : entry_data->max_y;
            double growth =
                rtree_area(min_x, min_y, max_x, max_y) -
                rtree_area(child->min_x, child->min_y,
                           child->max_x, child->max_y);
            if (i == 0 || growth < best_growth) {
                best = i;
                best_growth = growth;
            }
        }
        node_index = node->children[best];
    }
    return node_index;
}

static bool rtree_insert(RTreeIndex *index, uint32_t entry) {
    if (index->node_count == 0) {
        if (!rtree_new_node(index, true, &index->root)) {
            return false;
        }
        index->nodes[index->root].children[0] = entry;
        index->nodes[index->root].child_count = 1;
        rtree_recompute(index, index->root);
        return true;
    }
    uint32_t leaf = rtree_choose_leaf(index, entry);
    return rtree_insert_into_node(index, leaf, entry, false);
}

static bool rtree_read_entry(Table *table, uint32_t row, RTreeIndex *index,
                             RTreeEntry *out) {
    CellValue values[4];
    for (size_t i = 0; i < 4; i++) {
        if (!table_get_value(table, row, index->columns[i], &values[i]) ||
            !cell_is_number(&values[i])) {
            return false;
        }
    }
    *out = (RTreeEntry){row, cell_number(&values[0]),
                         cell_number(&values[1]),
                         cell_number(&values[2]),
                         cell_number(&values[3])};
    return true;
}

bool opendata_rtree_rebuild(Table *table, uint32_t min_x_column,
                            uint32_t min_y_column,
                            uint32_t max_x_column,
                            uint32_t max_y_column) {
    if (table == NULL ||
        min_x_column >= table->column_count ||
        min_y_column >= table->column_count ||
        max_x_column >= table->column_count ||
        max_y_column >= table->column_count) {
        return false;
    }
    RTreeIndex *index = od_calloc(table->owner, 1, sizeof(*index));
    if (index == NULL) {
        return false;
    }
    index->owner = table->owner;
    index->columns[0] = min_x_column;
    index->columns[1] = min_y_column;
    index->columns[2] = max_x_column;
    index->columns[3] = max_y_column;
    for (uint32_t row = 0; row < table->row_count; row++) {
        RTreeEntry entry;
        if (!rtree_read_entry(table, row, index, &entry) ||
            !rtree_ensure_entries(index)) {
            rtree_destroy_index(index);
            return false;
        }
        uint32_t position = index->entry_count++;
        index->entries[position] = entry;
        if ((index->node_count > UINT32_MAX - 32u ||
             !rtree_reserve_nodes(index, index->node_count + 32u)) ||
            !rtree_insert(index, position)) {
            rtree_destroy_index(index);
            return false;
        }
    }
    rtree_destroy_index(table->rtree_index);
    table->rtree_index = index;
    return true;
}

bool rtree_index_append(Table *table, uint32_t row) {
    if (table->rtree_index == NULL) {
        return opendata_rtree_rebuild(table, 0, 1, 2, 3);
    }
    RTreeIndex *index = table->rtree_index;
    RTreeEntry entry;
    if (!rtree_read_entry(table, row, index, &entry) ||
        !rtree_ensure_entries(index)) {
        return false;
    }
    uint32_t position = index->entry_count++;
    index->entries[position] = entry;
    if ((index->node_count > UINT32_MAX - 32u ||
         !rtree_reserve_nodes(index, index->node_count + 32u)) ||
        !rtree_insert(index, position)) {
        index->entry_count--;
        return false;
    }
    return true;
}

bool opendata_rtree_range(const Table *table, double min_x, double min_y,
                          double max_x, double max_y, uint32_t *row_ids,
                          uint32_t capacity, uint32_t *match_count) {
    if (table == NULL || table->rtree_index == NULL ||
        row_ids == NULL || match_count == NULL) {
        return false;
    }
    uint32_t count = 0;
    if (table->rtree_index->node_count > 0) {
        size_t stack_size =
            (size_t)table->rtree_index->node_count * sizeof(uint32_t);
        uint32_t *stack = od_malloc(table->rtree_index->owner, stack_size);
        if (stack == NULL) {
            return false;
        }
        uint32_t stack_count = 0;
        stack[stack_count++] = table->rtree_index->root;
        while (stack_count > 0 && count < capacity) {
            RTreeNode *node =
                &table->rtree_index->nodes[stack[--stack_count]];
            if (node->max_x < min_x || node->min_x > max_x ||
                node->max_y < min_y || node->min_y > max_y) {
                continue;
            }
            if (node->leaf) {
                for (uint32_t i = 0; i < node->child_count; i++) {
                    RTreeEntry *entry =
                        &table->rtree_index->entries[node->children[i]];
                    if (entry->max_x >= min_x && entry->min_x <= max_x &&
                        entry->max_y >= min_y && entry->min_y <= max_y) {
                        if (count >= capacity) {
                            break;
                        }
                        row_ids[count++] = entry->row;
                    }
                }
            } else {
                for (uint32_t i = 0; i < node->child_count; i++) {
                    if (stack_count >= table->rtree_index->node_count) {
                        od_free(table->rtree_index->owner, stack, stack_size);
                        *match_count = count;
                        return false;
                    }
                    stack[stack_count++] = node->children[i];
                }
            }
        }
        od_free(table->rtree_index->owner, stack, stack_size);
    }
    *match_count = count;
    return true;
}

/* -------------------------------------------------------------------------- */
