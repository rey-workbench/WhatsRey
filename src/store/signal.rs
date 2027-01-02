use crate::crypto::{noise::Keypair, sender_key::SenderKey, signal::{Prekey, SignalSession}};
use super::db::{kv_del, kv_get, kv_put, kv_scan_prefix};

fn norm_addr(addr: &str) -> String { addr.replace(":0@", "@") }

pub fn del_session(addr: &str) { kv_del(&format!("sig:{}", norm_addr(addr))); }

pub fn save_session(addr: &str, s: &SignalSession) {
    let mut b = Vec::with_capacity(283);
    b.extend_from_slice(&s.root_key); b.extend_from_slice(&s.send_chain); b.extend_from_slice(&s.recv_chain);
    b.extend_from_slice(&s.send_ratchet.priv_k); b.extend_from_slice(&s.send_ratchet.pub_k);
    b.extend_from_slice(&s.recv_ratchet_pub); b.push(s.has_recv_ratchet as u8);
    b.extend_from_slice(&s.remote_ident);
    for v in [s.send_n, s.recv_n, s.prev_n, s.remote_reg_id, s.remote_skey_id, s.remote_prekey_id] { b.extend_from_slice(&v.to_be_bytes()); }
    b.push(s.pending_pkmsg as u8); b.push(s.has_remote_prekey as u8); b.extend_from_slice(&s.base_pub);
    kv_put(&format!("sig:{}", norm_addr(addr)), &b);
}

pub fn load_session(addr: &str) -> Option<SignalSession> {
    let b = kv_get(&format!("sig:{}", norm_addr(addr)))?;
    if b.len() != 283 { return None; }
    let u = |o: usize| u32::from_be_bytes(b[o..o + 4].try_into().unwrap());
    Some(SignalSession {
        root_key: b[0..32].try_into().unwrap(), send_chain: b[32..64].try_into().unwrap(), recv_chain: b[64..96].try_into().unwrap(),
        send_ratchet: Keypair { priv_k: b[96..128].try_into().unwrap(), pub_k: b[128..160].try_into().unwrap() },
        recv_ratchet_pub: b[160..192].try_into().unwrap(), has_recv_ratchet: b[192] != 0,
        remote_ident: b[193..225].try_into().unwrap(), send_n: u(225), recv_n: u(229), prev_n: u(233),
        remote_reg_id: u(237), remote_skey_id: u(241), remote_prekey_id: u(245),
        pending_pkmsg: b[249] != 0, has_remote_prekey: b[250] != 0, base_pub: b[251..283].try_into().unwrap(),
    })
}

pub fn ensure_prekeys(count: u32) -> Vec<Prekey> {
    let mut out = Vec::new();
    for (k, v) in kv_scan_prefix("pk:") {
        if v.len() == 64 {
            if let Ok(id) = k[3..].parse::<u32>() {
                out.push(Prekey { id, kp: Keypair { priv_k: v[0..32].try_into().unwrap(), pub_k: v[32..64].try_into().unwrap() } });
            }
        }
    }
    let mut next_id = out.iter().map(|p| p.id).max().unwrap_or(0) + 1;
    while (out.len() as u32) < count {
        let kp = Keypair::generate();
        let mut b = Vec::with_capacity(64);
        b.extend_from_slice(&kp.priv_k); b.extend_from_slice(&kp.pub_k);
        kv_put(&format!("pk:{next_id}"), &b);
        out.push(Prekey { id: next_id, kp });
        next_id += 1;
    }
    out
}

pub fn save_sender_key(gid: &str, sender: &str, sk: &SenderKey) {
    let mut b = Vec::with_capacity(105);
    b.extend_from_slice(&sk.key_id.to_be_bytes()); b.extend_from_slice(&sk.iteration.to_be_bytes());
    b.extend_from_slice(&sk.chain_key); b.extend_from_slice(&sk.sig_priv); b.extend_from_slice(&sk.sig_pub);
    b.push(sk.has_priv as u8);
    kv_put(&format!("sk:{gid}:{sender}"), &b);
}

pub fn load_sender_key(gid: &str, sender: &str) -> Option<SenderKey> {
    let b = kv_get(&format!("sk:{gid}:{sender}"))?;
    if b.len() != 105 { return None; }
    Some(SenderKey {
        key_id: u32::from_be_bytes(b[0..4].try_into().unwrap()),
        iteration: u32::from_be_bytes(b[4..8].try_into().unwrap()),
        chain_key: b[8..40].try_into().unwrap(),
        sig_priv: b[40..72].try_into().unwrap(),
        sig_pub: b[72..104].try_into().unwrap(),
        has_priv: b[104] != 0,
    })
}
