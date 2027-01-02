use crate::wire::*;
use core::ffi::c_int;
use core::ptr;

#[repr(C)]
pub struct WaAdvHmac {
    pub details: *const u8,
    pub details_len: usize,
    pub hmac: *const u8,
    pub hmac_len: usize,
    pub account_type: u32,
}

#[repr(C)]
pub struct WaAdvSigned {
    pub details: *const u8,
    pub details_len: usize,
    pub account_sig_key: *const u8,
    pub account_sig_key_len: usize,
    pub account_sig: *const u8,
    pub account_sig_len: usize,
}

#[no_mangle]
pub unsafe extern "C" fn pb_decode_adv_hmac(buf: *const u8, len: usize, out: *mut WaAdvHmac) -> c_int {
    ptr::write_bytes(out, 0, 1);
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 2 {
            let (mut sub, mut slen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, len, &mut pos, &mut sub, &mut slen) != 0 { return -1; }
            if f == 1 { (*out).details = sub; (*out).details_len = slen; } else if f == 2 { (*out).hmac = sub; (*out).hmac_len = slen; }
        } else if w == 0 && f == 3 {
            let mut v = 0u64; if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { return -1; } (*out).account_type = v as u32;
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    if !(*out).details.is_null() && !(*out).hmac.is_null() { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn pb_decode_adv_signed(buf: *const u8, len: usize, out: *mut WaAdvSigned) -> c_int {
    ptr::write_bytes(out, 0, 1);
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 2 {
            let (mut sub, mut slen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, len, &mut pos, &mut sub, &mut slen) != 0 { return -1; }
            if f == 1 { (*out).details = sub; (*out).details_len = slen; }
            else if f == 2 { (*out).account_sig_key = sub; (*out).account_sig_key_len = slen; }
            else if f == 3 { (*out).account_sig = sub; (*out).account_sig_len = slen; }
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    if !(*out).details.is_null() && !(*out).account_sig_key.is_null() && !(*out).account_sig.is_null() { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn pb_decode_adv_key_index(buf: *const u8, len: usize, out: *mut u32) -> c_int {
    *out = 0; let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 0 && f == 3 { let mut v = 0u64; if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { return -1; } *out = v as u32; return 0; }
        if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn pb_encode_adv_signed_reply(inp: *const WaAdvSigned, device_sig: *const u8, out: *mut PbBuf) -> c_int {
    let rc = pb_write_bytes(out, 1, (*inp).details, (*inp).details_len)
        | pb_write_bytes(out, 3, (*inp).account_sig, (*inp).account_sig_len)
        | pb_write_bytes(out, 4, device_sig, 64);
    if rc != 0 { -1 } else { 0 }
}
