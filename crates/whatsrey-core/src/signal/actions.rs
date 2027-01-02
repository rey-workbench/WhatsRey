use crate::signal::text::signal_decode_msg_pb_raw;
use crate::wire::*;
use core::ffi::{c_char, c_int, CStr};
use core::ptr;
use std::time::{SystemTime, UNIX_EPOCH};

fn now_ms() -> u64 { SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_millis() as u64).unwrap_or(0) }
fn mk() -> PbBuf { PbBuf { data: ptr::null_mut(), len: 0, cap: 0 } }

unsafe fn wr_key(b: *mut PbBuf, jid: *const c_char, from_me: c_int, id: *const c_char) {
    if !jid.is_null() && *jid != 0 { pb_write_string(b, 1, jid); }
    pb_write_u64(b, 2, if from_me != 0 { 1 } else { 0 });
    if !id.is_null() && *id != 0 { pb_write_string(b, 3, id); }
}

#[no_mangle]
pub unsafe extern "C" fn signal_encode_action_msg(
    act: c_int, remote_jid: *const c_char, from_me: c_int, target_id: *const c_char,
    arg: *const c_char, out: *mut u8, cap: usize, out_len: *mut usize,
) -> c_int {
    let (mut kb, mut ib, mut sb, mut ob, mut cb) = (mk(), mk(), mk(), mk(), mk());
    wr_key(&mut kb, remote_jid, from_me, target_id);
    let mut rc = 0;
    if act == 1 {
        pb_write_string(&mut sb, 1, b"...\0".as_ptr().cast());
        if !target_id.is_null() { pb_write_string(&mut cb, 1, target_id); }
        if !remote_jid.is_null() && *remote_jid != 0 { pb_write_string(&mut cb, 2, remote_jid); }
        pb_write_bytes(&mut cb, 3, sb.data, sb.len);
        if !arg.is_null() { pb_write_string(&mut ib, 1, arg); }
        pb_write_bytes(&mut ib, 17, cb.data, cb.len); pb_write_bytes(&mut ob, 6, ib.data, ib.len);
    } else if act == 2 {
        pb_write_bytes(&mut ib, 1, kb.data, kb.len);
        if !arg.is_null() { pb_write_string(&mut ib, 2, arg); }
        pb_write_u64(&mut ib, 4, now_ms()); pb_write_bytes(&mut ob, 46, ib.data, ib.len);
    } else if act == 3 || act == 4 {
        pb_write_bytes(&mut ib, 1, kb.data, kb.len); pb_write_u64(&mut ib, 2, if act == 3 { 14 } else { 0 });
        if act == 3 && !arg.is_null() { pb_write_string(&mut sb, 1, arg); pb_write_bytes(&mut ib, 14, sb.data, sb.len); }
        pb_write_bytes(&mut ob, 12, ib.data, ib.len);
    } else { rc = -1; }
    let pad = 0x01u8;
    if rc == 0 && pb_buf_append(&mut ob, &pad, 1) == 0 && ob.len <= cap { ptr::copy_nonoverlapping(ob.data, out, ob.len); *out_len = ob.len; } else { rc = -1; }
    for b in [&mut kb, &mut ib, &mut sb, &mut ob, &mut cb] { pb_buf_free(b); }
    rc
}
#[no_mangle]
pub unsafe extern "C" fn signal_encode_reply_msg(remote_jid: *const c_char, _from_me: c_int, target_id: *const c_char, arg: *const c_char, quoted_text: *const c_char, out: *mut u8, cap: usize, out_len: *mut usize) -> c_int {
    let (mut ib, mut sb, mut ob, mut cb) = (mk(), mk(), mk(), mk());
    let qt = if !quoted_text.is_null() && *quoted_text != 0 { CStr::from_ptr(quoted_text).to_bytes() } else { b"..." };
    if qt.starts_with(b"[Gambar]") {
        let mut im = mk();
        if qt.len() > 9 && qt[8] == b' ' { pb_write_bytes(&mut im, 3, qt[9..].as_ptr(), qt.len() - 9); }
        pb_write_bytes(&mut sb, 3, im.data, im.len); pb_buf_free(&mut im);
    } else { pb_write_bytes(&mut sb, 1, qt.as_ptr(), qt.len()); }
    if !target_id.is_null() { pb_write_string(&mut cb, 1, target_id); }
    if !remote_jid.is_null() && *remote_jid != 0 { pb_write_string(&mut cb, 2, remote_jid); }
    pb_write_bytes(&mut cb, 3, sb.data, sb.len);
    if !arg.is_null() { pb_write_string(&mut ib, 1, arg); }
    pb_write_bytes(&mut ib, 17, cb.data, cb.len); pb_write_bytes(&mut ob, 6, ib.data, ib.len);
    let pad = 0x01u8;
    let rc = if pb_buf_append(&mut ob, &pad, 1) == 0 && ob.len <= cap { ptr::copy_nonoverlapping(ob.data, out, ob.len); *out_len = ob.len; 0 } else { -1 };
    for b in [&mut ib, &mut sb, &mut ob, &mut cb] { pb_buf_free(b); }
    rc
}

#[no_mangle]
pub unsafe extern "C" fn signal_extract_msg_action(
    pb: *const u8, mut len: usize, act_out: *mut c_int, tid: *mut c_char, tid_cap: usize, arg: *mut c_char, arg_cap: usize,
) -> c_int {
    *act_out = 0; if tid_cap > 0 { *tid = 0; } if arg_cap > 0 { *arg = 0; }
    if pb.is_null() || len == 0 { return -1; }
    let pad = *pb.add(len - 1) as usize; if (1..=16).contains(&pad) && pad <= len { len -= pad; }
    let mut pos = 0usize;
    while pos < len {
        let (mut f, mut w) = (0u32, 0u8);
        if pb_read_tag(pb, len, &mut pos, &mut f, &mut w) != 0 { break; }
        let (mut s, mut sn) = (ptr::null(), 0usize);
        if w == 2 && matches!(f, 6 | 12 | 46) && pb_read_sub(pb, len, &mut pos, &mut s, &mut sn) == 0 {
            let mut sp = 0usize;
            while sp < sn {
                let (mut sf, mut sw) = (0u32, 0u8);
                if pb_read_tag(s, sn, &mut sp, &mut sf, &mut sw) != 0 { break; }
                let (mut k, mut kn) = (ptr::null(), 0usize);
                if (f == 46 || f == 12) && sf == 1 && sw == 2 && pb_read_sub(s, sn, &mut sp, &mut k, &mut kn) == 0 {
                    let mut kp = 0usize;
                    while kp < kn { let (mut kf, mut kw) = (0u32, 0u8); if pb_read_tag(k, kn, &mut kp, &mut kf, &mut kw) != 0 { break; } if kf == 3 && kw == 2 { pb_read_str(k, kn, &mut kp, tid, tid_cap); } else if pb_skip_field(k, kn, &mut kp, kw) != 0 { break; } }
                    if f == 46 { *act_out = 2; }
                } else if f == 46 && sf == 2 && sw == 2 { pb_read_str(s, sn, &mut sp, arg, arg_cap); }
                else if f == 12 && sf == 2 && sw == 0 { let mut pt = 99u64; pb_read_varint(s, sn, &mut sp, &mut pt); *act_out = if pt == 0 { 4 } else if pt == 14 { 3 } else { 0 }; }
                else if f == 12 && sf == 14 && sw == 2 && pb_read_sub(s, sn, &mut sp, &mut k, &mut kn) == 0 { signal_decode_msg_pb_raw(k, kn, arg, arg_cap); }
                else if f == 6 && sf == 17 && sw == 2 && pb_read_sub(s, sn, &mut sp, &mut k, &mut kn) == 0 {
                    let mut cp = 0usize;
                    while cp < kn { let (mut cf, mut cw) = (0u32, 0u8); if pb_read_tag(k, kn, &mut cp, &mut cf, &mut cw) != 0 { break; } let (mut q, mut qn) = (ptr::null(), 0usize); if cf == 1 && cw == 2 { pb_read_str(k, kn, &mut cp, tid, tid_cap); *act_out = 1; } else if cf == 3 && cw == 2 && pb_read_sub(k, kn, &mut cp, &mut q, &mut qn) == 0 { signal_decode_msg_pb_raw(q, qn, arg, arg_cap); } else if pb_skip_field(k, kn, &mut cp, cw) != 0 { break; } }
                } else if pb_skip_field(s, sn, &mut sp, sw) != 0 { break; }
            }
            if *act_out != 0 { return 0; }
        } else if pb_skip_field(pb, len, &mut pos, w) != 0 { break; }
    }
    -1
}
