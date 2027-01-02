use core::ffi::{c_int, c_uint, c_void};
use core::ptr;
use super::*;

#[no_mangle]
pub unsafe extern "C" fn noise_sha512_raw(data: *const u8, len: usize, out: *mut u8) {
    let ctx = EVP_MD_CTX_new();
    let mut olen: c_uint = 0;
    EVP_DigestInit_ex(ctx, EVP_sha512(), ptr::null_mut());
    EVP_DigestUpdate(ctx, data as *const c_void, len);
    EVP_DigestFinal_ex(ctx, out, &mut olen);
    EVP_MD_CTX_free(ctx);
}

#[no_mangle]
pub unsafe extern "C" fn noise_x25519_keygen(kp: *mut NoiseKeypair) -> c_int {
    let pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, ptr::null_mut());
    if pctx.is_null() { return -1; }
    let mut pkey: *mut c_void = ptr::null_mut();
    if EVP_PKEY_keygen_init(pctx) <= 0 || EVP_PKEY_keygen(pctx, &mut pkey) <= 0 {
        EVP_PKEY_CTX_free(pctx);
        return -1;
    }
    let (mut plen, mut slen) = (32usize, 32usize);
    let ok = EVP_PKEY_get_raw_public_key(pkey, (*kp).pub_key.as_mut_ptr(), &mut plen) == 1
        && EVP_PKEY_get_raw_private_key(pkey, (*kp).priv_key.as_mut_ptr(), &mut slen) == 1
        && plen == 32 && slen == 32;
    EVP_PKEY_free(pkey);
    EVP_PKEY_CTX_free(pctx);
    if ok { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn noise_x25519_dh(priv_k: *const u8, pub_k: *const u8, shared: *mut u8) -> c_int {
    let pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, ptr::null_mut(), priv_k, 32);
    let peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, ptr::null_mut(), pub_k, 32);
    let ctx = if !pkey.is_null() { EVP_PKEY_CTX_new(pkey, ptr::null_mut()) } else { ptr::null_mut() };
    let mut slen = 32usize;
    let ok = !pkey.is_null() && !peer.is_null() && !ctx.is_null()
        && EVP_PKEY_derive_init(ctx) > 0
        && EVP_PKEY_derive_set_peer(ctx, peer) > 0
        && EVP_PKEY_derive(ctx, shared, &mut slen) > 0 && slen == 32;
    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(peer);
    EVP_PKEY_free(pkey);
    if ok { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn noise_hkdf_sha256(
    salt: *const u8, salt_len: usize, ikm: *const u8, ikm_len: usize, okm: *mut u8, okm_len: usize,
) -> c_int {
    let zero_salt = [0u8; 32];
    let (s_ptr, s_len) = if salt.is_null() || salt_len == 0 { (zero_salt.as_ptr(), 32) } else { (salt, salt_len) };
    let (mut prk, mut t, mut prk_len) = ([0u8; 32], [0u8; 32], 0u32);
    if HMAC(EVP_sha256(), s_ptr as *const c_void, s_len as c_int, ikm, ikm_len, prk.as_mut_ptr(), &mut prk_len).is_null() {
        return -1;
    }
    let (mut t_len, mut pos, mut ctr) = (0usize, 0usize, 1u8);
    while pos < okm_len {
        let mut buf = [0u8; 33];
        buf[..t_len].copy_from_slice(&t[..t_len]);
        buf[t_len] = ctr;
        ctr = ctr.wrapping_add(1);
        let mut olen: c_uint = 0;
        if HMAC(EVP_sha256(), prk.as_ptr() as *const c_void, prk_len as c_int, buf.as_ptr(), t_len + 1, t.as_mut_ptr(), &mut olen).is_null() {
            return -1;
        }
        t_len = olen as usize;
        let take = (okm_len - pos).min(t_len);
        ptr::copy_nonoverlapping(t.as_ptr(), okm.add(pos), take);
        pos += take;
    }
    0
}
