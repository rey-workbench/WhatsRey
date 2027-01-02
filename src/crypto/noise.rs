use aes_gcm::{aead::{Aead, Payload}, Aes256Gcm, KeyInit, Nonce};
use hkdf::Hkdf;
use rand::RngCore;
use sha2::{Digest, Sha256};
use x25519_dalek::{PublicKey, StaticSecret};
use zeroize::Zeroize;

pub const WA_MAGIC: [u8; 4] = [b'W', b'A', 6, 3];

#[derive(Clone, Default)]
pub struct Keypair { pub priv_k: [u8; 32], pub pub_k: [u8; 32] }

impl Drop for Keypair { fn drop(&mut self) { self.priv_k.zeroize(); } }

impl Keypair {
    pub fn generate() -> Self {
        let mut priv_k = [0u8; 32];
        rand::thread_rng().fill_bytes(&mut priv_k);
        let pub_k = PublicKey::from(&StaticSecret::from(priv_k)).to_bytes();
        Self { priv_k, pub_k }
    }
}

pub fn x25519_dh(priv_k: &[u8; 32], pub_k: &[u8; 32]) -> [u8; 32] {
    StaticSecret::from(*priv_k).diffie_hellman(&PublicKey::from(*pub_k)).to_bytes()
}

pub fn hkdf_sha256(salt: &[u8], ikm: &[u8], info: &[u8], out: &mut [u8]) -> bool {
    let z = [0u8; 32];
    let s = if salt.is_empty() { &z[..] } else { salt };
    Hkdf::<Sha256>::new(Some(s), ikm).expand(info, out).is_ok()
}

fn make_iv(ctr: u64) -> [u8; 12] {
    let mut iv = [0u8; 12];
    iv[4..12].copy_from_slice(&ctr.to_be_bytes());
    iv
}

pub fn aes_gcm_encrypt(key: &[u8; 32], ctr: u64, aad: &[u8], pt: &[u8]) -> Option<Vec<u8>> {
    let iv = make_iv(ctr);
    Aes256Gcm::new_from_slice(key).ok()?.encrypt(Nonce::from_slice(&iv), Payload { msg: pt, aad }).ok()
}

pub fn aes_gcm_decrypt(key: &[u8; 32], ctr: u64, aad: &[u8], ct: &[u8]) -> Option<Vec<u8>> {
    let iv = make_iv(ctr);
    Aes256Gcm::new_from_slice(key).ok()?.decrypt(Nonce::from_slice(&iv), Payload { msg: ct, aad }).ok()
}

pub struct NoiseCtx {
    pub hash: [u8; 32], pub salt: [u8; 32], pub enc_key: [u8; 32], pub dec_key: [u8; 32],
    pub write_ctr: u64, pub read_ctr: u64, pub in_buf: Vec<u8>,
}

impl Drop for NoiseCtx {
    fn drop(&mut self) { self.salt.zeroize(); self.enc_key.zeroize(); self.dec_key.zeroize(); }
}

impl NoiseCtx {
    pub fn new() -> Self {
        let mut h = [0u8; 32];
        let proto = b"Noise_XX_25519_AESGCM_SHA256";
        h[..proto.len()].copy_from_slice(proto);
        let mut c = Self { hash: h, salt: h, enc_key: h, dec_key: h, write_ctr: 0, read_ctr: 0, in_buf: Vec::new() };
        c.authenticate(&WA_MAGIC);
        c
    }
    pub fn authenticate(&mut self, data: &[u8]) {
        let mut d = Sha256::new(); d.update(self.hash); d.update(data);
        self.hash.copy_from_slice(&d.finalize());
    }
    pub fn mix_key(&mut self, ikm: &[u8]) {
        let mut okm = [0u8; 64];
        hkdf_sha256(&self.salt, ikm, b"", &mut okm);
        self.salt.copy_from_slice(&okm[..32]);
        self.enc_key.copy_from_slice(&okm[32..]);
        self.dec_key.copy_from_slice(&okm[32..]);
        self.write_ctr = 0; self.read_ctr = 0;
    }
    pub fn encrypt_and_hash(&mut self, pt: &[u8]) -> Option<Vec<u8>> {
        let ctr = self.write_ctr; self.write_ctr += 1; self.read_ctr = self.write_ctr;
        let ct = aes_gcm_encrypt(&self.enc_key, ctr, &self.hash, pt)?;
        self.authenticate(&ct); Some(ct)
    }
    pub fn decrypt_and_hash(&mut self, ct: &[u8]) -> Option<Vec<u8>> {
        let ctr = self.read_ctr; self.read_ctr += 1; self.write_ctr = self.read_ctr;
        let pt = aes_gcm_decrypt(&self.dec_key, ctr, &self.hash, ct)?;
        self.authenticate(ct); Some(pt)
    }
    pub fn finish_init(&mut self) {
        let mut okm = [0u8; 64];
        hkdf_sha256(&self.salt, b"", b"", &mut okm);
        self.enc_key.copy_from_slice(&okm[..32]);
        self.dec_key.copy_from_slice(&okm[32..]);
        self.write_ctr = 0; self.read_ctr = 0;
    }
}
