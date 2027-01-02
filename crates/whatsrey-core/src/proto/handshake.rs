use crate::wire::*;
use core::ffi::{c_int, c_void};
use core::ptr;

extern "C" {
    fn malloc(size: usize) -> *mut c_void;
    fn free(ptr: *mut c_void);
}

#[repr(C)]
pub struct WaServerHello {
    pub ephemeral: [u8; 32],
    pub ephemeral_len: usize,
    pub static_enc: *mut u8,
    pub static_len: usize,
    pub payload_enc: *mut u8,
    pub payload_len: usize,
}

unsafe fn dup_c(src: *const u8, len: usize) -> *mut u8 {
    let p = malloc(if len > 0 { len } else { 1 }).cast::<u8>();
    if !p.is_null() && len > 0 { ptr::copy_nonoverlapping(src, p, len); }
    p
}

#[no_mangle]
pub unsafe extern "C" fn pb_encode_client_hello(eph: *const u8, out: *mut PbBuf) -> c_int {
    let mut inner = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    if pb_write_bytes(&mut inner, 1, eph, 32) != 0 { pb_buf_free(&mut inner); return -1; }
    let rc = pb_write_bytes(out, 2, inner.data, inner.len);
    pb_buf_free(&mut inner); rc
}

#[no_mangle]
pub unsafe extern "C" fn pb_encode_client_finish(stat: *const u8, stat_len: usize, payload: *const u8, payload_len: usize, out: *mut PbBuf) -> c_int {
    let mut inner = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    if pb_write_bytes(&mut inner, 1, stat, stat_len) != 0 || pb_write_bytes(&mut inner, 2, payload, payload_len) != 0 {
        pb_buf_free(&mut inner); return -1;
    }
    let rc = pb_write_bytes(out, 4, inner.data, inner.len);
    pb_buf_free(&mut inner); rc
}

#[no_mangle]
pub unsafe extern "C" fn wa_server_hello_free(sh: *mut WaServerHello) {
    if sh.is_null() { return; }
    free((*sh).static_enc.cast());
    free((*sh).payload_enc.cast());
    ptr::write_bytes(sh, 0, 1);
}

unsafe fn parse_sh_inner(buf: *const u8, len: usize, out: *mut WaServerHello) -> c_int {
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w != 2 { if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; } continue; }
        let (mut sub, mut slen) = (ptr::null(), 0usize);
        if pb_read_sub(buf, len, &mut pos, &mut sub, &mut slen) != 0 { return -1; }
        if f == 1 && slen <= 32 { ptr::copy_nonoverlapping(sub, (*out).ephemeral.as_mut_ptr(), slen); (*out).ephemeral_len = slen; }
        else if f == 2 { (*out).static_enc = dup_c(sub, slen); if (*out).static_enc.is_null() { return -1; } (*out).static_len = slen; }
        else if f == 3 { (*out).payload_enc = dup_c(sub, slen); if (*out).payload_enc.is_null() { return -1; } (*out).payload_len = slen; }
    }
    if (*out).ephemeral_len == 32 && !(*out).static_enc.is_null() && !(*out).payload_enc.is_null() { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn pb_decode_server_hello(buf: *const u8, len: usize, out: *mut WaServerHello) -> c_int {
    ptr::write_bytes(out, 0, 1);
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { wa_server_hello_free(out); return -1; }
        if f == 3 && w == 2 {
            let (mut sub, mut slen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, len, &mut pos, &mut sub, &mut slen) == 0 && parse_sh_inner(sub, slen, out) == 0 { return 0; }
            wa_server_hello_free(out); return -1;
        }
        if pb_skip_field(buf, len, &mut pos, w) != 0 { wa_server_hello_free(out); return -1; }
    }
    wa_server_hello_free(out); -1
}
