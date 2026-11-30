#ifndef WABINARY_H
#define WABINARY_H

#include <stddef.h>
#include <stdint.h>

typedef struct wa_node {
    char *tag;
    char **attr_keys;
    char **attr_vals;
    size_t attr_count;
    size_t attr_cap;
    struct wa_node **children;
    size_t child_count;
    size_t child_cap;
    uint8_t *content;
    size_t content_len;
} wa_node_t;

wa_node_t *wa_node_new(const char *tag);
void wa_node_free(wa_node_t *node);
int wa_node_set_attr(wa_node_t *node, const char *key, const char *val);
int wa_node_add_child(wa_node_t *node, wa_node_t *child);
const char *wa_node_get_attr(const wa_node_t *node, const char *key);
const wa_node_t *wa_node_find_child(const wa_node_t *node, const char *tag);

int wa_node_decode(const uint8_t *frame, size_t len, wa_node_t **out);
int wa_node_encode(const wa_node_t *node, uint8_t **out, size_t *len);
void wa_node_dump(const wa_node_t *node, int indent);

#endif
