use std::path::Path;
use std::sync::Mutex;
use base64::{engine::general_purpose::URL_SAFE_NO_PAD, Engine};
use crate::crypto::media;
use crate::net::http;
use crate::wabinary::{encode::encode, Node};
use crate::wire::PbBuf;
use super::{msg_pb, noise_io::NoiseTransport, session::WaSession, tx};

static MEDIA_CONN: Mutex<Option<(String, String)>> = Mutex::new(None);

pub fn request_media_conn(tr: &mut NoiseTransport) {
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "set").with_attr("xmlns", "w:m").with_attr("id", "mconn_1");
    iq.add_child(Node::new("media_conn"));
    let _ = tr.send(&encode(&iq));
}

pub fn handle_media_conn_iq(node: &Node) {
    let Some(mc) = node.child("media_conn") else { return; };
    let auth = mc.attr("auth").unwrap_or("").to_string();
    let host = mc.child("host").and_then(|h| h.attr("hostname")).unwrap_or("mmg.whatsapp.net").to_string();
    if !auth.is_empty() {
        crate::log_dev!("media", "conn host={host}");
        *MEDIA_CONN.lock().unwrap() = Some((host, auth));
    }
}

pub fn get_media_conn() -> Option<(String, String)> { MEDIA_CONN.lock().unwrap().clone() }

pub fn download_and_decrypt(host: &str, path: &str, media_key: &[u8; 32], info: &[u8]) -> Option<Vec<u8>> {
    let enc = http::get(host, 443, path)?;
    media::decrypt_media(&enc, media_key, info)
}

fn json_str(body: &str, key: &str) -> Option<String> {
    let pat = format!("\"{key}\":\"");
    let start = body.find(&pat)? + pat.len();
    let rest = &body[start..];
    let end = rest.find('"')?;
    Some(rest[..end].replace("\\/", "/"))
}

fn url_enc(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    for b in s.bytes() {
        if b.is_ascii_alphanumeric() || matches!(b, b'-' | b'_' | b'.' | b'~') { out.push(b as char); }
        else { out.push_str(&format!("%{b:02X}")); }
    }
    out
}

pub fn send_media_file(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, file_path: &str, caption: &str) {
    let Ok(plain) = std::fs::read(file_path) else { crate::log_dev!("media", "read fail {file_path}"); return; };
    let Some((host, auth)) = get_media_conn() else { request_media_conn(tr); crate::log_dev!("media", "no media_conn yet"); return; };
    let p = Path::new(file_path);
    let ext = p.extension().and_then(|e| e.to_str()).unwrap_or("").to_lowercase();
    let (is_img, kind, mime, info) = match ext.as_str() {
        "jpg" | "jpeg" => (true, "image", "image/jpeg", b"WhatsApp Image Keys".as_slice()),
        "png" => (true, "image", "image/png", b"WhatsApp Image Keys".as_slice()),
        "webp" => (true, "image", "image/webp", b"WhatsApp Image Keys".as_slice()),
        _ => (false, "document", "application/octet-stream", b"WhatsApp Document Keys".as_slice()),
    };
    let enc = media::encrypt_media(&plain, info);
    let tok = URL_SAFE_NO_PAD.encode(enc.file_enc_sha256);
    let up_path = format!("/mms/{kind}/{tok}?auth={}&token={tok}", url_enc(&auth));
    let Some(resp) = http::post(&host, 443, &up_path, &enc.enc_data) else { crate::log_dev!("media", "upload failed"); return; };
    let body = String::from_utf8_lossy(&resp);
    let (Some(url), Some(dpath)) = (json_str(&body, "url"), json_str(&body, "direct_path")) else { crate::log_dev!("media", "bad upload json: {body}"); return; };
    let (mut inner, mut msg) = (PbBuf::new(), PbBuf::new());
    inner.write_str(1, &url); inner.write_str(2, mime);
    if is_img {
        if !caption.is_empty() { inner.write_str(3, caption); }
        inner.write_bytes(4, &enc.file_sha256); inner.write_u64(5, enc.plain_len as u64);
        inner.write_bytes(8, &enc.media_key); inner.write_bytes(9, &enc.file_enc_sha256); inner.write_str(11, &dpath);
        msg.write_bytes(3, &inner.0);
    } else {
        let fname = p.file_name().and_then(|n| n.to_str()).unwrap_or("file");
        inner.write_str(3, fname); inner.write_bytes(4, &enc.file_sha256); inner.write_u64(5, enc.plain_len as u64);
        inner.write_bytes(7, &enc.media_key); inner.write_str(8, fname); inner.write_bytes(9, &enc.file_enc_sha256); inner.write_str(10, &dpath);
        msg.write_bytes(7, &inner.0);
    }
    tx::send_encrypted(tr, sess, jid, msg_id, &msg_pb::pad_wa(&msg.0), None);
    crate::log_dev!("media", "sent {kind} {msg_id} to {jid}");
}
