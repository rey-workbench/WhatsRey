#include "ui/internal.h"
#include "config/app.h"

static GtkWidget *make_chip(const char *label, int mode, int active) {
    GtkWidget *b = gtk_button_new_with_label(label); gtk_widget_add_css_class(b, "wa-chip");
    if (active) gtk_widget_add_css_class(b, "wa-chip-active");
    g_signal_connect(b, "clicked", G_CALLBACK(ui_on_filter_chip), GINT_TO_POINTER(mode)); return b;
}
static void on_req_pair_code(GtkButton *b, gpointer d) {
    (void)b; const char *p = gtk_editable_get_text(GTK_EDITABLE(d));
    if (p && p[0] && g_ui.pair_code_cb) g_ui.pair_code_cb(p);
}
static GtkWidget *build_qr_card(void) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8), *area = gtk_drawing_area_new();
    gtk_widget_add_css_class(box, "qr-card"); gtk_widget_set_visible(box, FALSE);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 210);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 210);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), ui_on_draw_qr, NULL, NULL);
    gtk_widget_set_halign(area, GTK_ALIGN_CENTER); g_ui.qr_area = area;
    GtkWidget *btn = gtk_button_new_with_label("Copy QR Payload"), *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *ep = gtk_entry_new(), *bp = gtk_button_new_with_label("Kode");
    gtk_entry_set_placeholder_text(GTK_ENTRY(ep), "628xxx (OTP)"); gtk_widget_set_hexpand(ep, TRUE);
    gtk_widget_add_css_class(btn, "wa-chip"); gtk_widget_add_css_class(bp, "wa-chip");
    g_signal_connect(btn, "clicked", G_CALLBACK(ui_on_copy_qr), NULL);
    g_signal_connect(bp, "clicked", G_CALLBACK(on_req_pair_code), ep);
    gtk_box_append(GTK_BOX(row), ep); gtk_box_append(GTK_BOX(row), bp);
    gtk_box_append(GTK_BOX(box), area); gtk_box_append(GTK_BOX(box), btn); gtk_box_append(GTK_BOX(box), row);
    g_ui.qr_box = box; return box;
}

GtkWidget *ui_build_sidebar(void) {
    GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(side, "wa-sidebar");
    gtk_widget_set_size_request(side, 320, -1);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_top(hdr, 12); gtk_widget_set_margin_start(hdr, 16);
    gtk_widget_set_margin_end(hdr, 12); gtk_widget_set_margin_bottom(hdr, 4);
    GtkWidget *title = gtk_label_new(APP_NAME);
    gtk_widget_add_css_class(title, "sidebar-title"); gtk_widget_set_hexpand(title, TRUE);
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    GtkWidget *btn_add = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_widget_add_css_class(btn_add, "new-chat-btn"); gtk_widget_set_tooltip_text(btn_add, "Obrolan baru");
    g_signal_connect(btn_add, "clicked", G_CALLBACK(ui_on_toggle_add), NULL);
    gtk_box_append(GTK_BOX(hdr), title); gtk_box_append(GTK_BOX(hdr), btn_add); gtk_box_append(GTK_BOX(side), hdr);

    GtkWidget *search = gtk_entry_new();
    gtk_widget_add_css_class(search, "wa-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(search), "Cari atau mulai obrolan baru");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(search), GTK_ENTRY_ICON_PRIMARY, "system-search-symbolic");
    gtk_widget_set_margin_start(search, 12); gtk_widget_set_margin_end(search, 12);
    g_signal_connect(search, "changed", G_CALLBACK(ui_on_search_changed), NULL);
    g_signal_connect(search, "icon-release", G_CALLBACK(ui_on_search_icon), NULL);
    g_ui.ent_search = GTK_ENTRY(search);
    gtk_box_append(GTK_BOX(side), search);

    GtkWidget *chips = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(chips, 12); gtk_widget_set_margin_end(chips, 12);
    g_ui.chip_all = make_chip("Semua", 0, 1);
    g_ui.chip_direct = make_chip("Kontak", 2, 0);
    g_ui.chip_groups = make_chip("Grup", 1, 0);
    gtk_box_append(GTK_BOX(chips), g_ui.chip_all);
    gtk_box_append(GTK_BOX(chips), g_ui.chip_direct);
    gtk_box_append(GTK_BOX(chips), g_ui.chip_groups);
    gtk_box_append(GTK_BOX(side), chips);

    GtkWidget *add_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(add_bar, 12); gtk_widget_set_margin_end(add_bar, 12);
    GtkWidget *e_add = gtk_entry_new();
    gtk_widget_add_css_class(e_add, "wa-search"); gtk_widget_set_hexpand(e_add, TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(e_add), "628xxx...");
    g_ui.ent_add_jid = GTK_ENTRY(e_add);
    GtkWidget *b_go = gtk_button_new_with_label("Chat");
    gtk_widget_add_css_class(b_go, "wa-chip-active"); gtk_widget_add_css_class(b_go, "wa-chip");
    g_signal_connect(b_go, "clicked", G_CALLBACK(ui_on_add_chat), NULL);
    gtk_box_append(GTK_BOX(add_bar), e_add); gtk_box_append(GTK_BOX(add_bar), b_go);
    gtk_widget_set_visible(add_bar, FALSE);
    g_ui.box_add_bar = add_bar;
    gtk_box_append(GTK_BOX(side), add_bar);

    GtkWidget *sbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(sbar, "sync-bar"); gtk_widget_set_visible(sbar, FALSE);
    GtkWidget *spin = gtk_spinner_new(), *slbl = gtk_label_new("Connecting..."), *spb = gtk_progress_bar_new();
    gtk_widget_add_css_class(slbl, "sync-lbl"); gtk_widget_add_css_class(spb, "sync-pb");
    gtk_widget_set_hexpand(spb, TRUE); gtk_widget_set_valign(spb, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(sbar), spin); gtk_box_append(GTK_BOX(sbar), slbl); gtk_box_append(GTK_BOX(sbar), spb);
    g_ui.sync_bar = sbar; g_ui.sync_spin = GTK_SPINNER(spin);
    g_ui.lbl_sync = GTK_LABEL(slbl); g_ui.sync_pb = GTK_PROGRESS_BAR(spb);
    gtk_box_append(GTK_BOX(side), sbar);
    gtk_box_append(GTK_BOX(side), build_qr_card());

    GtkWidget *sw = gtk_scrolled_window_new(), *lb = gtk_list_box_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE); gtk_widget_add_css_class(lb, "wa-list");
    g_signal_connect(lb, "row-selected", G_CALLBACK(ui_on_row_selected), NULL);
    g_ui.lb_contacts = GTK_LIST_BOX(lb);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), lb);
    gtk_box_append(GTK_BOX(side), sw);
    return side;
}
