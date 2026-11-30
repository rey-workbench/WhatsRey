#include "ui/internal.h"

#include "store/store.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void ui_format_jid(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "%s", jid);
    char *at = strchr(out, '@'); if (at) *at = '\0';
    char *col = strchr(out, ':'); if (col) *col = '\0';
}

GtkWidget *ui_make_avatar(const char *pp_path, int size) {
    GtkWidget *slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(slot, size, size);
    gtk_widget_set_hexpand(slot, FALSE); gtk_widget_set_vexpand(slot, FALSE);
    gtk_widget_set_halign(slot, GTK_ALIGN_START); gtk_widget_set_valign(slot, GTK_ALIGN_CENTER);
    gtk_widget_set_overflow(slot, GTK_OVERFLOW_HIDDEN);
    int has_pp = pp_path && g_file_test(pp_path, G_FILE_TEST_EXISTS);
    GtkWidget *img = has_pp ? gtk_image_new_from_file(pp_path)
                            : gtk_image_new_from_icon_name("avatar-default-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(img), has_pp ? size : size / 2);
    gtk_widget_set_size_request(img, size, size);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER); gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(slot, has_pp ? "avatar" : "avatar-default");
    gtk_box_append(GTK_BOX(slot), img);
    return slot;
}

static int ci_contains(const char *hay, const char *needle) {
    if (!needle[0]) return 1;
    size_t nl = strlen(needle);
    for (; *hay; ++hay) {
        size_t i = 0;
        while (i < nl && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static void fmt_contact_time(int64_t ts, char *out, size_t cap) {
    if (ts <= 0) { out[0] = '\0'; return; }
    time_t now = time(NULL), t = (time_t)ts;
    struct tm tm_now, tm_val;
    localtime_r(&now, &tm_now); localtime_r(&t, &tm_val);
    if (tm_now.tm_year == tm_val.tm_year && tm_now.tm_yday == tm_val.tm_yday)
        snprintf(out, cap, "%02d:%02d", tm_val.tm_hour, tm_val.tm_min);
    else if (tm_now.tm_year == tm_val.tm_year && tm_now.tm_yday == tm_val.tm_yday + 1)
        snprintf(out, cap, "Kemarin");
    else snprintf(out, cap, "%02d/%02d", tm_val.tm_mday, tm_val.tm_mon + 1);
}

void ui_render_contacts(void) {
    if (!g_ui.lb_contacts) return;
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_ui.lb_contacts)); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c);
        gtk_list_box_remove(g_ui.lb_contacts, c); c = nx;
    }
    wa_contact_t *cs = malloc(STORE_MAX_CONTACTS * sizeof(*cs));
    if (!cs) return;
    size_t n = store_get_contacts(cs, STORE_MAX_CONTACTS);
    if (g_ui.lbl_badge) gtk_widget_set_visible(GTK_WIDGET(g_ui.lbl_badge), FALSE);
    for (size_t i = 0; i < n; ++i) {
        int is_grp = strstr(cs[i].jid, "@g.us") != NULL;
        if ((g_ui.filter_mode == 1 && !is_grp) || (g_ui.filter_mode == 2 && is_grp)) continue;
        char disp[128], pp[576], tstr[16];
        if (cs[i].name[0]) snprintf(disp, sizeof(disp), "%s", cs[i].name); else ui_format_jid(cs[i].jid, disp, sizeof(disp));
        if (!ci_contains(disp, g_ui.search_query) && !ci_contains(cs[i].last_msg, g_ui.search_query)) continue;
        store_jid_path("pp_", cs[i].jid, ".jpg", pp, sizeof(pp)); fmt_contact_time(cs[i].last_ts, tstr, sizeof(tstr));

        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        gtk_widget_set_halign(hb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(hb, TRUE);
        gtk_widget_set_margin_top(hb, 8); gtk_widget_set_margin_bottom(hb, 8);
        gtk_widget_set_margin_start(hb, 10); gtk_widget_set_margin_end(hb, 10);
        gtk_box_append(GTK_BOX(hb), ui_make_avatar(pp, 44));
        gtk_widget_set_halign(vb, GTK_ALIGN_FILL); gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER);
        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_set_halign(top, GTK_ALIGN_FILL); gtk_widget_set_hexpand(top, TRUE);
        GtkWidget *ln = gtk_label_new(disp), *lt = gtk_label_new(tstr), *lp = gtk_label_new(cs[i].last_msg);
        gtk_widget_add_css_class(ln, "contact-name"); gtk_widget_add_css_class(lt, "contact-time"); gtk_widget_add_css_class(lp, "contact-preview");
        gtk_label_set_xalign(GTK_LABEL(ln), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
        gtk_widget_set_halign(ln, GTK_ALIGN_FILL); gtk_widget_set_hexpand(ln, TRUE);
        gtk_label_set_xalign(GTK_LABEL(lp), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(lp), PANGO_ELLIPSIZE_END);
        gtk_widget_set_halign(lp, GTK_ALIGN_FILL); gtk_widget_set_hexpand(lp, TRUE);
        gtk_box_append(GTK_BOX(top), ln); gtk_box_append(GTK_BOX(top), lt);
        gtk_box_append(GTK_BOX(vb), top); gtk_box_append(GTK_BOX(vb), lp); gtk_box_append(GTK_BOX(hb), vb);

        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hb);
        g_object_set_data_full(G_OBJECT(row), "jid", strdup(cs[i].jid), free);
        gtk_list_box_append(g_ui.lb_contacts, row);
    }
    free(cs);
}
