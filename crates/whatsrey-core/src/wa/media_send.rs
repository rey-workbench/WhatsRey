use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use std::fs;
use crate::noise::{free, NoiseCtx};
use crate::signal::encrypt::signal_encrypt;
use crate::signal::media_enc::signal_encrypt_media;
use crate::signal::media_pb::signal_encode_media_msg;
use crate::signal::sender_key::{signal_sk_encrypt, signal_sk_keygen};
use crate::signal::{WaMediaEnc, WaSenderKey, WaSignalSession};
use crate::store::chat_actions::store_set_msg_extra;
use crate::store::chat_messages::store_add_message_ex;
use crate::store::session_io::{session_load_adv_acc, session_load_sk, session_save_sig, session_save_sk};
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use super::devices_fanout::wa_md_append_fanout;
use super::events::{wa_emit_refresh, wa_make_bin_node, wa_rand_u32, wa_send_node};
use super::lid::hist_pn_to_lid;
use super::media_conn::wa_media_upload;

fn detect_meta(path: &str, force_ptt: bool) -> (c_int, &'static CStr) {
    if force_ptt { return (3, c"audio/ogg; codecs=opus"); }
    let ext = path.rsplit('.').next().unwrap_or("").to_ascii_lowercase();
    match ext.as_str() {
        "jpg" | "jpeg" => (0, c"image/jpeg"), "png" => (0, c"image/png"), "webp" => (0, c"image/webp"), "gif" => (0, c"image/gif"),
        "mp3" => (2, c"audio/mpeg"), "ogg" | "opus" => (2, c"audio/ogg; codecs=opus"), "wav" => (2, c"audio/wav"), "m4a" => (2, c"audio/mp4"),
        "mp4" => (4, c"video/mp4"), "webm" => (4, c"video/webm"), "pdf" => (1, c"application/pdf"), _ => (1, c"application/octet-stream"),
    }
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_media_file(
    noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession,
    to_jid: *const c_char, sig: *mut WaSignalSession, filepath: *const c_char, force_ptt: c_int, caption: *const c_char,
) {
    const HKDF: [&CStr; 5] = [c"WhatsApp Image Keys", c"WhatsApp Document Keys", c"WhatsApp Audio Keys", c"WhatsApp Audio Keys", c"WhatsApp Video Keys"];
    const MTAG: [&CStr; 5] = [c"image", c"document", c"audio", c"ptt", c"video"];
    const LBL: [&str; 5] = ["[Gambar]", "[Dokumen]", "[Audio]", "[Voice Note]", "[Video]"];
    if filepath.is_null() { return; }
    let fp = CStr::from_ptr(filepath).to_str().unwrap_or("");
    let Ok(plain) = fs::read(fp) else { return; };
    if plain.is_empty() || plain.len() > 16 * 1024 * 1024 { return; }
    let (mtype, mime) = detect_meta(fp, force_ptt != 0);
    let mut enc = core::mem::zeroed::<WaMediaEnc>();
    if signal_encrypt_media(plain.as_ptr(), plain.len(), HKDF[mtype as usize].as_ptr(), &mut enc) != 0 { return; }
    let (mut url, mut dpath) = ([0 as c_char; 1024], [0 as c_char; 512]);
    if wa_media_upload(mtype, &enc, url.as_mut_ptr(), 1024, dpath.as_mut_ptr(), 512) != 0 { free(enc.enc_data as *mut c_void); return; }

    let base = fp.rsplit('/').next().unwrap_or(fp);
    let cbase = CString::new(base).unwrap_or_default();
    let (mut pt, mut pt_len, mut ct, mut ct_len, mut is_pk) = (ptr::null_mut(), 0usize, ptr::null_mut(), 0usize, 0);
    let rc = signal_encode_media_msg(mtype, url.as_ptr(), dpath.as_ptr(), mime.as_ptr(), cbase.as_ptr(), caption, 3, &enc, &mut pt, &mut pt_len);
    free(enc.enc_data as *mut c_void);
    if rc != 0 { free(pt as *mut c_void); return; }

    let mid = CString::new(format!("3EB0{:08X}", wa_rand_u32())).unwrap_or_default();
    let wire_to = if !sig.is_null() { let l = hist_pn_to_lid(to_jid); if !l.is_null() { l } else { to_jid } } else { to_jid };
    let msg = wa_node_new(c"message".as_ptr());
    wa_node_set_attr(msg, c"id".as_ptr(), mid.as_ptr()); wa_node_set_attr(msg, c"to".as_ptr(), wire_to); wa_node_set_attr(msg, c"type".as_ptr(), c"media".as_ptr());
    if sig.is_null() {
        let mut sk = core::mem::zeroed::<WaSenderKey>();
        if (session_load_sk(to_jid, c"me".as_ptr(), &mut sk) != 0 && signal_sk_keygen(&mut sk) != 0)
            || signal_sk_encrypt(&mut sk, pt, pt_len, &mut ct, &mut ct_len) != 0 { free(pt as *mut c_void); wa_node_free(msg); return; }
        session_save_sk(to_jid, c"me".as_ptr(), &sk); free(pt as *mut c_void);
        let en = wa_make_bin_node(c"enc".as_ptr(), ct, ct_len); free(ct as *mut c_void);
        wa_node_set_attr(en, c"v".as_ptr(), c"2".as_ptr()); wa_node_set_attr(en, c"type".as_ptr(), c"skmsg".as_ptr()); wa_node_set_attr(en, c"mediatype".as_ptr(), MTAG[mtype as usize].as_ptr());
        wa_node_add_child(msg, en);
    } else {
        if signal_encrypt(sig, &(*sess).ident_kp, (*sess).reg_id, pt, pt_len, &mut ct, &mut ct_len, &mut is_pk) != 0 { free(pt as *mut c_void); wa_node_free(msg); return; }
        session_save_sig(to_jid, sig);
        let (parts, to_n, en) = (wa_node_new(c"participants".as_ptr()), wa_node_new(c"to".as_ptr()), wa_make_bin_node(c"enc".as_ptr(), ct, ct_len)); free(ct as *mut c_void);
        wa_node_set_attr(to_n, c"jid".as_ptr(), wire_to); wa_node_set_attr(en, c"v".as_ptr(), c"2".as_ptr());
        wa_node_set_attr(en, c"type".as_ptr(), if is_pk != 0 { c"pkmsg".as_ptr() } else { c"msg".as_ptr() }); wa_node_set_attr(en, c"mediatype".as_ptr(), MTAG[mtype as usize].as_ptr());
        wa_node_add_child(to_n, en); wa_node_add_child(parts, to_n); wa_md_append_fanout(parts, sess, to_jid, pt, pt_len); free(pt as *mut c_void); wa_node_add_child(msg, parts);
        for i in 0..(*parts).child_count {
            if is_pk != 0 { break; }
            let et = wa_node_get_attr(wa_node_find_child(*(*parts).children.add(i), c"enc".as_ptr()), c"type".as_ptr());
            if !et.is_null() && CStr::from_ptr(et) == c"pkmsg" { is_pk = 1; }
        }
        if is_pk != 0 {
            let mut abuf = [0u8; 1024]; let alen = session_load_adv_acc(abuf.as_mut_ptr(), 1024);
            if alen > 0 { wa_node_add_child(msg, wa_make_bin_node(c"device-identity".as_ptr(), abuf.as_ptr(), alen)); }
        }
    }
    wa_send_node(noise, ws, msg); wa_node_free(msg);
    let cap_s = if caption.is_null() { "" } else { CStr::from_ptr(caption).to_str().unwrap_or("") };
    let prev = if mtype == 3 { LBL[3].to_string() }
    else if mtype == 1 {
        let ext = base.rsplit('.').next().filter(|&e| e != base).unwrap_or("FILE").to_ascii_uppercase();
        format!("[Dokumen] {base} | {ext} · {} kB", (plain.len() + 1023) / 1024)
    } else { format!("{} {}", LBL[mtype as usize], if !cap_s.is_empty() { cap_s } else { base }) };
    if let Ok(cp) = CString::new(prev) { store_add_message_ex(to_jid, mid.as_ptr(), 1, 0, 1, cp.as_ptr()); }
    store_set_msg_extra(mid.as_ptr(), filepath, ptr::null()); wa_emit_refresh();
}
