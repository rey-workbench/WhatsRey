use hmac::{Hmac, Mac};
use rand::RngCore;
use sha2::{Digest, Sha256};
use super::noise::hkdf_sha256;
use super::signal::{aes_cbc_decrypt, aes_cbc_encrypt};

type HmacSha256 = Hmac<Sha256>;

pub struct MediaEnc {
    pub media_key: [u8; 32], pub file_sha256: [u8; 32], pub file_enc_sha256: [u8; 32],
    pub enc_data: Vec<u8>, pub plain_len: usize,
}

pub fn encrypt_media(plain: &[u8], info: &[u8]) -> MediaEnc {
    let mut media_key = [0u8; 32];
    rand::thread_rng().fill_bytes(&mut media_key);
    let file_sha256: [u8; 32] = Sha256::digest(plain).into();
    let mut okm = [0u8; 112];
    hkdf_sha256(&[], &media_key, info, &mut okm);
    let (iv, ck, mk) = (&okm[..16], &okm[16..48], &okm[48..80]);
    let mut ct = aes_cbc_encrypt(ck.try_into().unwrap(), iv.try_into().unwrap(), plain);
    let mut m = <HmacSha256 as Mac>::new_from_slice(mk).unwrap();
    m.update(iv); m.update(&ct);
    ct.extend_from_slice(&m.finalize().into_bytes()[..10]);
    let file_enc_sha256: [u8; 32] = Sha256::digest(&ct).into();
    MediaEnc { media_key, file_sha256, file_enc_sha256, enc_data: ct, plain_len: plain.len() }
}

pub fn decrypt_media(enc: &[u8], media_key: &[u8; 32], info: &[u8]) -> Option<Vec<u8>> {
    if enc.len() <= 10 { return None; }
    let mut okm = [0u8; 112];
    hkdf_sha256(&[], media_key, info, &mut okm);
    let (iv, ck, mk) = (&okm[..16], &okm[16..48], &okm[48..80]);
    let (ct, tag) = (&enc[..enc.len() - 10], &enc[enc.len() - 10..]);
    let mut m = <HmacSha256 as Mac>::new_from_slice(mk).ok()?;
    m.update(iv); m.update(ct);
    if &m.finalize().into_bytes()[..10] != tag { return None; }
    aes_cbc_decrypt(ck.try_into().unwrap(), iv.try_into().unwrap(), ct)
}
