#include "ui/internal.h"

static void on_emoji_picked(GtkEmojiChooser *chooser, const char *text, gpointer data) {
    (void)chooser; (void)data;
    if (!g_ui.ent_msg || !text || !text[0]) return;
    int pos = gtk_editable_get_position(GTK_EDITABLE(g_ui.ent_msg));
    gtk_editable_insert_text(GTK_EDITABLE(g_ui.ent_msg), text, -1, &pos);
    gtk_editable_set_position(GTK_EDITABLE(g_ui.ent_msg), pos);
    gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_msg));
}

GtkWidget *ui_build_emoji_popover(void) {
    GtkWidget *chooser = gtk_emoji_chooser_new();
    g_signal_connect(chooser, "emoji-picked", G_CALLBACK(on_emoji_picked), NULL);
    return chooser;
}
