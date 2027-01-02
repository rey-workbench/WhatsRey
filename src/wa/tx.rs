use crate::crypto::{sender_key::SenderKey, xeddsa};
use crate::store::signal as sig_store;
use crate::wabinary::{encode::encode, Node};
use super::{msg_pb, noise_io::NoiseTransport, session::WaSession};

pub fn upload_prekeys(tr: &mut NoiseTransport, sess: &WaSession) {
    let pks = sig_store::ensure_prekeys(30);
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "set").with_attr("xmlns", "encrypt").with_attr("id", "pk_up_1");
    let mut reg = Node::new("registration"); reg.content = sess.reg_id.to_be_bytes().to_vec(); iq.add_child(reg);
    let mut tp = Node::new("type"); tp.content = vec![0x05]; iq.add_child(tp);
    let mut idn = Node::new("identity"); idn.content = sess.ident_kp.pub_k.to_vec(); iq.add_child(idn);
    let mut list = Node::new("list");
    for p in pks.iter().take(30) {
        let mut k = Node::new("key");
        let mut kid = Node::new("id"); kid.content = p.id.to_be_bytes()[1..4].to_vec();
        let mut kv = Node::new("value"); kv.content = p.kp.pub_k.to_vec();
        k.add_child(kid); k.add_child(kv); list.add_child(k);
    }
    iq.add_child(list);
    let mut sk = Node::new("skey");
    let mut sid = Node::new("id"); sid.content = sess.skey_id.to_be_bytes()[1..4].to_vec();
    let mut sv = Node::new("value"); sv.content = sess.skey_kp.pub_k.to_vec();
    let mut msg = [0x05u8; 33]; msg[1..].copy_from_slice(&sess.skey_kp.pub_k);
    let mut sig = Node::new("signature"); sig.content = xeddsa::sign(&sess.ident_kp.priv_k, &msg).to_vec();
    sk.add_child(sid); sk.add_child(sv); sk.add_child(sig); iq.add_child(sk);
    let _ = tr.send(&encode(&iq));
    crate::log_dev!("tx", "uploaded {} prekeys", pks.len().min(30));
}

pub fn send_encrypted(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, pt: &[u8], edit: Option<&str>) {
    let mut msg = Node::new("message").with_attr("to", jid).with_attr("id", msg_id).with_attr("type", "text");
    if let Some(e) = edit { msg = msg.with_attr("edit", e); }
    if jid.ends_with("@g.us") {
        let me = format!("{}@s.whatsapp.net", sess.username);
        let mut sk = sig_store::load_sender_key(jid, &me).unwrap_or_else(SenderKey::generate);
        if let Some(ct) = sk.encrypt(pt) {
            sig_store::save_sender_key(jid, &me, &sk);
            let mut enc = Node::new("enc").with_attr("v", "2").with_attr("type", "skmsg");
            enc.content = ct; msg.add_child(enc);
            let _ = tr.send(&encode(&msg));
        }
        return;
    }
    if let Some(mut s) = sig_store::load_session(jid) {
        let (ct, is_pk) = s.encrypt(&sess.ident_kp, sess.reg_id, pt);
        sig_store::save_session(jid, &s);
        let mut enc = Node::new("enc").with_attr("v", "2").with_attr("type", if is_pk { "pkmsg" } else { "msg" });
        enc.content = ct; msg.add_child(enc);
        let _ = tr.send(&encode(&msg));
    } else {
        let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "get").with_attr("xmlns", "encrypt").with_attr("id", &format!("key_{msg_id}"));
        let mut key = Node::new("key");
        key.add_child(Node::new("user").with_attr("jid", jid));
        iq.add_child(key);
        let _ = tr.send(&encode(&iq));
        crate::log_dev!("tx", "no session for {jid}, requested prekey bundle");
    }
}

pub fn send_text(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, text: &str, quoted: Option<&str>) {
    let pt = msg_pb::encode_text(text, quoted, None);
    send_encrypted(tr, sess, jid, msg_id, &pt, None);
}

pub fn send_reaction(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, target_id: &str, from_me: bool, emoji: &str) {
    let ts_ms = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_millis() as u64).unwrap_or(0);
    let pt = msg_pb::encode_reaction(jid, target_id, from_me, emoji, ts_ms);
    send_encrypted(tr, sess, jid, msg_id, &pt, None);
}

pub fn send_revoke(tr: &mut NoiseTransport, sess: &WaSession, jid: &str, msg_id: &str, target_id: &str, from_me: bool) {
    let pt = msg_pb::encode_revoke(jid, target_id, from_me);
    send_encrypted(tr, sess, jid, msg_id, &pt, Some("7"));
}

pub fn send_block(tr: &mut NoiseTransport, jid: &str, block: bool) {
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "set").with_attr("xmlns", "blocklist").with_attr("id", "blk_1");
    iq.add_child(Node::new("item").with_attr("action", if block { "block" } else { "unblock" }).with_attr("jid", jid));
    let _ = tr.send(&encode(&iq));
}
