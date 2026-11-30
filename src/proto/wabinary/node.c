#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *wab_xstrdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

wa_node_t *wa_node_new(const char *tag) {
    wa_node_t *n = calloc(1, sizeof(*n));
    if (!n) return NULL;
    n->tag = wab_xstrdup(tag ? tag : "");
    if (!n->tag) { free(n); return NULL; }
    return n;
}

void wa_node_free(wa_node_t *node) {
    if (!node) return;
    free(node->tag);
    for (size_t i = 0; i < node->attr_count; ++i) {
        free(node->attr_keys[i]);
        free(node->attr_vals[i]);
    }
    free(node->attr_keys);
    free(node->attr_vals);
    for (size_t i = 0; i < node->child_count; ++i) wa_node_free(node->children[i]);
    free(node->children);
    free(node->content);
    free(node);
}

int wa_node_set_attr(wa_node_t *node, const char *key, const char *val) {
    if (node->attr_count >= node->attr_cap) {
        size_t ncap = node->attr_cap ? node->attr_cap * 2 : 4;
        char **nk = realloc(node->attr_keys, ncap * sizeof(char *));
        if (!nk) return -1;
        node->attr_keys = nk;
        char **nv = realloc(node->attr_vals, ncap * sizeof(char *));
        if (!nv) return -1;
        node->attr_vals = nv;
        node->attr_cap = ncap;
    }
    node->attr_keys[node->attr_count] = wab_xstrdup(key);
    node->attr_vals[node->attr_count] = wab_xstrdup(val);
    if (!node->attr_keys[node->attr_count] || !node->attr_vals[node->attr_count]) return -1;
    node->attr_count++;
    return 0;
}

int wa_node_add_child(wa_node_t *node, wa_node_t *child) {
    if (node->child_count >= node->child_cap) {
        size_t ncap = node->child_cap ? node->child_cap * 2 : 4;
        wa_node_t **nc = realloc(node->children, ncap * sizeof(wa_node_t *));
        if (!nc) return -1;
        node->children = nc;
        node->child_cap = ncap;
    }
    node->children[node->child_count++] = child;
    return 0;
}

const char *wa_node_get_attr(const wa_node_t *node, const char *key) {
    if (!node) return NULL;
    for (size_t i = 0; i < node->attr_count; ++i)
        if (strcmp(node->attr_keys[i], key) == 0) return node->attr_vals[i];
    return NULL;
}

const wa_node_t *wa_node_find_child(const wa_node_t *node, const char *tag) {
    if (!node) return NULL;
    for (size_t i = 0; i < node->child_count; ++i)
        if (strcmp(node->children[i]->tag, tag) == 0) return node->children[i];
    return NULL;
}

void wa_node_dump(const wa_node_t *node, int indent) {
    if (!node) return;
    for (int i = 0; i < indent; ++i) putchar(' ');
    printf("<%s", node->tag);
    for (size_t i = 0; i < node->attr_count; ++i)
        printf(" %s=\"%s\"", node->attr_keys[i], node->attr_vals[i]);
    if (node->child_count == 0 && node->content_len == 0) { printf("/>\n"); return; }
    printf(">");
    if (node->child_count > 0) {
        putchar('\n');
        for (size_t i = 0; i < node->child_count; ++i) wa_node_dump(node->children[i], indent + 2);
        for (int i = 0; i < indent; ++i) putchar(' ');
    } else if (node->content_len > 0) printf("[%zu bytes]", node->content_len);
    printf("</%s>\n", node->tag);
}
