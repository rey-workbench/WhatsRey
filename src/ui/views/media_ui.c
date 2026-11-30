#include "ui/internal.h"

#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t g_rec_pid = 0;
static const char VN_TMP_PATH[] = "/tmp/whatsrey_vn.ogg";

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
