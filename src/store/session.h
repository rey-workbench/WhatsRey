#ifndef WA_SESSION_H
#define WA_SESSION_H

#include "crypto/noise/noise.h"
#include "crypto/signal/signal.h"
#include <stddef.h>
#include <stdint.h>

#define WA_SESSION_FILE "session.bin"
#define WA_PREKEY_FILE  "prekeys.bin"
#define WA_ADV_ACC_FILE "adv_account.bin"
#define WA_SESSION_MAGIC 0x53424157U /* "WABS" */
#define WA_PREKEY_COUNT  16

typedef struct {
    uint32_t magic;
    uint32_t version;
    noise_keypair_t noise_kp;
    noise_keypair_t ident_kp;
    noise_keypair_t skey_kp;
    uint8_t adv_secret[32];
    uint32_t reg_id;
    uint32_t skey_id;
    uint64_t username;
    uint32_t device;
} wa_session_t;

typedef struct {
    int uploaded;
    wa_prekey_t keys[WA_PREKEY_COUNT];
} wa_prekey_store_t;

extern wa_prekey_store_t g_prekeys;

int session_load(wa_session_t *s);
int session_save(const wa_session_t *s);
void session_clear(void);
void session_load_or_init_prekeys(void);
void session_save_prekeys(void);
int session_load_sig(const char *jid, wa_signal_session_t *s);
void session_save_sig(const char *jid, const wa_signal_session_t *s);
void session_del_sig(const char *jid);
size_t session_load_adv_acc(uint8_t *buf, size_t cap);
void session_save_adv_acc(const uint8_t *buf, size_t len);

#include "crypto/signal/sender_key.h"
int session_load_sk(const char *group_id, const char *sender_jid, wa_sender_key_t *sk);
void session_save_sk(const char *group_id, const char *sender_jid, const wa_sender_key_t *sk);

#endif
