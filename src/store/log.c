#include "config/log.h"
#include "config/compat.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static wa_log_sink_fn g_log_sink = NULL;

void wa_log_set_sink(wa_log_sink_fn sink) { g_log_sink = sink; }

void wa_logf(const char *lvl, const char *mod, const char *fmt, ...) {
    time_t now = time(NULL);
    struct tm tv;
    wa_localtime(&now, &tv);
    char body[384], line[448];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof(body), fmt, ap);
    va_end(ap);
    snprintf(line, sizeof(line), "[%02d:%02d:%02d] [%s] [%s] %s",
             tv.tm_hour, tv.tm_min, tv.tm_sec, lvl, mod, body);
    FILE *out = (lvl[0] == 'E' || lvl[0] == 'W') ? stderr : stdout;
    fprintf(out, "%s\n", line);
    fflush(out);
    if (g_log_sink) g_log_sink(line);
}
