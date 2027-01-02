use crate::wire::*;
use core::ffi::{c_char, c_int};
use core::ptr;

#[no_mangle]
pub unsafe extern "C" fn signal_encode_text_msg(text: *const c_char, out: *mut *mut u8, out_len: *mut usize) -> c_int {
    let mut b = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    let pad = 0x01u8;
    if pb_write_string(&mut b, 1, text) != 0 || pb_buf_append(&mut b, &pad, 1) != 0 { pb_buf_free(&mut b); return -1; }
    *out = b.data; *out_len = b.len; 0
}

unsafe fn copy_str(src: *const u8, slen: usize, out: *mut c_char, cap: usize) {
    if cap == 0 || out.is_null() { return; }
    let n = slen.min(cap - 1);
    if n > 0 { ptr::copy_nonoverlapping(src, out.cast::<u8>(), n); }
    *out.add(n) = 0;
}

unsafe fn decode_msg_pb(buf: *const u8, len: usize, out: *mut c_char, cap: usize, depth: u8) -> c_int {
    if depth > 8 { return -1; }
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, len, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 0 {
            let mut v = 0u64;
            if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { return -1; }
        } else if w == 2 {
            let (mut p, mut blen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, len, &mut pos, &mut p, &mut blen) != 0 { return -1; }
            if f == 1 { copy_str(p, blen, out, cap); return 0; }
            if matches!(f, 3 | 7 | 8 | 9) {
                let tag: &[u8] = match f { 3 => b"[Gambar]", 7 => b"[Dokumen]", 8 => b"[Audio]", _ => b"[Video]" };
                copy_str(tag.as_ptr(), tag.len(), out, cap); return 0;
            }
            if f == 6 && decode_msg_pb(p, blen, out, cap, depth + 1) == 0 { return 0; }
            if f == 31 {
                let mut ipos = 0usize;
                while ipos < blen {
                    let (mut ifn, mut iw) = (0u32, 0u8);
                    if pb_read_tag(p, blen, &mut ipos, &mut ifn, &mut iw) != 0 { break; }
                    if iw == 2 {
                        let (mut sp, mut sl) = (ptr::null(), 0usize);
                        if pb_read_sub(p, blen, &mut ipos, &mut sp, &mut sl) != 0 { break; }
                        if ifn == 2 && decode_msg_pb(sp, sl, out, cap, depth + 1) == 0 { return 0; }
                    } else if pb_skip_field(p, blen, &mut ipos, iw) != 0 { break; }
                }
            }
        } else { return -1; }
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn signal_decode_msg_pb_raw(buf: *const u8, len: usize, out: *mut c_char, cap: usize) -> c_int {
    decode_msg_pb(buf, len, out, cap, 0)
}

#[no_mangle]
pub unsafe extern "C" fn signal_decode_text_msg(buf: *const u8, len: usize, out: *mut c_char, cap: usize) -> c_int {
    if buf.is_null() || len == 0 || cap == 0 { return -1; }
    let pad = *buf.add(len - 1) as usize;
    let unpadded = if (1..=16).contains(&pad) && pad <= len { len - pad } else { len };
    decode_msg_pb(buf, unpadded, out, cap, 0)
}

#[no_mangle]
pub unsafe extern "C" fn signal_extract_device_sent_jid(buf: *const u8, len: usize, jid_out: *mut c_char, cap: usize) -> c_int {
    if buf.is_null() || len == 0 || jid_out.is_null() || cap == 0 { return -1; }
    let pad = *buf.add(len - 1) as usize;
    let unpadded = if (1..=16).contains(&pad) && pad <= len { len - pad } else { len };
    let mut pos = 0usize;
    while pos < unpadded {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(buf, unpadded, &mut pos, &mut f, &mut w) != 0 { return -1; }
        if w == 2 && f == 31 {
            let (mut p, mut blen) = (ptr::null(), 0usize);
            if pb_read_sub(buf, unpadded, &mut pos, &mut p, &mut blen) != 0 { return -1; }
            let mut ipos = 0usize;
            while ipos < blen {
                let (mut ifn, mut iw) = (0u32, 0u8);
                if pb_read_tag(p, blen, &mut ipos, &mut ifn, &mut iw) != 0 { return -1; }
                if iw == 2 && ifn == 1 {
                    let (mut sp, mut sl) = (ptr::null(), 0usize);
                    if pb_read_sub(p, blen, &mut ipos, &mut sp, &mut sl) != 0 { return -1; }
                    copy_str(sp, sl, jid_out, cap);
                    return if sl > 0 { 0 } else { -1 };
                }
                if pb_skip_field(p, blen, &mut ipos, iw) != 0 { return -1; }
            }
            return -1;
        }
        if pb_skip_field(buf, unpadded, &mut pos, w) != 0 { return -1; }
    }
    -1
}
