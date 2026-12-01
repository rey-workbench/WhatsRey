#ifndef CONFIG_APP_H
#define CONFIG_APP_H

/* Global application identity (Single Source of Truth) */
#define APP_NAME        "WhatsRey"
#define APP_VERSION     "0.1.0"
#define APP_REPO        "rey-workbench/ubuntu-whatsapp"
#define APP_ID          "com.rey.whatsrey"
#define APP_DATA_SUBDIR "wa_baileys"
#define WA_DB_FILE      "whatsrey.mdb"
#define WA_DB_MAPSIZE   (64ULL * 1024 * 1024)

/* Default WhatsApp Web transport endpoint */
#define WA_DEFAULT_HOST "web.whatsapp.com"
#define WA_DEFAULT_PORT 443
#define WA_DEFAULT_PATH "/ws/chat"
#define WA_ORIGIN       "https://" WA_DEFAULT_HOST
#define WA_MMG_HOST     "mmg.whatsapp.net"

/* WhatsApp Web client version */
#define WA_VER_PRIMARY   2U
#define WA_VER_SECONDARY 3000U
#define WA_VER_TERTIARY  1056616254U

#include <stdint.h>
extern uint32_t g_wa_ver_tertiary;

#endif
