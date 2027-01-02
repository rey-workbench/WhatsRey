#ifndef SIGNAL_WA_H
#define SIGNAL_WA_H

#include "crypto/noise/noise.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t id;
    noise_keypair_t kp;
} wa_prekey_t;

typedef struct {
    uint8_t root_key[32];
    uint8_t send_chain[32];
    uint8_t recv_chain[32];
    noise_keypair_t send_ratchet;
    uint8_t recv_ratchet_pub[32];
    int has_recv_ratchet;
    uint8_t remote_ident[32];
    uint32_t send_n;
    uint32_t recv_n;
    uint32_t prev_n;
    int pending_pkmsg;
    uint32_t remote_reg_id;
    uint32_t remote_skey_id;
    uint32_t remote_prekey_id;
    int has_remote_prekey;
    uint8_t base_pub[32];
} wa_signal_session_t;

int signal_hkdf_info(const uint8_t *salt, size_t salt_len,
                     const uint8_t *ikm, size_t ikm_len,
                     const char *info, uint8_t *okm, size_t okm_len);

int signal_init_outbound(wa_signal_session_t *sess,
                         const noise_keypair_t *our_ident,
                         uint32_t remote_reg_id,
                         const uint8_t remote_ident[32],
                         uint32_t remote_skey_id,
                         const uint8_t remote_skey_pub[32],
                         int has_prekey,
                         uint32_t remote_prekey_id,
                         const uint8_t remote_prekey_pub[32]);

int signal_encrypt(wa_signal_session_t *sess,
                   const noise_keypair_t *our_ident,
                   uint32_t our_reg_id,
                   const uint8_t *pt, size_t pt_len,
                   uint8_t **out, size_t *out_len,
                   int *is_pkmsg_out);

int signal_decrypt_pkmsg(wa_signal_session_t *sess,
                         const noise_keypair_t *our_ident,
                         const noise_keypair_t *our_skey,
                         const wa_prekey_t *prekeys, size_t prekey_count,
                         const uint8_t *pkt, size_t pkt_len,
                         uint8_t **pt_out, size_t *pt_len);

int signal_decrypt_msg(wa_signal_session_t *sess,
                       const noise_keypair_t *our_ident,
                       const uint8_t *pkt, size_t pkt_len,
                       uint8_t **pt_out, size_t *pt_len);

int signal_encode_text_msg(const char *text, uint8_t **out, size_t *out_len);
int signal_decode_text_msg(const uint8_t *buf, size_t len, char *out, size_t cap);
int signal_decode_msg_pb_raw(const uint8_t *buf, size_t len, char *out, size_t cap);
int signal_extract_device_sent_jid(const uint8_t *buf, size_t len, char *jid_out, size_t cap);

typedef struct {
    char direct_path[256]; uint8_t media_key[32]; int has_key;
    uint8_t *inline_payload; size_t inline_len;
} wa_history_notif_t;
int signal_extract_history_notif(const uint8_t *buf, size_t len, wa_history_notif_t *out);
int signal_decrypt_media(const uint8_t *enc, size_t enc_len, const uint8_t media_key[32],
                         const char *info, uint8_t **pt_out, size_t *pt_len);
typedef enum { WA_MEDIA_IMAGE, WA_MEDIA_DOCUMENT, WA_MEDIA_AUDIO, WA_MEDIA_PTT, WA_MEDIA_VIDEO, WA_MEDIA_STICKER, WA_MEDIA_GIF } wa_media_type_t;
typedef struct {
    uint8_t media_key[32], file_sha256[32], file_enc_sha256[32];
    uint8_t *enc_data; size_t enc_len, plain_len;
    uint32_t width, height;
} wa_media_enc_t;
typedef struct {
    int type; char direct_path[512], caption[256], filename[128];
    uint8_t media_key[32]; int has_key;
} wa_media_desc_t;
int signal_extract_media_msg(const uint8_t *buf, size_t len, wa_media_desc_t *out);
int signal_extract_media_msg_raw(const uint8_t *buf, size_t len, wa_media_desc_t *out);
int signal_encrypt_media(const uint8_t *plain, size_t plain_len, const char *hkdf_info, wa_media_enc_t *out);
int signal_encode_media_msg(wa_media_type_t type, const char *url, const char *direct_path,
                            const char *mimetype, const char *filename, const char *caption,
                            uint32_t seconds, const wa_media_enc_t *enc, uint8_t **out, size_t *out_len);
int signal_aes_cbc_decrypt(const uint8_t key[32], const uint8_t iv[16],
                           const uint8_t *ct, size_t ct_len, uint8_t **pt_out, size_t *pt_len);
int signal_encode_action_msg(int act, const char *remote_jid, int from_me, const char *target_id, const char *arg, uint8_t *out, size_t cap, size_t *out_len);
int signal_encode_reply_msg(const char *remote_jid, int from_me, const char *target_id, const char *arg, const char *quoted_text, uint8_t *out, size_t cap, size_t *out_len);
int signal_extract_msg_action(const uint8_t *pb, size_t len, int *act_out, char *target_id,
                              size_t tid_cap, char *arg, size_t arg_cap);

#endif
