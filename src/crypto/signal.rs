use hmac::{Hmac, Mac};
use sha2::Sha256;
use crate::wire::{read_sub, read_tag, read_varint, PbBuf};
pub use super::cbc::{aes_cbc_decrypt, aes_cbc_encrypt, strip_05};
use super::noise::{hkdf_sha256, x25519_dh, Keypair};

type HmacSha256 = Hmac<Sha256>;

#[derive(Clone, Default)]
pub struct Prekey { pub id: u32, pub kp: Keypair }

#[derive(Clone, Default)]
pub struct SignalSession {
    pub root_key: [u8; 32], pub send_chain: [u8; 32], pub recv_chain: [u8; 32],
    pub send_ratchet: Keypair, pub recv_ratchet_pub: [u8; 32], pub has_recv_ratchet: bool,
    pub remote_ident: [u8; 32], pub send_n: u32, pub recv_n: u32, pub prev_n: u32,
    pub pending_pkmsg: bool, pub remote_reg_id: u32, pub remote_skey_id: u32,
    pub remote_prekey_id: u32, pub has_remote_prekey: bool, pub base_pub: [u8; 32],
}

fn chain_step(ck: &mut [u8; 32]) -> ([u8; 32], [u8; 32], [u8; 16]) {
    let mut m1 = <HmacSha256 as Mac>::new_from_slice(ck).unwrap(); m1.update(&[1]);
    let seed: [u8; 32] = m1.finalize().into_bytes().into();
    let mut m2 = <HmacSha256 as Mac>::new_from_slice(ck).unwrap(); m2.update(&[2]);
    ck.copy_from_slice(&m2.finalize().into_bytes());
    let mut okm = [0u8; 80]; hkdf_sha256(&[], &seed, b"WhisperMessageKeys", &mut okm);
    (okm[..32].try_into().unwrap(), okm[32..64].try_into().unwrap(), okm[64..80].try_into().unwrap())
}

fn compute_mac(mk: &[u8; 32], sender: &[u8; 32], recv: &[u8; 32], body: &[u8]) -> [u8; 8] {
    let mut m = <HmacSha256 as Mac>::new_from_slice(mk).unwrap();
    m.update(&[0x05]); m.update(sender); m.update(&[0x05]); m.update(recv); m.update(body);
    m.finalize().into_bytes()[..8].try_into().unwrap()
}

impl SignalSession {
    pub fn init_outbound(our_id: &Keypair, r_reg: u32, r_id: &[u8; 32], r_sid: u32, r_skey: &[u8; 32], r_pk: Option<(u32, &[u8; 32])>) -> Self {
        let (base, send_rat) = (Keypair::generate(), Keypair::generate());
        let mut master = vec![0xFFu8; 32];
        master.extend_from_slice(&x25519_dh(&our_id.priv_k, r_skey)); master.extend_from_slice(&x25519_dh(&base.priv_k, r_id));
        master.extend_from_slice(&x25519_dh(&base.priv_k, r_skey));
        if let Some((_, pk)) = r_pk { master.extend_from_slice(&x25519_dh(&base.priv_k, pk)); }
        let (mut okm, mut rok) = ([0u8; 64], [0u8; 64]);
        hkdf_sha256(&[], &master, b"WhisperText", &mut okm);
        hkdf_sha256(&okm[..32], &x25519_dh(&send_rat.priv_k, r_skey), b"WhisperRatchet", &mut rok);
        Self {
            root_key: rok[..32].try_into().unwrap(), send_chain: rok[32..].try_into().unwrap(), recv_chain: [0; 32],
            send_ratchet: send_rat, recv_ratchet_pub: *r_skey, has_recv_ratchet: true, remote_ident: *r_id,
            send_n: 0, recv_n: 0, prev_n: 0, pending_pkmsg: true, remote_reg_id: r_reg, remote_skey_id: r_sid,
            has_remote_prekey: r_pk.is_some(), remote_prekey_id: r_pk.map_or(0, |(id, _)| id), base_pub: base.pub_k,
        }
    }

    pub fn encrypt(&mut self, our_id: &Keypair, our_reg: u32, pt: &[u8]) -> (Vec<u8>, bool) {
        let (ck, mk, iv) = chain_step(&mut self.send_chain);
        let ct = aes_cbc_encrypt(&ck, &iv, pt);
        let mut rat33 = [0x05u8; 33]; rat33[1..].copy_from_slice(&self.send_ratchet.pub_k);
        let (mut mpb, mut wire) = (PbBuf::new(), PbBuf::new());
        mpb.write_bytes(1, &rat33); mpb.write_u32(2, self.send_n); self.send_n += 1; mpb.write_u32(3, self.prev_n); mpb.write_bytes(4, &ct);
        wire.append(&[0x33]); wire.append(&mpb.0); wire.append(&compute_mac(&mk, &our_id.pub_k, &self.remote_ident, &wire.0));
        if !self.pending_pkmsg { return (wire.0, false); }
        let (mut b33, mut i33) = ([0x05u8; 33], [0x05u8; 33]);
        b33[1..].copy_from_slice(&self.base_pub); i33[1..].copy_from_slice(&our_id.pub_k);
        let (mut pk, mut out) = (PbBuf::new(), PbBuf::new());
        if self.has_remote_prekey { pk.write_u32(1, self.remote_prekey_id); }
        pk.write_bytes(2, &b33); pk.write_bytes(3, &i33); pk.write_bytes(4, &wire.0); pk.write_u32(5, our_reg); pk.write_u32(6, self.remote_skey_id);
        out.append(&[0x33]); out.append(&pk.0); (out.0, true)
    }

    pub fn decrypt_msg(&mut self, our_id: &Keypair, pkt: &[u8]) -> Option<Vec<u8>> {
        if pkt.len() < 10 || (pkt[0] & 0x0F) != 3 { return None; }
        let (body, mac) = (&pkt[..pkt.len() - 8], &pkt[pkt.len() - 8..]);
        let (mut pos, mut rat, mut ctr, mut ct) = (0, None, 0u32, None);
        while pos < body.len() - 1 {
            let (f, w) = read_tag(&body[1..], &mut pos)?;
            if w == 0 { let v = read_varint(&body[1..], &mut pos)? as u32; if f == 2 { ctr = v; } }
            else if w == 2 { let s = read_sub(&body[1..], &mut pos)?; if f == 1 { rat = Some(strip_05(s)); } else if f == 4 { ct = Some(s); } }
            else { return None; }
        }
        let (rat_pub, ct) = (rat?, ct?);
        let mut next = self.clone();
        if !next.has_recv_ratchet || next.recv_ratchet_pub != rat_pub {
            let mut okm = [0u8; 64];
            hkdf_sha256(&next.root_key, &x25519_dh(&next.send_ratchet.priv_k, &rat_pub), b"WhisperRatchet", &mut okm);
            next.root_key.copy_from_slice(&okm[..32]); next.recv_chain.copy_from_slice(&okm[32..]);
            next.recv_ratchet_pub = rat_pub; next.has_recv_ratchet = true; next.recv_n = 0; next.prev_n = next.send_n; next.send_n = 0; next.send_ratchet = Keypair::generate();
            hkdf_sha256(&next.root_key, &x25519_dh(&next.send_ratchet.priv_k, &rat_pub), b"WhisperRatchet", &mut okm);
            next.root_key.copy_from_slice(&okm[..32]); next.send_chain.copy_from_slice(&okm[32..]);
        }
        if ctr < next.recv_n || ctr - next.recv_n > 2000 { return None; }
        let (mut ck, mut mk, mut iv) = ([0; 32], [0; 32], [0; 16]);
        while next.recv_n <= ctr { (ck, mk, iv) = chain_step(&mut next.recv_chain); next.recv_n += 1; }
        if compute_mac(&mk, &next.remote_ident, &our_id.pub_k, body) != mac { return None; }
        next.pending_pkmsg = false; *self = next; aes_cbc_decrypt(&ck, &iv, ct)
    }
}
