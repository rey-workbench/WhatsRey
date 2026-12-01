#ifndef TEST_DATA_H
#define TEST_DATA_H

#include <assert.h>
#include <stdlib.h>

static inline void test_data_home(void) {
    const char *path = getenv("WA_TEST_DATA_HOME");
#ifdef _WIN32
    if (!path || !*path) path = getenv("TEMP");
    assert(_putenv_s("XDG_DATA_HOME", path && *path ? path : ".") == 0);
#else
    assert(setenv("XDG_DATA_HOME", path && *path ? path : "/tmp/wa_baileys_test", 1) == 0);
#endif
}

#endif
