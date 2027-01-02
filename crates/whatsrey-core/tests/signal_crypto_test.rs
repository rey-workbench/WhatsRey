use core::ffi::c_void;
use core::mem::zeroed;
use core::ptr;
use whatsrey_core::noise::dh::noise_x25519_keygen;
use whatsrey_core::noise::NoiseKeypair;
use whatsrey_core::signal::cbc::signal_decrypt_media;
use whatsrey_core::signal::encrypt::signal_encrypt;
use whatsrey_core::signal::media_enc::signal_encrypt_media;
use whatsrey_core::signal::outbound::signal_init_outbound;
use whatsrey_core::signal::pkmsg::signal_decrypt_pkmsg;
use whatsrey_core::signal::sender_key::{signal_sk_decrypt, signal_sk_encode_dist, signal_sk_encrypt, signal_sk_keygen, signal_sk_parse_dist};
use whatsrey_core::signal::{WaMediaEnc, WaPrekey, WaSenderKey, WaSignalSession};

extern "C" { fn free(ptr: *mut c_void); }

#[test]
fn signal_session_and_sender_key_and_media_roundtrip() {
    unsafe {
        let (mut a_id, mut b_id, mut b_skey, mut b_pk) = (zeroed::<NoiseKeypair>(), zeroed::<NoiseKeypair>(), zeroed::<NoiseKeypair>(), zeroed::<NoiseKeypair>());
        assert_eq!(noise_x25519_keygen(&mut a_id), 0);
        assert_eq!(noise_x25519_keygen(&mut b_id), 0);
        assert_eq!(noise_x25519_keygen(&mut b_skey), 0);
        assert_eq!(noise_x25519_keygen(&mut b_pk), 0);

        let (mut a_sess, mut b_sess) = (zeroed::<WaSignalSession>(), zeroed::<WaSignalSession>());
        assert_eq!(signal_init_outbound(&mut a_sess, &a_id, 2, b_id.pub_key.as_ptr(), 1, b_skey.pub_key.as_ptr(), 1, 7, b_pk.pub_key.as_ptr()), 0);
        let (mut ct, mut ct_len, mut is_pk) = (ptr::null_mut(), 0usize, 0);
        assert_eq!(signal_encrypt(&mut a_sess, &a_id, 1, b"secret".as_ptr(), 6, &mut ct, &mut ct_len, &mut is_pk), 0);
        assert_eq!(is_pk, 1);

        let prekeys = [WaPrekey { id: 7, kp: b_pk }];
        let (mut pt, mut pt_len) = (ptr::null_mut(), 0usize);
        assert_eq!(signal_decrypt_pkmsg(&mut b_sess, &b_id, &b_skey, prekeys.as_ptr(), 1, ct, ct_len, &mut pt, &mut pt_len), 0);
        assert_eq!(core::slice::from_raw_parts(pt, pt_len), b"secret");
        free(ct as *mut c_void); free(pt as *mut c_void);

        let mut sk = zeroed::<WaSenderKey>();
        assert_eq!(signal_sk_keygen(&mut sk), 0);
        let (mut dist, mut dlen) = (ptr::null_mut(), 0usize);
        assert_eq!(signal_sk_encode_dist(&sk, c"123@g.us".as_ptr(), &mut dist, &mut dlen), 0);
        let (mut sk2, mut gid) = (zeroed::<WaSenderKey>(), [0i8; 64]);
        assert_eq!(signal_sk_parse_dist(dist, dlen, gid.as_mut_ptr(), 64, &mut sk2), 0);
        free(dist as *mut c_void);

        let (mut gct, mut gcl, mut gpt, mut gpl) = (ptr::null_mut(), 0usize, ptr::null_mut(), 0usize);
        assert_eq!(signal_sk_encrypt(&mut sk, b"group".as_ptr(), 5, &mut gct, &mut gcl), 0);
        assert_eq!(signal_sk_decrypt(&mut sk2, gct, gcl, &mut gpt, &mut gpl), 0);
        assert_eq!(core::slice::from_raw_parts(gpt, gpl), b"group");
        free(gct as *mut c_void); free(gpt as *mut c_void);

        let mut enc = zeroed::<WaMediaEnc>();
        assert_eq!(signal_encrypt_media(b"imgdata".as_ptr(), 7, c"WhatsApp Image Keys".as_ptr(), &mut enc), 0);
        let (mut dec, mut dcl) = (ptr::null_mut(), 0usize);
        assert_eq!(signal_decrypt_media(enc.enc_data, enc.enc_len, enc.media_key.as_ptr(), c"WhatsApp Image Keys".as_ptr(), &mut dec, &mut dcl), 0);
        assert_eq!(core::slice::from_raw_parts(dec, dcl), b"imgdata");
        free(enc.enc_data as *mut c_void); free(dec as *mut c_void);
    }
}
