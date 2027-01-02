use super::tokens::{find_double, find_single};
use super::*;

fn write_list_start(out: &mut Vec<u8>, size: usize) {
    if size == 0 { out.push(TAG_LIST_EMPTY); }
    else if size < 256 { out.push(TAG_LIST_8); out.push(size as u8); }
    else { out.push(TAG_LIST_16); out.extend_from_slice(&(size as u16).to_be_bytes()); }
}

fn write_bytes(out: &mut Vec<u8>, data: &[u8]) {
    if data.len() < 256 { out.push(TAG_BINARY_8); out.push(data.len() as u8); }
    else if data.len() < (1 << 20) {
        out.push(TAG_BINARY_20);
        out.push(((data.len() >> 16) & 0x0F) as u8);
        out.push(((data.len() >> 8) & 0xFF) as u8);
        out.push((data.len() & 0xFF) as u8);
    } else { out.push(TAG_BINARY_32); out.extend_from_slice(&(data.len() as u32).to_be_bytes()); }
    out.extend_from_slice(data);
}

fn write_str(out: &mut Vec<u8>, s: &str) {
    if s.is_empty() { out.push(TAG_BINARY_8); out.push(0); return; }
    if let Some(idx) = find_single(s) { out.push(idx); return; }
    if let Some((d, idx)) = find_double(s) { out.push(d); out.push(idx); return; }
    if let Some((user, srv)) = s.split_once('@') {
        if let Some((u, dev_s)) = user.split_once(':') {
            if let Ok(dev) = dev_s.parse::<u8>() {
                out.push(TAG_AD_JID);
                out.push(if srv == "lid" { 1 } else { 0 });
                out.push(dev);
                write_str(out, u);
                return;
            }
        }
        out.push(TAG_JID_PAIR);
        if user.is_empty() { out.push(TAG_LIST_EMPTY); } else { write_str(out, user); }
        write_str(out, srv);
        return;
    }
    write_bytes(out, s.as_bytes());
}

fn encode_node(out: &mut Vec<u8>, n: &Node) {
    let has_content = !n.children.is_empty() || !n.content.is_empty();
    write_list_start(out, 1 + 2 * n.attrs.len() + has_content as usize);
    write_str(out, &n.tag);
    for (k, v) in &n.attrs {
        write_str(out, k);
        if v == "s.whatsapp.net" && matches!(k.as_str(), "to" | "from" | "jid") {
            out.push(TAG_JID_PAIR); out.push(TAG_LIST_EMPTY);
        }
        write_str(out, v);
    }
    if !n.children.is_empty() {
        write_list_start(out, n.children.len());
        for c in &n.children { encode_node(out, c); }
    } else if !n.content.is_empty() {
        write_bytes(out, &n.content);
    }
}

pub fn encode(node: &Node) -> Vec<u8> {
    let mut out = Vec::with_capacity(64);
    out.push(0x00);
    encode_node(&mut out, node);
    out
}
