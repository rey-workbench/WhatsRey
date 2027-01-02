use crate::wire::*;
use core::ffi::{c_char, c_int};
use core::ptr;
use std::time::{SystemTime, UNIX_EPOCH};

#[repr(C)]
pub struct WaMediaEnc {
    pub media_key: [u8; 32],
    pub file_sha256: [u8; 32],
    pub file_enc_sha256: [u8; 32],
    pub enc_data: *mut u8,
    pub enc_len: usize,
    pub plain_len: usize,
    pub width: u32,
    pub height: u32,
}

#[no_mangle]
pub unsafe extern "C" fn signal_encode_media_msg(
    mtype: c_int, url: *const c_char, direct_path: *const c_char,
    mimetype: *const c_char, filename: *const c_char, caption: *const c_char,
    seconds: u32, enc: *const WaMediaEnc, out: *mut *mut u8, out_len: *mut usize,
) -> c_int {
    let (mut inner, mut msg) = (PbBuf { data: ptr::null_mut(), len: 0, cap: 0 }, PbBuf { data: ptr::null_mut(), len: 0, cap: 0 });
    let ts = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
    let mut rc = pb_write_string(&mut inner, 1, url) | pb_write_string(&mut inner, 2, mimetype);
    let outer_field = if mtype == 0 {
        if !caption.is_null() && *caption != 0 { rc |= pb_write_string(&mut inner, 3, caption); }
        rc |= pb_write_bytes(&mut inner, 4, (*enc).file_sha256.as_ptr(), 32) | pb_write_u64(&mut inner, 5, (*enc).plain_len as u64);
        if (*enc).height != 0 { rc |= pb_write_u32(&mut inner, 6, (*enc).height); }
        if (*enc).width != 0 { rc |= pb_write_u32(&mut inner, 7, (*enc).width); }
        rc |= pb_write_bytes(&mut inner, 8, (*enc).media_key.as_ptr(), 32) | pb_write_bytes(&mut inner, 9, (*enc).file_enc_sha256.as_ptr(), 32)
            | pb_write_string(&mut inner, 11, direct_path) | pb_write_u64(&mut inner, 12, ts);
        3
    } else if mtype == 2 || mtype == 3 {
        rc |= pb_write_bytes(&mut inner, 3, (*enc).file_sha256.as_ptr(), 32) | pb_write_u64(&mut inner, 4, (*enc).plain_len as u64)
            | pb_write_u32(&mut inner, 5, if seconds != 0 { seconds } else { 1 }) | pb_write_bool(&mut inner, 6, if mtype == 3 { 1 } else { 0 })
            | pb_write_bytes(&mut inner, 7, (*enc).media_key.as_ptr(), 32) | pb_write_bytes(&mut inner, 8, (*enc).file_enc_sha256.as_ptr(), 32)
            | pb_write_string(&mut inner, 9, direct_path) | pb_write_u64(&mut inner, 10, ts);
        8
    } else if mtype == 4 {
        rc |= pb_write_bytes(&mut inner, 3, (*enc).file_sha256.as_ptr(), 32) | pb_write_u64(&mut inner, 4, (*enc).plain_len as u64)
            | pb_write_bytes(&mut inner, 6, (*enc).media_key.as_ptr(), 32);
        if !caption.is_null() && *caption != 0 { rc |= pb_write_string(&mut inner, 7, caption); }
        rc |= pb_write_bytes(&mut inner, 11, (*enc).file_enc_sha256.as_ptr(), 32)
            | pb_write_string(&mut inner, 13, direct_path) | pb_write_u64(&mut inner, 14, ts);
        9
    } else {
        let fnm = if !filename.is_null() && *filename != 0 { filename } else { b"file\0".as_ptr().cast() };
        rc |= pb_write_string(&mut inner, 3, fnm) | pb_write_bytes(&mut inner, 4, (*enc).file_sha256.as_ptr(), 32)
            | pb_write_u64(&mut inner, 5, (*enc).plain_len as u64) | pb_write_bytes(&mut inner, 7, (*enc).media_key.as_ptr(), 32)
            | pb_write_string(&mut inner, 8, fnm) | pb_write_bytes(&mut inner, 9, (*enc).file_enc_sha256.as_ptr(), 32)
            | pb_write_string(&mut inner, 10, direct_path) | pb_write_u64(&mut inner, 11, ts);
        7
    };
    let pad = 0x01u8;
    rc |= pb_write_bytes(&mut msg, outer_field, inner.data, inner.len) | pb_buf_append(&mut msg, &pad, 1);
    pb_buf_free(&mut inner);
    if rc != 0 { pb_buf_free(&mut msg); return -1; }
    *out = msg.data; *out_len = msg.len; 0
}
