use std::io::Read;
use flate2::read::ZlibDecoder;
use super::tokens::{get_double, get_single};
use super::*;

struct Reader<'a> { buf: &'a [u8], pos: usize }
impl<'a> Reader<'a> {
    fn u8(&mut self) -> Option<u8> { let v = *self.buf.get(self.pos)?; self.pos += 1; Some(v) }
    fn u16(&mut self) -> Option<u16> { let s = self.buf.get(self.pos..self.pos + 2)?; self.pos += 2; Some(u16::from_be_bytes([s[0], s[1]])) }
    fn u20(&mut self) -> Option<u32> { let s = self.buf.get(self.pos..self.pos + 3)?; self.pos += 3; Some(((s[0] as u32 & 0x0F) << 16) | ((s[1] as u32) << 8) | s[2] as u32) }
    fn u32(&mut self) -> Option<u32> { let s = self.buf.get(self.pos..self.pos + 4)?; self.pos += 4; Some(u32::from_be_bytes([s[0], s[1], s[2], s[3]])) }
    fn bytes(&mut self, n: usize) -> Option<&'a [u8]> { let s = self.buf.get(self.pos..self.pos.checked_add(n)?)?; self.pos += n; Some(s) }
}

fn read_packed(r: &mut Reader, tag: u8) -> Option<String> {
    let b = r.u8()?;
    let (odd, n) = ((b & 0x80) != 0, (b & 0x7F) as usize);
    let raw = r.bytes(n)?;
    let mut out = String::with_capacity(n * 2);
    let unpack = |v: u8| -> Option<char> {
        if tag == TAG_NIBBLE_8 {
            match v { 0..=9 => Some((b'0' + v) as char), 10 => Some('-'), 11 => Some('.'), 15 => None, _ => None }
        } else {
            match v { 0..=9 => Some((b'0' + v) as char), 10..=15 => Some((b'A' + v - 10) as char), _ => None }
        }
    };
    for (i, &byte) in raw.iter().enumerate() {
        if let Some(c) = unpack(byte >> 4) { out.push(c); }
        if !(odd && i + 1 == n) { if let Some(c) = unpack(byte & 0x0F) { out.push(c); } }
    }
    Some(out)
}

fn read_str(r: &mut Reader, tag: u8) -> Option<String> {
    match tag {
        1..=235 => Some(get_single(tag)?.to_string()),
        TAG_DICT_0..=TAG_DICT_3 => { let i = r.u8()?; Some(get_double(tag, i)?.to_string()) }
        TAG_BINARY_8 => { let n = r.u8()? as usize; Some(String::from_utf8_lossy(r.bytes(n)?).into_owned()) }
        TAG_BINARY_20 => { let n = r.u20()? as usize; Some(String::from_utf8_lossy(r.bytes(n)?).into_owned()) }
        TAG_BINARY_32 => { let n = r.u32()? as usize; Some(String::from_utf8_lossy(r.bytes(n)?).into_owned()) }
        TAG_NIBBLE_8 | TAG_HEX_8 => read_packed(r, tag),
        TAG_JID_PAIR => {
            let ut = r.u8()?; let user = if ut == TAG_LIST_EMPTY { String::new() } else { read_str(r, ut)? };
            let st = r.u8()?; let srv = read_str(r, st)?;
            Some(if user.is_empty() { srv } else { format!("{user}@{srv}") })
        }
        TAG_AD_JID => {
            let (dom, dev) = (r.u8()?, r.u8()?);
            let ut = r.u8()?; let user = read_str(r, ut)?;
            let srv = if dom == 1 { "lid" } else { "s.whatsapp.net" };
            Some(if dev != 0 { format!("{user}:{dev}@{srv}") } else { format!("{user}@{srv}") })
        }
        _ => None,
    }
}

fn read_list_size(r: &mut Reader, tag: u8) -> Option<usize> {
    match tag { TAG_LIST_EMPTY => Some(0), TAG_LIST_8 => Some(r.u8()? as usize), TAG_LIST_16 => Some(r.u16()? as usize), _ => None }
}

fn decode_node(r: &mut Reader, depth: usize) -> Option<Node> {
    if depth > 64 { return None; }
    let ltag = r.u8()?;
    let size = read_list_size(r, ltag)?;
    if size == 0 { return None; }
    let ttag = r.u8()?;
    let mut node = Node::new(&read_str(r, ttag)?);
    let nattr = (size - 1) / 2;
    for _ in 0..nattr {
        let kt = r.u8()?; let k = read_str(r, kt)?;
        let vt = r.u8()?; let v = read_str(r, vt)?;
        node.attrs.push((k, v));
    }
    if size % 2 == 0 {
        let ctag = r.u8()?;
        match ctag {
            TAG_LIST_EMPTY | TAG_LIST_8 | TAG_LIST_16 => {
                let n = read_list_size(r, ctag)?;
                for _ in 0..n { node.children.push(decode_node(r, depth + 1)?); }
            }
            TAG_BINARY_8 => { let n = r.u8()? as usize; node.content = r.bytes(n)?.to_vec(); }
            TAG_BINARY_20 => { let n = r.u20()? as usize; node.content = r.bytes(n)?.to_vec(); }
            TAG_BINARY_32 => { let n = r.u32()? as usize; node.content = r.bytes(n)?.to_vec(); }
            _ => { node.content = read_str(r, ctag)?.into_bytes(); }
        }
    }
    Some(node)
}

pub fn decode(frame: &[u8]) -> Option<Node> {
    if frame.is_empty() { return None; }
    let payload = &frame[1..];
    if frame[0] & 0x02 != 0 {
        let mut out = Vec::new(); ZlibDecoder::new(payload).read_to_end(&mut out).ok()?;
        decode_node(&mut Reader { buf: &out, pos: 0 }, 0)
    } else { decode_node(&mut Reader { buf: payload, pos: 0 }, 0) }
}
