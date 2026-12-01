#ifndef STORE_INTERNAL_H
#define STORE_INTERNAL_H

#include "store.h"
#include <pthread.h>
#include <stdio.h>

#define STORE_BIN_MAGIC   0x54534157U /* "WAST" */
#define STORE_BIN_VERSION 6U

extern pthread_mutex_t g_store_mu;
extern int g_batch_depth;
extern int g_dirty;
extern wa_contact_t *g_contacts;
extern size_t g_contact_count, g_contact_cap;
extern wa_chat_msg_t *g_msgs;
extern size_t g_msg_count, g_msg_cap;

int store_ensure_contacts_locked(size_t need);
int store_ensure_msgs_locked(size_t need);
void store_save_locked(void);
FILE *store_open_private(const char *path);
int store_commit_file(FILE *f, int ok, const char *tmp, const char *path);
void store_flatten_preview(const char *in, char *out, size_t cap);
wa_contact_t *store_find_or_add_locked(const char *jid);
void store_book_put(const char *jid, const char *name);
const char *store_book_get(const char *jid);
void store_book_flush(void);

#endif
