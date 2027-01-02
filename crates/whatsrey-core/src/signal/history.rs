use crate::wire::*;
use core::ffi::{c_char, c_int, c_void};
use core::ptr;

extern "C" {
    fn malloc(size: usize) -> *mut c_void;
    fn free(ptr: *mut c_void);
}

#[repr(C)]
pub struct WaHistoryNotif {
    pub direct_path: [c_char; 256],
    pub media_key: [u8; 32],
    pub has_key: c_int,
    pub inline_payload: *mut u8,
    pub inline_len: usize,
}

unsafe fn parse_hist_notif(buf: *const u8, len: usize, out: *mut WaHistoryNotif) -> c_int {
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 2 {
            let (mut p, mut blen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, len, &mut pos, &mut p, &mut blen) != 0 { return -1; }
            if f == 5 {
                let n = blen.min(255);
                ptr::copy_nonoverlapping(p, (*out).direct_path.as_mut_ptr().cast::<u8>(), n);
                (*out).direct_path[n] = 0;
            } else if f == 3 && blen == 32 {
                ptr::copy_nonoverlapping(p, (*out).media_key.as_mut_ptr(), 32);
                (*out).has_key = 1;
            } else if f == 11 && blen > 0 && (*out).inline_payload.is_null() {
                let dst = malloc(blen).cast::<u8>();
                if !dst.is_null() { ptr::copy_nonoverlapping(p, dst, blen); (*out).inline_payload = dst; (*out).inline_len = blen; }
            }
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    if (!(*out).inline_payload.is_null() && (*out).inline_len > 0) || ((*out).direct_path[0] != 0 && (*out).has_key != 0) { return 0; }
    free((*out).inline_payload.cast());
    (*out).inline_payload = ptr::null_mut(); (*out).inline_len = 0;
    -1
}

unsafe fn find_hist_proto(buf: *const u8, len: usize, out: *mut WaHistoryNotif) -> c_int {
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 2 {
            let (mut p, mut blen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, len, &mut pos, &mut p, &mut blen) != 0 { return -1; }
            if f == 6 && parse_hist_notif(p, blen, out) == 0 { return 0; }
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    -1
}

unsafe fn extract_hist(buf: *const u8, len: usize, out: *mut WaHistoryNotif, depth: u8) -> c_int {
    if depth > 8 { return -1; }
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 2 {
            let (mut p, mut blen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, len, &mut pos, &mut p, &mut blen) != 0 { return -1; }
            if f == 12 && find_hist_proto(p, blen, out) == 0 { return 0; }
            if f == 31 {
                let mut ipos = 0usize;
                while ipos < blen {
                    let (mut ifn, mut iw) = (0u32, 0u8);
                    if pb_read_tag(p, blen, &mut ipos, &mut ifn, &mut iw) != 0 { break; }
                    if iw == 2 {
                        let (mut sp, mut sl) = (ptr::null(), 0usize);
                        if pb_read_sub(p, blen, &mut ipos, &mut sp, &mut sl) != 0 { break; }
                        if ifn == 2 && extract_hist(sp, sl, out, depth + 1) == 0 { return 0; }
                    } else if pb_skip_field(p, blen, &mut ipos, iw) != 0 { break; }
                }
            }
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn signal_extract_history_notif(buf: *const u8, len: usize, out: *mut WaHistoryNotif) -> c_int {
    if buf.is_null() || out.is_null() || len == 0 { return -1; }
    ptr::write_bytes(out, 0, 1);
    let pad = *buf.add(len - 1) as usize;
    let unpadded = if (1..=16).contains(&pad) && pad <= len { len - pad } else { len };
    extract_hist(buf, unpadded, out, 0)
}
