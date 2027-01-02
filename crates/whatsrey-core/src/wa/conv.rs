use core::ffi::{c_char, c_int, CStr};
use core::ptr;
use std::ffi::CString;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};
use crate::signal::media_dec::signal_extract_media_msg_raw;
use crate::signal::text::signal_decode_msg_pb_raw;
use crate::signal::WaMediaDesc;
use crate::store::chat_contacts::store_upsert_contact;
use crate::store::chat_messages::store_add_message_ex;
use crate::wire::read::{pb_read_varint, pb_skip_field};
use super::as_keys::as_read_inner;
use super::group_meta::wa_set_group_sender;
use super::lid::{hist_is_ignored, hist_lid_add, hist_resolve_jid, wa_upsert_pushname};
use super::media_recv::wa_download_media_async;

static HIST_IMG_DL: AtomicUsize = AtomicUsize::new(0);

unsafe fn parse_msg_key(buf: *const u8, len: usize) -> (String, String, String, bool) {
    let (mut jid, mut mid, mut part, mut from_me, mut pos) = (String::new(), String::new(), String::new(), false, 0usize);
    while pos < len {
        let (mut tag, mut blen, mut v) = (0u64, 0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { break; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 && matches!(f, 1 | 3 | 4) {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { break; }
            let s = core::str::from_utf8(core::slice::from_raw_parts(buf.add(pos), (blen as usize).min(127))).unwrap_or("").to_string();
            match f { 1 => jid = s, 3 => mid = s, _ => part = s } pos += blen as usize;
        } else if w == 0 && f == 2 { if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { break; } from_me = v != 0; }
        else if pb_skip_field(buf, len, &mut pos, w) != 0 { break; }
    }
    (jid, mid, part, from_me)
}

unsafe fn parse_web_msg(buf: *const u8, len: usize, conv_jid: &str) {
    let (mut jid, mut mid, mut part, mut push) = (conv_jid.to_string(), String::new(), String::new(), String::new());
    let (mut text, mut md) = ([0 as c_char; 2048], core::mem::zeroed::<WaMediaDesc>());
    let (mut from_me, mut has_text, mut has_media, mut status, mut ts, mut pos) = (false, false, false, 0 as c_int, 0i64, 0usize);
    while pos < len {
        let (mut tag, mut blen, mut v) = (0u64, 0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { break; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 && matches!(f, 1 | 2 | 5 | 26) {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { break; }
            let (p, n) = (buf.add(pos), blen as usize); pos += n;
            if f == 1 { let (kj, km, kp, fm) = parse_msg_key(p, n); if !kj.is_empty() { jid = kj; } mid = km; if !kp.is_empty() { part = kp; } from_me = fm; }
            else if f == 2 { has_text = signal_decode_msg_pb_raw(p, n, text.as_mut_ptr(), 2048) == 0; has_media = signal_extract_media_msg_raw(p, n, &mut md) == 0; }
            else { let s = core::str::from_utf8(core::slice::from_raw_parts(p, n.min(127))).unwrap_or("").to_string(); if f == 5 { part = s; } else { push = s; } }
        } else if w == 0 && (f == 3 || f == 4) { if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { break; } if f == 3 { ts = v as i64; } else { status = v as c_int; } }
        else if pb_skip_field(buf, len, &mut pos, w) != 0 { break; }
    }
    let Ok(cj) = CString::new(jid) else { return; }; let rjid = hist_resolve_jid(cj.as_ptr());
    if hist_is_ignored(rjid) != 0 { return; }
    let cpush = CString::new(push.as_str()).unwrap_or_default();
    if !from_me && !push.is_empty() { wa_upsert_pushname(rjid, cpush.as_ptr()); }
    if has_text {
        let (cmid, cpart) = (CString::new(mid).unwrap_or_default(), CString::new(part).unwrap_or_default());
        store_add_message_ex(rjid, cmid.as_ptr(), from_me as c_int, ts, if from_me && status == 0 { 2 } else { status }, text.as_ptr());
        wa_set_group_sender(rjid, cmid.as_ptr(), cpart.as_ptr(), cpush.as_ptr(), from_me as c_int);
        let now = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64);
        if has_media && (md.mtype == 0 || md.mtype == 5) && ts > 0 && now - ts < 7 * 86400 && HIST_IMG_DL.fetch_add(1, Ordering::Relaxed) < 32 { wa_download_media_async(cmid.as_ptr(), &md); }
    }
}

#[no_mangle]
pub unsafe extern "C" fn hist_parse_conversation(buf: *const u8, len: usize) {
    let (mut jid, mut pn, mut name, mut pos) = (String::new(), String::new(), String::new(), 0usize);
    while pos < len {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { break; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 && matches!(f, 1 | 38 | 25 | 26) {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { break; }
            let s = core::str::from_utf8(core::slice::from_raw_parts(buf.add(pos), (blen as usize).min(127))).unwrap_or("").to_string();
            if f == 1 { jid = s; } else if f == 38 { pn = s; } else if name.is_empty() { name = s; }
            pos += blen as usize;
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { break; }
    }
    if !jid.is_empty() && !pn.is_empty() { if let (Ok(cl), Ok(cp)) = (CString::new(jid.as_str()), CString::new(pn.as_str())) { hist_lid_add(cl.as_ptr(), cp.as_ptr()); } }
    let cjid = CString::new(if !pn.is_empty() { pn.as_str() } else { jid.as_str() }).unwrap_or_default();
    let rjid = if !pn.is_empty() { cjid.as_ptr() } else { hist_resolve_jid(cjid.as_ptr()) };
    if hist_is_ignored(rjid) != 0 { return; }
    let cname = CString::new(name.as_str()).unwrap_or_default();
    store_upsert_contact(rjid, if !name.is_empty() { cname.as_ptr() } else { ptr::null() });
    let rjs = CStr::from_ptr(rjid).to_str().unwrap_or(""); pos = 0;
    while pos < len {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { break; }
        if (tag & 7) == 2 && (tag >> 3) == 2 {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { break; }
            let (mut w, mut wlen) = (ptr::null(), 0usize);
            if as_read_inner(buf.add(pos), blen as usize, 1, &mut w, &mut wlen) == 0 { parse_web_msg(w, wlen, rjs); }
            pos += blen as usize;
        } else if pb_skip_field(buf, len, &mut pos, (tag & 7) as u8) != 0 { break; }
    }
}
