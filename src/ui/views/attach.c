#include "ui/internal.h"
#include <stdio.h>
#include <string.h>

static GtkWidget *g_attach_pop = NULL;

static int normalize_img_to_jpg(const char *src, char *out, size_t cap) {
    const char *dot = strrchr(src, '.');
    if (!dot || (g_ascii_strcasecmp(dot, ".png") && g_ascii_strcasecmp(dot, ".webp") &&
                 g_ascii_strcasecmp(dot, ".gif") && g_ascii_strcasecmp(dot, ".jpg") &&
                 g_ascii_strcasecmp(dot, ".jpeg"))) return 0;
    GdkPixbuf *pb = gdk_pixbuf_new_from_file(src, NULL);
    if (!pb) return 0;
    snprintf(out, cap, "%s/whatsrey_send_%ld.jpg", g_get_tmp_dir(), (long)g_get_monotonic_time());
    int ok = gdk_pixbuf_save(pb, out, "jpeg", NULL, "quality", "90", NULL);
    g_object_unref(pb);
    return ok ? 1 : 0;
}

void ui_open_media_file(GtkWidget *ref, const char *path) {
    if (!path || !path[0] || !g_ui.active_jid[0]) return;
    char jpg[512];
    GtkRoot *root = ref ? gtk_widget_get_root(ref) : NULL;
    GtkWindow *parent = (root && GTK_IS_WINDOW(root)) ? GTK_WINDOW(root) : NULL;
    ui_show_media_preview(parent, normalize_img_to_jpg(path, jpg, sizeof(jpg)) ? jpg : path);
}

static void on_picked(GObject *src, GAsyncResult *res, gpointer data) {
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f) return;
    char *path = g_file_get_path(f);
    if (path) { ui_open_media_file(GTK_WIDGET(data), path); g_free(path); }
    g_object_unref(f);
}

static void open_picker(GtkButton *btn, int kind) {
    if (g_attach_pop) gtk_popover_popdown(GTK_POPOVER(g_attach_pop));
    if (!g_ui.active_jid[0]) return;
    GtkFileDialog *dlg = gtk_file_dialog_new();
    const char *titles[] = {"Pilih Dokumen", "Pilih Foto & Video", "Pilih Audio"};
    gtk_file_dialog_set_title(dlg, titles[kind % 3]);
    if (kind == 1 || kind == 2) {
        GtkFileFilter *flt = gtk_file_filter_new();
        if (kind == 1) {
            gtk_file_filter_set_name(flt, "Foto & Video");
            gtk_file_filter_add_mime_type(flt, "image/*");
            gtk_file_filter_add_mime_type(flt, "video/*");
        } else {
            gtk_file_filter_set_name(flt, "Audio");
            gtk_file_filter_add_mime_type(flt, "audio/*");
        }
        GListStore *st = g_list_store_new(GTK_TYPE_FILE_FILTER);
        g_list_store_append(st, flt);
        gtk_file_dialog_set_filters(dlg, G_LIST_MODEL(st));
        g_object_unref(flt); g_object_unref(st);
    }
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(btn));
    GtkWindow *parent = GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : NULL;
    gtk_file_dialog_open(dlg, parent, NULL, on_picked, parent);
    g_object_unref(dlg);
}

static void on_pick_doc(GtkButton *b, gpointer d) { (void)d; open_picker(b, 0); }
static void on_pick_img(GtkButton *b, gpointer d) { (void)d; open_picker(b, 1); }
static void on_pick_aud(GtkButton *b, gpointer d) { (void)d; open_picker(b, 2); }

static GtkWidget *make_item(const char *icon, const char *cls, const char *label, GCallback cb) {
    GtkWidget *b = gtk_button_new(), *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(b, "att-item");
    GtkWidget *ico = gtk_image_new_from_icon_name(icon);
    gtk_image_set_pixel_size(GTK_IMAGE(ico), 18);
    gtk_widget_add_css_class(ico, cls);
    GtkWidget *lbl = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_box_append(GTK_BOX(hb), ico); gtk_box_append(GTK_BOX(hb), lbl);
    gtk_button_set_child(GTK_BUTTON(b), hb);
    g_signal_connect(b, "clicked", cb, NULL);
    return b;
}

GtkWidget *ui_build_attach_popover(void) {
    GtkWidget *pop = gtk_popover_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE); gtk_widget_add_css_class(pop, "msg-pop");
    gtk_widget_add_css_class(vb, "wa-pop-box");
    gtk_widget_set_size_request(vb, 190, -1);
    gtk_box_append(GTK_BOX(vb), make_item("text-x-generic-symbolic", "att-doc", "Dokumen", G_CALLBACK(on_pick_doc)));
    gtk_box_append(GTK_BOX(vb), make_item("image-x-generic-symbolic", "att-img", "Foto & Video", G_CALLBACK(on_pick_img)));
    gtk_box_append(GTK_BOX(vb), make_item("camera-photo-symbolic", "att-cam", "Kamera", G_CALLBACK(on_pick_img)));
    gtk_box_append(GTK_BOX(vb), make_item("audio-x-generic-symbolic", "att-aud", "Audio", G_CALLBACK(on_pick_aud)));
    gtk_box_append(GTK_BOX(vb), make_item("face-smile-symbolic", "att-stk", "Stiker baru", G_CALLBACK(on_pick_img)));
    gtk_popover_set_child(GTK_POPOVER(pop), vb);
    g_attach_pop = pop;
    return pop;
}
