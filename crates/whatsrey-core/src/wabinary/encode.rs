use super::*;
use core::ffi::{c_int, CStr};
use core::ptr;
use core::slice;

fn wr_bin(w: &mut Vec<u8>, data: &[u8]) -> bool {
    if data.is_empty() { w.push(TAG_LIST_EMPTY); return true; }
    if data.len() < 256 { w.push(TAG_BINARY_8); w.push(data.len() as u8); w.extend_from_slice(data); return true; }
    if data.len() < (1 << 20) {
        let l = data.len();
        w.extend_from_slice(&[TAG_BINARY_20, ((l >> 16) & 0x0F) as u8, ((l >> 8) & 0xFF) as u8, (l & 0xFF) as u8]);
        w.extend_from_slice(data); return true;
    }
    false
}

unsafe fn wr_str(w: &mut Vec<u8>, s: &[u8]) -> bool {
    if s.is_empty() { w.push(TAG_LIST_EMPTY); return true; }
    if !s.contains(&0) {
        let mut c = Vec::with_capacity(s.len() + 1); c.extend_from_slice(s); c.push(0);
        let tok = wab_find_single_token(c.as_ptr().cast());
        if tok > 0 { w.push(tok as u8); return true; }
        let (mut d, mut i) = (0u8, 0u8);
        if wab_find_double_token(c.as_ptr().cast(), &mut d, &mut i) == 0 { w.extend_from_slice(&[d, i]); return true; }
        if let Some(at) = s.iter().position(|&b| b == b'@').filter(|&p| p > 0) {
            if let Some(col) = s[..at].iter().position(|&b| b == b':') {
                let dev: u8 = core::str::from_utf8(&s[col + 1..at]).ok().and_then(|x| x.parse().ok()).unwrap_or(0);
                let dom: u8 = if s[at + 1..].starts_with(b"lid") { 1 } else { 0 };
                w.extend_from_slice(&[TAG_AD_JID, dom, dev]);
                return wr_str(w, &s[..col]);
            }
            w.push(TAG_JID_PAIR);
            return wr_str(w, &s[..at]) && wr_str(w, &s[at + 1..]);
        }
    }
    wr_bin(w, s)
}

fn wr_list_hdr(w: &mut Vec<u8>, n: usize) {
    if n == 0 { w.push(TAG_LIST_EMPTY); }
    else if n < 256 { w.extend_from_slice(&[TAG_LIST_8, n as u8]); }
    else { w.extend_from_slice(&[TAG_LIST_16, ((n >> 8) & 0xFF) as u8, (n & 0xFF) as u8]); }
}

unsafe fn encode_node(w: &mut Vec<u8>, node: *const WaNode) -> bool {
    let n = &*node;
    let has_c = n.child_count > 0 || n.content_len > 0;
    wr_list_hdr(w, 1 + n.attr_count * 2 + usize::from(has_c));
    if !wr_str(w, CStr::from_ptr(n.tag).to_bytes()) { return false; }
    for i in 0..n.attr_count {
        let k = CStr::from_ptr(*n.attr_keys.add(i)).to_bytes();
        let v = CStr::from_ptr(*n.attr_vals.add(i)).to_bytes();
        if !wr_str(w, k) { return false; }
        if v == b"s.whatsapp.net" && matches!(k, b"to" | b"from" | b"jid") { w.extend_from_slice(&[TAG_JID_PAIR, TAG_LIST_EMPTY]); }
        if !wr_str(w, v) { return false; }
    }
    if n.child_count > 0 {
        wr_list_hdr(w, n.child_count);
        for i in 0..n.child_count { if !encode_node(w, *n.children.add(i)) { return false; } }
    } else if n.content_len > 0 {
        if !wr_bin(w, slice::from_raw_parts(n.content, n.content_len)) { return false; }
    }
    true
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_encode(node: *const WaNode, out: *mut *mut u8, len: *mut usize) -> c_int {
    if node.is_null() || out.is_null() || len.is_null() { return -1; }
    let mut w = Vec::with_capacity(128);
    w.push(0x00);
    if !encode_node(&mut w, node) { return -1; }
    let p = malloc(w.len()).cast::<u8>();
    if p.is_null() { return -1; }
    ptr::copy_nonoverlapping(w.as_ptr(), p, w.len());
    *out = p; *len = w.len();
    0
}
