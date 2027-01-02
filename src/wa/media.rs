use std::sync::Mutex;
use crate::crypto::media;
use crate::net::http;
use crate::wabinary::{encode::encode, Node};
use super::noise_io::NoiseTransport;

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

pub fn encrypt_and_upload(host: &str, path: &str, plain: &[u8], info: &[u8]) -> Option<media::MediaEnc> {
    let enc = media::encrypt_media(plain, info);
    let _ = http::post(host, 443, path, &enc.enc_data)?;
    Some(enc)
}
