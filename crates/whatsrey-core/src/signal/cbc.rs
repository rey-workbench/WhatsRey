use core::ffi::{c_char, c_int, c_void};
use core::ptr;
use crate::noise::{free, malloc, EVP_CIPHER_CTX_free, EVP_CIPHER_CTX_new, EVP_DecryptFinal_ex, EVP_DecryptInit_ex, EVP_DecryptUpdate, EVP_EncryptFinal_ex, EVP_EncryptInit_ex, EVP_EncryptUpdate};
use super::kdf::{sig_hmac_sha256_v, signal_hkdf_info};
use super::{CRYPTO_memcmp, EVP_aes_256_cbc};

pub unsafe fn sig_aes_cbc_encrypt(key: *const u8, iv: *const u8, pt: *const u8, pt_len: usize, ct_out: *mut *mut u8, ct_len: *mut usize) -> c_int {
    let ctx = EVP_CIPHER_CTX_new();
    if ctx.is_null() { return -1; }
    let ct = malloc(pt_len + 32) as *mut u8;
    if ct.is_null() { EVP_CIPHER_CTX_free(ctx); return -1; }
    let (mut outl, mut finl) = (0i32, 0i32);
    let ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), ptr::null_mut(), key, iv) == 1
        && EVP_EncryptUpdate(ctx, ct, &mut outl, pt, pt_len as c_int) == 1
        && EVP_EncryptFinal_ex(ctx, ct.add(outl as usize), &mut finl) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if ok { *ct_out = ct; *ct_len = (outl + finl) as usize; 0 } else { free(ct as *mut c_void); -1 }
}

#[no_mangle]
pub unsafe extern "C" fn signal_aes_cbc_decrypt(key: *const u8, iv: *const u8, ct: *const u8, ct_len: usize, pt_out: *mut *mut u8, pt_len: *mut usize) -> c_int {
    let ctx = EVP_CIPHER_CTX_new();
    if ctx.is_null() { return -1; }
    let pt = malloc(ct_len + 16) as *mut u8;
    if pt.is_null() { EVP_CIPHER_CTX_free(ctx); return -1; }
    let (mut outl, mut finl) = (0i32, 0i32);
    let ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), ptr::null_mut(), key, iv) == 1
        && EVP_DecryptUpdate(ctx, pt, &mut outl, ct, ct_len as c_int) == 1
        && EVP_DecryptFinal_ex(ctx, pt.add(outl as usize), &mut finl) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if ok { *pt_out = pt; *pt_len = (outl + finl) as usize; 0 } else { free(pt as *mut c_void); -1 }
}

#[no_mangle]
pub unsafe extern "C" fn signal_decrypt_media(
    enc: *const u8, enc_len: usize, media_key: *const u8, info: *const c_char,
    pt_out: *mut *mut u8, pt_len: *mut usize,
) -> c_int {
    if enc.is_null() || enc_len <= 10 || media_key.is_null() || info.is_null() { return -1; }
    let (mut okm, mut mac) = ([0u8; 112], [0u8; 32]);
    if signal_hkdf_info(ptr::null(), 0, media_key, 32, info, okm.as_mut_ptr(), 112) != 0 { return -1; }
    let (iv, cipher_key, mac_key) = (okm.as_ptr(), okm.as_ptr().add(16), okm.as_ptr().add(48));
    let ct_len = enc_len - 10;
    let pts = [iv, enc];
    let lns = [16, ct_len];
    if sig_hmac_sha256_v(mac_key, 32, &pts, &lns, mac.as_mut_ptr()) != 0
        || CRYPTO_memcmp(mac.as_ptr() as *const c_void, enc.add(ct_len) as *const c_void, 10) != 0
    {
        return -1;
    }
    signal_aes_cbc_decrypt(cipher_key, iv, enc, ct_len, pt_out, pt_len)
}
