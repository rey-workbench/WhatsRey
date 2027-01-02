use crate::wire::{read_sub, read_tag, read_varint, skip_field, PbBuf};

#[derive(Default)]
pub struct DecodedMsg {
    pub text: String, pub dest_jid: String, pub react_target: String,
    pub react_emoji: String, pub revoke_target: String,
    pub hist_path: String, pub hist_key: Option<[u8; 32]>,
    pub img_path: String, pub img_key: Option<[u8; 32]>,
}

pub fn pad_wa(raw: &[u8]) -> Vec<u8> { let pad = 16 - (raw.len() % 16); let mut out = raw.to_vec(); out.resize(raw.len() + pad, pad as u8); out }
pub fn unpad_wa(raw: &[u8]) -> &[u8] { let Some(&l) = raw.last() else { return raw; }; let n = l as usize; if n > 0 && n <= raw.len() && raw[raw.len() - n..].iter().all(|&b| b == l) { &raw[..raw.len() - n] } else { raw } }
pub fn encode_text(text: &str, quoted_id: Option<&str>, quoted_participant: Option<&str>) -> Vec<u8> {
    let mut msg = PbBuf::new();
    if let Some(qid) = quoted_id {
        let (mut ext, mut ctx) = (PbBuf::new(), PbBuf::new());
        ctx.write_str(1, qid);
        if let Some(p) = quoted_participant { ctx.write_str(2, p); }
        ext.write_str(1, text); ext.write_bytes(17, &ctx.0); msg.write_bytes(6, &ext.0);
    } else { msg.write_str(1, text); }
    pad_wa(&msg.0)
}pub fn encode_reaction(remote_jid: &str, target_id: &str, from_me: bool, emoji: &str, ts_ms: u64) -> Vec<u8> {
    let (mut key, mut rm, mut msg) = (PbBuf::new(), PbBuf::new(), PbBuf::new());
    key.write_str(1, remote_jid); key.write_bool(2, from_me); key.write_str(3, target_id);
    rm.write_bytes(1, &key.0); rm.write_str(2, emoji); rm.write_u64(4, ts_ms); msg.write_bytes(46, &rm.0); pad_wa(&msg.0)
}
pub fn encode_revoke(remote_jid: &str, target_id: &str, from_me: bool) -> Vec<u8> {
    let (mut key, mut pm, mut msg) = (PbBuf::new(), PbBuf::new(), PbBuf::new());
    key.write_str(1, remote_jid); key.write_bool(2, from_me); key.write_str(3, target_id);
    pm.write_bytes(1, &key.0); pm.write_u32(2, 0); msg.write_bytes(12, &pm.0); pad_wa(&msg.0)
}

fn read_key_id(kb: &[u8]) -> String {
    let mut p = 0;
    while p < kb.len() {
        let Some((f, w)) = read_tag(kb, &mut p) else { break; };
        if w == 2 && f == 3 { if let Some(v) = read_sub(kb, &mut p) { return String::from_utf8_lossy(v).into_owned(); } }
        else if !skip_field(kb, &mut p, w) { break; }
    }
    String::new()
}
pub fn encode_device_sent(dest_jid: &str, inner_padded: &[u8]) -> Vec<u8> {
    let (mut ds, mut msg) = (PbBuf::new(), PbBuf::new());
    ds.write_str(1, dest_jid); ds.write_bytes(2, unpad_wa(inner_padded)); msg.write_bytes(31, &ds.0); pad_wa(&msg.0)
}
fn decode_hist(hb: &[u8], out: &mut DecodedMsg) {
    let mut hp = 0;
    while hp < hb.len() {
        let Some((hf, hw)) = read_tag(hb, &mut hp) else { break; };
        if hw == 2 { if let Some(v) = read_sub(hb, &mut hp) { if hf == 3 && v.len() == 32 { out.hist_key = v.try_into().ok(); } else if hf == 5 { out.hist_path = String::from_utf8_lossy(v).into_owned(); } } }
        else if !skip_field(hb, &mut hp, hw) { break; }
    }
}

fn decode_inner(buf: &[u8], out: &mut DecodedMsg, depth: u8) {
    if depth > 4 { return; }
    let mut pos = 0;
    while pos < buf.len() {
        let Some((f, w)) = read_tag(buf, &mut pos) else { break; };
        if w != 2 { if !skip_field(buf, &mut pos, w) { break; } continue; }
        let Some(s) = read_sub(buf, &mut pos) else { break; };
        let mut p = 0;
        match f {
            1 => out.text = String::from_utf8_lossy(s).into_owned(),
            3 => while p < s.len() {
                let Some((sf, sw)) = read_tag(s, &mut p) else { break; };
                if sw == 2 { if let Some(v) = read_sub(s, &mut p) { match sf {
                    3 => out.text = String::from_utf8_lossy(v).into_owned(),
                    8 if v.len() == 32 => out.img_key = v.try_into().ok(),
                    11 => out.img_path = String::from_utf8_lossy(v).into_owned(),
                    _ => {}
                } } } else if !skip_field(s, &mut p, sw) { break; }
            },
            6 => while p < s.len() {
                let Some((sf, sw)) = read_tag(s, &mut p) else { break; };
                if sw == 2 && sf == 1 { if let Some(v) = read_sub(s, &mut p) { out.text = String::from_utf8_lossy(v).into_owned(); } }
                else if !skip_field(s, &mut p, sw) { break; }
            },
            12 => {
                let (mut ptype, mut tid) = (99u64, String::new());
                while p < s.len() {
                    let Some((sf, sw)) = read_tag(s, &mut p) else { break; };
                    if sw == 0 && sf == 2 { ptype = read_varint(s, &mut p).unwrap_or(99); }
                    else if sw == 2 && sf == 1 { if let Some(kb) = read_sub(s, &mut p) { tid = read_key_id(kb); } }
                    else if sw == 2 && sf == 6 { if let Some(hb) = read_sub(s, &mut p) { decode_hist(hb, out); } }
                    else if !skip_field(s, &mut p, sw) { break; }
                }
                if ptype == 0 { out.revoke_target = tid; }
            },
            31 => while p < s.len() {
                let Some((sf, sw)) = read_tag(s, &mut p) else { break; };
                if sw == 2 { if let Some(v) = read_sub(s, &mut p) { if sf == 1 { out.dest_jid = String::from_utf8_lossy(v).into_owned(); } else if sf == 2 { decode_inner(v, out, depth + 1); } } }
                else if !skip_field(s, &mut p, sw) { break; }
            },
            37 | 40 | 53 => while p < s.len() {
                let Some((sf, sw)) = read_tag(s, &mut p) else { break; };
                if sw == 2 && sf == 1 { if let Some(v) = read_sub(s, &mut p) { decode_inner(v, out, depth + 1); } }
                else if !skip_field(s, &mut p, sw) { break; }
            },
            46 => while p < s.len() {
                let Some((sf, sw)) = read_tag(s, &mut p) else { break; };
                if sw == 2 { if let Some(v) = read_sub(s, &mut p) { if sf == 2 { out.react_emoji = String::from_utf8_lossy(v).into_owned(); } else if sf == 1 { out.react_target = read_key_id(v); } } }
                else if !skip_field(s, &mut p, sw) { break; }
            },
            _ => {}
        }
    }
}
pub fn decode_msg(raw: &[u8]) -> DecodedMsg { let mut out = DecodedMsg::default(); decode_inner(unpad_wa(raw), &mut out, 0); out }
