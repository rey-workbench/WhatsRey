use crate::crypto::signal::{strip_05, SignalSession};
use crate::store::signal as sig_store;
use crate::wabinary::Node;
use super::session::WaSession;

fn be_u32(b: &[u8]) -> u32 {
    let mut v = 0u32;
    for &x in b.iter().take(4) { v = (v << 8) | x as u32; }
    v
}

pub fn handle_iq_result(node: &Node, sess: &WaSession) {
    let Some(list) = node.child("list") else { return; };
    for user in list.children.iter().filter(|c| c.tag == "user") {
        let Some(jid) = user.attr("jid") else { continue; };
        let (Some(reg), Some(idn), Some(skey)) = (user.child("registration"), user.child("identity"), user.child("skey")) else { continue; };
        let (Some(sid), Some(sval)) = (skey.child("id"), skey.child("value")) else { continue; };
        let r_pk = user.child("key").and_then(|k| Some((be_u32(&k.child("id")?.content), strip_05(&k.child("value")?.content))));
        let r_id = strip_05(&idn.content);
        let r_sk = strip_05(&sval.content);
        let s = SignalSession::init_outbound(
            &sess.ident_kp, be_u32(&reg.content), &r_id, be_u32(&sid.content), &r_sk,
            r_pk.as_ref().map(|(id, k)| (*id, k)),
        );
        sig_store::save_session(jid, &s);
        crate::log_dev!("iq", "initialized outbound signal session for {jid}");
    }
}
