#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void free_qid(gpointer d, GClosure *c) { (void)c; free(d); }
static void on_quote_click(GtkGestureClick *g, int n, double x, double y, gpointer d) {
    (void)g; (void)n; (void)x; (void)y; const char *id = d;
    if (!g_ui.box_chat || !g_ui.sw_chat || !id || !id[0]) return;
    for (int pass = 0; pass < 2; ++pass) {
        for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_ui.box_chat)); c; c = gtk_widget_get_next_sibling(c)) {
            const char *mid = g_object_get_data(G_OBJECT(c), "msg_id"); graphene_rect_t b;
            if (mid && strcmp(mid, id) == 0 && gtk_widget_compute_bounds(c, GTK_WIDGET(g_ui.box_chat), &b)) {
                gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(g_ui.sw_chat), b.origin.y > 80.0 ? b.origin.y - 80.0 : 0.0);
                return;
            }
        }
        if (pass == 0) ui_expand_chat_limit();
    }
}
GtkWidget *ui_make_quote_card(const wa_chat_msg_t *m, const wa_chat_msg_t *msgs, size_t n) {
    char who[128] = "", txt[128] = "", target_id[64] = ""; const char *thumb = NULL; int is_me = !m->from_me;
    const char *nl = strchr(m->quoted, '\n');
    if (nl) {
        size_t wn = (size_t)(nl - m->quoted) < sizeof(who) - 1 ? (size_t)(nl - m->quoted) : sizeof(who) - 1;
        memcpy(who, m->quoted, wn); who[wn] = '\0'; snprintf(txt, sizeof(txt), "%s", nl + 1); is_me = (strcmp(who, "Anda") == 0);
    } else {
        snprintf(txt, sizeof(txt), "%s", m->quoted);
        for (size_t i = n; i > 0; --i) {
            if (&msgs[i - 1] == m) continue;
            if ((msgs[i - 1].id[0] && strcmp(msgs[i - 1].id, txt) == 0) || (msgs[i - 1].text[0] && strcmp(msgs[i - 1].text, txt) == 0)) {
                is_me = msgs[i - 1].from_me; snprintf(target_id, sizeof(target_id), "%.63s", msgs[i - 1].id);
                snprintf(txt, sizeof(txt), "%.127s", msgs[i - 1].text); if (msgs[i - 1].media_path[0]) thumb = msgs[i - 1].media_path;
                break;
            }
        }
        if (is_me) snprintf(who, sizeof(who), "Anda");
        else if (store_get_contact_name(g_ui.active_jid, who, sizeof(who)) != 0) ui_format_jid(g_ui.active_jid, who, sizeof(who));
    }
    int is_img = (strncmp(txt, "[Gambar]", 8) == 0 || strcmp(txt, "Foto") == 0);
    if (is_img && !thumb) {
        for (size_t i = n; i > 0; --i) {
            if (&msgs[i - 1] != m && msgs[i - 1].from_me == is_me &&
                strncmp(msgs[i - 1].text, "[Gambar]", 8) == 0 && msgs[i - 1].media_path[0]) {
                thumb = msgs[i - 1].media_path; break;
            }
        }
    }
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(card, "bubble-quote");
    if (!is_me) gtk_widget_add_css_class(card, "bubble-quote-peer");
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER);
    GtkWidget *lw = gtk_label_new(who[0] ? who : "Anda");
    gtk_widget_add_css_class(lw, is_me ? "quote-who-me" : "quote-who-them");
    gtk_label_set_xalign(GTK_LABEL(lw), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(lw), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(vb), lw);
    GtkWidget *pr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    if (is_img) {
        GtkWidget *ic = gtk_image_new_from_icon_name("image-x-generic-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(ic), 14); gtk_widget_add_css_class(ic, "quote-ico");
        gtk_box_append(GTK_BOX(pr), ic);
    }
    GtkWidget *lt = gtk_label_new(is_img ? "Foto" : txt);
    gtk_widget_add_css_class(lt, "quote-txt"); gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(lt), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(lt), 34);
    gtk_box_append(GTK_BOX(pr), lt); gtk_box_append(GTK_BOX(vb), pr);
    gtk_box_append(GTK_BOX(card), vb);
    if (is_img && thumb && g_file_test(thumb, G_FILE_TEST_EXISTS)) {
        GdkTexture *tex = ui_peek_thumb_tex(thumb); if (!tex) tex = ui_load_thumb_tex(thumb, 330, 330);
        if (tex) { GtkWidget *pic = gtk_image_new_from_paintable(GDK_PAINTABLE(tex)); gtk_image_set_pixel_size(GTK_IMAGE(pic), 52); gtk_widget_add_css_class(pic, "quote-thumb"); gtk_widget_set_overflow(pic, GTK_OVERFLOW_HIDDEN); gtk_box_append(GTK_BOX(card), pic); }
    }
    if (target_id[0]) { gtk_widget_set_cursor_from_name(card, "pointer"); GtkGesture *gc = gtk_gesture_click_new(); g_signal_connect_data(gc, "released", G_CALLBACK(on_quote_click), strdup(target_id), free_qid, 0); gtk_widget_add_controller(card, GTK_EVENT_CONTROLLER(gc)); }
    return card;
}
void ui_pack_bubble_body(GtkWidget *bubble, const wa_chat_msg_t *m, GtkWidget *mw,
                         GtkWidget *lp, GtkWidget *meta, int is_doc, int is_img, int vert) {
    if (strcmp(m->text, "[Pesan dihapus]") == 0) {
        GtkWidget *dr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6), *ic = gtk_image_new_from_icon_name("action-unavailable-symbolic"), *lb = gtk_label_new("Pesan ini dihapus");
        gtk_image_set_pixel_size(GTK_IMAGE(ic), 16); gtk_widget_add_css_class(ic, "msg-deleted"); gtk_widget_add_css_class(lb, "msg-deleted");
        gtk_box_append(GTK_BOX(dr), ic); gtk_box_append(GTK_BOX(dr), lb); gtk_box_append(GTK_BOX(bubble), dr); gtk_box_append(GTK_BOX(bubble), meta); return;
    }
    if (is_doc) { gtk_box_append(GTK_BOX(bubble), ui_make_doc_card(m->text + 10)); gtk_box_append(GTK_BOX(bubble), meta); return; }
    if (mw && is_img) {
        GtkWidget *iov = gtk_overlay_new(); gtk_overlay_set_child(GTK_OVERLAY(iov), mw);
        gtk_widget_add_css_class(meta, "img-meta"); gtk_overlay_add_overlay(GTK_OVERLAY(iov), meta);
        gtk_box_append(GTK_BOX(bubble), iov); return;
    }
    if (mw) { gtk_box_append(GTK_BOX(bubble), mw); gtk_box_append(GTK_BOX(bubble), meta); return; }
    if (vert) {
        if (lp) gtk_box_append(GTK_BOX(bubble), lp);
        GtkWidget *br = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_box_append(GTK_BOX(br), ui_make_msg_body(m->text)); gtk_widget_set_hexpand(meta, TRUE);
        gtk_box_append(GTK_BOX(br), meta); gtk_box_append(GTK_BOX(bubble), br);
    } else { gtk_box_append(GTK_BOX(bubble), ui_make_msg_body(m->text)); gtk_box_append(GTK_BOX(bubble), meta); }
}
