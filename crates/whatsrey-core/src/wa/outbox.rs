use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::collections::VecDeque;
use std::ffi::CString;
use std::sync::Mutex;
use crate::noise::NoiseCtx;
use crate::signal::WaSignalSession;
use crate::store::chat_contacts::store_mark_read;
use crate::store::chat_state::set_buf;
use crate::store::session_io::session_load_sig;
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use super::chat_ctl::wa_handle_chat_ctl;
use super::devices::wa_md_fetch_devs;
use super::events::{g_wa_pending, wa_send_node};
use super::extras::wa_send_status_text;
use super::group::wa_send_group_text;
use super::group_act::wa_send_group_action;
use super::group_meta::wa_send_group_meta;
use super::lid::{hist_pn_to_lid, hist_resolve_jid};
use super::loop_ev::wa_wake_loop;
use super::media_send::wa_send_media_file;
use super::ondemand::wa_send_history_ondemand;
use super::pair_code::wa_request_pairing_code;
use super::prefetch::wa_prefetch_tick;
use super::rx_presence::wa_send_presence_subscribe;
use super::tx_msg::{wa_resend_encrypted_text, wa_send_encrypted_action, wa_send_encrypted_text};
use super::tx_state::{wa_send_chatstate, wa_send_pp_req, wa_send_read_receipts, wa_send_usync};

struct OutItem { is_media: bool, is_ptt: bool, act: c_int, fme: c_int, jid: String, text: String, fp: String, tid: String }
#[derive(Default)]
struct Outbox { q: VecDeque<OutItem>, lookup: Option<String>, pp: Option<String>, pres: Option<String>, read: Option<String>, cs: Option<(String, c_int)>, pc: Option<String> }
static Q_MU: Mutex<Option<Outbox>> = Mutex::new(None);

fn with_q<F: FnOnce(&mut Outbox)>(f: F) {
    let mut g = Q_MU.lock().unwrap();
    f(g.get_or_insert_with(Outbox::default));
    drop(g); wa_wake_loop();
}
unsafe fn c2s(p: *const c_char) -> String { if p.is_null() { String::new() } else { CStr::from_ptr(p).to_string_lossy().into_owned() } }

#[no_mangle] pub unsafe extern "C" fn wa_on_ui_send(j: *const c_char, t: *const c_char) { with_q(|q| if q.q.len() < 8 { q.q.push_back(OutItem { is_media: false, is_ptt: false, act: 0, fme: 0, jid: c2s(j), text: c2s(t), fp: String::new(), tid: String::new() }); }); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_action(j: *const c_char, act: c_int, tid: *const c_char, fme: c_int, arg: *const c_char) { with_q(|q| if q.q.len() < 8 { q.q.push_back(OutItem { is_media: false, is_ptt: false, act, fme, jid: c2s(j), text: c2s(arg), fp: String::new(), tid: c2s(tid) }); }); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_send_media(j: *const c_char, fp: *const c_char, ptt: c_int, cap: *const c_char) { with_q(|q| if q.q.len() < 8 { q.q.push_back(OutItem { is_media: true, is_ptt: ptt != 0, act: 0, fme: 0, jid: c2s(j), text: c2s(cap), fp: c2s(fp), tid: String::new() }); }); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_lookup(j: *const c_char) { with_q(|q| q.lookup = Some(c2s(j))); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_pp(j: *const c_char) { with_q(|q| q.pp = Some(c2s(j))); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_presence(j: *const c_char) { with_q(|q| q.pres = Some(c2s(j))); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_read(j: *const c_char) { store_mark_read(j); with_q(|q| q.read = Some(c2s(j))); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_pair_code(p: *const c_char) { with_q(|q| q.pc = Some(c2s(p))); }
#[no_mangle] pub unsafe extern "C" fn wa_on_ui_chatstate(j: *const c_char, c: c_int) { with_q(|q| q.cs = Some((c2s(j), c))); }

#[no_mangle]
pub unsafe extern "C" fn wa_process_outbox(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession) {
    let pend = &mut *ptr::addr_of_mut!(g_wa_pending);
    let (lk, pp, pr, rd, cs, pc, it) = {
        let mut g = Q_MU.lock().unwrap();
        let q = g.get_or_insert_with(Outbox::default);
        (q.lookup.take(), q.pp.take(), q.pres.take(), q.read.take(), q.cs.take(), q.pc.take(), if pend.active == 0 { q.q.pop_front() } else { None })
    };
    if let Some(j) = &lk { if let Ok(c) = CString::new(j.as_str()) { if j.contains("@g.us") { wa_send_group_meta(noise, ws, c.as_ptr()); } else { wa_send_usync(noise, ws, c.as_ptr()); } } }
    if let Some(j) = pp { if let Ok(c) = CString::new(j) { wa_send_pp_req(noise, ws, c.as_ptr()); } }
    if let Some(j) = pr { if let Ok(c) = CString::new(j.as_str()) { wa_send_presence_subscribe(noise, ws, c.as_ptr()); if lk.is_none() && j.contains("@s.whatsapp.net") { wa_send_usync(noise, ws, c.as_ptr()); } } }
    if let Some(j) = rd { if let Ok(c) = CString::new(j) { wa_send_read_receipts(noise, ws, c.as_ptr()); } }
    if let Some((j, comp)) = cs { if let Ok(c) = CString::new(j) { wa_send_chatstate(noise, ws, sess, c.as_ptr(), comp); } }
    if let Some(p) = pc { if let Ok(c) = CString::new(p) { wa_request_pairing_code(noise, ws, sess, c.as_ptr()); } }
    wa_prefetch_tick(noise, ws);
    let Some(it) = it else { return; };
    let ci = CString::new(it.jid.as_str()).unwrap_or_default();
    let rj = if it.jid.contains("@lid") { CStr::from_ptr(hist_resolve_jid(ci.as_ptr())).to_str().unwrap_or(&it.jid).to_string() } else { it.jid.clone() };
    let full = if rj.contains('@') { rj } else { format!("{rj}@s.whatsapp.net") };
    let (cj, ct, cfp, ctid) = (CString::new(full.as_str()).unwrap_or_default(), CString::new(it.text.as_str()).unwrap_or_default(), CString::new(it.fp.as_str()).unwrap_or_default(), CString::new(it.tid.as_str()).unwrap_or_default());
    if it.act == 5 { wa_send_history_ondemand(noise, ws, sess, cj.as_ptr(), ctid.as_ptr(), it.fme, it.text.parse().unwrap_or(0)); return; }
    if (6..=10).contains(&it.act) { wa_handle_chat_ctl(noise, ws, cj.as_ptr(), it.act, ctid.as_ptr(), it.fme, ct.as_ptr()); return; }
    if full == "status@broadcast" && !it.is_media && it.act == 0 { wa_send_status_text(noise, ws, sess, ct.as_ptr()); return; }
    if full.contains("@g.us") {
        if it.act > 0 { wa_send_group_action(noise, ws, sess, cj.as_ptr(), it.act, ctid.as_ptr(), it.fme, ct.as_ptr()); }
        else if it.is_media { wa_send_media_file(noise, ws, sess, cj.as_ptr(), ptr::null_mut(), cfp.as_ptr(), it.is_ptt as c_int, ct.as_ptr()); }
        else { wa_send_group_text(noise, ws, sess, cj.as_ptr(), ct.as_ptr()); }
        return;
    }
    let mut sig = core::mem::zeroed::<WaSignalSession>();
    if session_load_sig(cj.as_ptr(), &mut sig) == 0 {
        wa_md_fetch_devs(noise, ws, cj.as_ptr());
        if it.act < 0 { wa_resend_encrypted_text(noise, ws, sess, cj.as_ptr(), &mut sig, ctid.as_ptr(), ct.as_ptr()); }
        else if it.act != 0 { wa_send_encrypted_action(noise, ws, sess, cj.as_ptr(), &mut sig, it.act, ctid.as_ptr(), it.fme, ct.as_ptr()); }
        else if it.is_media { wa_send_media_file(noise, ws, sess, cj.as_ptr(), &mut sig, cfp.as_ptr(), it.is_ptt as c_int, ct.as_ptr()); }
        else { wa_send_encrypted_text(noise, ws, sess, cj.as_ptr(), &mut sig, ct.as_ptr()); }
        return;
    }
    let kjid = { let l = hist_pn_to_lid(cj.as_ptr()); if !l.is_null() { l } else { cj.as_ptr() } };
    pend.active = 1; pend.is_media = it.is_media as c_int; pend.is_ptt = it.is_ptt as c_int;
    set_buf(&mut pend.resend_id, if it.act < 0 { &it.tid } else { "" }); set_buf(&mut pend.jid, &full); set_buf(&mut pend.text, &it.text); set_buf(&mut pend.filepath, &it.fp);
    let (iq, key, usr) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"key".as_ptr()), wa_node_new(c"user".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"encrypt".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"getkey_1".as_ptr());
    wa_node_set_attr(usr, c"jid".as_ptr(), kjid); wa_node_add_child(key, usr); wa_node_add_child(iq, key); wa_send_node(noise, ws, iq); wa_node_free(iq);
}
