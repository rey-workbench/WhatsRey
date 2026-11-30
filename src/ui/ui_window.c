#include "ui_internal.h"

#include <pthread.h>

ui_app_t g_ui = {0};

static void on_activate(GtkApplication *app, gpointer data) {
    (void)data;
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css,
        ".bubble-me { background: #005c4b; color: #e9edef; border-radius: 12px; padding: 8px 12px; }"
        ".bubble-them { background: #202c33; color: #e9edef; border-radius: 12px; padding: 8px 12px; }"
        ".bubble-time { font-size: 10px; opacity: 0.7; }"
        ".avatar { border-radius: 18px; min-width: 36px; min-height: 36px; }"
        ".avatar-default { background: #2a3942; color: #8696a0; border-radius: 18px; min-width: 36px; min-height: 36px; }"
        ".sync-bar { background: #111b21; border: 1px solid #005c4b; border-radius: 8px; padding: 6px 10px; }"
        ".sync-pb progress { background: #00a884; border-radius: 4px; }"
        ".sync-pb trough { background: #202c33; border-radius: 4px; min-height: 4px; }");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    GtkWidget *win = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(win), "wa-baileys (Native C11)");
    gtk_window_set_default_size(GTK_WINDOW(win), 880, 600);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(vbox, 10); gtk_widget_set_margin_bottom(vbox, 10);
    gtk_widget_set_margin_start(vbox, 10); gtk_widget_set_margin_end(vbox, 10);
    gtk_window_set_child(GTK_WINDOW(win), vbox);

    gtk_box_append(GTK_BOX(vbox), ui_build_top_bar());
    gtk_box_append(GTK_BOX(vbox), ui_build_sync_bar());

    GtkWidget *area = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 240);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 240);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), ui_on_draw_qr, NULL, NULL);
    gtk_widget_set_halign(area, GTK_ALIGN_CENTER);
    gtk_widget_set_visible(area, FALSE);
    g_ui.qr_area = area;
    gtk_box_append(GTK_BOX(vbox), area);

    gtk_box_append(GTK_BOX(vbox), ui_build_paned());

    GtkWidget *exp = gtk_expander_new("Protocol Logs");
    GtkWidget *l_scroll = gtk_scrolled_window_new();
    gtk_widget_set_size_request(l_scroll, -1, 110);
    GtkWidget *tv_logs = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv_logs), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv_logs), TRUE);
    g_ui.tv_logs = GTK_TEXT_VIEW(tv_logs);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(l_scroll), tv_logs);
    gtk_expander_set_child(GTK_EXPANDER(exp), l_scroll);
    gtk_box_append(GTK_BOX(vbox), exp);

    ui_render_contacts_list();
    GtkListBoxRow *first = gtk_list_box_get_row_at_index(g_ui.lb_contacts, 0);
    if (first) gtk_list_box_select_row(g_ui.lb_contacts, first);
    gtk_window_present(GTK_WINDOW(win));

    if (g_ui.worker) {
        pthread_t th;
        if (pthread_create(&th, NULL, g_ui.worker, g_ui.worker_arg) == 0) pthread_detach(th);
    }
}

int ui_gtk_run(int argc, char **argv, wa_worker_fn worker, void *arg) {
    g_ui.worker = worker;
    g_ui.worker_arg = arg;
    GtkApplication *app = gtk_application_new("com.local.wabaileys", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    int st = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return st;
}
