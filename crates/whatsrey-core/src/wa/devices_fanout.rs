use core::ffi::{c_char, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::free;
use crate::signal::encrypt::signal_encrypt;
use crate::signal::WaSignalSession;
use crate::store::chat_state::buf_str;
use crate::store::session_io::{session_load_sig, session_save_sig};
use crate::store::WaSession;
use crate::wabinary::node::wa_node_add_child;
use crate::wabinary::WaNode;
use crate::wire::buf::{pb_buf_append, pb_buf_free, pb_write_bytes, pb_write_string, PbBuf};
use super::devices::wa_md_get_devices;
use super::events::wa_make_enc_to_node;
use super::lid::hist_pn_to_lid;

#[no_mangle]
pub unsafe extern "C" fn wa_md_append_fanout(parts: *mut WaNode, sess: *const WaSession, to_jid: *const c_char, pt: *const u8, pt_len: usize) {
    let is_lid = !hist_pn_to_lid(to_jid).is_null() || CStr::from_ptr(to_jid).to_str().unwrap_or("").contains("@lid");
    if (*sess).username != 0 && pt_len > 0 {
        let me = CString::new(format!("{}@s.whatsapp.net", (*sess).username)).unwrap_or_default();
        let me_wire = if is_lid { hist_pn_to_lid(me.as_ptr()) } else { me.as_ptr() };
        let mut msig = core::mem::zeroed::<WaSignalSession>();
        if !me_wire.is_null() && CStr::from_ptr(me.as_ptr()) != CStr::from_ptr(to_jid)
            && (session_load_sig(me_wire, &mut msig) == 0 || session_load_sig(me.as_ptr(), &mut msig) == 0)
        {
            let pad = *pt.add(pt_len - 1) as usize;
            let raw_len = if (1..=16).contains(&pad) && pad <= pt_len { pt_len - pad } else { pt_len };
            let (mut dsm, mut wrap, p1, mut ct, mut cl, mut pk) = (PbBuf::new(), PbBuf::new(), 1u8, ptr::null_mut(), 0usize, 0);
            pb_write_string(&mut dsm, 1, to_jid); pb_write_bytes(&mut dsm, 2, pt, raw_len);
            pb_write_bytes(&mut wrap, 31, dsm.data, dsm.len); pb_buf_append(&mut wrap, &p1, 1);
            if signal_encrypt(&mut msig, &(*sess).ident_kp, (*sess).reg_id, wrap.data, wrap.len, &mut ct, &mut cl, &mut pk) == 0 {
                session_save_sig(me_wire, &msig); wa_node_add_child(parts, wa_make_enc_to_node(me_wire, ct, cl, pk)); free(ct as *mut c_void);
            }
            pb_buf_free(&mut dsm); pb_buf_free(&mut wrap);
        }
    }
    let mut devs = [[0 as c_char; 96]; 8];
    let dn = wa_md_get_devices(to_jid, devs.as_mut_ptr(), 8);
    for i in 0..dn {
        if is_lid != buf_str(&devs[i]).contains("@lid") { continue; }
        let (mut dsig, mut dct, mut dcl, mut dpk) = (core::mem::zeroed::<WaSignalSession>(), ptr::null_mut(), 0usize, 0);
        if session_load_sig(devs[i].as_ptr(), &mut dsig) == 0 && signal_encrypt(&mut dsig, &(*sess).ident_kp, (*sess).reg_id, pt, pt_len, &mut dct, &mut dcl, &mut dpk) == 0 {
            session_save_sig(devs[i].as_ptr(), &dsig); wa_node_add_child(parts, wa_make_enc_to_node(devs[i].as_ptr(), dct, dcl, dpk)); free(dct as *mut c_void);
        }
    }
}
