#include "ui/internal.h"
#include "store/store.h"
#include "wa/wa.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static void resolve_mention_jid(const char *digits, char *jid, size_t jcap, char *disp, size_t dcap) {
    char s1[96], s2[96], nm[64];
    snprintf(s1, sizeof(s1), "%.60s@s.whatsapp.net", digits);
    snprintf(s2, sizeof(s2), "%.60s@lid", digits);
    const char *res = hist_resolve_jid(s2);
    const char *cand = (res && strcmp(res, s2) != 0) ? res : (strlen(digits) >= 14 ? s2 : s1);
    snprintf(jid, jcap, "%s", cand);
    if (store_get_contact_name(cand, nm, sizeof(nm)) == 0 ||
        store_get_contact_name(s2, nm, sizeof(nm)) == 0 ||
        store_get_contact_name(s1, nm, sizeof(nm)) == 0) {
        snprintf(disp, dcap, "%s", nm[0] == '~' ? nm + 1 : nm);
    } else ui_format_jid(cand, disp, dcap);
}

static gboolean on_mention_link(GtkLabel *lbl, const char *uri, gpointer data) {
    (void)lbl; (void)data;
    if (!uri || strncmp(uri, "wa:", 3) != 0 || !uri[3]) return FALSE;
    char jid[96], disp[64];
    resolve_mention_jid(uri + 3, jid, sizeof(jid), disp, sizeof(disp));
    store_upsert_contact(jid, NULL);
    ui_select_chat(jid); ui_render_contacts();
    return TRUE;
}

static void append_esc(GString *gs, const char *s, gssize len) {
    char *esc = g_markup_escape_text(s, len);
    g_string_append(gs, esc); g_free(esc);
}

static const char *fmt_tag(char c) {
    return c == '*' ? "b" : c == '_' ? "i" : c == '~' ? "s" : c == '`' ? "tt" : NULL;
}

void ui_set_formatted_text(GtkLabel *lt, const char *text, int links) {
    if (!text || (!strpbrk(text, "@*_~`>") && !strstr(text, "http"))) {
        gtk_label_set_text(lt, text ? text : ""); return;
    }
    GString *gs = g_string_new(NULL);
    for (const char *p = text; *p;) {
        int sol = (p == text || p[-1] == '\n');
        if (links && sol && !strncmp(p, "> ", 2)) { g_string_append(gs, "<span foreground=\"#8696a0\">│ </span>"); p += 2; continue; }
        if (links && sol && (!strncmp(p, "* ", 2) || !strncmp(p, "- ", 2))) { g_string_append(gs, "• "); p += 2; continue; }
        if (!strncmp(p, "```", 3)) {
            const char *q = strstr(p + 3, "```");
            if (q && q > p + 3) {
                g_string_append(gs, "<tt>"); append_esc(gs, p + 3, (gssize)(q - p - 3));
                g_string_append(gs, "</tt>"); p = q + 3; continue;
            }
        }
        if (links && (!strncmp(p, "https://", 8) || !strncmp(p, "http://", 7))) {
            const char *q = p; while (*q && !isspace((unsigned char)*q)) q++;
            g_string_append(gs, "<a href=\""); append_esc(gs, p, (gssize)(q - p));
            g_string_append(gs, "\"><span foreground=\"#53bdeb\">"); append_esc(gs, p, (gssize)(q - p));
            g_string_append(gs, "</span></a>"); p = q; continue;
        }
        if (*p == '@' && isdigit((unsigned char)p[1])) {
            size_t n = 0; while (isdigit((unsigned char)p[1 + n]) && n < 30) n++;
            if (n >= 5) {
                char dig[32], jid[96], disp[64]; memcpy(dig, p + 1, n); dig[n] = '\0';
                resolve_mention_jid(dig, jid, sizeof(jid), disp, sizeof(disp));
                if (links) g_string_append_printf(gs, "<a href=\"wa:%s\"><span foreground=\"#25d366\" underline=\"none\"><b>@", dig);
                else g_string_append(gs, "@");
                append_esc(gs, disp, -1);
                if (links) g_string_append(gs, "</b></span></a>");
                p += 1 + n; continue;
            }
        }
        const char *tag = fmt_tag(*p);
        if (tag && p[1] && !isspace((unsigned char)p[1])) {
            const char *q = p + 1; while (*q && *q != '\n' && *q != *p) q++;
            if (*q == *p && q > p + 1 && !isspace((unsigned char)q[-1])) {
                g_string_append_printf(gs, "<%s>", tag); append_esc(gs, p + 1, (gssize)(q - p - 1));
                g_string_append_printf(gs, "</%s>", tag); p = q + 1; continue;
            }
        }
        append_esc(gs, p, 1); p++;
    }
    gtk_label_set_markup(lt, gs->str); g_string_free(gs, TRUE);
}

GtkWidget *ui_make_msg_label(const char *text) {
    GtkWidget *lt = gtk_label_new(NULL);
    gtk_widget_add_css_class(lt, "bubble-text");
    gtk_label_set_wrap(GTK_LABEL(lt), TRUE); gtk_label_set_wrap_mode(GTK_LABEL(lt), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(lt), 46); gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
    gtk_label_set_selectable(GTK_LABEL(lt), TRUE);
    ui_set_formatted_text(GTK_LABEL(lt), text, 1);
    g_signal_connect(lt, "activate-link", G_CALLBACK(on_mention_link), NULL);
    return lt;
}
