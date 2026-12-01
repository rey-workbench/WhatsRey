#include "store/internal.h"
#include <lmdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static pthread_mutex_t g_mdb_mu = PTHREAD_MUTEX_INITIALIZER;
static MDB_env *g_env = NULL; static MDB_dbi g_dbi = 0; static char g_mdb_path[576] = {0};
static int begin_tx(unsigned flags, MDB_txn **txn) {
    char path[576]; store_path(WA_DB_FILE, path, sizeof(path));
    if (!g_env || strcmp(g_mdb_path, path) != 0) {
        if (g_env) { mdb_env_close(g_env); g_env = NULL; }
        if (mdb_env_create(&g_env) != 0) { g_env = NULL; return -1; }
        mdb_env_set_mapsize(g_env, WA_DB_MAPSIZE);
        if (mdb_env_open(g_env, path, MDB_NOSUBDIR | MDB_NOMETASYNC, 0600) != 0) { mdb_env_close(g_env); g_env = NULL; return -1; }
        MDB_txn *t = NULL;
        if (mdb_txn_begin(g_env, NULL, 0, &t) != 0 || mdb_dbi_open(t, NULL, 0, &g_dbi) != 0 || mdb_txn_commit(t) != 0) {
            if (t) mdb_txn_abort(t);
            mdb_env_close(g_env); g_env = NULL; return -1;
        }
        snprintf(g_mdb_path, sizeof(g_mdb_path), "%s", path);
    }
    return mdb_txn_begin(g_env, NULL, flags, txn) == 0 ? 0 : -1;
}
int kv_get(const char *key, void *dst, size_t cap, size_t *out_len) {
    if (!key || !dst) return -1;
    pthread_mutex_lock(&g_mdb_mu);
    MDB_txn *txn = NULL; MDB_val k = {strlen(key), (void *)key}, v = {0}; int rc = -1;
    if (begin_tx(MDB_RDONLY, &txn) == 0) {
        if (mdb_get(txn, g_dbi, &k, &v) == 0 && (out_len ? v.mv_size <= cap : v.mv_size == cap)) {
            if (v.mv_size) memcpy(dst, v.mv_data, v.mv_size);
            if (out_len) *out_len = v.mv_size;
            rc = 0;
        }
        mdb_txn_abort(txn);
    }
    pthread_mutex_unlock(&g_mdb_mu); return rc;
}
int kv_get_alloc(const char *key, void **out, size_t *out_len) {
    if (!key || !out || !out_len) return -1;
    pthread_mutex_lock(&g_mdb_mu);
    MDB_txn *txn = NULL; MDB_val k = {strlen(key), (void *)key}, v = {0}; int rc = -1;
    if (begin_tx(MDB_RDONLY, &txn) == 0) {
        if (mdb_get(txn, g_dbi, &k, &v) == 0) {
            void *b = malloc(v.mv_size ? v.mv_size : 1);
            if (b) { if (v.mv_size) memcpy(b, v.mv_data, v.mv_size); *out = b; *out_len = v.mv_size; rc = 0; }
        }
        mdb_txn_abort(txn);
    }
    pthread_mutex_unlock(&g_mdb_mu); return rc;
}
int kv_put(const char *key, const void *src, size_t len) {
    if (!key) return -1;
    pthread_mutex_lock(&g_mdb_mu);
    MDB_txn *txn = NULL; MDB_val k = {strlen(key), (void *)key}, v = {len, (void *)src}; int rc = -1;
    if (begin_tx(0, &txn) == 0) {
        if (mdb_put(txn, g_dbi, &k, &v, 0) == 0 && mdb_txn_commit(txn) == 0) rc = 0; else mdb_txn_abort(txn);
    }
    pthread_mutex_unlock(&g_mdb_mu); return rc;
}
int kv_del(const char *key) {
    if (!key) return -1;
    pthread_mutex_lock(&g_mdb_mu);
    MDB_txn *txn = NULL; MDB_val k = {strlen(key), (void *)key}; int rc = -1;
    if (begin_tx(0, &txn) == 0) {
        int r = mdb_del(txn, g_dbi, &k, NULL);
        if ((r == 0 || r == MDB_NOTFOUND) && mdb_txn_commit(txn) == 0) rc = 0; else mdb_txn_abort(txn);
    }
    pthread_mutex_unlock(&g_mdb_mu); return rc;
}

void kv_del_prefix(const char *prefix) {
    if (!prefix || !prefix[0]) return;
    pthread_mutex_lock(&g_mdb_mu);
    MDB_txn *txn = NULL; MDB_cursor *cur = NULL; size_t plen = strlen(prefix);
    MDB_val k = {plen, (void *)prefix}, v = {0};
    if (begin_tx(0, &txn) == 0) {
        if (mdb_cursor_open(txn, g_dbi, &cur) == 0) {
            for (int r = mdb_cursor_get(cur, &k, &v, MDB_SET_RANGE); r == 0 && k.mv_size >= plen && memcmp(k.mv_data, prefix, plen) == 0; r = mdb_cursor_get(cur, &k, &v, MDB_NEXT))
                mdb_cursor_del(cur, 0);
            mdb_cursor_close(cur);
        }
        mdb_txn_commit(txn);
    }
    pthread_mutex_unlock(&g_mdb_mu);
}
void kv_scan_prefix(const char *prefix, kv_scan_fn cb, void *ctx) {
    if (!prefix || !cb) return;
    pthread_mutex_lock(&g_mdb_mu);
    MDB_txn *txn = NULL; MDB_cursor *cur = NULL; size_t plen = strlen(prefix);
    MDB_val k = {plen, (void *)prefix}, v = {0};
    if (begin_tx(MDB_RDONLY, &txn) == 0) {
        if (mdb_cursor_open(txn, g_dbi, &cur) == 0) {
            for (int r = mdb_cursor_get(cur, &k, &v, MDB_SET_RANGE); r == 0 && k.mv_size >= plen && memcmp(k.mv_data, prefix, plen) == 0; r = mdb_cursor_get(cur, &k, &v, MDB_NEXT))
                cb((const char *)k.mv_data, k.mv_size, v.mv_data, v.mv_size, ctx);
            mdb_cursor_close(cur);
        }
        mdb_txn_abort(txn);
    }
    pthread_mutex_unlock(&g_mdb_mu);
}
