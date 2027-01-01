#include "wa/internal.h"
#include "config/app.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
static int parse_ver(const char *s, int v[3]) { if (*s == 'v' || *s == 'V') s++; return sscanf(s, "%d.%d.%d", &v[0], &v[1], &v[2]) == 3; }
static int is_newer(const char *tag) {
    int cur[3] = {0}, rem[3] = {0};
    if (!parse_ver(APP_VERSION, cur) || !parse_ver(tag, rem)) return 0;
    for (int i = 0; i < 3; ++i) if (rem[i] != cur[i]) return rem[i] > cur[i];
    return 0;
}
static int find_dl_url(const char *json, const char *name, char *host, size_t hcap, char *path, size_t pcap) {
    const char *p = json;
    while ((p = strstr(p, "\"browser_download_url\"")) != NULL) {
        const char *q1 = strstr(p, "https://"), *q2 = q1 ? strchr(q1, '"') : NULL;
        if (!q1 || !q2) break;
        size_t ulen = (size_t)(q2 - q1);
        if (ulen < 1024) {
            char url[1024]; memcpy(url, q1, ulen); url[ulen] = '\0';
            if (strstr(url, name) && sscanf(url, "https://%255[^/]%767s", host, path) == 2 && hcap && pcap) return 0;
        }
        p = q2 + 1;
    }
    return -1;
}
static int verify_sha(const uint8_t *buf, size_t len, const char *sums, const char *asset) {
    const char *hit = strstr(sums, asset), *ls = hit;
    if (!hit) return -1;
    while (ls > sums && ls[-1] != '\n') ls--;
    if ((size_t)(hit - ls) < 64) return -1;
    uint8_t dig[32]; unsigned int dlen = 0; char hex[65];
    if (EVP_Digest(buf, len, dig, &dlen, EVP_sha256(), NULL) != 1 || dlen != 32) return -1;
    for (int i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", dig[i]);
    return CRYPTO_memcmp(hex, ls, 64) == 0 ? 0 : -1;
}
static void apply_pkg(const uint8_t *pkg, size_t len, const char *tag) {
#ifdef _WIN32
    char tmp[MAX_PATH]; DWORD n = GetTempPathA(sizeof(tmp) - 24, tmp);
    if (!n) return;
    snprintf(tmp + n, sizeof(tmp) - n, "whatsrey-setup.exe");
    FILE *f = fopen(tmp, "wb"); if (!f || fwrite(pkg, 1, len, f) != len) { if (f) fclose(f); return; }
    fclose(f);
    STARTUPINFOA si = {.cb = sizeof(si)}; PROCESS_INFORMATION pi = {0};
    char cmd[MAX_PATH + 8]; snprintf(cmd, sizeof(cmd), "\"%s\" /S", tmp);
    if (CreateProcessA(tmp, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        LOG_I("updater", "started installer for %s", tag);
        wa_emit_notify("WhatsRey Update", "Installing update...");
    }
#else
    char dir[] = "/tmp/whatsrey-upd-XXXXXX", gz[64], bin[64];
    if (!mkdtemp(dir)) return;
    snprintf(gz, sizeof(gz), "%s/pkg.tar.gz", dir); snprintf(bin, sizeof(bin), "%s/whatsrey", dir);
    FILE *f = fopen(gz, "wb"); if (!f || fwrite(pkg, 1, len, f) != len) { if (f) fclose(f); remove(gz); rmdir(dir); return; }
    fclose(f);
    char exe[512]; ssize_t el = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (el <= 0) { remove(gz); rmdir(dir); return; }
    exe[el] = '\0';
    pid_t pid = fork();
    if (pid == 0) { execlp("tar", "tar", "-xzf", gz, "--strip-components=1", "-C", dir, (char *)NULL); _exit(127); }
    int st = 0;
    if (pid > 0 && waitpid(pid, &st, 0) > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0 && rename(bin, exe) == 0) {
        LOG_I("updater", "updated to %s", tag); wa_emit_notify("WhatsRey Update", "Updated - restart app");
    }
    remove(gz); remove(bin); rmdir(dir);
#endif
}
static void *updater_thread(void *arg) {
    (void)arg; uint8_t *js = NULL, *sums = NULL, *pkg = NULL; size_t jl = 0, sl = 0, pl = 0;
    if (tls_http_get("api.github.com", 443, "/repos/" APP_REPO "/releases/latest", &js, &jl) != 0) return NULL;
    const char *tn = strstr((char *)js, "\"tag_name\""), *q1 = tn ? strchr(tn + 10, '"') : NULL, *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
    char tag[32] = {0}, shost[256], spath[768], phost[256], ppath[768];
    if (!q1 || !q2 || (size_t)(q2 - q1 - 1) >= sizeof(tag)) { free(js); return NULL; }
    memcpy(tag, q1 + 1, (size_t)(q2 - q1 - 1));
    const char *asset =
#ifdef _WIN32
        "whatsrey-windows-x86_64-setup.exe";
#else
        "whatsrey-linux-ubuntu-24.04-x86_64.tar.gz";
#endif
    if (is_newer(tag) && find_dl_url((char *)js, "SHA256SUMS.txt", shost, sizeof(shost), spath, sizeof(spath)) == 0 &&
        find_dl_url((char *)js, asset, phost, sizeof(phost), ppath, sizeof(ppath)) == 0 &&
        tls_http_get(shost, 443, spath, &sums, &sl) == 0 && tls_http_get(phost, 443, ppath, &pkg, &pl) == 0 &&
        verify_sha(pkg, pl, (char *)sums, asset) == 0) apply_pkg(pkg, pl, tag);
    free(js); free(sums); free(pkg); return NULL;
}
void wa_updater_start(void) {
    pthread_t th; if (pthread_create(&th, NULL, updater_thread, NULL) == 0) pthread_detach(th);
}
