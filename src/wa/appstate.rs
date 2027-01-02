use crate::crypto::{noise::hkdf_sha256, signal::aes_cbc_decrypt};
use crate::store::{chat, db::{kv_get, kv_put}};
use crate::wabinary::{encode::encode, Node};
use crate::wire::{read_inner, read_sub, read_tag, skip_field};
use super::noise_io::NoiseTransport;

fn hex(b: &[u8]) -> String { b.iter().map(|x| format!("{x:02x}")).collect() }

pub fn put_key(id: &[u8], key: &[u8]) {
    if !id.is_empty() && key.len() == 32 { kv_put(&format!("ask:{}", hex(id)), key); }
}

pub fn find_key(id: &[u8]) -> Option<[u8; 32]> {
    kv_get(&format!("ask:{}", hex(id)))?.try_into().ok()
}

pub fn request_sync(tr: &mut NoiseTransport) {
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "set").with_attr("xmlns", "w:sync:app:state").with_attr("id", "appstate_1");
    let mut sync = Node::new("sync");
    sync.add_child(Node::new("collection").with_attr("name", "critical_unblock_low").with_attr("version", "0").with_attr("return_snapshot", "true"));
    iq.add_child(sync);
    let _ = tr.send(&encode(&iq));
}

fn parse_contact_action(val: &[u8]) {
    let Some(act) = read_inner(val, 2) else { return; };
    let Some(ca) = read_inner(act, 4) else { return; };
    let name = read_inner(ca, 1).or_else(|| read_inner(ca, 2)).map(|b| String::from_utf8_lossy(b).into_owned()).unwrap_or_default();
    let idx = read_inner(val, 1).map(|b| String::from_utf8_lossy(b).into_owned()).unwrap_or_default();
    if !name.is_empty() && idx.contains("contact") {
        if let Some(jid) = idx.split('"').find(|s| s.contains('@')) {
            chat::upsert_contact(jid, Some(&name));
        }
    }
}

fn process_record(rec: &[u8]) {
    let (mut pos, mut kid, mut blob) = (0, None, None);
    while pos < rec.len() {
        let Some((f, w)) = read_tag(rec, &mut pos) else { break; };
        if w == 2 {
            let Some(s) = read_sub(rec, &mut pos) else { break; };
            if f == 2 { blob = read_inner(s, 1); }
            else if f == 3 { kid = read_inner(s, 1); }
        } else if !skip_field(rec, &mut pos, w) { break; }
    }
    let (Some(id), Some(b)) = (kid, blob) else { return; };
    if b.len() < 48 { return; }
    let Some(key) = find_key(id) else { return; };
    let mut okm = [0u8; 160];
    hkdf_sha256(&[], &key, b"WhatsApp Mutation Keys", &mut okm);
    let enc_k: [u8; 32] = okm[32..64].try_into().unwrap();
    let iv: [u8; 16] = b[..16].try_into().unwrap();
    let ct = &b[16..b.len() - 32];
    if let Some(pt) = aes_cbc_decrypt(&enc_k, &iv, ct) { parse_contact_action(&pt); }
}

pub fn handle_iq(node: &Node) {
    let Some(sync) = node.child("sync") else { return; };
    for col in sync.children.iter().filter(|c| c.tag == "collection") {
        for snap in col.children.iter().filter(|c| c.tag == "snapshot" || c.tag == "patch") {
            let mut pos = 0;
            while pos < snap.content.len() {
                let Some((f, w)) = read_tag(&snap.content, &mut pos) else { break; };
                if w == 2 && (f == 2 || f == 3) {
                    if let Some(rec) = read_sub(&snap.content, &mut pos) { process_record(rec); }
                } else if !skip_field(&snap.content, &mut pos, w) { break; }
            }
        }
    }
}
