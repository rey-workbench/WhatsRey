use std::ffi::CString;
use crate::wire::read::{pb_read_varint, pb_skip_field};
use super::lid::{hist_is_ignored, hist_lid_add, hist_resolve_jid, wa_upsert_pushname};

#[no_mangle]
pub unsafe extern "C" fn hist_parse_lid_mapping(buf: *const u8, len: usize) {
    let (mut f1, mut f2, mut pos) = (String::new(), String::new(), 0usize);
    while pos < len {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { break; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 && (f == 1 || f == 2) {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { break; }
            let s = core::str::from_utf8(core::slice::from_raw_parts(buf.add(pos), (blen as usize).min(47))).unwrap_or("").to_string();
            if f == 1 { f1 = s; } else { f2 = s; }
            pos += blen as usize;
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { break; }
    }
    let (mut pn, mut lid) = if f1.contains("@lid") || f2.contains("@s.whatsapp.net") { (f2, f1) } else { (f1, f2) };
    if !lid.is_empty() && !lid.contains('@') { lid.push_str("@lid"); }
    if !pn.is_empty() && !pn.contains('@') { pn.push_str("@s.whatsapp.net"); }
    if let (Ok(cl), Ok(cp)) = (CString::new(lid), CString::new(pn)) { hist_lid_add(cl.as_ptr(), cp.as_ptr()); }
}

#[no_mangle]
pub unsafe extern "C" fn hist_parse_pushname(buf: *const u8, len: usize) {
    let (mut jid, mut name, mut pos) = (String::new(), String::new(), 0usize);
    while pos < len {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { break; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 && (f == 1 || f == 2) {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { break; }
            let s = core::str::from_utf8(core::slice::from_raw_parts(buf.add(pos), (blen as usize).min(127))).unwrap_or("").to_string();
            if f == 1 { jid = s; } else { name = s; }
            pos += blen as usize;
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { break; }
    }
    if let (Ok(cj), Ok(cn)) = (CString::new(jid), CString::new(name)) {
        let rjid = hist_resolve_jid(cj.as_ptr());
        if hist_is_ignored(rjid) == 0 { wa_upsert_pushname(rjid, cn.as_ptr()); }
    }
}
