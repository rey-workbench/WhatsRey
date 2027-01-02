use core::ffi::{c_char, c_int};
use core::ptr;
use crate::wire::read::{pb_read_varint, pb_skip_field};
use super::WaMediaDesc;

unsafe fn cp_str(p: *const u8, blen: usize, dst: *mut c_char, cap: usize) {
    let n = blen.min(cap - 1);
    ptr::copy_nonoverlapping(p, dst as *mut u8, n);
    *dst.add(n) = 0;
}

unsafe fn cp_url_path(p: *const u8, blen: usize, dst: *mut c_char, cap: usize) {
    if *dst != 0 { return; }
    let s = core::slice::from_raw_parts(p, blen);
    let path = if let Some(i) = s.windows(3).position(|w| w == b"://") {
        s[i + 3..].iter().position(|&b| b == b'/').map(|j| &s[i + 3 + j..])
    } else if s.first() == Some(&b'/') { Some(s) } else { None };
    if let Some(sub) = path { cp_str(sub.as_ptr(), sub.len(), dst, cap); }
}

unsafe fn parse_media_inner(buf: *const u8, len: usize, kind: u32, out: *mut WaMediaDesc) -> c_int {
    let o = &mut *out;
    o.mtype = match kind { 3 => 0, 7 => 1, 8 => 2, 26 => 5, _ => 4 };
    let mut pos = 0usize;
    while pos < len {
        let (mut tag, mut blen, mut v) = (0u64, 0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { return -1; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 0 {
            if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { return -1; }
            if kind == 8 && f == 6 && v != 0 { o.mtype = 3; }
            if kind == 9 && f == 8 && v != 0 { o.mtype = 6; }
        } else if w == 2 {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { return -1; }
            let (p, n) = (buf.add(pos), blen as usize); pos += n;
            match (kind, f) {
                (_, 1) => cp_url_path(p, n, o.direct_path.as_mut_ptr(), 512),
                (3, 3) | (9, 7) => cp_str(p, n, o.caption.as_mut_ptr(), 256),
                (3, 8) | (7, 7) | (8, 7) | (9, 6) | (26, 4) if n == 32 => { ptr::copy_nonoverlapping(p, o.media_key.as_mut_ptr(), 32); o.has_key = 1; }
                (7, 8) => cp_str(p, n, o.filename.as_mut_ptr(), 128),
                (3, 11) | (7, 10) | (8, 9) | (9, 13) | (26, 8) => cp_str(p, n, o.direct_path.as_mut_ptr(), 512),
                _ => {}
            }
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    if o.has_key != 0 && o.direct_path[0] != 0 { 0 } else { -1 }
}

unsafe fn scan_media_pb(buf: *const u8, len: usize, out: *mut WaMediaDesc) -> c_int {
    let mut pos = 0usize;
    while pos < len {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { return -1; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { return -1; }
            let (p, n) = (buf.add(pos), blen as usize); pos += n;
            if matches!(f, 3 | 7 | 8 | 9 | 26) && parse_media_inner(p, n, f, out) == 0 { return 0; }
            if f == 6 && scan_media_pb(p, n, out) == 0 { return 0; }
            if f == 31 {
                let mut ip = 0usize;
                while ip < n {
                    let (mut it, mut il) = (0u64, 0u64);
                    if pb_read_varint(p, n, &mut ip, &mut it) != 0 { break; }
                    if (it & 7) == 2 {
                        if pb_read_varint(p, n, &mut ip, &mut il) != 0 || ip + il as usize > n { break; }
                        if (it >> 3) == 2 && scan_media_pb(p.add(ip), il as usize, out) == 0 { return 0; }
                        ip += il as usize;
                    } else if pb_skip_field(p, n, &mut ip, (it & 7) as u8) != 0 { break; }
                }
            }
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { return -1; }
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn signal_extract_media_msg_raw(buf: *const u8, len: usize, out: *mut WaMediaDesc) -> c_int {
    if buf.is_null() || len == 0 || out.is_null() { return -1; }
    ptr::write_bytes(out, 0, 1);
    scan_media_pb(buf, len, out)
}

#[no_mangle]
pub unsafe extern "C" fn signal_extract_media_msg(buf: *const u8, len: usize, out: *mut WaMediaDesc) -> c_int {
    if buf.is_null() || len == 0 || out.is_null() { return -1; }
    ptr::write_bytes(out, 0, 1);
    let pad = *buf.add(len - 1) as usize;
    let unpadded = if (1..=16).contains(&pad) && pad <= len { len - pad } else { len };
    scan_media_pb(buf, unpadded, out)
}
