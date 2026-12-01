#ifndef CONFIG_LOG_H
#define CONFIG_LOG_H

typedef void (*wa_log_sink_fn)(const char *line);

void wa_log_set_sink(wa_log_sink_fn sink);
void wa_logf(const char *lvl, const char *mod, const char *fmt, ...)
#ifdef __MINGW32__
    __attribute__((format(gnu_printf, 3, 4)));
#else
    __attribute__((format(printf, 3, 4)));
#endif

#define LOG_I(mod, ...) wa_logf("INFO", mod, __VA_ARGS__)
#define LOG_W(mod, ...) wa_logf("WARN", mod, __VA_ARGS__)
#define LOG_E(mod, ...) wa_logf("ERR ", mod, __VA_ARGS__)

#endif
