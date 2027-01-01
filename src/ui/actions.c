#include "internal.h"
#include "store/session.h"
#include "store/store.h"
#include <stdio.h>
#include <string.h>
static GLogWriterOutput gtk_warn_writer(GLogLevelFlags lvl, const GLogField *f, gsize nf, gpointer d) {
    (void)d;
    if (lvl == G_LOG_LEVEL_WARNING) for (gsize i = 0; i < nf; ++i)
        if (!strcmp(f[i].key, "MESSAGE") && f[i].value && strstr(f[i].value, "reported baselines of minimum -2147483648")) return G_LOG_WRITER_HANDLED;
    return g_log_writer_default(lvl, f, nf, NULL);
}
void ui_install_log_filter(void) { g_log_set_writer_func(gtk_warn_writer, NULL, NULL); }
void ui_on_reset_session(GtkButton *btn, gpointer data) {
    (void)btn; (void)data; if (g_ui.reset_cb) g_ui.reset_cb(); g_ui.active_jid[0] = '\0';
    ui_render_contacts(); ui_render_messages(); ui_gtk_set_state("RESET", "Memuat ulang sesi...");
}

void ui_on_toggle_add(GtkButton *btn, gpointer data) { (void)btn; (void)data; ui_open_new_chat(); }
void ui_on_toggle_logs(GtkButton *btn, gpointer data) {
    (void)btn; (void)data;
    if (!g_ui.logs_revealer) return;
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_ui.logs_revealer),
        !gtk_revealer_get_reveal_child(GTK_REVEALER(g_ui.logs_revealer)));
}

void ui_on_add_chat(GtkButton *btn, gpointer data) {
    (void)btn; (void)data;
    const char *raw = g_ui.ent_add_jid ? gtk_editable_get_text(GTK_EDITABLE(g_ui.ent_add_jid)) : NULL;
    if (!raw || !raw[0]) return;
    char jid[128];
    snprintf(jid, sizeof(jid), strchr(raw, '@') ? "%s" : "%s@s.whatsapp.net", raw);
    store_upsert_contact(jid, NULL);
    gtk_editable_set_text(GTK_EDITABLE(g_ui.ent_add_jid), "");
    if (g_ui.box_add_bar) gtk_widget_set_visible(g_ui.box_add_bar, FALSE);
    ui_render_contacts(); ui_select_chat(jid);
}

void ui_on_search_changed(GtkEditable *ed, gpointer data) {
    (void)data;
    const char *q = gtk_editable_get_text(ed);
    snprintf(g_ui.search_query, sizeof(g_ui.search_query), "%s", q ? q : "");
    if (g_ui.ent_search) gtk_entry_set_icon_from_icon_name(g_ui.ent_search, GTK_ENTRY_ICON_SECONDARY, g_ui.search_query[0] ? "window-close-symbolic" : NULL);
    ui_render_contacts();
}

void ui_on_search_icon(GtkEntry *e, GtkEntryIconPosition pos, gpointer data) {
    (void)data; if (pos == GTK_ENTRY_ICON_SECONDARY) gtk_editable_set_text(GTK_EDITABLE(e), "");
}

void ui_on_filter_chip(GtkButton *btn, gpointer data) {
    g_ui.filter_mode = GPOINTER_TO_INT(data);
    GtkWidget *chips[3] = {g_ui.chip_all, g_ui.chip_groups, g_ui.chip_direct};
    for (int i = 0; i < 3; ++i) {
        if (!chips[i]) continue;
        if (chips[i] == GTK_WIDGET(btn)) gtk_widget_add_css_class(chips[i], "wa-chip-active");
        else gtk_widget_remove_css_class(chips[i], "wa-chip-active");
    }
    ui_render_contacts();
}

void ui_on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data) {
    (void)box; (void)data;
    if (g_ui.rendering_contacts) return;
    const char *jid = row ? g_object_get_data(G_OBJECT(row), "jid") : NULL;
    if (jid) ui_select_chat(jid);
}

static void trigger_send(void) {
    if (!g_ui.ent_msg || !g_ui.active_jid[0] || !g_ui.send_cb) return;
    GtkTextBuffer *tb = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_ui.ent_msg));
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(tb, &s, &e);
    char *txt = gtk_text_buffer_get_text(tb, &s, &e, FALSE);
    if (!txt || !txt[0]) { g_free(txt); return; }
    if (g_ui.edit_id[0] && g_ui.action_cb) {
        g_ui.action_cb(g_ui.active_jid, 3, g_ui.edit_id, 1, txt);
        ui_set_composer_mode(0, NULL, 0, NULL);
    } else if (g_ui.reply_id[0] && g_ui.action_cb) {
        g_ui.action_cb(g_ui.active_jid, 1, g_ui.reply_id, g_ui.reply_from_me, txt);
        ui_set_composer_mode(0, NULL, 0, NULL);
    } else g_ui.send_cb(g_ui.active_jid, txt);
    gtk_text_buffer_set_text(tb, "", 0);
    g_free(txt);
}

void ui_on_send_btn(GtkButton *btn, gpointer data) { (void)btn; (void)data; trigger_send(); }

void ui_on_draw_qr(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data) {
    (void)area; (void)data;
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0); cairo_paint(cr);
    if (!g_ui.has_qr) return;
    int sz = qrcodegen_getSize(g_ui.qr_modules);
    double sc = (double)(w < h ? w : h) / (double)(sz + 4);
    double ox = (w - sc * sz) / 2.0, oy = (h - sc * sz) / 2.0;
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    for (int y = 0; y < sz; ++y) for (int x = 0; x < sz; ++x)
        if (qrcodegen_getModule(g_ui.qr_modules, x, y)) cairo_rectangle(cr, ox + x * sc, oy + y * sc, sc + 0.5, sc + 0.5);
    cairo_fill(cr);
}
