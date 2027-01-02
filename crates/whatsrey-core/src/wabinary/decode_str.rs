use super::*;
use core::ffi::CStr;

fn unpack_ch(tag: u8, v: u8) -> Option<char> {
    match v {
        0..=9 => Some((b'0' + v) as char),
        10 if tag == TAG_NIBBLE_8 => Some('-'),
        11 if tag == TAG_NIBBLE_8 => Some('.'),
        10..=15 if tag != TAG_NIBBLE_8 => Some((b'A' + (v - 10)) as char),
        _ => None,
    }
}

pub unsafe fn read_str(r: &mut Reader<'_>, tag: u8, depth: u8) -> Option<Vec<u8>> {
    if depth > 32 { return None; }
    match tag {
        1..=235 => {
            let p = wab_get_single_token(tag);
            if p.is_null() { Some(format!("tok_{tag}").into_bytes()) } else { Some(CStr::from_ptr(p).to_bytes().to_vec()) }
        }
        TAG_DICT_0..=TAG_DICT_3 => {
            let idx = r.u8()?;
            let p = wab_get_double_token(tag, idx);
            Some(if p.is_null() { Vec::new() } else { CStr::from_ptr(p).to_bytes().to_vec() })
        }
        TAG_LIST_EMPTY => Some(Vec::new()),
        TAG_BINARY_8 => { let n = r.u8()? as usize; Some(r.bytes(n)?.to_vec()) }
        TAG_BINARY_20 => { let n = r.u20()? as usize; Some(r.bytes(n)?.to_vec()) }
        TAG_BINARY_32 => { let n = r.u32()? as usize; Some(r.bytes(n)?.to_vec()) }
        TAG_NIBBLE_8 | TAG_HEX_8 => {
            let start = r.u8()?; let len = (start & 0x7F) as usize;
            let mut out = Vec::with_capacity(len * 2);
            for i in 0..len {
                let b = r.u8()?;
                if let Some(c1) = unpack_ch(tag, (b >> 4) & 0x0F) { out.push(c1 as u8); }
                if !(i == len - 1 && (start & 0x80) != 0) { if let Some(c2) = unpack_ch(tag, b & 0x0F) { out.push(c2 as u8); } }
            }
            Some(out)
        }
        TAG_JID_PAIR => {
            let t1 = r.u8()?; let u = read_str(r, t1, depth + 1)?;
            let t2 = r.u8()?; let s = read_str(r, t2, depth + 1)?;
            let mut out = Vec::with_capacity(u.len() + s.len() + 1);
            if !u.is_empty() { out.extend_from_slice(&u); out.push(b'@'); }
            out.extend_from_slice(&s); Some(out)
        }
        TAG_AD_JID => {
            let dom = r.u8()?; let dev = r.u8()?; let t1 = r.u8()?; let u = read_str(r, t1, depth + 1)?;
            let srv = match dom { 1 => "lid", 2 => "hosted", 129 => "hosted.lid", _ => "s.whatsapp.net" };
            let us = String::from_utf8_lossy(&u);
            Some(if dev != 0 { format!("{us}:{dev}@{srv}") } else { format!("{us}@{srv}") }.into_bytes())
        }
        245 => {
            let t1 = r.u8()?; let u = read_str(r, t1, depth + 1)?;
            let d16 = r.u16()?; let t2 = r.u8()?; let s = read_str(r, t2, depth + 1)?;
            Some(format!("{}:{d16}@{}", String::from_utf8_lossy(&u), String::from_utf8_lossy(&s)).into_bytes())
        }
        _ => None,
    }
}
