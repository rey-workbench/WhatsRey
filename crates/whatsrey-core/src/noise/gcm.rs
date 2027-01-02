use core::ffi::{c_int, c_void};
use core::ptr;
use super::*;

fn make_iv(counter: u64) -> [u8; 12] {
    let mut iv = [0u8; 12];
    iv[4..12].copy_from_slice(&counter.to_be_bytes());
    iv
}

#[no_mangle]
pub unsafe extern "C" fn noise_aes_gcm_encrypt(
    key: *const u8, counter: u64, aad: *const u8, aad_len: usize,
    pt: *const u8, pt_len: usize, ct_out: *mut u8,
) -> c_int {
    let ctx = EVP_CIPHER_CTX_new();
    if ctx.is_null() { return -1; }
    let iv = make_iv(counter);
    let (mut outl, mut finl) = (0i32, 0i32);
    let ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), ptr::null_mut(), ptr::null(), ptr::null()) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, ptr::null_mut()) == 1
        && EVP_EncryptInit_ex(ctx, ptr::null(), ptr::null_mut(), key, iv.as_ptr()) == 1
        && (aad.is_null() || aad_len == 0 || EVP_EncryptUpdate(ctx, ptr::null_mut(), &mut outl, aad, aad_len as c_int) == 1)
        && (pt_len == 0 || EVP_EncryptUpdate(ctx, ct_out, &mut outl, pt, pt_len as c_int) == 1)
        && EVP_EncryptFinal_ex(ctx, ct_out.add(outl as usize), &mut finl) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, ct_out.add((outl + finl) as usize) as *mut c_void) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if ok { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn noise_aes_gcm_decrypt(
    key: *const u8, counter: u64, aad: *const u8, aad_len: usize,
    ct: *const u8, ct_len: usize, pt_out: *mut u8,
) -> c_int {
    if ct_len < 16 { return -1; }
    let data_len = ct_len - 16;
    let ctx = EVP_CIPHER_CTX_new();
    if ctx.is_null() { return -1; }
    let iv = make_iv(counter);
    let (mut outl, mut finl) = (0i32, 0i32);
    let ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), ptr::null_mut(), ptr::null(), ptr::null()) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, ptr::null_mut()) == 1
        && EVP_DecryptInit_ex(ctx, ptr::null(), ptr::null_mut(), key, iv.as_ptr()) == 1
        && (aad.is_null() || aad_len == 0 || EVP_DecryptUpdate(ctx, ptr::null_mut(), &mut outl, aad, aad_len as c_int) == 1)
        && (data_len == 0 || EVP_DecryptUpdate(ctx, pt_out, &mut outl, ct, data_len as c_int) == 1)
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, ct.add(data_len) as *mut c_void) == 1
        && EVP_DecryptFinal_ex(ctx, pt_out.add(outl as usize), &mut finl) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if ok { 0 } else { -1 }
}
