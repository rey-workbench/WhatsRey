#include "ui/internal.h"

#include "store/store.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *highlight_markup(const char *text, const char *q) {
    size_t ql = strlen(q);
    const char *hit = NULL;
    for (const char *p = text; *p && ql > 0; ++p) {
        size_t i = 0;
        while (i < ql && tolower((unsigned char)p[i]) == tolower((unsigned char)q[i])) i++;
        if (i == ql) { hit = p; break; }
    }
    if (!hit) return g_markup_escape_text(text, -1);
    char *pre = g_markup_escape_text(text, (gssize)(hit - text));
    char *mid = g_markup_escape_text(hit, (gssize)ql);
    char *post = g_markup_escape_text(hit + ql, -1);
    char *res = g_strdup_printf("%s<span foreground=\"#25d366\" weight=\"bold\">%s</span>%s", pre, mid, post);
    g_free(pre); g_free(mid); g_free(post);
    return res;
}

static void add_section_header(const char *title) {
    GtkWidget *lbl = gtk_label_new(title);
    gtk_widget_add_css_class(lbl, "search-section");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_widget_set_halign(lbl, GTK_ALIGN_FILL);
    GtkWidget *row = gtk_list_box_row_new();
    gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), lbl);
    gtk_list_box_append(g_ui.lb_contacts, row);
}

static void add_result_row(const char *jid, const char *pp, const char *title_markup,
                           const char *sub_markup, const char *tstr) {
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_halign(hb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(hb, TRUE);
    gtk_widget_set_margin_top(hb, 7); gtk_widget_set_margin_bottom(hb, 7);
    gtk_widget_set_margin_start(hb, 10); gtk_widget_set_margin_end(hb, 10);
    if (pp) gtk_box_append(GTK_BOX(hb), ui_make_avatar(pp, 44));
    gtk_widget_set_halign(vb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER);
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(top, GTK_ALIGN_FILL); gtk_widget_set_hexpand(top, TRUE);
    GtkWidget *ln = gtk_label_new(NULL), *lt = gtk_label_new(tstr), *lp = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(ln), title_markup); gtk_label_set_markup(GTK_LABEL(lp), sub_markup);
    gtk_widget_add_css_class(ln, "contact-name"); gtk_widget_add_css_class(lt, "contact-time"); gtk_widget_add_css_class(lp, "contact-preview");
    gtk_label_set_xalign(GTK_LABEL(ln), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
    gtk_widget_set_halign(ln, GTK_ALIGN_FILL); gtk_widget_set_hexpand(ln, TRUE);
    gtk_label_set_xalign(GTK_LABEL(lp), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(lp), PANGO_ELLIPSIZE_END);
    gtk_widget_set_halign(lp, GTK_ALIGN_FILL); gtk_widget_set_hexpand(lp, TRUE);
    gtk_box_append(GTK_BOX(top), ln); gtk_box_append(GTK_BOX(top), lt);
    gtk_box_append(GTK_BOX(vb), top); gtk_box_append(GTK_BOX(vb), lp); gtk_box_append(GTK_BOX(hb), vb);
    GtkWidget *row = gtk_list_box_row_new();
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hb);
    g_object_set_data_full(G_OBJECT(row), "jid", strdup(jid), free);
    gtk_list_box_append(g_ui.lb_contacts, row);
}

void ui_render_search_results(void) {
    wa_contact_t *cs = malloc(STORE_MAX_CONTACTS * sizeof(*cs));
    wa_chat_msg_t *ms = malloc(64 * sizeof(*ms));
    if (!cs || !ms) { free(cs); free(ms); return; }
    size_t cn = store_get_contacts(cs, STORE_MAX_CONTACTS);
    int chat_hdr = 0;
    for (size_t i = 0; i < cn; ++i) {
        char disp[128], pp[576], tstr[16];
        if (cs[i].name[0]) snprintf(disp, sizeof(disp), "%s", cs[i].name); else ui_format_jid(cs[i].jid, disp, sizeof(disp));
        char *hm = highlight_markup(disp, g_ui.search_query);
        if (!strstr(hm, "#25d366")) { g_free(hm); continue; }
        if (!chat_hdr) { add_section_header("Chat"); chat_hdr = 1; }
        store_jid_path("pp_", cs[i].jid, ".jpg", pp, sizeof(pp));
        ui_fmt_contact_time(cs[i].last_ts, tstr, sizeof(tstr));
        char *sub = g_markup_escape_text(cs[i].last_msg, -1);
        add_result_row(cs[i].jid, pp, hm, sub, tstr);
        g_free(hm); g_free(sub);
    }
    size_t mn = store_search_messages(g_ui.search_query, ms, 64);
    if (mn > 0) add_section_header("Pesan");
    for (size_t i = 0; i < mn; ++i) {
        char disp[128], tstr[16];
        if (store_get_contact_name(ms[i].jid, disp, sizeof(disp)) != 0) ui_format_jid(ms[i].jid, disp, sizeof(disp));
        ui_fmt_contact_time(ms[i].ts, tstr, sizeof(tstr));
        char *nm = g_markup_escape_text(disp, -1), *tm = highlight_markup(ms[i].text, g_ui.search_query);
        add_result_row(ms[i].jid, NULL, nm, tm, tstr);
        g_free(nm); g_free(tm);
    }
    free(cs); free(ms);
}
