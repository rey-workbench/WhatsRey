use std::sync::Mutex;
use crate::store::{db::kv_get, signal as sig_store};
use crate::wabinary::{encode::encode, Node};
use super::{devices, group, lid, msg_pb, noise_io::NoiseTransport, pending, session::WaSession, usync};

static LAST_TX: Mutex<Option<(String, String, Vec<u8>)>> = Mutex::new(None);

pub fn retry_last(tr: &mut NoiseTransport, sess: &WaSession, id: &str) {
    let item = {
        let mut g = LAST_TX.lock().unwrap();
        if g.as_ref().is_some_and(|(mid, _, _)| mid == id) { g.take() } else { None }
    };
    if let Some((mid, jid, pt)) = item {
        crate::log_dev!("retry", "resending {mid} to {jid}");
        send_encrypted(tr, sess, &jid, &mid, &pt, None);
    }
}

pub fn enc_to(sess: &WaSession, sig_jid: &str, pt: &[u8]) -> Option<(Node, bool)> {
    let mut s = sig_store::load_session(sig_jid)?;
    let (ct, is_pk) = s.encrypt(&sess.ident_kp, sess.reg_id, pt);
    sig_store::save_session(sig_jid, &s);
    let mut enc = Node::new("enc").with_attr("v", "2").with_attr("type", if is_pk { "pkmsg" } else { "msg" });
    enc.content = ct;
    let mut to_n = Node::new("to").with_attr("jid", sig_jid);
    to_n.add_child(enc);
    Some((to_n, is_pk))
}

pub fn send_encrypted(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, pt: &[u8], edit: Option<&str>) {
    if jid.ends_with("@g.us") { group::send_group_msg(tr, sess, jid, msg_id, pt, edit); return; }
    *LAST_TX.lock().unwrap() = Some((msg_id.into(), jid.into(), pt.to_vec()));
    let mut msg = Node::new("message").with_attr("to", jid).with_attr("id", msg_id).with_attr("type", "text");
    if let Some(e) = edit { msg = msg.with_attr("edit", e); }
    let wire_to = lid::pn_to_lid(jid).unwrap_or_else(|| jid.to_string());
    let Some((to_n, mut any_pk)) = enc_to(sess, &wire_to, pt) else { pending::enqueue(tr, &wire_to, msg_id, pt, edit); return; };
    let mut parts = Node::new("participants");
    parts.add_child(to_n);
    let devs = devices::get_devices(&wire_to);
    if devs.is_empty() { usync::send_usync(tr, &wire_to); }
    let mut miss_dev = false;
    for dev in devs {
        if let Some((dn, dpk)) = enc_to(sess, &dev, pt) { parts.add_child(dn); any_pk |= dpk; }
        else { miss_dev = true; }
    }
    if miss_dev { devices::fetch_missing(tr, &wire_to); }
    let me = format!("{}@s.whatsapp.net", sess.username);
    if wire_to != me {
        let dsm = msg_pb::encode_device_sent(&wire_to, pt);
        if let Some((mn, mpk)) = enc_to(sess, &me, &dsm) { parts.add_child(mn); any_pk |= mpk; }
    }
    msg.set_attr("to", &wire_to);
    if any_pk {
        if let Some(acc) = kv_get("adv_acc") { msg.add_child(Node::bin("device-identity", acc)); }
        else { crate::log_dev!("tx", "WARN: adv_acc missing for pkmsg (re-pair required!)"); }
    }
    crate::log_dev!("tx", "send {msg_id} to={wire_to} targets={} pk={any_pk}", parts.children.len());
    msg.add_child(parts);
    let _ = tr.send(&encode(&msg));
}

pub fn send_text(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, text: &str, quoted: Option<&str>) {
    send_encrypted(tr, sess, jid, msg_id, &msg_pb::encode_text(text, quoted, None), None);
}
pub fn send_reaction(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, target_id: &str, from_me: bool, emoji: &str) {
    let ts_ms = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_millis() as u64).unwrap_or(0);
    send_encrypted(tr, sess, jid, msg_id, &msg_pb::encode_reaction(jid, target_id, from_me, emoji, ts_ms), None);
}
pub fn send_revoke(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, target_id: &str, from_me: bool) {
    send_encrypted(tr, sess, jid, msg_id, &msg_pb::encode_revoke(jid, target_id, from_me), Some("7"));
}

pub fn send_block(tr: &mut NoiseTransport, jid: &str, block: bool) {
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "set").with_attr("xmlns", "blocklist").with_attr("id", "blk_1");
    iq.add_child(Node::new("item").with_attr("action", if block { "block" } else { "unblock" }).with_attr("jid", jid));
    let _ = tr.send(&encode(&iq));
}
