use std::sync::mpsc::Sender;
use crate::crypto::{pkmsg, sender_key};
use crate::store::{chat, signal as sig_store};
use crate::wabinary::{encode::encode, Node};
use super::{devices, history, lid, media, msg_pb, noise_io::NoiseTransport, session::WaSession, WaEvent};

fn is_self(jid: &str, sess: &WaSession) -> bool {
    let u = jid.split('@').next().unwrap_or("").split(':').next().unwrap_or("");
    sess.username != 0 && u == sess.username.to_string()
}
fn save_in_msg(node: &Node, sess: &WaSession, from: &str, sender: &str, id: &str, ts: i64, dest: &str, body: &str, ev_tx: &Sender<WaEvent>) {
    let from_me = !dest.is_empty() || is_self(sender, sess);
    let raw_chat = if !dest.is_empty() { dest } else { from };
    let chat_jid = if raw_chat.ends_with("@g.us") { raw_chat.to_string() } else { lid::lid_to_pn(raw_chat).unwrap_or_else(|| lid::strip_dev(raw_chat)) };
    chat::upsert_contact(&chat_jid, if from_me { None } else { node.attr("notify") });
    chat::add_message(&chat_jid, id, from_me, ts, 3, body);
    let _ = ev_tx.send(WaEvent::Refresh);
}

pub fn handle_message(tr: &mut NoiseTransport, node: &Node, sess: &WaSession, ev_tx: &Sender<WaEvent>) {
    let from = node.attr("from").unwrap_or("");
    let id = node.attr("id").unwrap_or("");
    let ts: i64 = node.attr("t").and_then(|s| s.parse().ok()).unwrap_or(0);
    let sender = node.attr("participant").unwrap_or(from);
    if sender.contains(':') { devices::add_device(sender, sender); }
    if let Some(pn) = node.attr("sender_pn") { if from.ends_with("@lid") { lid::save_mapping(pn, from); } }

    if !id.is_empty() && !from.is_empty() {
        let mut ack = Node::new("receipt").with_attr("to", from).with_attr("id", id);
        if let Some(p) = node.attr("participant") { ack = ack.with_attr("participant", p); }
        let _ = tr.send(&encode(&ack));
    }

    let prekeys = sig_store::ensure_prekeys(30);
    for enc in node.children.iter().filter(|c| c.tag == "enc") {
        let etype = enc.attr("type").unwrap_or("");
        let pt = match etype {
            "pkmsg" => pkmsg::decrypt_pkmsg(&sess.ident_kp, &sess.skey_kp, &prekeys, &enc.content).map(|(s, pt)| {
                sig_store::save_session(sender, &s); pt
            }),
            "msg" => sig_store::load_session(sender).and_then(|mut s| {
                let pt = s.decrypt_msg(&sess.ident_kp, &enc.content)?;
                sig_store::save_session(sender, &s); Some(pt)
            }),
            "skmsg" => sig_store::load_sender_key(from, sender).and_then(|mut sk| {
                let pt = sk.decrypt(&enc.content)?;
                sig_store::save_sender_key(from, sender, &sk); Some(pt)
            }),
            _ => None,
        };
        let Some(raw) = pt else { crate::log_dev!("rx", "decrypt fail type={etype} from={sender}"); continue; };
        let dec = msg_pb::decode_msg(&raw);
        crate::log_dev!("rx", "decrypted {}B from={sender} text_len={} hist={}", raw.len(), dec.text.len(), !dec.hist_path.is_empty());
        if let Some((gid, sk)) = sender_key::parse_dist(msg_pb::unpad_wa(&raw)) {
            sig_store::save_sender_key(&gid, sender, &sk);
        }
        if !dec.hist_path.is_empty() {
            if let Some(k) = dec.hist_key {
                crate::log_dev!("rx", "downloading HistorySync {}", dec.hist_path);
                if let Some(plain) = media::download_and_decrypt("mmg.whatsapp.net", &dec.hist_path, &k, b"WhatsApp History Keys") {
                    history::ingest_history_sync(&plain);
                    let _ = ev_tx.send(WaEvent::Refresh);
                }
            }
        }
        if !dec.react_target.is_empty() {
            chat::set_reaction(&dec.react_target, &dec.react_emoji);
            let _ = ev_tx.send(WaEvent::Refresh);
        } else if !dec.revoke_target.is_empty() {
            chat::revoke_message(&dec.revoke_target);
            let _ = ev_tx.send(WaEvent::Refresh);
        } else if !dec.img_path.is_empty() {
            if let Some(bytes) = dec.img_key.and_then(|k| media::download_and_decrypt("mmg.whatsapp.net", &dec.img_path, &k, b"WhatsApp Image Keys")) {
                let dir = crate::store::db::data_dir().join("media"); let _ = std::fs::create_dir_all(&dir);
                let fpath = dir.join(format!("{id}.jpg"));
                if std::fs::write(&fpath, &bytes).is_ok() {
                    save_in_msg(node, sess, from, sender, id, ts, &dec.dest_jid, &format!("[IMG:{}]{}", fpath.display(), dec.text), ev_tx);
                }
            }
        } else if !dec.text.is_empty() {
            save_in_msg(node, sess, from, sender, id, ts, &dec.dest_jid, &dec.text, ev_tx);
        }
    }
}

pub fn handle_receipt(tr: &mut NoiseTransport, node: &Node, sess: &WaSession, ev_tx: &Sender<WaEvent>) {
    let id = node.attr("id").unwrap_or("");
    let rtype = node.attr("type").unwrap_or("");
    if rtype == "retry" {
        if let Some(f) = node.attr("from") {
            sig_store::del_session(f);
            let base = lid::strip_dev(f);
            if base != f { sig_store::del_session(&base); }
        }
        if !id.is_empty() { super::tx::retry_last(tr, sess, id); }
        return;
    }
    let status = if rtype == "read" || rtype == "read-self" { 4 } else { 3 };
    if !id.is_empty() {
        chat::update_status(id, status);
        let _ = ev_tx.send(WaEvent::Refresh);
    }
}

pub fn handle_presence(node: &Node, ev_tx: &Sender<WaEvent>) {
    let from = node.attr("from").unwrap_or("");
    let st = node.attr("type").unwrap_or("available");
    crate::log_dev!("presence", "{from} -> {st}");
    let _ = ev_tx.send(WaEvent::Refresh);
}
