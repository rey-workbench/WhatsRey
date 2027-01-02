use curve25519_dalek::{edwards::EdwardsPoint, scalar::Scalar};
use rand::RngCore;
use sha2::{Digest, Sha512};

fn clamp(priv_k: &[u8; 32]) -> [u8; 32] {
    let mut k = *priv_k;
    k[0] &= 248; k[31] &= 127; k[31] |= 64;
    k
}

pub fn ed_pubkey(priv_k: &[u8; 32]) -> [u8; 32] {
    let s = Scalar::from_bytes_mod_order(clamp(priv_k));
    let mut pub_b = EdwardsPoint::mul_base(&s).compress().to_bytes();
    pub_b[31] &= 0x7F;
    pub_b
}

pub fn sign(priv_k: &[u8; 32], msg: &[u8]) -> [u8; 64] {
    let k = Scalar::from_bytes_mod_order(clamp(priv_k));
    let mut a_bytes = EdwardsPoint::mul_base(&k).compress().to_bytes();
    let a = if a_bytes[31] & 0x80 != 0 { a_bytes[31] &= 0x7F; -k } else { k };
    let mut z = [0u8; 64];
    rand::thread_rng().fill_bytes(&mut z);

    let mut h1 = Sha512::new();
    let mut pfx = [0xFFu8; 32]; pfx[0] = 0xFE;
    h1.update(pfx); h1.update(a.to_bytes()); h1.update(msg); h1.update(z);
    let r = Scalar::from_bytes_mod_order_wide(&h1.finalize().into());
    let r_bytes = EdwardsPoint::mul_base(&r).compress().to_bytes();

    let mut h2 = Sha512::new();
    h2.update(r_bytes); h2.update(a_bytes); h2.update(msg);
    let h = Scalar::from_bytes_mod_order_wide(&h2.finalize().into());
    let s = r + h * a;

    let mut sig = [0u8; 64];
    sig[..32].copy_from_slice(&r_bytes);
    sig[32..].copy_from_slice(&s.to_bytes());
    sig
}
