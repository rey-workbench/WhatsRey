#include "ui/internal.h"
#include "config/compat.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct { char jid[128]; uint64_t h; GtkWidget *row, *ln, *lt, *lp, *ub, *tk, *mi; } srow_t;
static srow_t g_srows[100]; static size_t g_srow_n = 0;
static void clear_lb(void) { g_srow_n = 0; for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_ui.lb_contacts)); c;) { GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_list_box_remove(g_ui.lb_contacts, c); c = nx; } }
void ui_fmt_contact_time(int64_t ts, char *out, size_t cap) {
    if (ts <= 0) { out[0] = '\0'; return; }
    time_t now = time(NULL), t = (time_t)ts; struct tm tn, tv;
    wa_localtime(&now, &tn); wa_localtime(&t, &tv);
    if (tn.tm_year == tv.tm_year && tn.tm_yday == tv.tm_yday) snprintf(out, cap, "%02d:%02d", tv.tm_hour, tv.tm_min);
    else if (tn.tm_year == tv.tm_year && tn.tm_yday == tv.tm_yday + 1) snprintf(out, cap, "Kemarin");
    else snprintf(out, cap, "%02d/%02d", tv.tm_mday, tv.tm_mon + 1);
}
static uint64_t hash_row(const char *d, const char *t, const char *m, int u, int has_pp, int st) {
    uint64_t h = 1469598103934665603ULL ^ (uint64_t)u ^ ((uint64_t)has_pp << 32) ^ ((uint64_t)st << 40);
    const char *ss[3] = {d, t, m};
    for (int j = 0; j < 3; ++j) for (const char *p = ss[j]; *p; ++p) h = (h ^ (uint8_t)*p) * 1099511628211ULL;
    return h ? h : 1;
}
static void fmt_row_fields(const wa_contact_t *c, char *disp, size_t dcap, char *tstr, size_t tcap, char *pp, size_t pcap) {
    char num[128]; ui_format_jid(c->jid, num, sizeof(num));
    if (c->name[0] == '~') snprintf(disp, dcap, "%s", strcmp(num, "Pengguna") == 0 ? c->name : num);
    else snprintf(disp, dcap, "%s", c->name[0] ? c->name : num);
    store_jid_path("pp_", c->jid, ".jpg", pp, pcap); ui_fmt_contact_time(c->last_ts, tstr, tcap);
}
static void set_unread_lbl(GtkWidget *ub, int u) {
    char ustr[16]; snprintf(ustr, sizeof(ustr), "%d", u);
    gtk_label_set_text(GTK_LABEL(ub), ustr); gtk_widget_set_visible(ub, u > 0);
}
static void set_row_preview(GtkWidget *lp, GtkWidget *tk, GtkWidget *mi, const char *txt, const char *ico, int st, int typ) {
    ui_set_formatted_text(GTK_LABEL(lp), txt, 0); gtk_widget_set_visible(mi, ico != NULL); if (ico) gtk_image_set_from_icon_name(GTK_IMAGE(mi), ico);
    if (typ) gtk_widget_add_css_class(lp, "contact-typing"); else gtk_widget_remove_css_class(lp, "contact-typing");
    g_object_set_data(G_OBJECT(tk), "tick_st", GINT_TO_POINTER(st)); gtk_widget_set_visible(tk, st > 0); gtk_widget_queue_draw(tk);
}
void ui_render_contacts(void) {
    if (!g_ui.lb_contacts) return;
    g_ui.rendering_contacts = true;
    if (g_ui.search_query[0]) { clear_lb(); ui_render_search_results(); g_ui.rendering_contacts = false; return; }
    wa_contact_t *cs = malloc(STORE_MAX_CONTACTS * sizeof(*cs));
    if (!cs) { g_ui.rendering_contacts = false; return; }
    size_t n = store_get_contacts(cs, STORE_MAX_CONTACTS), idx[100], shown = 0; int tot_u = 0;
    for (int pass = 0; pass < 2; ++pass) for (size_t i = 0; i < n; ++i) {
        if (ui_pin_is(cs[i].jid) != (pass == 0)) continue;
        int is_grp = strstr(cs[i].jid, "@g.us") != NULL, is_nl = strstr(cs[i].jid, "@newsletter") != NULL || strcmp(cs[i].jid, "status@broadcast") == 0;
        if (!is_nl) { tot_u += cs[i].unread; if (shown < 100 && !(g_ui.filter_mode == 1 && !is_grp) && !(g_ui.filter_mode == 2 && cs[i].unread <= 0)) idx[shown++] = i; }
    }
    if (g_ui.lbl_badge) set_unread_lbl(GTK_WIDGET(g_ui.lbl_badge), tot_u);
    int same = (shown == g_srow_n && g_srow_n > 0);
    for (size_t k = 0; same && k < shown; ++k) if (strcmp(g_srows[k].jid, cs[idx[k]].jid) != 0) same = 0;
    if (same) {
        GtkWidget *act = NULL;
        for (size_t k = 0; k < shown; ++k) {
            const wa_contact_t *c = &cs[idx[k]]; char disp[160], tstr[16], pp[576]; int st, typ; const char *ico = NULL;
            const char *pv = ui_contact_preview(c, &st, &typ, &ico); fmt_row_fields(c, disp, sizeof(disp), tstr, sizeof(tstr), pp, sizeof(pp));
            uint64_t rh = hash_row(disp, tstr, pv, c->unread, g_file_test(pp, G_FILE_TEST_EXISTS), st ^ (typ << 8));
            if (rh != g_srows[k].h) {
                gtk_label_set_text(GTK_LABEL(g_srows[k].ln), disp); gtk_label_set_text(GTK_LABEL(g_srows[k].lt), tstr);
                set_row_preview(g_srows[k].lp, g_srows[k].tk, g_srows[k].mi, pv, ico, st, typ); set_unread_lbl(g_srows[k].ub, c->unread); g_srows[k].h = rh;
            }
            if (g_ui.active_jid[0] && strcmp(c->jid, g_ui.active_jid) == 0) act = g_srows[k].row;
        }
        if (act) gtk_list_box_select_row(g_ui.lb_contacts, GTK_LIST_BOX_ROW(act));
        free(cs); g_ui.rendering_contacts = false; return;
    }
    clear_lb(); GtkWidget *active_row = NULL;
    for (size_t k = 0; k < shown; ++k) {
        const wa_contact_t *c = &cs[idx[k]]; char disp[160], tstr[16], pp[576]; int st, typ; const char *ico = NULL;
        const char *pv = ui_contact_preview(c, &st, &typ, &ico); fmt_row_fields(c, disp, sizeof(disp), tstr, sizeof(tstr), pp, sizeof(pp));
        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        gtk_widget_set_halign(hb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(hb, TRUE);
        gtk_widget_set_margin_top(hb, 8); gtk_widget_set_margin_bottom(hb, 8); gtk_widget_set_margin_start(hb, 10); gtk_widget_set_margin_end(hb, 10);
        gtk_box_append(GTK_BOX(hb), ui_make_avatar(pp, 44));
        gtk_widget_set_halign(vb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER);
        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6), *bot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_set_halign(top, GTK_ALIGN_FILL); gtk_widget_set_hexpand(top, TRUE);
        if (strstr(c->jid, "@g.us") && !c->name[0]) gtk_widget_add_css_class(hb, "shimmer-row");
        GtkWidget *ln = gtk_label_new(disp), *lt = gtk_label_new(tstr), *lp = gtk_label_new(NULL), *ub = gtk_label_new(""); ui_set_formatted_text(GTK_LABEL(lp), pv, 0);
        GtkWidget *tk = ui_make_tick_widget(st), *mi = gtk_image_new_from_icon_name(ico ? ico : "image-x-generic-symbolic"); gtk_image_set_pixel_size(GTK_IMAGE(mi), 14); gtk_widget_set_valign(mi, GTK_ALIGN_CENTER); gtk_widget_add_css_class(mi, "contact-preview"); gtk_widget_set_visible(mi, ico != NULL);
        gtk_widget_set_valign(tk, GTK_ALIGN_CENTER); gtk_widget_set_margin_bottom(tk, 0); gtk_widget_set_visible(tk, st > 0);
        gtk_widget_add_css_class(ln, "contact-name"); gtk_widget_add_css_class(lt, "contact-time"); gtk_widget_add_css_class(lp, "contact-preview"); gtk_widget_add_css_class(ub, "unread-badge"); if (typ) gtk_widget_add_css_class(lp, "contact-typing");
        gtk_label_set_xalign(GTK_LABEL(ln), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END); gtk_widget_set_halign(ln, GTK_ALIGN_FILL); gtk_widget_set_hexpand(ln, TRUE);
        gtk_label_set_xalign(GTK_LABEL(lp), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(lp), PANGO_ELLIPSIZE_END); gtk_widget_set_halign(lp, GTK_ALIGN_FILL); gtk_widget_set_hexpand(lp, TRUE);
        set_unread_lbl(ub, c->unread); gtk_widget_set_valign(ub, GTK_ALIGN_CENTER); gtk_box_append(GTK_BOX(top), ln); gtk_box_append(GTK_BOX(top), lt); gtk_box_append(GTK_BOX(bot), tk); gtk_box_append(GTK_BOX(bot), mi); gtk_box_append(GTK_BOX(bot), lp); gtk_box_append(GTK_BOX(bot), ub);
        gtk_box_append(GTK_BOX(vb), top); gtk_box_append(GTK_BOX(vb), bot); gtk_box_append(GTK_BOX(hb), vb);
        GtkWidget *row = gtk_list_box_row_new(); gtk_widget_set_focusable(row, FALSE); gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hb);
        g_object_set_data_full(G_OBJECT(row), "jid", strdup(c->jid), free); ui_attach_contact_rclick(row); gtk_list_box_append(g_ui.lb_contacts, row);
        g_srows[g_srow_n++] = (srow_t){ .h = hash_row(disp, tstr, pv, c->unread, g_file_test(pp, G_FILE_TEST_EXISTS), st ^ (typ << 8)), .row = row, .ln = ln, .lt = lt, .lp = lp, .ub = ub, .tk = tk, .mi = mi };
        snprintf(g_srows[g_srow_n - 1].jid, 128, "%s", c->jid);
        if (g_ui.active_jid[0] && strcmp(c->jid, g_ui.active_jid) == 0) active_row = row;
    }
    if (active_row) gtk_list_box_select_row(g_ui.lb_contacts, GTK_LIST_BOX_ROW(active_row));
    free(cs); g_ui.rendering_contacts = false;
}
