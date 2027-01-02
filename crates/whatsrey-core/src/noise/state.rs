use core::ffi::{c_int, c_uint, c_void};
use core::ptr;
use super::dh::noise_hkdf_sha256;
use super::gcm::{noise_aes_gcm_decrypt, noise_aes_gcm_encrypt};
use super::*;

#[no_mangle]
pub unsafe extern "C" fn noise_init(ctx: *mut NoiseCtx) {
    ptr::write_bytes(ctx, 0, 1);
    let proto = b"Noise_XX_25519_AESGCM_SHA256";
    let c = &mut *ctx;
    c.hash[..proto.len()].copy_from_slice(proto);
    c.salt = c.hash;
    c.enc_key = c.hash;
    c.dec_key = c.hash;
    noise_authenticate(ctx, NOISE_WA_MAGIC.as_ptr(), NOISE_WA_MAGIC.len());
}

#[no_mangle]
pub unsafe extern "C" fn noise_authenticate(ctx: *mut NoiseCtx, data: *const u8, len: usize) {
    let md = EVP_MD_CTX_new();
    if md.is_null() { return; }
    let mut olen: c_uint = 0;
    if EVP_DigestInit_ex(md, EVP_sha256(), ptr::null_mut()) == 1
        && EVP_DigestUpdate(md, (*ctx).hash.as_ptr() as *const c_void, 32) == 1
        && (len == 0 || EVP_DigestUpdate(md, data as *const c_void, len) == 1)
    {
        EVP_DigestFinal_ex(md, (*ctx).hash.as_mut_ptr(), &mut olen);
    }
    EVP_MD_CTX_free(md);
}

#[no_mangle]
pub unsafe extern "C" fn noise_mix_key(ctx: *mut NoiseCtx, ikm: *const u8, ikm_len: usize) -> c_int {
    let mut okm = [0u8; 64];
    if noise_hkdf_sha256((*ctx).salt.as_ptr(), 32, ikm, ikm_len, okm.as_mut_ptr(), 64) != 0 { return -1; }
    (*ctx).salt.copy_from_slice(&okm[..32]);
    (*ctx).enc_key.copy_from_slice(&okm[32..64]);
    (*ctx).dec_key.copy_from_slice(&okm[32..64]);
    (*ctx).write_counter = 0;
    (*ctx).read_counter = 0;
    0
}

#[no_mangle]
pub unsafe extern "C" fn noise_encrypt_and_hash(ctx: *mut NoiseCtx, pt: *const u8, pt_len: usize, out: *mut u8) -> c_int {
    let ctr = (*ctx).write_counter;
    (*ctx).write_counter += 1;
    (*ctx).read_counter = (*ctx).write_counter;
    if noise_aes_gcm_encrypt((*ctx).enc_key.as_ptr(), ctr, (*ctx).hash.as_ptr(), 32, pt, pt_len, out) != 0 { return -1; }
    noise_authenticate(ctx, out, pt_len + 16);
    0
}

#[no_mangle]
pub unsafe extern "C" fn noise_decrypt_and_hash(ctx: *mut NoiseCtx, ct: *const u8, ct_len: usize, out: *mut u8) -> c_int {
    if ct_len < 16 { return -1; }
    let ctr = (*ctx).read_counter;
    (*ctx).read_counter += 1;
    (*ctx).write_counter = (*ctx).read_counter;
    if noise_aes_gcm_decrypt((*ctx).dec_key.as_ptr(), ctr, (*ctx).hash.as_ptr(), 32, ct, ct_len, out) != 0 { return -1; }
    noise_authenticate(ctx, ct, ct_len);
    0
}

#[no_mangle]
pub unsafe extern "C" fn noise_finish_init(ctx: *mut NoiseCtx) -> c_int {
    let mut okm = [0u8; 64];
    if noise_hkdf_sha256((*ctx).salt.as_ptr(), 32, b"".as_ptr(), 0, okm.as_mut_ptr(), 64) != 0 { return -1; }
    (*ctx).enc_key.copy_from_slice(&okm[..32]);
    (*ctx).dec_key.copy_from_slice(&okm[32..64]);
    (*ctx).write_counter = 0;
    (*ctx).read_counter = 0;
    (*ctx).split = 1;
    0
}

#[no_mangle]
pub unsafe extern "C" fn noise_free(ctx: *mut NoiseCtx) {
    free((*ctx).in_buf as *mut c_void);
    OPENSSL_cleanse(ctx as *mut c_void, core::mem::size_of::<NoiseCtx>());
}
