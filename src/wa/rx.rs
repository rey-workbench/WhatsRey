use std::sync::mpsc::Sender;
use crate::crypto::{pkmsg, sender_key};
use crate::store::{chat, signal as sig_store};
use crate::wabinary::{encode::encode, Node};
use super::{history, media, msg_pb, noise_io::NoiseTransport, session::WaSession, WaEvent};

pub fn handle_message(tr: &mut NoiseTransport, node: &Node, sess: &WaSession, ev_tx: &Sender<WaEvent>) {
    let from = node.attr("from").unwrap_or("");
    let id = node.attr("id").unwrap_or("");
    let ts: i64 = node.attr("t").and_then(|s| s.parse().ok()).unwrap_or(0);
    let sender = node.attr("participant").unwrap_or(from);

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
        if !dec.skdm_gid.is_empty() && !dec.skdm_bytes.is_empty() {
            if let Some((gid, sk)) = sender_key::parse_dist(&dec.skdm_bytes) {
                sig_store::save_sender_key(&gid, sender, &sk);
            }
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
        } else if !dec.text.is_empty() {
            chat::upsert_contact(from, node.attr("notify"));
            chat::add_message(from, id, false, ts, 3, &dec.text);
            let _ = ev_tx.send(WaEvent::Refresh);
        }
    }
}

pub fn handle_receipt(node: &Node, ev_tx: &Sender<WaEvent>) {
    let id = node.attr("id").unwrap_or("");
    let rtype = node.attr("type").unwrap_or("");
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
