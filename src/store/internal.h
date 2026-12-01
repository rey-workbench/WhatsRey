#ifndef STORE_INTERNAL_H
#define STORE_INTERNAL_H

#include "store.h"
#include "config/app.h"
#include <pthread.h>

#define STORE_BIN_MAGIC   0x54534157U /* "WAST" */
#define STORE_BIN_VERSION 7U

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
void store_put_contact_kv(const wa_contact_t *c);
void store_put_msg_kv(const wa_chat_msg_t *m);
void store_del_msg_kv(const wa_chat_msg_t *m);
int store_unpack_msg(const char *jid, const uint8_t *buf, size_t len, wa_chat_msg_t *m);
void store_flatten_preview(const char *in, char *out, size_t cap);
wa_contact_t *store_find_or_add_locked(const char *jid);
void store_book_put(const char *jid, const char *name);
const char *store_book_get(const char *jid);
void store_book_flush(void);

#endif
