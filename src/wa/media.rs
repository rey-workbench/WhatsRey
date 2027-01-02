use crate::crypto::media;
use crate::net::http;

pub fn download_and_decrypt(host: &str, path: &str, media_key: &[u8; 32], info: &[u8]) -> Option<Vec<u8>> {
    let enc = http::get(host, 443, path)?;
    media::decrypt_media(&enc, media_key, info)
}

pub fn encrypt_and_upload(host: &str, path: &str, plain: &[u8], info: &[u8]) -> Option<media::MediaEnc> {
    let enc = media::encrypt_media(plain, info);
    let _ = http::post(host, 443, path, &enc.enc_data)?;
    Some(enc)
}
