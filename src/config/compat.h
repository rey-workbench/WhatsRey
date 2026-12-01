#ifndef CONFIG_COMPAT_H
#define CONFIG_COMPAT_H

#include <time.h>

static inline void wa_localtime(const time_t *value, struct tm *out) {
    *out = (struct tm){0};
#ifdef _WIN32
    localtime_s(out, value);
#else
    localtime_r(value, out);
#endif
}

#endif
