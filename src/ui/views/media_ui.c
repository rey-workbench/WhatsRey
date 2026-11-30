#include "ui/internal.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t g_rec_pid = 0;
static const char VN_TMP_PATH[] = "/tmp/whatsrey_vn.ogg";

static void on_file_picked(GObject *src, GAsyncResult *res, gpointer data) {
    (void)data;
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f) return;
    char *path = g_file_get_path(f);
    if (path && g_ui.active_jid[0] && g_ui.media_cb) {
        const char *cap = g_ui.ent_msg ? gtk_editable_get_text(GTK_EDITABLE(g_ui.ent_msg)) : NULL;
        g_ui.media_cb(g_ui.active_jid, path, 0, cap && cap[0] ? cap : NULL);
        if (g_ui.ent_msg && cap && cap[0]) gtk_editable_set_text(GTK_EDITABLE(g_ui.ent_msg), "");
    }
    g_free(path);
    g_object_unref(f);
}

void ui_on_attach_clicked(GtkButton *btn, gpointer data) {
    (void)data;
    if (!g_ui.active_jid[0]) return;
    GtkFileDialog *dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, "Kirim Gambar, Dokumen, Audio, atau File");
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(btn));
    gtk_file_dialog_open(dlg, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : NULL, NULL, on_file_picked, NULL);
    g_object_unref(dlg);
}

static void on_emoji_pick(GtkButton *btn, gpointer data) {
    (void)data;
    if (!g_ui.ent_msg) return;
    const char *em = gtk_button_get_label(btn);
    if (!em) return;
    int pos = gtk_editable_get_position(GTK_EDITABLE(g_ui.ent_msg));
    gtk_editable_insert_text(GTK_EDITABLE(g_ui.ent_msg), em, -1, &pos);
    gtk_editable_set_position(GTK_EDITABLE(g_ui.ent_msg), pos);
    gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_msg));
}

GtkWidget *ui_build_emoji_popover(void) {
    static const char *EMOJIS[] = {
        "😀","😂","🤣","😍","🥰","😎","🤔","😭","😡","👍","👎","🙏",
        "❤️","🔥","🎉","💯","✨","🤝","🫡","🥳","😴","🤯","🙌","👏",
        "💪","🚀","🎵","📷","📄","✅","❌","⚡","🌟","💬","📞","👋"
    };
    GtkWidget *pop = gtk_popover_new(), *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 2);
    for (int i = 0; i < 36; ++i) {
        GtkWidget *b = gtk_button_new_with_label(EMOJIS[i]);
        gtk_widget_add_css_class(b, "emoji-btn");
        g_signal_connect(b, "clicked", G_CALLBACK(on_emoji_pick), NULL);
        gtk_grid_attach(GTK_GRID(grid), b, i % 6, i / 6, 1, 1);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), grid);
    return pop;
}

void ui_on_voice_clicked(GtkButton *btn, gpointer data) {
    (void)data;
    if (!g_ui.active_jid[0] || !g_ui.media_cb) return;
    if (g_rec_pid <= 0) {
        remove(VN_TMP_PATH);
        pid_t pid = fork();
        if (pid == 0) {
            execlp("parecord", "parecord", "--file-format=ogg", "--channels=1", "--rate=16000", VN_TMP_PATH, (char *)NULL);
            execlp("arecord", "arecord", "-f", "cd", VN_TMP_PATH, (char *)NULL);
            _exit(127);
        }
        if (pid > 0) {
            g_rec_pid = pid;
            gtk_widget_remove_css_class(GTK_WIDGET(btn), "icon-btn");
            gtk_widget_add_css_class(GTK_WIDGET(btn), "rec-btn");
            if (g_ui.ent_msg) gtk_entry_set_placeholder_text(g_ui.ent_msg, "Merekam voice note... klik mic untuk kirim");
        }
    } else {
        kill(g_rec_pid, SIGINT);
        waitpid(g_rec_pid, NULL, 0);
        g_rec_pid = 0;
        gtk_widget_remove_css_class(GTK_WIDGET(btn), "rec-btn");
        gtk_widget_add_css_class(GTK_WIDGET(btn), "icon-btn");
        if (g_ui.ent_msg) gtk_entry_set_placeholder_text(g_ui.ent_msg, "Ketik pesan");
        if (g_file_test(VN_TMP_PATH, G_FILE_TEST_EXISTS))
            g_ui.media_cb(g_ui.active_jid, VN_TMP_PATH, 1, NULL);
    }
}
