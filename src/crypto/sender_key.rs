use hmac::{Hmac, Mac};
use rand::RngCore;
use sha2::Sha256;
use crate::wire::{read_str, read_sub, read_tag, read_varint, skip_field, PbBuf};
use super::noise::{hkdf_sha256, Keypair};
use super::signal::{aes_cbc_decrypt, aes_cbc_encrypt, strip_05};
use super::xeddsa;

type HmacSha256 = Hmac<Sha256>;

#[derive(Clone, Default)]
pub struct SenderKey {
    pub key_id: u32, pub iteration: u32, pub chain_key: [u8; 32],
    pub sig_pub: [u8; 32], pub sig_priv: [u8; 32], pub has_priv: bool,
}

fn sk_step(ck: &mut [u8; 32]) -> ([u8; 16], [u8; 32]) {
    let mut m1 = <HmacSha256 as Mac>::new_from_slice(ck).unwrap(); m1.update(&[1]);
    let seed: [u8; 32] = m1.finalize().into_bytes().into();
    let mut m2 = <HmacSha256 as Mac>::new_from_slice(ck).unwrap(); m2.update(&[2]);
    ck.copy_from_slice(&m2.finalize().into_bytes());
    let mut okm = [0u8; 48];
    hkdf_sha256(&[], &seed, b"WhisperGroup", &mut okm);
    (okm[..16].try_into().unwrap(), okm[16..48].try_into().unwrap())
}

impl SenderKey {
    pub fn generate() -> Self {
        let (mut rng, mut ck, kp) = (rand::thread_rng(), [0u8; 32], Keypair::generate()); rng.fill_bytes(&mut ck);
        Self { key_id: rng.next_u32() & 0x7FFF_FFFF, iteration: 0, chain_key: ck, sig_pub: kp.pub_k, sig_priv: kp.priv_k, has_priv: true }
    }

    pub fn encode_dist(&self, group_id: &str) -> Vec<u8> {
        let (mut ax, mut wr, mut msg) = (PbBuf::new(), PbBuf::new(), PbBuf::new());
        let mut p33 = [0x05u8; 33]; p33[1..].copy_from_slice(&self.sig_pub);
        ax.append(&[0x33]); ax.write_u32(1, self.key_id); ax.write_u32(2, self.iteration);
        ax.write_bytes(3, &self.chain_key); ax.write_bytes(4, &p33);
        wr.write_str(1, group_id); wr.write_bytes(2, &ax.0);
        msg.write_bytes(2, &wr.0); msg.append(&[0x01]);
        msg.0
    }

    pub fn encrypt(&mut self, pt: &[u8]) -> Option<Vec<u8>> {
        if !self.has_priv { return None; }
        let (iv, key) = sk_step(&mut self.chain_key);
        let aes = aes_cbc_encrypt(&key, &iv, pt);
        let mut b = PbBuf::new();
        b.append(&[0x33]); b.write_u32(1, self.key_id); b.write_u32(2, self.iteration); self.iteration += 1;
        b.write_bytes(3, &aes);
        let sig = xeddsa::sign(&self.sig_priv, &b.0);
        b.append(&sig);
        Some(b.0)
    }

    pub fn decrypt(&mut self, ct: &[u8]) -> Option<Vec<u8>> {
        if ct.len() < 66 || ct[0] != 0x33 { return None; }
        let (mut pos, mut iter, mut enc) = (1, 0u32, None);
        let body = &ct[..ct.len() - 64];
        while pos < body.len() {
            let (f, w) = read_tag(body, &mut pos)?;
            if w == 0 && f == 2 { iter = read_varint(body, &mut pos)? as u32; }
            else if w == 2 && f == 3 { enc = Some(read_sub(body, &mut pos)?); }
            else if !skip_field(body, &mut pos, w) { return None; }
        }
        if iter < self.iteration || iter - self.iteration > 2000 { return None; }
        let (mut iv, mut key) = ([0; 16], [0; 32]);
        while self.iteration <= iter { (iv, key) = sk_step(&mut self.chain_key); self.iteration += 1; }
        aes_cbc_decrypt(&key, &iv, enc?)
    }
}

pub fn parse_dist(pb: &[u8]) -> Option<(String, SenderKey)> {
    let mut pos = 0;
    while pos < pb.len() {
        let (f, w) = read_tag(pb, &mut pos)?;
        if f == 2 && w == 2 {
            let s = read_sub(pb, &mut pos)?;
            let (mut sp, mut gid, mut sk) = (0, String::new(), SenderKey::default());
            while sp < s.len() {
                let (sf, sw) = read_tag(s, &mut sp)?;
                if sf == 1 && sw == 2 { gid = read_str(s, &mut sp)?; }
                else if sf == 2 && sw == 2 {
                    let ax = read_sub(s, &mut sp)?;
                    if ax.len() < 2 || ax[0] != 0x33 { return None; }
                    let mut ap = 1;
                    while ap < ax.len() {
                        let (af, aw) = read_tag(ax, &mut ap)?;
                        if aw == 0 && af == 1 { sk.key_id = read_varint(ax, &mut ap)? as u32; }
                        else if aw == 0 && af == 2 { sk.iteration = read_varint(ax, &mut ap)? as u32; }
                        else if aw == 2 && af == 3 { let b = read_sub(ax, &mut ap)?; if b.len() == 32 { sk.chain_key.copy_from_slice(b); } }
                        else if aw == 2 && af == 4 { sk.sig_pub = strip_05(read_sub(ax, &mut ap)?); }
                        else if !skip_field(ax, &mut ap, aw) { return None; }
                    }
                    return Some((gid, sk));
                } else if !skip_field(s, &mut sp, sw) { break; }
            }
        } else if !skip_field(pb, &mut pos, w) { break; }
    }
    None
}
