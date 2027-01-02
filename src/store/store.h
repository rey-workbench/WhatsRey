#ifndef STORE_H
#define STORE_H

#include <stddef.h>
#include <stdint.h>

#define STORE_MAX_CONTACTS 1024
#define STORE_MAX_MSGS     16384

typedef struct {
    char jid[128];
    char name[128];
    char last_msg[256];
    int64_t last_ts;
    int unread;
} wa_contact_t;

typedef enum {
    WA_STATUS_PENDING      = 1,
    WA_STATUS_SERVER_ACK   = 2,
    WA_STATUS_DELIVERY_ACK = 3,
    WA_STATUS_READ         = 4,
    WA_STATUS_PLAYED       = 5
} wa_msg_status_t;

typedef struct {
    char jid[128];
    char id[64];
    int from_me;
    int status;
    int64_t ts;
    char text[2048];
    char media_path[192];
    char reaction[16];
    char quoted[128];
    char sender[64];
} wa_chat_msg_t;

void store_init(void);
void store_begin_batch(void);
void store_end_batch(void);
void store_flush(void);
void store_path(const char *name, char *out, size_t cap);
void store_jid_path(const char *prefix, const char *jid, const char *ext, char *out, size_t cap);
int store_write_atomic(const char *path, const void *buf, size_t len);
int kv_get(const char *key, void *dst, size_t cap, size_t *out_len);
int kv_get_alloc(const char *key, void **out, size_t *out_len);
int kv_put(const char *key, const void *src, size_t len);
int kv_del(const char *key);
void kv_del_prefix(const char *prefix);
typedef void (*kv_scan_fn)(const char *key, size_t klen, const void *val, size_t vlen, void *ctx);
void kv_scan_prefix(const char *prefix, kv_scan_fn cb, void *ctx);
void store_upsert_contact(const char *jid, const char *name);
void store_update_contact_name(const char *jid, const char *name);
void store_merge_jid(const char *old_jid, const char *new_jid);
int store_get_contact_name(const char *jid, char *out, size_t cap);
void store_add_message(const char *jid, int from_me, int64_t ts, const char *text);
void store_add_message_ex(const char *jid, const char *id, int from_me, int64_t ts, int status, const char *text);
void store_set_msg_extra(const char *msg_id, const char *media_path, const char *quoted);
void store_set_msg_sender(const char *msg_id, const char *sender);
void store_set_msg_reaction(const char *msg_id, const char *emoji);
void store_edit_msg(const char *msg_id, const char *new_text); void store_delete_msg(const char *msg_id);
int store_update_msg_status(const char *msg_id, int status);
int store_get_last_msg_status(const char *jid);
size_t store_get_unread_ids(const char *jid, char out[][64], size_t max_out);
void store_mark_read(const char *jid);
void store_inc_unread(const char *jid, int delta);
size_t store_get_contacts(wa_contact_t *out, size_t max_out);
size_t store_get_book(wa_contact_t *out, size_t max_out);
size_t store_get_messages(const char *jid, wa_chat_msg_t *out, size_t max_out);
size_t store_search_messages(const char *query, wa_chat_msg_t *out, size_t max_out);
typedef enum {
    WA_PRES_UNKNOWN = 0,
    WA_PRES_AVAILABLE,
    WA_PRES_UNAVAILABLE,
    WA_PRES_COMPOSING,
    WA_PRES_RECORDING
} wa_presence_state_t;

void store_set_presence(const char *jid, int state, int64_t last_seen);
int store_get_presence(const char *jid, int *state_out, int64_t *last_seen_out);
void store_clear(void);

#endif
