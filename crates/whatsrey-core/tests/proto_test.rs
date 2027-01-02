use core::ptr;
use whatsrey_core::proto::adv::*;
use whatsrey_core::proto::handshake::*;
use whatsrey_core::proto::payload::*;
use whatsrey_core::wire::*;

#[test]
fn handshake_and_login_encode() {
    unsafe {
        let eph = [0x42u8; 32];
        let mut out = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
        assert_eq!(pb_encode_client_hello(eph.as_ptr(), &mut out), 0);
        assert!(out.len > 32);
        pb_buf_free(&mut out);

        assert_eq!(pb_encode_client_payload_login(628123456789, 1, &mut out), 0);
        assert!(out.len > 20);
        pb_buf_free(&mut out);
    }
}

#[test]
fn adv_hmac_decode_roundtrip() {
    unsafe {
        let mut b = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
        assert_eq!(pb_write_bytes(&mut b, 1, b"det".as_ptr(), 3), 0);
        assert_eq!(pb_write_bytes(&mut b, 2, b"mac".as_ptr(), 3), 0);
        assert_eq!(pb_write_u32(&mut b, 3, 1), 0);
        let mut out = WaAdvHmac { details: ptr::null(), details_len: 0, hmac: ptr::null(), hmac_len: 0, account_type: 0 };
        assert_eq!(pb_decode_adv_hmac(b.data, b.len, &mut out), 0);
        assert_eq!((out.details_len, out.hmac_len, out.account_type), (3, 3, 1));
        pb_buf_free(&mut b);
    }
}
