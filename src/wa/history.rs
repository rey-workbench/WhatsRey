use std::io::Read;
use flate2::read::ZlibDecoder;
use crate::store::chat;
use crate::wire::{read_sub, read_tag, read_varint, skip_field};
use super::{lid, msg_pb};

fn parse_wmi(conv_jid: &str, buf: &[u8]) {
    let (mut pos, mut id, mut from_me, mut ts, mut text) = (0, String::new(), false, 0i64, String::new());
    while pos < buf.len() {
        let Some((f, w)) = read_tag(buf, &mut pos) else { break; };
        if w == 2 && f == 1 {
            if let Some(kb) = read_sub(buf, &mut pos) {
                let mut kp = 0;
                while kp < kb.len() {
                    let Some((kf, kw)) = read_tag(kb, &mut kp) else { break; };
                    if kw == 0 && kf == 2 { from_me = read_varint(kb, &mut kp).unwrap_or(0) != 0; }
                    else if kw == 2 && kf == 3 { if let Some(v) = read_sub(kb, &mut kp) { id = String::from_utf8_lossy(v).into_owned(); } }
                    else if !skip_field(kb, &mut kp, kw) { break; }
                }
            }
        } else if w == 2 && f == 2 {
            if let Some(mb) = read_sub(buf, &mut pos) { text = msg_pb::decode_msg(mb).text; }
        } else if w == 0 && f == 3 {
            ts = read_varint(buf, &mut pos).unwrap_or(0) as i64;
        } else if !skip_field(buf, &mut pos, w) { break; }
    }
    if !id.is_empty() && !text.is_empty() { chat::add_message(conv_jid, &id, from_me, ts, 3, &text); }
}

fn parse_conv(buf: &[u8]) {
    let (mut pos, mut jid, mut name, mut pn, mut lid_j) = (0, String::new(), String::new(), String::new(), String::new());
    let mut wmis: Vec<&[u8]> = Vec::new();
    while pos < buf.len() {
        let Some((f, w)) = read_tag(buf, &mut pos) else { break; };
        if w == 2 {
            let Some(s) = read_sub(buf, &mut pos) else { break; };
            match f {
                1 => jid = String::from_utf8_lossy(s).into_owned(),
                2 => {
                    let mut mp = 0;
                    while mp < s.len() {
                        let Some((mf, mw)) = read_tag(s, &mut mp) else { break; };
                        if mw == 2 && mf == 1 { if let Some(wmi) = read_sub(s, &mut mp) { wmis.push(wmi); } }
                        else if !skip_field(s, &mut mp, mw) { break; }
                    }
                }
                13 => name = String::from_utf8_lossy(s).into_owned(),
                38 => pn = String::from_utf8_lossy(s).into_owned(),
                39 => lid_j = String::from_utf8_lossy(s).into_owned(),
                _ => {}
            }
        } else if !skip_field(buf, &mut pos, w) { break; }
    }
    if !pn.is_empty() && !lid_j.is_empty() { lid::save_mapping(&pn, &lid_j); }
    let canonical = if !pn.is_empty() { pn } else { lid::lid_to_pn(&jid).unwrap_or(jid) };
    if canonical.is_empty() { return; }
    chat::upsert_contact(&canonical, if name.is_empty() { None } else { Some(&name) });
    for wmi in wmis { parse_wmi(&canonical, wmi); }
}

fn parse_pair_str(buf: &[u8]) -> (String, String) {
    let (mut pos, mut a, mut b) = (0, String::new(), String::new());
    while pos < buf.len() {
        let Some((f, w)) = read_tag(buf, &mut pos) else { break; };
        if w == 2 {
            let Some(s) = read_sub(buf, &mut pos) else { break; };
            if f == 1 { a = String::from_utf8_lossy(s).into_owned(); } else if f == 2 { b = String::from_utf8_lossy(s).into_owned(); }
        } else if !skip_field(buf, &mut pos, w) { break; }
    }
    (a, b)
}

pub fn ingest_history_sync(zlib_bytes: &[u8]) -> usize {
    let mut raw = Vec::new();
    if ZlibDecoder::new(zlib_bytes).read_to_end(&mut raw).is_err() { return 0; }
    let (mut pos, mut count) = (0, 0usize);
    while pos < raw.len() {
        let Some((f, w)) = read_tag(&raw, &mut pos) else { break; };
        if w == 2 {
            let Some(s) = read_sub(&raw, &mut pos) else { break; };
            match f {
                2 => { parse_conv(s); count += 1; }
                7 => { let (j, n) = parse_pair_str(s); if !j.is_empty() && !n.is_empty() { chat::upsert_contact(&lid::lid_to_pn(&j).unwrap_or(j), Some(&n)); } }
                15 => { let (p, l) = parse_pair_str(s); lid::save_mapping(&p, &l); }
                _ => {}
            }
        } else if !skip_field(&raw, &mut pos, w) { break; }
    }
    crate::log_dev!("history", "ingested {count} conversations");
    count
}
