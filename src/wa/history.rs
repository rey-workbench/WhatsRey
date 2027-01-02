use std::io::Read;
use flate2::read::ZlibDecoder;
use crate::store::chat;
use crate::wire::{read_sub, read_tag, read_varint, skip_field};

fn parse_conv(buf: &[u8]) {
    let (mut pos, mut jid, mut name) = (0, String::new(), String::new());
    while pos < buf.len() {
        let Some((f, w)) = read_tag(buf, &mut pos) else { break; };
        if w == 2 {
            let Some(s) = read_sub(buf, &mut pos) else { break; };
            match f {
                1 => jid = String::from_utf8_lossy(s).into_owned(),
                13 => name = String::from_utf8_lossy(s).into_owned(),
                _ => {}
            }
        } else if !skip_field(buf, &mut pos, w) { break; }
    }
    if !jid.is_empty() {
        chat::upsert_contact(&jid, if name.is_empty() { None } else { Some(&name) });
    }
}

pub fn ingest_history_sync(zlib_bytes: &[u8]) -> usize {
    let mut raw = Vec::new();
    if ZlibDecoder::new(zlib_bytes).read_to_end(&mut raw).is_err() { return 0; }
    let (mut pos, mut count) = (0, 0usize);
    while pos < raw.len() {
        let Some((f, w)) = read_tag(&raw, &mut pos) else { break; };
        if w == 2 && f == 2 {
            if let Some(s) = read_sub(&raw, &mut pos) { parse_conv(s); count += 1; }
        } else if w == 0 && f == 1 {
            let _ = read_varint(&raw, &mut pos);
        } else if !skip_field(&raw, &mut pos, w) { break; }
    }
    crate::log_dev!("history", "ingested {count} conversations");
    count
}
