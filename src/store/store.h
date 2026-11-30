#ifndef STORE_H
#define STORE_H

#include <stddef.h>
#include <stdint.h>

#define STORE_MAX_CONTACTS 256
#define STORE_MAX_MSGS     1024

typedef struct {
    char jid[128];
    char name[128];
    char last_msg[256];
    int64_t last_ts;
} wa_contact_t;

typedef struct {
    char jid[128];
    int from_me;
    int64_t ts;
    char text[512];
} wa_chat_msg_t;

void store_init(void);
void store_begin_batch(void);
void store_end_batch(void);
void store_path(const char *name, char *out, size_t cap);
void store_jid_path(const char *prefix, const char *jid, const char *ext, char *out, size_t cap);
void store_upsert_contact(const char *jid, const char *name);
void store_update_contact_name(const char *jid, const char *name);
void store_merge_jid(const char *old_jid, const char *new_jid);
int store_get_contact_name(const char *jid, char *out, size_t cap);
void store_add_message(const char *jid, int from_me, int64_t ts, const char *text);
size_t store_get_contacts(wa_contact_t *out, size_t max_out);
size_t store_get_messages(const char *jid, wa_chat_msg_t *out, size_t max_out);
void store_clear(void);

#endif
