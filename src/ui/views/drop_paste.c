#include "ui/internal.h"
#include <stdio.h>
#include <string.h>

static void open_first_file(GtkWidget *ref, GdkFileList *fl) {
    if (!fl) return;
    GSList *files = gdk_file_list_get_files(fl);
    if (files && files->data) {
        char *p = g_file_get_path(G_FILE(files->data));
        if (p) { ui_open_media_file(ref, p); g_free(p); }
    }
    g_slist_free(files);
}

static gboolean on_drop(GtkDropTarget *dt, const GValue *val, double x, double y, gpointer d) {
    (void)x; (void)y; (void)d;
    if (!G_VALUE_HOLDS(val, GDK_TYPE_FILE_LIST)) return FALSE;
    open_first_file(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(dt)), g_value_get_boxed(val));
    return TRUE;
}

static void on_paste_tex(GObject *src, GAsyncResult *res, gpointer ref) {
    GdkTexture *tex = gdk_clipboard_read_texture_finish(GDK_CLIPBOARD(src), res, NULL);
    if (!tex) return;
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s/whatsrey_paste_%ld.png", g_get_tmp_dir(), (long)g_get_monotonic_time());
    if (gdk_texture_save_to_png(tex, tmp)) ui_open_media_file(GTK_WIDGET(ref), tmp);
    g_object_unref(tex);
}

static void on_paste_files(GObject *src, GAsyncResult *res, gpointer ref) {
    const GValue *v = gdk_clipboard_read_value_finish(GDK_CLIPBOARD(src), res, NULL);
    if (v && G_VALUE_HOLDS(v, GDK_TYPE_FILE_LIST)) open_first_file(GTK_WIDGET(ref), g_value_get_boxed(v));
}

int ui_try_paste_media(GtkWidget *ref) {
    if (!ref || !g_ui.active_jid[0]) return 0;
    GdkClipboard *cb = gtk_widget_get_clipboard(ref);
    GdkContentFormats *fmt = gdk_clipboard_get_formats(cb);
    if (gdk_content_formats_contain_gtype(fmt, GDK_TYPE_TEXTURE)) {
        gdk_clipboard_read_texture_async(cb, NULL, on_paste_tex, ref);
        return 1;
    }
    if (gdk_content_formats_contain_gtype(fmt, GDK_TYPE_FILE_LIST)) {
        gdk_clipboard_read_value_async(cb, GDK_TYPE_FILE_LIST, G_PRIORITY_DEFAULT, NULL, on_paste_files, ref);
        return 1;
    }
    return 0;
}

void ui_attach_drop_target(GtkWidget *target) {
    GtkDropTarget *dt = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    g_signal_connect(dt, "drop", G_CALLBACK(on_drop), NULL);
    gtk_widget_add_controller(target, GTK_EVENT_CONTROLLER(dt));
}

static void wrap_sel(GtkTextBuffer *tb, const char *m) {
    GtkTextIter a, b; int ml = (int)strlen(m);
    if (gtk_text_buffer_get_selection_bounds(tb, &a, &b)) {
        int off = gtk_text_iter_get_offset(&a);
        char *s = gtk_text_buffer_get_text(tb, &a, &b, FALSE);
        int clen = (int)g_utf8_strlen(s, -1);
        gtk_text_buffer_delete(tb, &a, &b);
        gtk_text_buffer_insert(tb, &a, m, ml);
        gtk_text_buffer_insert(tb, &a, s, -1);
        gtk_text_buffer_insert(tb, &a, m, ml);
        g_free(s);
        gtk_text_buffer_get_iter_at_offset(tb, &a, off + ml);
        gtk_text_buffer_get_iter_at_offset(tb, &b, off + ml + clen);
        gtk_text_buffer_select_range(tb, &a, &b);
    } else {
        gtk_text_buffer_get_iter_at_mark(tb, &a, gtk_text_buffer_get_insert(tb));
        int off = gtk_text_iter_get_offset(&a);
        gtk_text_buffer_insert(tb, &a, m, ml);
        gtk_text_buffer_insert(tb, &a, m, ml);
        gtk_text_buffer_get_iter_at_offset(tb, &a, off + ml);
        gtk_text_buffer_place_cursor(tb, &a);
    }
}

int ui_composer_shortcut(GtkWidget *tv, guint kv, GdkModifierType st) {
    if (!tv || !(st & GDK_CONTROL_MASK)) return 0;
    if ((kv == GDK_KEY_v || kv == GDK_KEY_V) && ui_try_paste_media(tv)) return 1;
    const char *m = NULL; int sh = (st & GDK_SHIFT_MASK) != 0;
    if (!sh && (kv == GDK_KEY_b || kv == GDK_KEY_B)) m = "*";
    else if (!sh && (kv == GDK_KEY_i || kv == GDK_KEY_I)) m = "_";
    else if ((!sh && (kv == GDK_KEY_u || kv == GDK_KEY_U)) || (sh && (kv == GDK_KEY_x || kv == GDK_KEY_X))) m = "~";
    else if ((!sh && (kv == GDK_KEY_e || kv == GDK_KEY_E)) || (sh && (kv == GDK_KEY_m || kv == GDK_KEY_M))) m = "`";
    else if (sh && (kv == GDK_KEY_c || kv == GDK_KEY_C)) m = "```";
    if (!m) return 0;
    wrap_sel(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), m);
    return 1;
}
