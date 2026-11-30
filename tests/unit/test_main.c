#include <stdio.h>

void test_pb_roundtrip(void);
void test_login_and_adv_pb(void);
void test_wabinary_roundtrip(void);
void test_noise_crypto(void);
void test_xeddsa_verify(void);
void test_signal_roundtrip(void);
void test_history_notif_extract(void);

int main(void) {
    test_pb_roundtrip();
    test_login_and_adv_pb();
    test_wabinary_roundtrip();
    test_noise_crypto();
    test_xeddsa_verify();
    test_signal_roundtrip();
    test_history_notif_extract();
    printf("unit tests passed!\n");
    return 0;
}
