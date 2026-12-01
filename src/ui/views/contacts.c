#include "ui/internal.h"
#include "config/compat.h"

#include "store/store.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void ui_fmt_contact_time(int64_t ts, char *out, size_t cap) {
    if (ts <= 0) { out[0] = '\0'; return; }
    time_t now = time(NULL), t = (time_t)ts;
    struct tm tm_now, tm_val;
    wa_localtime(&now, &tm_now); wa_localtime(&t, &tm_val);
    if (tm_now.tm_year == tm_val.tm_year && tm_now.tm_yday == tm_val.tm_yday)
        snprintf(out, cap, "%02d:%02d", tm_val.tm_hour, tm_val.tm_min);
    else if (tm_now.tm_year == tm_val.tm_year && tm_now.tm_yday == tm_val.tm_yday + 1)
        snprintf(out, cap, "Kemarin");
    else snprintf(out, cap, "%02d/%02d", tm_val.tm_mday, tm_val.tm_mon + 1);
}

void ui_render_contacts(void) {
    if (!g_ui.lb_contacts) return;
    g_ui.rendering_contacts = true;
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_ui.lb_contacts)); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c);
        gtk_list_box_remove(g_ui.lb_contacts, c); c = nx;
    }
    if (g_ui.search_query[0]) { ui_render_search_results(); g_ui.rendering_contacts = false; return; }
    wa_contact_t *cs = malloc(STORE_MAX_CONTACTS * sizeof(*cs));
    if (!cs) { g_ui.rendering_contacts = false; return; }
    size_t n = store_get_contacts(cs, STORE_MAX_CONTACTS);
    int total_unread = 0;
    for (size_t i = 0; i < n; ++i) total_unread += cs[i].unread;
    if (g_ui.lbl_badge) {
        char bstr[16]; snprintf(bstr, sizeof(bstr), "%d", total_unread);
        gtk_label_set_text(g_ui.lbl_badge, bstr);
        gtk_widget_set_visible(GTK_WIDGET(g_ui.lbl_badge), total_unread > 0);
    }
    GtkWidget *active_row = NULL;
    size_t shown = 0;
    for (size_t i = 0; i < n && shown < 100; ++i) {
        int is_grp = strstr(cs[i].jid, "@g.us") != NULL;
        if ((g_ui.filter_mode == 1 && !is_grp) || (g_ui.filter_mode == 2 && is_grp)) continue;
        ++shown;
        char disp[160], num[128], pp[576], tstr[16];
        ui_format_jid(cs[i].jid, num, sizeof(num));
        if (cs[i].name[0] == '~') snprintf(disp, sizeof(disp), "%s  %s", num, cs[i].name);
        else if (cs[i].name[0]) snprintf(disp, sizeof(disp), "%s", cs[i].name);
        else snprintf(disp, sizeof(disp), "%s", num);
        store_jid_path("pp_", cs[i].jid, ".jpg", pp, sizeof(pp)); ui_fmt_contact_time(cs[i].last_ts, tstr, sizeof(tstr));

        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        gtk_widget_set_halign(hb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(hb, TRUE);
        gtk_widget_set_margin_top(hb, 8); gtk_widget_set_margin_bottom(hb, 8);
        gtk_widget_set_margin_start(hb, 10); gtk_widget_set_margin_end(hb, 10);
        gtk_box_append(GTK_BOX(hb), ui_make_avatar(pp, 44));
        gtk_widget_set_halign(vb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER);
        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_set_halign(top, GTK_ALIGN_FILL); gtk_widget_set_hexpand(top, TRUE);
        int shim = (is_grp && !cs[i].name[0]);
        if (shim) gtk_widget_add_css_class(hb, "shimmer-row");
        GtkWidget *ln = gtk_label_new(disp), *lt = gtk_label_new(tstr), *lp = gtk_label_new(cs[i].last_msg);
        gtk_widget_add_css_class(ln, "contact-name"); gtk_widget_add_css_class(lt, "contact-time"); gtk_widget_add_css_class(lp, "contact-preview");
        gtk_label_set_xalign(GTK_LABEL(ln), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
        gtk_widget_set_halign(ln, GTK_ALIGN_FILL); gtk_widget_set_hexpand(ln, TRUE);
        gtk_label_set_xalign(GTK_LABEL(lp), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(lp), PANGO_ELLIPSIZE_END);
        gtk_widget_set_halign(lp, GTK_ALIGN_FILL); gtk_widget_set_hexpand(lp, TRUE);
        gtk_box_append(GTK_BOX(top), ln); gtk_box_append(GTK_BOX(top), lt);
        GtkWidget *bot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_box_append(GTK_BOX(bot), lp);
        if (cs[i].unread > 0) {
            char ustr[16]; snprintf(ustr, sizeof(ustr), "%d", cs[i].unread);
            GtkWidget *ub = gtk_label_new(ustr);
            gtk_widget_add_css_class(ub, "unread-badge");
            gtk_box_append(GTK_BOX(bot), ub);
        }
        gtk_box_append(GTK_BOX(vb), top); gtk_box_append(GTK_BOX(vb), bot); gtk_box_append(GTK_BOX(hb), vb);

        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hb);
        g_object_set_data_full(G_OBJECT(row), "jid", strdup(cs[i].jid), free);
        gtk_list_box_append(g_ui.lb_contacts, row);
        if (g_ui.active_jid[0] && strcmp(cs[i].jid, g_ui.active_jid) == 0) active_row = row;
    }
    if (active_row) gtk_list_box_select_row(g_ui.lb_contacts, GTK_LIST_BOX_ROW(active_row));
    free(cs); g_ui.rendering_contacts = false;
}
