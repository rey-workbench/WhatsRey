use super::decode_str::read_str;
use super::*;
use core::ffi::{c_int, c_ulong};
use core::ptr;
use core::slice;

fn read_list_sz(r: &mut Reader<'_>, tag: u8) -> Option<usize> {
    match tag {
        TAG_LIST_EMPTY => Some(0),
        TAG_LIST_8 => Some(r.u8()? as usize),
        TAG_LIST_16 => Some(r.u16()? as usize),
        _ => None,
    }
}

fn to_cstr(mut v: Vec<u8>) -> Vec<u8> { v.push(0); v }

unsafe fn decode_node(r: &mut Reader<'_>, depth: u8) -> Option<*mut WaNode> {
    if depth > 64 { return None; }
    let ltag = r.u8()?; let list_sz = read_list_sz(r, ltag)?;
    if list_sz == 0 { return None; }
    let dtag = r.u8()?; let tag_s = to_cstr(read_str(r, dtag, 0)?);
    let node = wa_node_new(tag_s.as_ptr().cast());
    if node.is_null() { return None; }
    for _ in 0..((list_sz - 1) >> 1) {
        let kt = match r.u8() { Some(v) => v, None => { wa_node_free(node); return None; } };
        let ks = match read_str(r, kt, 0) { Some(v) => to_cstr(v), None => { wa_node_free(node); return None; } };
        let vt = match r.u8() { Some(v) => v, None => { wa_node_free(node); return None; } };
        let vs = match read_str(r, vt, 0) { Some(v) => to_cstr(v), None => { wa_node_free(node); return None; } };
        wa_node_set_attr(node, ks.as_ptr().cast(), vs.as_ptr().cast());
    }
    if (list_sz & 1) == 0 {
        let ctag = match r.u8() { Some(v) => v, None => { wa_node_free(node); return None; } };
        if matches!(ctag, TAG_LIST_EMPTY | TAG_LIST_8 | TAG_LIST_16) {
            let cnt = match read_list_sz(r, ctag) { Some(v) => v, None => { wa_node_free(node); return None; } };
            for _ in 0..cnt {
                match decode_node(r, depth + 1) {
                    Some(ch) => { wa_node_add_child(node, ch); }
                    None => { wa_node_free(node); return None; }
                }
            }
        } else {
            let data = match read_str(r, ctag, 0) { Some(v) => v, None => { wa_node_free(node); return None; } };
            let p = malloc(data.len() + 1).cast::<u8>();
            if p.is_null() { wa_node_free(node); return None; }
            if !data.is_empty() { ptr::copy_nonoverlapping(data.as_ptr(), p, data.len()); }
            *p.add(data.len()) = 0;
            (*node).content = p; (*node).content_len = data.len();
        }
    }
    Some(node)
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_decode(frame: *const u8, len: usize, out: *mut *mut WaNode) -> c_int {
    if frame.is_null() || out.is_null() || len < 2 { return -1; }
    let raw = slice::from_raw_parts(frame, len);
    let mut uncomp: Vec<u8> = Vec::new();
    let payload = if (raw[0] & 0x02) != 0 {
        let mut cap = (len - 1) * 8 + 4096;
        let mut ok = false;
        for _ in 0..4 {
            uncomp.resize(cap, 0);
            let mut out_len = cap as c_ulong;
            let zrc = uncompress(uncomp.as_mut_ptr(), &mut out_len, raw[1..].as_ptr(), (len - 1) as c_ulong);
            if zrc == 0 { uncomp.truncate(out_len as usize); ok = true; break; }
            if zrc != -5 { return -1; }
            cap *= 2;
        }
        if !ok { return -1; }
        &uncomp[..]
    } else { &raw[1..] };
    let mut r = Reader { buf: payload, pos: 0 };
    match decode_node(&mut r, 0) { Some(n) => { *out = n; 0 } None => -1 }
}
