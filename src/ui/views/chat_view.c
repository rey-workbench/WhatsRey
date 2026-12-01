#include "ui/internal.h"
#include "config/compat.h"
#include "wa/wa.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static gboolean scroll_chat_bottom(gpointer data) {
    (void)data; if (!g_ui.sw_chat) return G_SOURCE_REMOVE;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(g_ui.sw_chat);
    gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj)); return G_SOURCE_REMOVE;
}
static void fmt_date_pill(const struct tm *tn, const struct tm *tv, char *out, size_t cap) {
    if (tn->tm_year == tv->tm_year && tn->tm_yday == tv->tm_yday) snprintf(out, cap, "Hari ini");
    else if (tn->tm_year == tv->tm_year && tn->tm_yday == tv->tm_yday + 1) snprintf(out, cap, "Kemarin");
    else snprintf(out, cap, "%02d/%02d/%04d", tv->tm_mday, tv->tm_mon + 1, tv->tm_year + 1900);
}
GtkWidget *ui_build_chat_view(void) {
    GtkWidget *ov = gtk_overlay_new(), *sw = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(ov, TRUE); gtk_widget_set_vexpand(ov, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), ui_build_chat_bg());
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_add_css_class(sw, "wa-chat-bg"); gtk_widget_set_hexpand(sw, TRUE); gtk_widget_set_vexpand(sw, TRUE);
    g_ui.sw_chat = GTK_SCROLLED_WINDOW(sw);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(box, TRUE); gtk_widget_set_halign(box, GTK_ALIGN_FILL);
    gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24);
    g_ui.box_chat = GTK_BOX(box);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), sw); return ov;
}

void ui_render_messages(void) {
    if (!g_ui.box_chat) return;
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_ui.box_chat)); c;) { GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_box_remove(g_ui.box_chat, c); c = nx; }
    if (!g_ui.active_jid[0]) return;
    wa_chat_msg_t *msgs = malloc(256 * sizeof(*msgs)); if (!msgs) return;
    size_t n = store_get_messages(g_ui.active_jid, msgs, 256), start = n > 80 ? n - 80 : 0;
    time_t now = time(NULL); struct tm tm_now; wa_localtime(&now, &tm_now); int last_day = -1;
    for (size_t i = start; i < n; ++i) {
        struct tm tm_val; time_t t = (time_t)msgs[i].ts; wa_localtime(&t, &tm_val);
        int day_key = tm_val.tm_year * 400 + tm_val.tm_yday;
        if (day_key != last_day) {
            last_day = day_key; char dstr[32]; fmt_date_pill(&tm_now, &tm_val, dstr, sizeof(dstr));
            GtkWidget *pill = gtk_label_new(dstr); gtk_widget_add_css_class(pill, "date-pill");
            gtk_widget_set_halign(pill, GTK_ALIGN_CENTER); gtk_box_append(g_ui.box_chat, pill);
        }
        char tstr[16]; snprintf(tstr, sizeof(tstr), "%02d:%02d", tm_val.tm_hour, tm_val.tm_min);
        int is_doc = (strncmp(msgs[i].text, "[Dokumen] ", 10) == 0);
        GtkWidget *mw = ui_make_media_widget(&msgs[i]);
        int vert = (is_doc || mw || msgs[i].quoted[0] || (msgs[i].sender[0] && !msgs[i].from_me));
        GtkWidget *bubble = gtk_box_new(vert ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, vert ? 4 : 8);
        gtk_widget_add_css_class(bubble, msgs[i].from_me ? "bubble-me" : "bubble-them");
        if (msgs[i].reaction[0]) gtk_widget_set_margin_bottom(bubble, 14);
    if (msgs[i].sender[0] && !msgs[i].from_me) {
        char sdisp[144], qj[96], cn[64];
        snprintf(sdisp, sizeof(sdisp), "%s", msgs[i].sender);
        if (sdisp[0] >= '0' && sdisp[0] <= '9' && !strchr(sdisp, '~')) {
            snprintf(qj, sizeof(qj), "%s@s.whatsapp.net", msgs[i].sender);
            if (store_get_contact_name(qj, cn, sizeof(cn)) == 0)
                snprintf(sdisp, sizeof(sdisp), cn[0] == '~' ? "~ %s  +%s" : "%s", cn[0] == '~' ? cn + 1 : cn, msgs[i].sender);
        }
        GtkWidget *sl = gtk_label_new(sdisp);
        gtk_widget_add_css_class(sl, "bubble-sender"); gtk_label_set_xalign(GTK_LABEL(sl), 0.0f); gtk_box_append(GTK_BOX(bubble), sl);
    }
        if (msgs[i].quoted[0]) {
            GtkWidget *ql = gtk_label_new(msgs[i].quoted);
            gtk_widget_add_css_class(ql, "bubble-quote"); gtk_label_set_xalign(GTK_LABEL(ql), 0.0f);
            gtk_box_append(GTK_BOX(bubble), ql);
        }
        GtkWidget *ts = gtk_label_new(tstr), *meta = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
        gtk_widget_add_css_class(ts, "bubble-time");
        gtk_widget_set_valign(meta, GTK_ALIGN_END); gtk_widget_set_halign(meta, GTK_ALIGN_END);
        gtk_box_append(GTK_BOX(meta), ts);
        if (msgs[i].from_me) gtk_box_append(GTK_BOX(meta), ui_make_tick_widget(msgs[i].status));
        if (is_doc) gtk_box_append(GTK_BOX(bubble), ui_make_doc_card(msgs[i].text + 10));
        else if (mw) gtk_box_append(GTK_BOX(bubble), mw);
        else {
            GtkWidget *lt = gtk_label_new(msgs[i].text); gtk_widget_add_css_class(lt, "bubble-text");
            gtk_label_set_wrap(GTK_LABEL(lt), TRUE); gtk_label_set_wrap_mode(GTK_LABEL(lt), PANGO_WRAP_WORD_CHAR);
            gtk_label_set_max_width_chars(GTK_LABEL(lt), 46); gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
            gtk_label_set_selectable(GTK_LABEL(lt), TRUE); gtk_box_append(GTK_BOX(bubble), lt);
        } gtk_box_append(GTK_BOX(bubble), meta);
        gtk_box_append(g_ui.box_chat, ui_wrap_bubble_hover(bubble, &msgs[i]));
    }
    free(msgs); g_idle_add(scroll_chat_bottom, NULL);
}
void ui_select_chat(const char *jid) {
    if (!jid || !jid[0]) return;
    snprintf(g_ui.active_jid, sizeof(g_ui.active_jid), "%s", jid);
    char disp[128], pp[576], gm[8] = {0};
    if (strstr(jid, "@g.us")) wa_group_get_members(jid, gm, sizeof(gm));
    if ((store_get_contact_name(jid, disp, sizeof(disp)) != 0 || (strstr(jid, "@g.us") && !gm[0])) && g_ui.lookup_cb) g_ui.lookup_cb(jid);
    store_jid_path("pp_", jid, ".jpg", pp, sizeof(pp));
    if (!g_file_test(pp, G_FILE_TEST_EXISTS) && g_ui.pp_cb) g_ui.pp_cb(jid);
    if (g_ui.presence_cb) g_ui.presence_cb(jid);
    if (g_ui.read_cb) g_ui.read_cb(jid);
    ui_update_chat_header(); ui_render_messages();
}
