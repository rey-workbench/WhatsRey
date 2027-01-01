#include "internal.h"
#include "config/app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int kind; char a[512]; char b[128]; } ui_msg_t;
static volatile int g_refresh_pending = 0;
void ui_gtk_set_send_cb(wa_send_fn cb) { g_ui.send_cb = cb; } void ui_gtk_set_media_cb(wa_media_fn cb) { g_ui.media_cb = cb; }
void ui_gtk_set_lookup_cb(wa_lookup_fn cb) { g_ui.lookup_cb = cb; } void ui_gtk_set_pp_cb(wa_lookup_fn cb) { g_ui.pp_cb = cb; }
void ui_gtk_set_presence_cb(wa_lookup_fn cb) { g_ui.presence_cb = cb; } void ui_gtk_set_read_cb(wa_lookup_fn cb) { g_ui.read_cb = cb; }
void ui_gtk_set_chatstate_cb(wa_chatstate_fn cb) { g_ui.chatstate_cb = cb; } void ui_gtk_set_action_cb(wa_action_fn cb) { g_ui.action_cb = cb; }
void ui_gtk_set_pair_code_cb(wa_lookup_fn cb) { g_ui.pair_code_cb = cb; } void ui_gtk_set_reset_cb(wa_reset_fn cb) { g_ui.reset_cb = cb; } void ui_gtk_set_resolve_jid_cb(wa_resolve_jid_fn cb) { g_ui.resolve_jid_cb = cb; } void ui_gtk_set_group_members_cb(wa_group_members_fn cb) { g_ui.group_members_cb = cb; }
static double g_load_frac = 0.15;
static gboolean on_sync_pulse(gpointer data) {
    (void)data; const char *cur = g_ui.root_stack ? gtk_stack_get_visible_child_name(GTK_STACK(g_ui.root_stack)) : NULL;
    if (!g_ui.sync_pb || !cur || strcmp(cur, "loading") != 0) { g_ui.sync_timer = 0; g_load_frac = 0.15; return G_SOURCE_REMOVE; }
    g_load_frac += (0.96 - g_load_frac) * 0.07; gtk_progress_bar_set_fraction(g_ui.sync_pb, g_load_frac); return G_SOURCE_CONTINUE;
}
static void set_sync_loading(int active, const char *text) {
    if (!g_ui.root_stack || ui_privacy_is_locked()) return;
    const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(g_ui.root_stack));
    if (active && cur && strcmp(cur, "app") != 0) {
        if (g_ui.lbl_sync) gtk_label_set_text(g_ui.lbl_sync, (text && text[0]) ? text : "Loading your chats");
        gtk_stack_set_visible_child_name(GTK_STACK(g_ui.root_stack), "loading");
        if (g_ui.sync_timer == 0) { g_load_frac = 0.15; g_ui.sync_timer = g_timeout_add(60, on_sync_pulse, NULL); }
    }
}
static gboolean on_idle_msg(gpointer data) {
    ui_msg_t *m = data;
    if (m->kind == 0) {
        if (g_ui.lbl_status && !g_ui.active_jid[0]) {
            char buf[680]; snprintf(buf, sizeof(buf), m->b[0] ? "%s · %s" : "%s", m->a, m->b);
            gtk_label_set_text(g_ui.lbl_status, buf); gtk_widget_set_visible(GTK_WIDGET(g_ui.lbl_status), TRUE);
        }
        if (!strcmp(m->a, "PAIRING") || !strcmp(m->a, "PAIR_CODE") || !strcmp(m->a, "RESET")) {
            g_ui.active_jid[0] = '\0';
            if (g_ui.root_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.root_stack), "auth");
            if (!strcmp(m->a, "RESET")) {
                g_ui.has_qr = false; if (g_ui.qr_area) gtk_widget_queue_draw(g_ui.qr_area);
                if (g_ui.lbl_pair_code) gtk_widget_set_visible(GTK_WIDGET(g_ui.lbl_pair_code), FALSE);
                if (g_ui.lbl_auth_status) gtk_label_set_text(g_ui.lbl_auth_status, m->b);
            }
            if (!strcmp(m->a, "PAIR_CODE") && g_ui.lbl_pair_code) {
                gtk_label_set_text(g_ui.lbl_pair_code, m->b); gtk_widget_set_visible(GTK_WIDGET(g_ui.lbl_pair_code), TRUE);
            }
            ui_render_contacts(); ui_render_messages();
        }
        if (strcmp(m->a, "CONNECTED") == 0) {
            if (g_ui.root_stack && !ui_privacy_is_locked()) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.root_stack), "app");
            if (g_ui.active_jid[0] && g_ui.presence_cb) g_ui.presence_cb(g_ui.active_jid);
        }
        int loading = (!strcmp(m->a, "CONNECTING") || !strcmp(m->a, "AUTHENTICATING") || !strcmp(m->a, "SYNCING"));
        set_sync_loading(loading, m->b[0] ? m->b : m->a);
    } else if (m->kind == 1) {
        if (m->a[0]) {
            uint8_t tmp[qrcodegen_BUFFER_LEN_MAX];
            g_ui.has_qr = qrcodegen_encodeText(m->a, tmp, g_ui.qr_modules, qrcodegen_Ecc_LOW,
                qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true);
        } else g_ui.has_qr = false;
        if (g_ui.lbl_auth_status) gtk_label_set_text(g_ui.lbl_auth_status, g_ui.has_qr ? "Scan QR with WhatsApp" : "Connecting...");
        if (g_ui.qr_area) gtk_widget_queue_draw(g_ui.qr_area);
    } else if (m->kind == 2 && g_ui.tv_logs) {
        GtkTextBuffer *tb = gtk_text_view_get_buffer(g_ui.tv_logs);
        if (gtk_text_buffer_get_line_count(tb) > 200) {
            GtkTextIter s, e; gtk_text_buffer_get_start_iter(tb, &s); gtk_text_buffer_get_iter_at_line(tb, &e, 50);
            gtk_text_buffer_delete(tb, &s, &e);
        }
        GtkTextIter end; gtk_text_buffer_get_end_iter(tb, &end);
        gtk_text_buffer_insert(tb, &end, m->a, -1); gtk_text_buffer_insert(tb, &end, "\n", 1);
    } else if (m->kind == 3 || m->kind == 4) {
        GApplication *app = g_application_get_default();
        GtkWindow *win = app ? gtk_application_get_active_window(GTK_APPLICATION(app)) : NULL;
        int focused = (win && gtk_window_is_active(win));
        if (m->kind == 3) {
            __sync_lock_release(&g_refresh_pending);
            if (g_ui.active_jid[0] && g_ui.read_cb && (!win || focused)) g_ui.read_cb(g_ui.active_jid);
            ui_render_contacts(); ui_update_chat_header(); ui_render_messages();
        } else { ui_play_notif_sound(); if (app && !focused) {
            char nt[128], nb[512]; ui_format_notif(m->a, m->b, nt, sizeof(nt), nb, sizeof(nb));
#ifdef _WIN32
            GNotification *n = g_notification_new(nt); g_notification_set_body(n, nb); g_application_send_notification(app, "wa-msg", n); g_object_unref(n);
#else
            GDBusConnection *bus = g_application_get_dbus_connection(app);
            if (bus) g_dbus_connection_call(bus, "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                "org.freedesktop.Notifications", "Notify", g_variant_new("(susss@as@a{sv}i)", APP_NAME, (guint32)0,
                APP_ID, nt, nb, g_variant_new_array(G_VARIANT_TYPE_STRING, NULL, 0),
                g_variant_new_array(G_VARIANT_TYPE("{sv}"), NULL, 0), -1), NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
#endif
        } }
    }
    free(m); return G_SOURCE_REMOVE;
}
static void post_msg(int kind, const char *a, const char *b) {
    ui_msg_t *m = calloc(1, sizeof(*m)); if (!m) return;
    m->kind = kind; if (a) snprintf(m->a, sizeof(m->a), "%s", a); if (b) snprintf(m->b, sizeof(m->b), "%s", b);
    if (kind == 3) g_timeout_add(300, on_idle_msg, m); else g_idle_add(on_idle_msg, m);
}
void ui_gtk_set_state(const char *state, const char *jid) { post_msg(0, state, jid); } void ui_gtk_set_qr(const char *qr_payload) { post_msg(1, qr_payload, NULL); }
void ui_gtk_log(const char *line) { post_msg(2, line, NULL); } void ui_gtk_notify(const char *title, const char *body) { post_msg(4, title, body); }
void ui_gtk_refresh_chats(void) { if (__sync_bool_compare_and_swap(&g_refresh_pending, 0, 1)) post_msg(3, NULL, NULL); }
