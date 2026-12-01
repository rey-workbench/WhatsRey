#include "wa/internal.h"

#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char g_mhost[128] = WA_MMG_HOST;
static char g_mauth[512] = {0};

void wa_request_media_conn(noise_ctx_t *noise, ws_tls_t *ws) {
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "w:m"); wa_node_set_attr(iq, "id", "mconn_1");
    wa_node_add_child(iq, wa_node_new("media_conn"));
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}

void wa_handle_media_conn_iq(const wa_node_t *node) {
    const wa_node_t *mc = wa_node_find_child(node, "media_conn");
    if (!mc) return;
    const char *auth = wa_node_get_attr(mc, "auth");
    if (auth && auth[0]) snprintf(g_mauth, sizeof(g_mauth), "%s", auth);
    const wa_node_t *fb = wa_node_find_child(mc, "host"), *pick = NULL;
    for (size_t i = 0; i < mc->child_count; ++i) {
        const wa_node_t *c = mc->children[i];
        if (c && strcmp(c->tag, "host") == 0 && wa_node_find_child(c, "upload")) { pick = c; break; }
    }
    const char *hn = wa_node_get_attr(pick ? pick : fb, "hostname");
    if (hn && hn[0]) snprintf(g_mhost, sizeof(g_mhost), "%s", hn);
}

static void b64url_encode(const uint8_t *in, size_t len, char *out, size_t cap) {
    if (cap < 64) { out[0] = '\0'; return; }
    int n = EVP_EncodeBlock((unsigned char *)out, in, (int)len);
    for (int i = 0; i < n; ++i) {
        if (out[i] == '+') out[i] = '-';
        else if (out[i] == '/') out[i] = '_';
        else if (out[i] == '=') { out[i] = '\0'; break; }
    }
    out[n] = '\0';
}

static void url_encode(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 4 < cap; ++i) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            out[j++] = (char)c;
        else j += (size_t)snprintf(out + j, cap - j, "%%%02X", c);
    }
    out[j] = '\0';
}

static int json_get_str(const char *json, const char *key, char *out, size_t cap) {
    char pat[64]; snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return -1;
    p += strlen(pat);
    size_t j = 0;
    while (*p && *p != '"' && j + 1 < cap) {
        if (*p == '\\' && p[1] == 'u' && p[2] == '0' && p[3] == '0' && p[4] && p[5]) {
            char hx[3] = {p[4], p[5], '\0'};
            out[j++] = (char)strtol(hx, NULL, 16); p += 6;
        } else if (*p == '\\' && p[1]) { p++; out[j++] = *p++; }
        else out[j++] = *p++;
    }
    out[j] = '\0';
    return j > 0 ? 0 : -1;
}

int wa_media_upload(wa_media_type_t type, const wa_media_enc_t *enc,
                    char *url_out, size_t ucap, char *dp_out, size_t dcap) {
    if (!g_mauth[0]) return -1;
    static const char *PATHS[] = {"/mms/image", "/mms/document", "/mms/audio", "/mms/ptt", "/mms/video"};
    const char *mpath = PATHS[type <= WA_MEDIA_VIDEO ? type : WA_MEDIA_DOCUMENT];
    char tok[64], auth_enc[768], path[1024];
    b64url_encode(enc->file_enc_sha256, 32, tok, sizeof(tok));
    url_encode(g_mauth, auth_enc, sizeof(auth_enc));
    snprintf(path, sizeof(path), "%s/%s?auth=%s&token=%s", mpath, tok, auth_enc, tok);

    uint8_t *resp = NULL;
    size_t rlen = 0;
    if (tls_http_post(g_mhost, 443, path, enc->enc_data, enc->enc_len, &resp, &rlen) != 0) return -1;
    int ok = (json_get_str((char *)resp, "url", url_out, ucap) == 0 &&
              json_get_str((char *)resp, "direct_path", dp_out, dcap) == 0);
    if (ok) LOG_I("media", "uploaded url=%s dp=%s", url_out, dp_out);
    else LOG_E("media", "upload bad json: %.200s", resp ? (char *)resp : "");
    free(resp);
    return ok ? 0 : -1;
}
