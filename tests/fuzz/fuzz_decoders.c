#include "proto/wabinary/wabinary.h"
#include "proto/protobuf/pb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void one(const uint8_t *d, size_t n) {
    wa_node_t *nd = NULL;
    if (wa_node_decode(d, n, &nd) == 0 && nd) {
        uint8_t *o = NULL; size_t ol = 0;
        if (wa_node_encode(nd, &o, &ol) == 0) free(o);
        wa_node_free(nd);
    }
    wa_server_hello_t sh; memset(&sh, 0, sizeof(sh));
    if (pb_decode_server_hello(d, n, &sh) == 0) wa_server_hello_free(&sh);
    uint32_t k = 0; wa_adv_hmac_t h; wa_adv_signed_t s;
    memset(&h, 0, sizeof(h)); memset(&s, 0, sizeof(s));
    (void)pb_decode_adv_key_index(d, n, &k); (void)pb_decode_adv_hmac(d, n, &h); (void)pb_decode_adv_signed(d, n, &s);
}

#ifdef FUZZ_LIBFUZZER
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) { one(d, n); return 0; }
#else
static uint64_t g_rng = 0x9E3779B97F4A7C15ULL;
static uint32_t rnd(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17; return (uint32_t)(g_rng >> 16); }

static size_t seed_input(uint8_t *buf, size_t cap) {
    wa_node_t *iq = wa_node_new("iq"), *q = wa_node_new("query");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get"); wa_node_set_attr(iq, "id", "fuzz_1");
    wa_node_add_child(iq, q);
    uint8_t *o = NULL; size_t ol = 0, n = 0;
    if (wa_node_encode(iq, &o, &ol) == 0 && ol <= cap) { memcpy(buf, o, ol); n = ol; }
    free(o); wa_node_free(iq);
    return n;
}

int main(int argc, char **argv) {
    uint8_t seed[512], buf[600]; size_t sn = seed_input(seed, sizeof(seed));
    for (int i = 1; i < argc && argv[i][0] != '-' && (argv[i][0] < '0' || argv[i][0] > '9'); ++i) {
        FILE *f = fopen(argv[i], "rb"); if (!f) continue;
        size_t n = fread(buf, 1, sizeof(buf), f); fclose(f); one(buf, n); printf("replayed %s\n", argv[i]); return 0;
    }
    long iters = argc > 1 ? atol(argv[argc - 1]) : 100000; if (iters <= 0) iters = 100000;
    for (long it = 0; it < iters; ++it) {
        size_t n = sn ? sn : 16; if (sn) memcpy(buf, seed, sn); else for (size_t i = 0; i < n; ++i) buf[i] = (uint8_t)rnd();
        for (uint32_t m = 1 + rnd() % 6; m--;) buf[rnd() % n] = (uint8_t)rnd();
        if (rnd() % 4 == 0) n = 1 + rnd() % n;
        one(buf, n);
    }
    printf("fuzz: %ld iterations ok\n", iters);
    return 0;
}
#endif
