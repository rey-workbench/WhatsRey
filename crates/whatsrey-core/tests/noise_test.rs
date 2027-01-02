use core::mem::zeroed;
use whatsrey_core::noise::dh::{noise_hkdf_sha256, noise_x25519_dh, noise_x25519_keygen};
use whatsrey_core::noise::gcm::{noise_aes_gcm_decrypt, noise_aes_gcm_encrypt};
use whatsrey_core::noise::state::{noise_decrypt_and_hash, noise_encrypt_and_hash, noise_free, noise_init, noise_mix_key};
use whatsrey_core::noise::xeddsa::{noise_xeddsa_ed_pubkey, noise_xeddsa_sign};
use whatsrey_core::noise::{NoiseCtx, NoiseKeypair};

#[test]
fn x25519_gcm_hkdf_xeddsa_roundtrip() {
    unsafe {
        let (mut a, mut b) = (zeroed::<NoiseKeypair>(), zeroed::<NoiseKeypair>());
        assert_eq!(noise_x25519_keygen(&mut a), 0);
        assert_eq!(noise_x25519_keygen(&mut b), 0);
        let (mut sa, mut sb) = ([0u8; 32], [0u8; 32]);
        assert_eq!(noise_x25519_dh(a.priv_key.as_ptr(), b.pub_key.as_ptr(), sa.as_mut_ptr()), 0);
        assert_eq!(noise_x25519_dh(b.priv_key.as_ptr(), a.pub_key.as_ptr(), sb.as_mut_ptr()), 0);
        assert_eq!(sa, sb);

        let mut okm = [0u8; 64];
        assert_eq!(noise_hkdf_sha256(core::ptr::null(), 0, sa.as_ptr(), 32, okm.as_mut_ptr(), 64), 0);

        let pt = b"hello noise";
        let (mut ct, mut dec) = ([0u8; 27], [0u8; 11]);
        assert_eq!(noise_aes_gcm_encrypt(sa.as_ptr(), 1, b"aad".as_ptr(), 3, pt.as_ptr(), pt.len(), ct.as_mut_ptr()), 0);
        assert_eq!(noise_aes_gcm_decrypt(sa.as_ptr(), 1, b"aad".as_ptr(), 3, ct.as_ptr(), ct.len(), dec.as_mut_ptr()), 0);
        assert_eq!(&dec, pt);

        let (mut ed_pub, mut sig) = ([0u8; 32], [0u8; 64]);
        assert_eq!(noise_xeddsa_ed_pubkey(a.priv_key.as_ptr(), ed_pub.as_mut_ptr()), 0);
        assert_eq!(noise_xeddsa_sign(a.priv_key.as_ptr(), pt.as_ptr(), pt.len(), sig.as_mut_ptr()), 0);

        let (mut c1, mut c2) = (zeroed::<NoiseCtx>(), zeroed::<NoiseCtx>());
        noise_init(&mut c1); noise_init(&mut c2);
        assert_eq!(noise_mix_key(&mut c1, sa.as_ptr(), 32), 0);
        assert_eq!(noise_mix_key(&mut c2, sa.as_ptr(), 32), 0);
        assert_eq!(noise_encrypt_and_hash(&mut c1, pt.as_ptr(), pt.len(), ct.as_mut_ptr()), 0);
        assert_eq!(noise_decrypt_and_hash(&mut c2, ct.as_ptr(), ct.len(), dec.as_mut_ptr()), 0);
        assert_eq!(&dec, pt);
        noise_free(&mut c1); noise_free(&mut c2);
    }
}
