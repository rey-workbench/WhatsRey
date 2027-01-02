#include "ui/internal.h"
#include "config/compat.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static void fmt_date_pill(const struct tm *tn, const struct tm *tv, char *out, size_t cap) {
    if (tn->tm_year == tv->tm_year && tn->tm_yday == tv->tm_yday) snprintf(out, cap, "Hari ini");
    else if (tn->tm_year == tv->tm_year && tn->tm_yday == tv->tm_yday + 1) snprintf(out, cap, "Kemarin");
    else snprintf(out, cap, "%02d/%02d/%04d", tv->tm_mday, tv->tm_mon + 1, tv->tm_year + 1900);
}
static struct { GtkWidget *da; int st; } g_ticks[256];
static int g_chat_lim = 30, g_keep_scroll = 0, g_old_fme = 0;
static int64_t g_old_ts = 0; static char g_chat_jid[128] = "", g_old_id[64] = "";
static gboolean render_msgs_idle(gpointer d) { (void)d; ui_render_messages(); return G_SOURCE_REMOVE; }
void ui_defer_render_messages(void) { g_idle_add(render_msgs_idle, NULL); }
void ui_expand_chat_limit(void) { if (g_chat_lim < 256) { g_chat_lim = 256; g_keep_scroll = 1; ui_render_messages(); } }
static void on_load_more(GtkButton *b, gpointer d) {
    if (GPOINTER_TO_INT(d)) { g_chat_lim = g_chat_lim + 50 > 256 ? 256 : g_chat_lim + 50; g_keep_scroll = 1; ui_defer_render_messages(); return; }
    if (g_ui.action_cb && g_ui.active_jid[0] && g_old_id[0]) {
        char ts[32]; snprintf(ts, sizeof(ts), "%lld", (long long)g_old_ts);
        gtk_button_set_label(b, "Meminta riwayat dari HP..."); gtk_widget_set_sensitive(GTK_WIDGET(b), FALSE);
        g_chat_lim = g_chat_lim + 50 > 256 ? 256 : g_chat_lim + 50; g_keep_scroll = 1;
        g_ui.action_cb(g_ui.active_jid, 5, g_old_id, g_old_fme, ts);
    }
}
static uint64_t fnv_str(uint64_t h, const char *s) {
    for (; *s; ++s) h = (h ^ (uint8_t)*s) * 1099511628211ULL;
    return (h ^ 0xFFu) * 1099511628211ULL;
}
static uint64_t hash_chat_msgs(const char *jid, const wa_chat_msg_t *ms, size_t n) {
    uint64_t h = fnv_str(1469598103934665603ULL ^ ((uint64_t)g_chat_lim << 48), jid);
    for (size_t i = 0; i < n; ++i) {
        h = (h ^ (uint64_t)ms[i].ts ^ ((uint64_t)ms[i].from_me << 56)) * 1099511628211ULL;
        h = fnv_str(fnv_str(fnv_str(fnv_str(fnv_str(fnv_str(h, ms[i].id), ms[i].text), ms[i].media_path), ms[i].reaction), ms[i].quoted), ms[i].sender);
    }
    return h ? h : 1;
}
void ui_render_messages(void) {
    static uint64_t last_hash = 0;
    if (!g_ui.box_chat) return;
    if (strcmp(g_ui.active_jid, g_chat_jid) != 0) { g_chat_lim = 30; snprintf(g_chat_jid, sizeof(g_chat_jid), "%s", g_ui.active_jid); }
    size_t cap = (size_t)(g_chat_lim < 256 ? g_chat_lim + 1 : 256);
    wa_chat_msg_t *msgs = g_ui.active_jid[0] ? malloc(cap * sizeof(*msgs)) : NULL;
    size_t n = msgs ? store_get_messages(g_ui.active_jid, msgs, cap) : 0;
    int has_more = (g_chat_lim < 256 && n > (size_t)g_chat_lim);
    size_t st = has_more ? 1 : 0;
    uint64_t h = g_ui.active_jid[0] ? (hash_chat_msgs(g_ui.active_jid, msgs + st, n - st) ^ ((uint64_t)ui_msel_active() << 63)) : 0;
    if (h == last_hash) {
        for (size_t i = st; i < n; ++i) if (g_ticks[i - st].da && g_ticks[i - st].st != msgs[i].status) {
            g_ticks[i - st].st = msgs[i].status;
            g_object_set_data(G_OBJECT(g_ticks[i - st].da), "tick_st", GINT_TO_POINTER(msgs[i].status));
            gtk_widget_queue_draw(g_ticks[i - st].da);
        }
        free(msgs); return;
    }
    last_hash = h; memset(g_ticks, 0, sizeof(g_ticks));
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_ui.box_chat)); c;) { GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_box_remove(g_ui.box_chat, c); c = nx; }
    if (!msgs) return;
    if (n > st) {
        snprintf(g_old_id, sizeof(g_old_id), "%s", msgs[st].id); g_old_fme = msgs[st].from_me; g_old_ts = msgs[st].ts;
        if (has_more || g_old_id[0]) {
            GtkWidget *bm = gtk_button_new_with_label(has_more ? "Muat pesan lebih lama" : "Tarik pesan lama dari HP");
            gtk_widget_add_css_class(bm, "wa-chip"); gtk_widget_set_halign(bm, GTK_ALIGN_CENTER);
            g_signal_connect(bm, "clicked", G_CALLBACK(on_load_more), GINT_TO_POINTER(has_more)); gtk_box_append(g_ui.box_chat, bm);
        }
    }
    time_t now = time(NULL); struct tm tm_now; wa_localtime(&now, &tm_now); int last_day = -1, prev_me = -1;
    for (size_t i = st; i < n; ++i) {
        struct tm tm_val; time_t t = (time_t)msgs[i].ts; wa_localtime(&t, &tm_val);
        int day_key = tm_val.tm_year * 400 + tm_val.tm_yday;
        if (day_key != last_day) {
            last_day = day_key; prev_me = -1; char dstr[32]; fmt_date_pill(&tm_now, &tm_val, dstr, sizeof(dstr));
            GtkWidget *pill = gtk_label_new(dstr); gtk_widget_add_css_class(pill, "date-pill"); gtk_widget_set_halign(pill, GTK_ALIGN_CENTER); gtk_box_append(g_ui.box_chat, pill);
        }
        int cont = (prev_me == msgs[i].from_me); prev_me = msgs[i].from_me;
        char tstr[24]; snprintf(tstr, sizeof(tstr), "%s%02d:%02d", ui_star_is(msgs[i].id) ? "\xE2\x98\x85 " : "", tm_val.tm_hour, tm_val.tm_min);
        int is_doc = (strncmp(msgs[i].text, "[Dokumen] ", 10) == 0), is_img = (strncmp(msgs[i].text, "[Gambar]", 8) == 0);
        GtkWidget *mw = ui_make_media_widget(&msgs[i]), *lp = (!is_doc && !mw) ? ui_maybe_link_preview(msgs[i].text) : NULL;
        int vert = (is_doc || mw || lp || msgs[i].quoted[0] || (msgs[i].sender[0] && !msgs[i].from_me));
        GtkWidget *bubble = gtk_box_new(vert ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, vert ? 4 : 8);
        gtk_widget_add_css_class(bubble, msgs[i].from_me ? "bubble-me" : "bubble-them");
        if (cont) gtk_widget_add_css_class(bubble, "bubble-cont");
        if (msgs[i].reaction[0]) gtk_widget_set_margin_bottom(bubble, 14);
        int is_grp_in = (msgs[i].sender[0] && !msgs[i].from_me);
        if (is_grp_in) gtk_box_append(GTK_BOX(bubble), ui_make_sender_label(msgs[i].sender));
        if (msgs[i].quoted[0]) gtk_box_append(GTK_BOX(bubble), ui_make_quote_card(&msgs[i], msgs, n));
        GtkWidget *ts = gtk_label_new(tstr), *meta = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
        gtk_widget_add_css_class(ts, "bubble-time"); gtk_widget_set_valign(meta, GTK_ALIGN_END); gtk_widget_set_halign(meta, GTK_ALIGN_END); gtk_box_append(GTK_BOX(meta), ts);
        if (msgs[i].from_me) { g_ticks[i - st].da = ui_make_tick_widget(msgs[i].status); g_ticks[i - st].st = msgs[i].status; gtk_box_append(GTK_BOX(meta), g_ticks[i - st].da); }
        ui_pack_bubble_body(bubble, &msgs[i], mw, lp, meta, is_doc, is_img, vert);
        GtkWidget *row = ui_wrap_bubble_hover(bubble, &msgs[i]);
        if (!cont) gtk_widget_set_margin_top(row, 6);
        ui_msel_add_check(row, msgs[i].id, msgs[i].from_me);
        if (is_grp_in) gtk_box_prepend(GTK_BOX(row), ui_make_sender_avatar(msgs[i].sender));
        if (msgs[i].id[0]) g_object_set_data_full(G_OBJECT(row), "msg_id", strdup(msgs[i].id), free);
        gtk_box_append(g_ui.box_chat, row);
    }
    free(msgs); if (!g_keep_scroll) g_idle_add(ui_scroll_chat_bottom, NULL); g_keep_scroll = 0;
}
