use core::ffi::{c_char, c_int, c_uint, c_void};
use core::ptr;
use crate::noise::{free, EVP_sha256, RAND_bytes};
use super::cbc::sig_aes_cbc_encrypt;
use super::kdf::{sig_hmac_sha256_v, signal_hkdf_info};
use super::{EVP_Digest, WaMediaEnc};

unsafe fn sha256_buf(data: *const u8, len: usize, out: *mut u8) -> c_int {
    let mut olen: c_uint = 0;
    if EVP_Digest(data as *const c_void, len, out, &mut olen, EVP_sha256(), ptr::null()) == 1 { 0 } else { -1 }
}

fn detect_img_dim(b: &[u8]) -> (u32, u32) {
    if b.len() >= 24 && &b[0..4] == b"\x89PNG" {
        return (u32::from_be_bytes([b[16], b[17], b[18], b[19]]), u32::from_be_bytes([b[20], b[21], b[22], b[23]]));
    }
    if b.len() >= 4 && b[0] == 0xFF && b[1] == 0xD8 {
        let mut i = 2;
        while i + 9 < b.len() {
            if b[i] != 0xFF { i += 1; continue; }
            let m = b[i + 1];
            if m == 0xC0 || m == 0xC2 {
                return (u16::from_be_bytes([b[i + 7], b[i + 8]]) as u32, u16::from_be_bytes([b[i + 5], b[i + 6]]) as u32);
            }
            let sl = u16::from_be_bytes([b[i + 2], b[i + 3]]) as usize;
            if sl < 2 { break; }
            i += 2 + sl;
        }
    }
    (0, 0)
}

#[no_mangle]
pub unsafe extern "C" fn signal_encrypt_media(
    plain: *const u8, plain_len: usize, hkdf_info: *const c_char, out: *mut WaMediaEnc,
) -> c_int {
    if plain.is_null() || plain_len == 0 || hkdf_info.is_null() || out.is_null() { return -1; }
    ptr::write_bytes(out, 0, 1);
    let o = &mut *out;
    o.plain_len = plain_len;
    let (w, h) = detect_img_dim(core::slice::from_raw_parts(plain, plain_len));
    o.width = w; o.height = h;
    if RAND_bytes(o.media_key.as_mut_ptr(), 32) != 1 || sha256_buf(plain, plain_len, o.file_sha256.as_mut_ptr()) != 0 {
        return -1;
    }
    let mut okm = [0u8; 112];
    if signal_hkdf_info(ptr::null(), 0, o.media_key.as_ptr(), 32, hkdf_info, okm.as_mut_ptr(), 112) != 0 { return -1; }
    let (iv, cipher_key, mac_key) = (okm.as_ptr(), okm.as_ptr().add(16), okm.as_ptr().add(48));
    let (mut ct, mut ct_len, mut mac) = (ptr::null_mut(), 0usize, [0u8; 32]);
    if sig_aes_cbc_encrypt(cipher_key, iv, plain, plain_len, &mut ct, &mut ct_len) != 0 { return -1; }
    let pts = [iv, ct as *const u8];
    let lns = [16, ct_len];
    if sig_hmac_sha256_v(mac_key, 32, &pts, &lns, mac.as_mut_ptr()) != 0 { free(ct as *mut c_void); return -1; }
    ptr::copy_nonoverlapping(mac.as_ptr(), ct.add(ct_len), 10);
    if sha256_buf(ct, ct_len + 10, o.file_enc_sha256.as_mut_ptr()) != 0 { free(ct as *mut c_void); return -1; }
    o.enc_data = ct; o.enc_len = ct_len + 10;
    0
}
