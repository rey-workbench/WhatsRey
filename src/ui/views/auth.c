#include "ui/internal.h"
#include "config/app.h"

static GtkWidget *make_step(const char *num, const char *txt) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *n = gtk_label_new(num), *l = gtk_label_new(txt);
    gtk_widget_add_css_class(n, "auth-num");
    gtk_widget_add_css_class(l, "auth-step");
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_box_append(GTK_BOX(row), n);
    gtk_box_append(GTK_BOX(row), l);
    return row;
}

static void on_toggle_phone(GtkButton *b, gpointer d) {
    (void)b;
    gtk_widget_set_visible(GTK_WIDGET(d), !gtk_widget_get_visible(GTK_WIDGET(d)));
}

static void on_send_phone(GtkButton *b, gpointer d) {
    (void)b;
    const char *p = gtk_editable_get_text(GTK_EDITABLE(d));
    if (p && p[0] && g_ui.pair_code_cb) g_ui.pair_code_cb(p);
}

GtkWidget *ui_build_auth_view(void) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_add_css_class(outer, "auth-bg");
    gtk_widget_set_hexpand(outer, TRUE);
    gtk_widget_set_vexpand(outer, TRUE);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(top, 18); gtk_widget_set_margin_start(top, 28);
    GtkWidget *brand = gtk_label_new(APP_NAME);
    gtk_widget_add_css_class(brand, "auth-brand");
    gtk_box_append(GTK_BOX(top), brand); gtk_box_append(GTK_BOX(outer), top);

    GtkWidget *mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_set_valign(mid, GTK_ALIGN_CENTER); gtk_widget_set_halign(mid, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(mid, TRUE);

    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 44);
    gtk_widget_add_css_class(card, "auth-card");

    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_valign(left, GTK_ALIGN_CENTER);
    GtkWidget *ttl = gtk_label_new("Scan to log in");
    gtk_widget_add_css_class(ttl, "auth-title");
    gtk_label_set_xalign(GTK_LABEL(ttl), 0.0f);
    gtk_box_append(GTK_BOX(left), ttl);
    gtk_box_append(GTK_BOX(left), make_step("1", "Open WhatsApp on your phone"));
    gtk_box_append(GTK_BOX(left), make_step("2", "Tap Linked devices > Link a device"));
    gtk_box_append(GTK_BOX(left), make_step("3", "Point your phone at this screen"));

    GtkWidget *ph_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_visible(ph_box, FALSE);
    GtkWidget *ep = gtk_entry_new(), *bp = gtk_button_new_with_label("Next");
    gtk_entry_set_placeholder_text(GTK_ENTRY(ep), "628xxx...");
    gtk_widget_add_css_class(ep, "auth-entry");
    gtk_widget_add_css_class(bp, "auth-btn");
    g_signal_connect(bp, "clicked", G_CALLBACK(on_send_phone), ep);
    gtk_box_append(GTK_BOX(ph_box), ep); gtk_box_append(GTK_BOX(ph_box), bp);
    GtkWidget *lnk = gtk_button_new_with_label("Log in with phone number >");
    gtk_widget_add_css_class(lnk, "auth-link"); gtk_widget_set_halign(lnk, GTK_ALIGN_START);
    g_signal_connect(lnk, "clicked", G_CALLBACK(on_toggle_phone), ph_box);
    GtkWidget *pcode = gtk_label_new("");
    gtk_widget_add_css_class(pcode, "auth-code"); gtk_widget_set_visible(pcode, FALSE);
    gtk_label_set_selectable(GTK_LABEL(pcode), TRUE); g_ui.lbl_pair_code = GTK_LABEL(pcode);
    gtk_box_append(GTK_BOX(left), lnk); gtk_box_append(GTK_BOX(left), ph_box); gtk_box_append(GTK_BOX(left), pcode);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_valign(right, GTK_ALIGN_CENTER);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 230);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 230);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), ui_on_draw_qr, NULL, NULL);
    g_ui.qr_area = area;
    GtkWidget *st = gtk_label_new("Connecting...");
    gtk_widget_add_css_class(st, "auth-foot");
    g_ui.lbl_auth_status = GTK_LABEL(st);
    gtk_box_append(GTK_BOX(right), area);
    gtk_box_append(GTK_BOX(right), st);

    gtk_box_append(GTK_BOX(card), left);
    gtk_box_append(GTK_BOX(card), right);
    gtk_box_append(GTK_BOX(mid), card);

    GtkWidget *foot = gtk_label_new("Your personal messages are end-to-end encrypted");
    gtk_widget_add_css_class(foot, "auth-foot");
    gtk_box_append(GTK_BOX(mid), foot);
    gtk_box_append(GTK_BOX(outer), mid);
    return outer;
}
