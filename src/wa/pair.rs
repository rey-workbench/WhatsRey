use std::sync::mpsc::Sender;
use hmac::{Hmac, Mac};
use sha2::Sha256;
use crate::crypto::xeddsa;
use crate::proto::adv::{decode_adv_hmac, decode_adv_key_index, decode_adv_signed, encode_adv_signed_reply};
use crate::store::db::kv_put;
use crate::wabinary::{encode::encode, Node};
use crate::wire::PbBuf;
use super::noise_io::NoiseTransport;
use super::session::WaSession;
use super::WaEvent;

type HmacSha256 = Hmac<Sha256>;

pub fn handle_pair_success(tr: &mut NoiseTransport, node: &Node, sess: &mut WaSession, ev_tx: &Sender<WaEvent>) {
    let Some(ps) = node.child("pair-success") else { return; };
    let (Some(di), Some(dev), Some(iq_id)) = (ps.child("device-identity"), ps.child("device"), node.attr("id")) else { return; };
    let Some(jid) = dev.attr("jid") else { return; };
    let Some(adv_hmac) = decode_adv_hmac(&di.content) else { crate::log_dev!("pair", "adv_hmac decode fail"); return; };

    let mut mac = <HmacSha256 as Mac>::new_from_slice(&sess.adv_secret).unwrap();
    if adv_hmac.account_type == 1 { mac.update(&[6, 5]); }
    mac.update(&adv_hmac.details);
    if mac.finalize().into_bytes().as_slice() != adv_hmac.hmac.as_slice() {
        crate::log_dev!("pair", "adv hmac mismatch");
        return;
    }

    let Some(adv_s) = decode_adv_signed(&adv_hmac.details) else { crate::log_dev!("pair", "adv_signed decode fail"); return; };
    let key_idx = decode_adv_key_index(&adv_s.details);

    let mut dmsg = Vec::with_capacity(2 + adv_s.details.len() + 32 + adv_s.account_sig_key.len());
    dmsg.extend_from_slice(&[6, 1]);
    dmsg.extend_from_slice(&adv_s.details);
    dmsg.extend_from_slice(&sess.ident_kp.pub_k);
    dmsg.extend_from_slice(&adv_s.account_sig_key);
    let dev_sig = xeddsa::sign(&sess.ident_kp.priv_k, &dmsg);

    let mut full_acc = PbBuf::new();
    full_acc.write_bytes(1, &adv_s.details);
    full_acc.write_bytes(2, &adv_s.account_sig_key);
    full_acc.write_bytes(3, &adv_s.account_sig);
    full_acc.write_bytes(4, &dev_sig);
    kv_put("adv_acc", &full_acc.0);

    let reply_di = encode_adv_signed_reply(&adv_s, &dev_sig);
    let mut di_out = Node::new("device-identity").with_attr("key-index", &key_idx.to_string());
    di_out.content = reply_di;
    let mut pds = Node::new("pair-device-sign");
    pds.add_child(di_out);
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "result").with_attr("id", iq_id);
    iq.add_child(pds);
    let _ = tr.send(&encode(&iq));

    let user_part = jid.split('@').next().unwrap_or("");
    let (u_str, d_str) = user_part.split_once(':').unwrap_or((user_part, "0"));
    sess.username = u_str.parse().unwrap_or(0);
    sess.device = d_str.parse().unwrap_or(0);
    sess.save();
    crate::log_dev!("pair", "pair-success saved jid={jid}");
    let _ = ev_tx.send(WaEvent::State("CONNECTED".into(), jid.to_string()));
    let _ = ev_tx.send(WaEvent::Refresh);
}
