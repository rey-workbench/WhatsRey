use crate::wire::{read_sub, read_tag, read_varint};
use super::noise::{hkdf_sha256, x25519_dh, Keypair};
use super::signal::{strip_05, Prekey, SignalSession};

pub fn decrypt_pkmsg(our_id: &Keypair, our_skey: &Keypair, prekeys: &[Prekey], pkt: &[u8]) -> Option<(SignalSession, Vec<u8>)> {
    if pkt.len() < 2 || (pkt[0] & 0x0F) != 3 { return None; }
    let buf = &pkt[1..];
    let (mut pos, mut pk_id, mut base_pub, mut id_pub, mut inner) = (0, None, [0u8; 32], [0u8; 32], None);
    while pos < buf.len() {
        let (f, w) = read_tag(buf, &mut pos)?;
        if w == 0 { let v = read_varint(buf, &mut pos)? as u32; if f == 1 { pk_id = Some(v); } }
        else if w == 2 {
            let s = read_sub(buf, &mut pos)?;
            match f { 2 => base_pub = strip_05(s), 3 => id_pub = strip_05(s), 4 => inner = Some(s), _ => {} }
        } else { return None; }
    }
    let found_pk = if let Some(id) = pk_id { Some(prekeys.iter().find(|p| p.id == id)?) } else { None };
    let mut master = vec![0xFFu8; 32];
    master.extend_from_slice(&x25519_dh(&our_skey.priv_k, &id_pub));
    master.extend_from_slice(&x25519_dh(&our_id.priv_k, &base_pub));
    master.extend_from_slice(&x25519_dh(&our_skey.priv_k, &base_pub));
    if let Some(pk) = found_pk { master.extend_from_slice(&x25519_dh(&pk.kp.priv_k, &base_pub)); }
    let mut okm = [0u8; 64];
    hkdf_sha256(&[], &master, b"WhisperText", &mut okm);
    let mut sess = SignalSession { root_key: okm[..32].try_into().unwrap(), send_ratchet: our_skey.clone(), remote_ident: id_pub, ..Default::default() };
    let pt = sess.decrypt_msg(our_id, inner?)?;
    Some((sess, pt))
}
