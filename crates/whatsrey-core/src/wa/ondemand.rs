use core::ffi::{c_char, c_int, c_void};
use core::ptr;
use std::ffi::CString;
use crate::noise::{free, NoiseCtx};
use crate::signal::encrypt::signal_encrypt;
use crate::signal::WaSignalSession;
use crate::store::session_io::{session_load_adv_acc, session_load_sig, session_save_sig};
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use crate::wire::buf::{pb_buf_append, pb_buf_free, pb_write_bool, pb_write_bytes, pb_write_string, pb_write_u32, pb_write_u64, PbBuf};
use super::events::{wa_make_bin_node, wa_rand_u32, wa_send_node};

#[no_mangle]
pub unsafe extern "C" fn wa_send_history_ondemand(
    noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession,
    chat_jid: *const c_char, oldest_id: *const c_char, oldest_from_me: c_int, oldest_ts: i64,
) {
    if sess.is_null() || (*sess).username == 0 || chat_jid.is_null() || *chat_jid == 0 || oldest_id.is_null() || *oldest_id == 0 { return; }
    let me = CString::new(format!("{}@s.whatsapp.net", (*sess).username)).unwrap_or_default();
    let mut sig = core::mem::zeroed::<WaSignalSession>();
    if session_load_sig(me.as_ptr(), &mut sig) != 0 { return; }

    let (mut req, mut pdo, mut proto, mut msg) = (PbBuf::new(), PbBuf::new(), PbBuf::new(), PbBuf::new());
    let mut rc = pb_write_string(&mut req, 1, chat_jid);
    rc |= pb_write_string(&mut req, 2, oldest_id);
    rc |= pb_write_bool(&mut req, 3, (oldest_from_me != 0) as c_int);
    rc |= pb_write_u32(&mut req, 4, 50);
    rc |= pb_write_u64(&mut req, 5, if oldest_ts > 0 { (oldest_ts as u64) * 1000 } else { 0 });
    rc |= pb_write_u32(&mut pdo, 1, 3);
    rc |= pb_write_bytes(&mut pdo, 4, req.data, req.len);
    rc |= pb_write_u32(&mut proto, 2, 16);
    rc |= pb_write_bytes(&mut proto, 16, pdo.data, pdo.len);
    rc |= pb_write_bytes(&mut msg, 12, proto.data, proto.len);
    let pad = (16 - (msg.len % 16)) as u8;
    let pbuf = [pad; 16];
    rc |= pb_buf_append(&mut msg, pbuf.as_ptr(), pad as usize);
    pb_buf_free(&mut req); pb_buf_free(&mut pdo); pb_buf_free(&mut proto);
    if rc != 0 { pb_buf_free(&mut msg); return; }

    let (mut ct, mut ct_len, mut is_pkmsg) = (ptr::null_mut(), 0usize, 0);
    let enc_rc = signal_encrypt(&mut sig, &(*sess).ident_kp, (*sess).reg_id, msg.data, msg.len, &mut ct, &mut ct_len, &mut is_pkmsg);
    pb_buf_free(&mut msg);
    if enc_rc != 0 { return; }
    session_save_sig(me.as_ptr(), &sig);

    let mid = CString::new(format!("3EB0{:08X}", wa_rand_u32())).unwrap_or_default();
    let stz = wa_node_new(c"message".as_ptr());
    wa_node_set_attr(stz, c"id".as_ptr(), mid.as_ptr()); wa_node_set_attr(stz, c"to".as_ptr(), me.as_ptr());
    wa_node_set_attr(stz, c"type".as_ptr(), c"text".as_ptr()); wa_node_set_attr(stz, c"category".as_ptr(), c"peer".as_ptr());
    let meta = wa_node_new(c"meta".as_ptr()); wa_node_set_attr(meta, c"appdata".as_ptr(), c"default".as_ptr());
    let enc = wa_make_bin_node(c"enc".as_ptr(), ct, ct_len); free(ct as *mut c_void);
    wa_node_set_attr(enc, c"v".as_ptr(), c"2".as_ptr());
    wa_node_set_attr(enc, c"type".as_ptr(), if is_pkmsg != 0 { c"pkmsg".as_ptr() } else { c"msg".as_ptr() });
    wa_node_add_child(stz, meta); wa_node_add_child(stz, enc);
    if is_pkmsg != 0 {
        let mut abuf = [0u8; 1024];
        let alen = session_load_adv_acc(abuf.as_mut_ptr(), 1024);
        if alen > 0 { wa_node_add_child(stz, wa_make_bin_node(c"device-identity".as_ptr(), abuf.as_ptr(), alen)); }
    }
    wa_send_node(noise, ws, stz); wa_node_free(stz);
}
