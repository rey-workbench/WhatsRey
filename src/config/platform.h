#ifndef CONFIG_PLATFORM_H
#define CONFIG_PLATFORM_H

#if defined(_WIN32) || defined(_WIN64)
#define WA_PLAT_WINDOWS 1
#define WA_PLAT_MACOS   0
#define WA_PLAT_LINUX   0
#define WA_PLAT_NAME    "windows"
#elif defined(__APPLE__) && defined(__MACH__)
#define WA_PLAT_WINDOWS 0
#define WA_PLAT_MACOS   1
#define WA_PLAT_LINUX   0
#define WA_PLAT_NAME    "macos"
#else
#define WA_PLAT_WINDOWS 0
#define WA_PLAT_MACOS   0
#define WA_PLAT_LINUX   1
#define WA_PLAT_NAME    "linux"
#endif

#endif
