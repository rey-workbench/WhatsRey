#include "ui/internal.h"
#include "wa/wa.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static unsigned hash_str(const char *s) {
    unsigned h = 2166136261u;
    for (; s && *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

static int extract_digits(const char *sender, char *out, size_t cap) {
    const char *src = strstr(sender, "@lid") ? hist_resolve_jid(sender) : sender;
    if (strstr(src, "@lid")) return 0;
    const char *pl = strstr(src, "  +");
    const char *num = pl ? pl + 3 : ((src[0] >= '0' && src[0] <= '9' && !strchr(src, '~')) ? src : NULL);
    if (!num || num[0] < '0' || num[0] > '9') return 0;
    size_t k = 0;
    while (num[k] >= '0' && num[k] <= '9' && k + 1 < cap) { out[k] = num[k]; k++; }
    out[k] = '\0';
    return k >= 6;
}

GtkWidget *ui_make_sender_label(const char *sender) {
    char name[128] = {0}, digits[40] = {0}, ph[48] = {0}, cls[8], cn[64] = {0};
    int has_num = extract_digits(sender, digits, sizeof(digits));
    if (has_num) { ui_format_jid(digits, ph, sizeof(ph)); if (strcmp(ph, "Pengguna") == 0) ph[0] = '\0'; }
    const char *pl = strstr(sender, "  +");
    if (pl) {
        size_t nl = (size_t)(pl - sender); if (nl >= sizeof(name)) nl = sizeof(name) - 1;
        memcpy(name, sender, nl); name[nl] = '\0';
    } else if (has_num || strstr(sender, "@lid")) {
        char qj[96] = {0}; if (has_num) snprintf(qj, sizeof(qj), "%s@s.whatsapp.net", digits);
        int ok = (qj[0] && store_get_contact_name(qj, cn, sizeof(cn)) == 0) ||
                 (strstr(sender, "@lid") && store_get_contact_name(sender, cn, sizeof(cn)) == 0);
        if (ok) {
            if (cn[0] == '~') snprintf(name, sizeof(name), "~ %s", cn + 1);
            else { snprintf(name, sizeof(name), "%s", cn); ph[0] = '\0'; }
        } else { snprintf(name, sizeof(name), "%s", ph[0] ? ph : "Anggota"); ph[0] = '\0'; }
    } else snprintf(name, sizeof(name), "%s", sender);
    snprintf(cls, sizeof(cls), "sc%u", hash_str(has_num ? digits : sender) & 7u);
    GtkWidget *sl = gtk_label_new(name);
    gtk_widget_add_css_class(sl, "bubble-sender"); gtk_widget_add_css_class(sl, cls);
    gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
    if (!ph[0]) return sl;
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_hexpand(sl, TRUE); gtk_widget_set_halign(sl, GTK_ALIGN_START);
    GtkWidget *nl = gtk_label_new(ph);
    gtk_widget_add_css_class(nl, "contact-time");
    gtk_widget_set_halign(nl, GTK_ALIGN_END); gtk_widget_set_valign(nl, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hb), sl); gtk_box_append(GTK_BOX(hb), nl);
    return hb;
}

GtkWidget *ui_make_sender_avatar(const char *sender) {
    char d[40], sjid[96] = {0}, pp[576] = {0};
    if (extract_digits(sender, d, sizeof(d))) {
        snprintf(sjid, sizeof(sjid), "%s@s.whatsapp.net", d);
        store_jid_path("pp_", sjid, ".jpg", pp, sizeof(pp));
        if (!g_file_test(pp, G_FILE_TEST_EXISTS) && g_ui.pp_cb) {
            static char req[16][64]; static unsigned ridx = 0; int seen = 0;
            for (int i = 0; i < 16; ++i) if (strcmp(req[i], sjid) == 0) seen = 1;
            if (!seen) { snprintf(req[ridx++ & 15u], 64, "%s", sjid); g_ui.pp_cb(sjid); }
        }
    }
    GtkWidget *av = ui_make_avatar(pp, 28);
    gtk_widget_set_valign(av, GTK_ALIGN_START); gtk_widget_set_margin_top(av, 2); return av;
}
static void resolve_disp(const char *raw, char *out, size_t cap) {
    char s1[96], s2[96], nm[64];
    if (strchr(raw, '@')) {
        const char *rj = hist_resolve_jid(raw);
        if (store_get_contact_name(rj, nm, sizeof(nm)) == 0) { snprintf(out, cap, "%s", nm[0] == '~' ? nm + 1 : nm); return; }
        ui_format_jid(rj, out, cap); return;
    }
    snprintf(s1, sizeof(s1), "%.60s@s.whatsapp.net", raw); snprintf(s2, sizeof(s2), "%.60s@lid", raw);
    const char *res = hist_resolve_jid(s2), *cand = (res && strcmp(res, s2) != 0) ? res : (strlen(raw) >= 14 ? s2 : s1);
    if (store_get_contact_name(cand, nm, sizeof(nm)) == 0 || store_get_contact_name(s2, nm, sizeof(nm)) == 0 ||
        store_get_contact_name(s1, nm, sizeof(nm)) == 0) snprintf(out, cap, "%s", nm[0] == '~' ? nm + 1 : nm);
    else ui_format_jid(cand, out, cap);
}
void ui_format_notif(const char *t, const char *b, char *to, size_t tc, char *bo, size_t bc) {
    if (t && strchr(t, '@')) resolve_disp(t, to, tc);
    else snprintf(to, tc, "%s", (t && t[0]) ? (t[0] == '~' ? t + 1 : t) : "WhatsRey");
    size_t j = 0;
    for (const char *p = b ? b : ""; *p && j + 1 < bc;) {
        if (*p == '@' && isdigit((unsigned char)p[1])) {
            size_t n = 0; while (isdigit((unsigned char)p[1 + n]) && n < 30) n++;
            if (n >= 5) {
                char dig[32], disp[64]; memcpy(dig, p + 1, n); dig[n] = '\0'; resolve_disp(dig, disp, sizeof(disp));
                j += (size_t)snprintf(bo + j, bc - j, "@%s", disp); if (j >= bc) j = bc - 1;
                p += 1 + n; continue;
            }
        }
        bo[j++] = *p++;
    }
    bo[j] = '\0';
}
