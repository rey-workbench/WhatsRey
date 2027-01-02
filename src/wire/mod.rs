#[derive(Default, Clone)]
pub struct PbBuf(pub Vec<u8>);

impl PbBuf {
    pub fn new() -> Self { Self(Vec::new()) }
    pub fn append(&mut self, data: &[u8]) { self.0.extend_from_slice(data); }
    pub fn write_varint(&mut self, mut v: u64) {
        while v >= 0x80 { self.0.push((v as u8 & 0x7F) | 0x80); v >>= 7; }
        self.0.push(v as u8);
    }
    pub fn write_tag(&mut self, field: u32, wire: u8) { self.write_varint(((field as u64) << 3) | wire as u64); }
    pub fn write_u32(&mut self, field: u32, v: u32) { self.write_tag(field, 0); self.write_varint(v as u64); }
    pub fn write_u64(&mut self, field: u32, v: u64) { self.write_tag(field, 0); self.write_varint(v); }
    pub fn write_bool(&mut self, field: u32, v: bool) { self.write_u32(field, v as u32); }
    pub fn write_bytes(&mut self, field: u32, data: &[u8]) {
        self.write_tag(field, 2);
        self.write_varint(data.len() as u64);
        self.0.extend_from_slice(data);
    }
    pub fn write_str(&mut self, field: u32, s: &str) { self.write_bytes(field, s.as_bytes()); }
}

pub fn read_varint(buf: &[u8], pos: &mut usize) -> Option<u64> {
    let (mut v, mut shift) = (0u64, 0u32);
    while *pos < buf.len() && shift < 64 {
        let b = buf[*pos];
        *pos += 1;
        v |= ((b & 0x7F) as u64) << shift;
        if b & 0x80 == 0 { return Some(v); }
        shift += 7;
    }
    None
}

pub fn read_tag(buf: &[u8], pos: &mut usize) -> Option<(u32, u8)> {
    let t = read_varint(buf, pos)?;
    Some(((t >> 3) as u32, (t & 7) as u8))
}

pub fn read_sub<'a>(buf: &'a [u8], pos: &mut usize) -> Option<&'a [u8]> {
    let n = read_varint(buf, pos)? as usize;
    let end = pos.checked_add(n)?;
    if end > buf.len() { return None; }
    let s = &buf[*pos..end];
    *pos = end;
    Some(s)
}

pub fn read_str(buf: &[u8], pos: &mut usize) -> Option<String> {
    let s = read_sub(buf, pos)?;
    Some(String::from_utf8_lossy(s).into_owned())
}

pub fn skip_field(buf: &[u8], pos: &mut usize, wire: u8) -> bool {
    match wire {
        0 => read_varint(buf, pos).is_some(),
        1 => { if *pos + 8 > buf.len() { return false; } *pos += 8; true }
        2 => read_sub(buf, pos).is_some(),
        5 => { if *pos + 4 > buf.len() { return false; } *pos += 4; true }
        _ => false,
    }
}

pub fn read_inner<'a>(buf: &'a [u8], target: u32) -> Option<&'a [u8]> {
    let mut pos = 0;
    while pos < buf.len() {
        let (f, w) = read_tag(buf, &mut pos)?;
        if w == 2 {
            let sub = read_sub(buf, &mut pos)?;
            if f == target { return Some(sub); }
        } else if !skip_field(buf, &mut pos, w) { return None; }
    }
    None
}
