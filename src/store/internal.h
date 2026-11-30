#ifndef STORE_INTERNAL_H
#define STORE_INTERNAL_H

#include "store.h"
#include <pthread.h>

#define STORE_BIN_MAGIC   0x54534157U /* "WAST" */
#define STORE_BIN_VERSION 4U

extern pthread_mutex_t g_store_mu;
extern int g_batch_depth;
extern int g_dirty;
extern wa_contact_t g_contacts[STORE_MAX_CONTACTS];
extern size_t g_contact_count;
extern wa_chat_msg_t g_msgs[STORE_MAX_MSGS];
extern size_t g_msg_count;

void store_save_locked(void);
void store_flatten_preview(const char *in, char *out, size_t cap);
wa_contact_t *store_find_or_add_locked(const char *jid);

#endif
