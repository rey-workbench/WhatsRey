use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::NoiseCtx;
use crate::store::chat_actions::store_set_msg_sender;
use crate::store::chat_contacts::{store_get_contact_name, store_update_contact_name, store_upsert_contact};
use crate::store::chat_state::{buf_str, set_buf};
use crate::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;
use super::events::{wa_emit_refresh, wa_send_node};
use super::lid::{hist_lid_add, hist_resolve_jid};

#[repr(C)] #[derive(Clone, Copy)]
pub struct WaGrpCache { pub gid: [c_char; 128], pub members: [[c_char; 96]; 256], pub count: usize, pub summary: [c_char; 256] }

static mut G_GRPS: [WaGrpCache; 16] = [WaGrpCache { gid: [0; 128], members: [[0; 96]; 256], count: 0, summary: [0; 256] }; 16];

#[no_mangle]
pub unsafe extern "C" fn wa_group_find(gid: *const c_char) -> *mut WaGrpCache {
    let g = CStr::from_ptr(gid).to_str().unwrap_or("");
    let grps = &mut *ptr::addr_of_mut!(G_GRPS);
    if let Some(i) = grps.iter().position(|x| buf_str(&x.gid) == g) { return &mut grps[i]; }
    if let Some(i) = grps.iter().position(|x| x.gid[0] == 0) { set_buf(&mut grps[i].gid, g); return &mut grps[i]; }
    &mut grps[0]
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_group_meta(noise: *mut NoiseCtx, ws: *mut c_void, group_jid: *const c_char) {
    if group_jid.is_null() { return; }
    let g = CStr::from_ptr(group_jid).to_str().unwrap_or("");
    if !g.contains("@g.us") { return; }
    let id = CString::new(format!("gmeta_{g}")).unwrap_or_default();
    let (iq, q) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"query".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), group_jid); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:g2".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), id.as_ptr());
    wa_node_set_attr(q, c"request".as_ptr(), c"interactive".as_ptr());
    wa_node_add_child(iq, q); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_group_meta_iq(node: *const WaNode) {
    let g = wa_node_find_child(node, c"group".as_ptr());
    if g.is_null() {
        let iq_id = wa_node_get_attr(node, c"id".as_ptr());
        if !iq_id.is_null() { if let Some(rest) = CStr::from_ptr(iq_id).to_str().unwrap_or("").strip_prefix("gmeta_") {
            if !rest.is_empty() { let (nm, cr) = (CString::new(rest.split('@').next().unwrap_or(rest)).unwrap_or_default(), CString::new(rest).unwrap_or_default()); store_upsert_contact(cr.as_ptr(), nm.as_ptr()); wa_emit_refresh(); }
        }}
        return;
    }
    let (id, subj) = (wa_node_get_attr(g, c"id".as_ptr()), wa_node_get_attr(g, c"subject".as_ptr()));
    if id.is_null() { return; }
    let ids = CStr::from_ptr(id).to_str().unwrap_or("");
    let gid = CString::new(if ids.contains('@') { ids.to_string() } else { format!("{ids}@g.us") }).unwrap_or_default();
    if !subj.is_null() && *subj != 0 { store_upsert_contact(gid.as_ptr(), ptr::null()); store_update_contact_name(gid.as_ptr(), subj); }
    let gc = &mut *wa_group_find(gid.as_ptr()); gc.count = 0; let mut sum = String::new();
    for i in 0..(*g).child_count {
        let c = *(*g).children.add(i); if CStr::from_ptr((*c).tag) != c"participant" { continue; }
        let (pj, pn) = (wa_node_get_attr(c, c"jid".as_ptr()), wa_node_get_attr(c, c"phone_number".as_ptr()));
        if !pj.is_null() && !pn.is_null() && *pj != 0 && *pn != 0 { hist_lid_add(pj, pn); }
        if !pj.is_null() && *pj != 0 && gc.count < 256 { set_buf(&mut gc.members[gc.count], CStr::from_ptr(pj).to_str().unwrap_or("")); gc.count += 1; }
        let src = if !pn.is_null() && *pn != 0 { pn } else if !pj.is_null() { hist_resolve_jid(pj) } else { ptr::null() };
        if !src.is_null() && *src != 0 && sum.len() < 200 {
            let mut nm = [0 as c_char; 64];
            let label = if store_get_contact_name(src, nm.as_mut_ptr(), 64) == 0 { buf_str(&nm).to_string() } else {
                let s = CStr::from_ptr(src).to_str().unwrap_or(""); if s.contains("@lid") { continue; }
                let u = s.split('@').next().unwrap_or(s);
                if u.len() >= 10 && u.starts_with("62") { format!("+62 {}-{}-{}", &u[2..5], &u[5..9], &u[9..]) } else { format!("+{u}") }
            };
            if !sum.is_empty() { sum.push_str(", "); } sum.push_str(&label);
        }
    }
    set_buf(&mut gc.summary, &sum); wa_emit_refresh();
}

#[no_mangle]
pub unsafe extern "C" fn wa_group_get_members(gid: *const c_char, out: *mut c_char, cap: usize) {
    if out.is_null() || cap == 0 { return; } *out = 0; if gid.is_null() { return; }
    let g = CStr::from_ptr(gid).to_str().unwrap_or("");
    if let Some(x) = (*ptr::addr_of!(G_GRPS)).iter().find(|x| buf_str(&x.gid) == g) { set_buf(core::slice::from_raw_parts_mut(out, cap), buf_str(&x.summary)); }
}

#[no_mangle]
pub unsafe extern "C" fn wa_set_group_sender(target: *const c_char, mid: *const c_char, sender: *const c_char, notify: *const c_char, from_me: c_int) {
    if from_me != 0 || target.is_null() || !CStr::from_ptr(target).to_str().unwrap_or("").contains("@g.us") { return; }
    let (s, n) = (if sender.is_null() { "" } else { CStr::from_ptr(sender).to_str().unwrap_or("") }, if notify.is_null() { "" } else { CStr::from_ptr(notify).to_str().unwrap_or("") });
    if s.is_empty() && n.is_empty() { return; }
    let rj = if !s.is_empty() { CStr::from_ptr(hist_resolve_jid(sender)).to_str().unwrap_or("") } else { "" };
    let num = if !rj.is_empty() && !rj.contains("@lid") { rj.split(':').next().unwrap_or(rj).split('@').next().unwrap_or("") } else { "" };
    let mut cn = [0 as c_char; 64];
    let has_cn = (!rj.is_empty() && CString::new(rj).ok().map_or(false, |c| store_get_contact_name(c.as_ptr(), cn.as_mut_ptr(), 64) == 0))
        || (!s.is_empty() && s != rj && store_get_contact_name(sender, cn.as_mut_ptr(), 64) == 0);
    let cns = buf_str(&cn);
    let disp = if has_cn && !cns.starts_with('~') { cns.to_string() }
    else if let Some(pn) = if has_cn { cns.strip_prefix('~') } else if !n.is_empty() { Some(n.strip_prefix('~').unwrap_or(n)) } else { None } {
        if !num.is_empty() { format!("~ {pn}  +{num}") } else { format!("~ {pn}") }
    } else if !num.is_empty() { num.to_string() } else if !rj.is_empty() { rj.to_string() } else { s.to_string() };
    if let Ok(cd) = CString::new(disp) { store_set_msg_sender(mid, cd.as_ptr()); }
}
