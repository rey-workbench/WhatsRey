use core::ffi::c_int;
use core::ptr;
use super::dh::noise_sha512_raw;
use super::ed_math::*;
use super::*;

#[no_mangle]
pub unsafe extern "C" fn noise_xeddsa_ed_pubkey(priv_k: *const u8, ed_pub: *mut u8) -> c_int {
    let ctx = BN_CTX_new();
    let (p, q, d2) = ed_init_params(ctx);
    let k = BN_new();
    let mut clamped = [0u8; 32];
    ptr::copy_nonoverlapping(priv_k, clamped.as_mut_ptr(), 32);
    clamped[0] &= 248; clamped[31] &= 127; clamped[31] |= 64;
    ed_bn_from_le(k, clamped.as_ptr(), 32);
    let e = ed_pt_init();
    ed_scalarmult(&e, k, p, d2, ctx);
    ed_encode_point(&e, p, ctx, ed_pub);
    *ed_pub.add(31) &= 0x7F;
    ed_pt_free(&e);
    for x in [k, p, q, d2] { BN_free(x); }
    BN_CTX_free(ctx);
    0
}

#[no_mangle]
pub unsafe extern "C" fn noise_xeddsa_sign(priv_k: *const u8, msg: *const u8, msg_len: usize, sig: *mut u8) -> c_int {
    let ctx = BN_CTX_new();
    let (p, q, d2) = ed_init_params(ctx);
    let (k, a) = (BN_new(), BN_new());
    let (e, r_pt) = (ed_pt_init(), ed_pt_init());
    let (mut clamped, mut a_bytes, mut a_le, mut z) = ([0u8; 32], [0u8; 32], [0u8; 32], [0u8; 64]);
    let (mut r_hash, mut r_bytes, mut h_hash) = ([0u8; 64], [0u8; 32], [0u8; 64]);
    ptr::copy_nonoverlapping(priv_k, clamped.as_mut_ptr(), 32);
    clamped[0] &= 248; clamped[31] &= 127; clamped[31] |= 64;
    ed_bn_from_le(k, clamped.as_ptr(), 32);
    ed_scalarmult(&e, k, p, d2, ctx);
    ed_encode_point(&e, p, ctx, a_bytes.as_mut_ptr());
    BN_div(ptr::null_mut(), a, k, q, ctx);
    if a_bytes[31] & 0x80 != 0 { BN_mod_sub(a, q, a, q, ctx); a_bytes[31] &= 0x7F; }
    ed_bn_to_le(a, a_le.as_mut_ptr(), 32);

    let mut rc = -1;
    if RAND_bytes(z.as_mut_ptr(), 64) == 1 {
        let mut h1 = vec![0xFFu8; 128 + msg_len];
        h1[0] = 0xFE;
        h1[32..64].copy_from_slice(&a_le);
        if msg_len > 0 { ptr::copy_nonoverlapping(msg, h1.as_mut_ptr().add(64), msg_len); }
        h1[64 + msg_len..128 + msg_len].copy_from_slice(&z);
        noise_sha512_raw(h1.as_ptr(), h1.len(), r_hash.as_mut_ptr());

        let r = BN_new();
        ed_bn_from_le(r, r_hash.as_ptr(), 64);
        BN_div(ptr::null_mut(), r, r, q, ctx);
        ed_scalarmult(&r_pt, r, p, d2, ctx);
        ed_encode_point(&r_pt, p, ctx, r_bytes.as_mut_ptr());

        let mut h2 = vec![0u8; 64 + msg_len];
        h2[..32].copy_from_slice(&r_bytes);
        h2[32..64].copy_from_slice(&a_bytes);
        if msg_len > 0 { ptr::copy_nonoverlapping(msg, h2.as_mut_ptr().add(64), msg_len); }
        noise_sha512_raw(h2.as_ptr(), h2.len(), h_hash.as_mut_ptr());

        let (h, s, ha) = (BN_new(), BN_new(), BN_new());
        ed_bn_from_le(h, h_hash.as_ptr(), 64);
        BN_div(ptr::null_mut(), h, h, q, ctx);
        BN_mod_mul(ha, h, a, q, ctx);
        BN_mod_add(s, r, ha, q, ctx);
        ptr::copy_nonoverlapping(r_bytes.as_ptr(), sig, 32);
        ed_bn_to_le(s, sig.add(32), 32);
        for x in [h, s, ha, r] { BN_free(x); }
        rc = 0;
    }
    ed_pt_free(&r_pt); ed_pt_free(&e);
    for x in [k, a, p, q, d2] { BN_free(x); }
    BN_CTX_free(ctx);
    rc
}
