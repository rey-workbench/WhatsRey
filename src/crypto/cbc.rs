use aes::Aes256;
use cbc::{cipher::{block_padding::Pkcs7, BlockDecryptMut, BlockEncryptMut, KeyIvInit}, Decryptor, Encryptor};

pub fn strip_05(inp: &[u8]) -> [u8; 32] {
    let mut out = [0u8; 32];
    if inp.len() == 33 && inp[0] == 0x05 { out.copy_from_slice(&inp[1..]); }
    else if inp.len() >= 32 { out.copy_from_slice(&inp[..32]); }
    out
}

pub fn aes_cbc_encrypt(key: &[u8; 32], iv: &[u8; 16], pt: &[u8]) -> Vec<u8> {
    let mut buf = vec![0u8; pt.len() + 16];
    buf[..pt.len()].copy_from_slice(pt);
    let n = Encryptor::<Aes256>::new(key.into(), iv.into()).encrypt_padded_mut::<Pkcs7>(&mut buf, pt.len()).unwrap().len();
    buf.truncate(n); buf
}

pub fn aes_cbc_decrypt(key: &[u8; 32], iv: &[u8; 16], ct: &[u8]) -> Option<Vec<u8>> {
    let mut buf = ct.to_vec();
    let pt = Decryptor::<Aes256>::new(key.into(), iv.into()).decrypt_padded_mut::<Pkcs7>(&mut buf).ok()?;
    Some(pt.to_vec())
}
