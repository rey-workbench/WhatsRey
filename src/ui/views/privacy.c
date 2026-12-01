#include "ui/internal.h"
#include "config/app.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <string.h>

typedef struct {
    uint8_t ver, blur_msg, blur_prev, blur_name, blur_media, blur_av, has_pass, light_mode;
    uint8_t salt[16], hash[32];
} priv_cfg_t;

static priv_cfg_t g_priv = { .ver = 1 };
static GtkWidget *g_priv_win = NULL, *g_lock_err = NULL, *g_lock_ent = NULL;
static char g_unlock_page[16] = "app";

static void hash_pass(const uint8_t salt[16], const char *pw, uint8_t out[32]) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new(); unsigned int n = 0;
    EVP_DigestInit_ex(ctx, EVP_sha256(), NULL); EVP_DigestUpdate(ctx, salt, 16);
    EVP_DigestUpdate(ctx, pw, strlen(pw)); EVP_DigestFinal_ex(ctx, out, &n); EVP_MD_CTX_free(ctx);
}
void ui_privacy_apply(void) {
    if (!g_priv_win) return;
    static const char *CLS[5] = {"priv-msg", "priv-prev", "priv-name", "priv-media", "priv-av"};
    const uint8_t fl[5] = {g_priv.blur_msg, g_priv.blur_prev, g_priv.blur_name, g_priv.blur_media, g_priv.blur_av};
    for (int i = 0; i < 5; ++i) {
        if (fl[i]) gtk_widget_add_css_class(g_priv_win, CLS[i]); else gtk_widget_remove_css_class(g_priv_win, CLS[i]);
    }
    if (g_priv.light_mode) gtk_widget_add_css_class(g_priv_win, "light-mode");
    else gtk_widget_remove_css_class(g_priv_win, "light-mode");
    ui_redraw_chat_bg();
}
void ui_privacy_save(void) { g_priv.ver = 1; kv_put("privacy", &g_priv, sizeof(g_priv)); ui_privacy_apply(); }
uint8_t *ui_privacy_flags(void) { return &g_priv.blur_msg; }
int ui_privacy_has_pass(void) { return g_priv.has_pass != 0; }
int ui_is_light_mode(void) { return g_priv.light_mode != 0; }
void ui_set_light_mode(int on) { g_priv.light_mode = on ? 1 : 0; ui_privacy_save(); }
void ui_privacy_set_pass(const char *pw) {
    if (!pw || !pw[0]) {
        g_priv.has_pass = 0; OPENSSL_cleanse(g_priv.salt, sizeof(g_priv.salt)); OPENSSL_cleanse(g_priv.hash, sizeof(g_priv.hash));
    } else {
        RAND_bytes(g_priv.salt, sizeof(g_priv.salt)); hash_pass(g_priv.salt, pw, g_priv.hash); g_priv.has_pass = 1;
    }
    ui_privacy_save();
}
void ui_privacy_toggle_all(void) {
    uint8_t on = !(g_priv.blur_msg || g_priv.blur_prev || g_priv.blur_name || g_priv.blur_media || g_priv.blur_av);
    g_priv.blur_msg = g_priv.blur_prev = g_priv.blur_name = g_priv.blur_media = g_priv.blur_av = on;
    ui_privacy_save();
}
int ui_privacy_is_locked(void) {
    if (!g_ui.root_stack) return 0;
    const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(g_ui.root_stack));
    return cur && strcmp(cur, "lock") == 0;
}
void ui_privacy_lock(void) {
    if (!g_priv.has_pass || !g_ui.root_stack) return;
    const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(g_ui.root_stack));
    if (cur && strcmp(cur, "lock") != 0) snprintf(g_unlock_page, sizeof(g_unlock_page), "%s", cur);
    if (g_lock_err) gtk_widget_set_visible(g_lock_err, FALSE);
    if (g_lock_ent) { gtk_editable_set_text(GTK_EDITABLE(g_lock_ent), ""); gtk_widget_grab_focus(g_lock_ent); }
    gtk_stack_set_visible_child_name(GTK_STACK(g_ui.root_stack), "lock");
}
static void on_unlock(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    const char *pw = g_lock_ent ? gtk_editable_get_text(GTK_EDITABLE(g_lock_ent)) : "";
    uint8_t h[32]; hash_pass(g_priv.salt, pw, h);
    int ok = (CRYPTO_memcmp(h, g_priv.hash, 32) == 0);
    OPENSSL_cleanse(h, sizeof(h));
    if (ok) {
        gtk_editable_set_text(GTK_EDITABLE(g_lock_ent), "");
        if (g_lock_err) gtk_widget_set_visible(g_lock_err, FALSE);
        gtk_stack_set_visible_child_name(GTK_STACK(g_ui.root_stack), g_unlock_page);
    } else if (g_lock_err) gtk_widget_set_visible(g_lock_err, TRUE);
}
GtkWidget *ui_build_lock_view(void) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14), *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(root, "wa-preview-win"); gtk_widget_add_css_class(card, "preview-card");
    gtk_widget_set_size_request(card, 320, -1); gtk_widget_set_halign(card, GTK_ALIGN_CENTER); gtk_widget_set_valign(card, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(card, TRUE); gtk_widget_set_hexpand(card, TRUE);
    GtkWidget *ico = gtk_image_new_from_icon_name("changes-prevent-symbolic"); gtk_image_set_pixel_size(GTK_IMAGE(ico), 44);
    GtkWidget *tit = gtk_label_new(APP_NAME " Terkunci"); gtk_widget_add_css_class(tit, "sidebar-title");
    GtkWidget *ent = gtk_password_entry_new(); gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(ent), TRUE);
    gtk_widget_add_css_class(ent, "wa-search"); g_object_set(ent, "placeholder-text", "Masukkan kata sandi", NULL);
    GtkWidget *err = gtk_label_new("Kata sandi salah"); gtk_widget_add_css_class(err, "rec-dot"); gtk_widget_set_visible(err, FALSE);
    GtkWidget *btn = gtk_button_new_with_label("Buka Kunci"); gtk_widget_add_css_class(btn, "auth-btn");
    g_lock_ent = ent; g_lock_err = err;
    g_signal_connect(ent, "activate", G_CALLBACK(on_unlock), NULL); g_signal_connect(btn, "clicked", G_CALLBACK(on_unlock), NULL);
    gtk_box_append(GTK_BOX(card), ico); gtk_box_append(GTK_BOX(card), tit); gtk_box_append(GTK_BOX(card), ent);
    gtk_box_append(GTK_BOX(card), err); gtk_box_append(GTK_BOX(card), btn); gtk_box_append(GTK_BOX(root), card);
    return root;
}
void ui_privacy_init(GtkWidget *win) {
    g_priv_win = win;
    priv_cfg_t tmp = {0}; size_t n = 0;
    if (kv_get("privacy", &tmp, sizeof(tmp), &n) == 0 && n == sizeof(tmp) && tmp.ver == 1) g_priv = tmp;
    ui_privacy_apply();
}
