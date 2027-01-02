use crate::wire::{read_sub, read_tag, read_varint, skip_field, PbBuf};

pub struct AdvHmac {
    pub details: Vec<u8>,
    pub hmac: Vec<u8>,
    pub account_type: u32,
}

pub struct AdvSigned {
    pub details: Vec<u8>,
    pub account_sig_key: Vec<u8>,
    pub account_sig: Vec<u8>,
}

pub fn decode_adv_hmac(buf: &[u8]) -> Option<AdvHmac> {
    let (mut pos, mut details, mut hmac, mut account_type) = (0, Vec::new(), Vec::new(), 0u32);
    while pos < buf.len() {
        let (f, w) = read_tag(buf, &mut pos)?;
        if w == 2 {
            let s = read_sub(buf, &mut pos)?;
            if f == 1 { details = s.to_vec(); } else if f == 2 { hmac = s.to_vec(); }
        } else if w == 0 && f == 3 {
            account_type = read_varint(buf, &mut pos)? as u32;
        } else if !skip_field(buf, &mut pos, w) { return None; }
    }
    if details.is_empty() || hmac.is_empty() { None } else { Some(AdvHmac { details, hmac, account_type }) }
}

pub fn decode_adv_signed(buf: &[u8]) -> Option<AdvSigned> {
    let (mut pos, mut details, mut key, mut sig) = (0, Vec::new(), Vec::new(), Vec::new());
    while pos < buf.len() {
        let (f, w) = read_tag(buf, &mut pos)?;
        if w == 2 {
            let s = read_sub(buf, &mut pos)?;
            match f { 1 => details = s.to_vec(), 2 => key = s.to_vec(), 3 => sig = s.to_vec(), _ => {} }
        } else if !skip_field(buf, &mut pos, w) { return None; }
    }
    if details.is_empty() || key.is_empty() || sig.is_empty() { None }
    else { Some(AdvSigned { details, account_sig_key: key, account_sig: sig }) }
}

pub fn decode_adv_key_index(buf: &[u8]) -> u32 {
    let mut pos = 0;
    while pos < buf.len() {
        let Some((f, w)) = read_tag(buf, &mut pos) else { break; };
        if f == 3 && w == 0 { return read_varint(buf, &mut pos).unwrap_or(0) as u32; }
        if !skip_field(buf, &mut pos, w) { break; }
    }
    0
}

pub fn encode_adv_signed_reply(adv: &AdvSigned, dev_sig: &[u8; 64]) -> Vec<u8> {
    let mut out = PbBuf::new();
    out.write_bytes(1, &adv.details);
    out.write_bytes(3, &adv.account_sig);
    out.write_bytes(4, dev_sig);
    out.0
}
