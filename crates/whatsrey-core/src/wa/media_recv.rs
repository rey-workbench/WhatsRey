use core::ffi::{c_char, c_void, CStr};
use core::ptr;
use std::collections::VecDeque;
use std::ffi::CString;
use std::process::{Command, Stdio};
use std::sync::Mutex;
use crate::net::http::tls_http_get;
use crate::noise::free;
use crate::signal::cbc::signal_decrypt_media;
use crate::signal::WaMediaDesc;
use crate::store::chat_actions::store_set_msg_extra;
use crate::store::chat_state::{buf_str, store_jid_path, store_write_atomic};
use crate::store::lmdb::kv_get;
use super::events::wa_emit_refresh;

struct DlJob { msg_id: String, desc: WaMediaDesc }
unsafe impl Send for DlJob {}
struct DlQueue { q: VecDeque<DlJob>, active: usize }
static DL_MU: Mutex<DlQueue> = Mutex::new(DlQueue { q: VecDeque::new(), active: 0 });

unsafe fn run_dl_job(job: &DlJob) {
    const HKDF: [&CStr; 7] = [
        c"WhatsApp Image Keys", c"WhatsApp Document Keys", c"WhatsApp Audio Keys",
        c"WhatsApp Audio Keys", c"WhatsApp Video Keys", c"WhatsApp Image Keys", c"WhatsApp Video Keys",
    ];
    const EXTS: [&str; 7] = [".jpg", ".bin", ".ogg", ".ogg", ".mp4", ".webp", ".mp4"];
    let (mut enc, mut elen, mut dec, mut dlen) = (ptr::null_mut(), 0usize, ptr::null_mut(), 0usize);
    if tls_http_get(c"mmg.whatsapp.net".as_ptr(), 443, job.desc.direct_path.as_ptr(), &mut enc, &mut elen) == 0 && elen > 10 {
        let t = if (0..=6).contains(&job.desc.mtype) { job.desc.mtype as usize } else { 1 };
        let ok = signal_decrypt_media(enc, elen, job.desc.media_key.as_ptr(), HKDF[t].as_ptr(), &mut dec, &mut dlen);
        free(enc as *mut c_void);
        if ok == 0 && dlen > 0 {
            let fname = buf_str(&job.desc.filename);
            let ext = if t == 1 { fname.rfind('.').map_or(EXTS[t], |i| &fname[i..]) } else { EXTS[t] };
            let (Ok(cmid), Ok(cext)) = (CString::new(job.msg_id.as_str()), CString::new(ext)) else { free(dec as *mut c_void); return; };
            let mut path = [0 as c_char; 576];
            store_jid_path(c"media_".as_ptr(), cmid.as_ptr(), cext.as_ptr(), path.as_mut_ptr(), 576);
            if store_write_atomic(path.as_ptr(), dec as *const c_void, dlen) == 0 {
                if t == 5 {
                    let mut png = [0 as c_char; 576];
                    store_jid_path(c"media_".as_ptr(), cmid.as_ptr(), c".png".as_ptr(), png.as_mut_ptr(), 576);
                    let (ps, pngs) = (buf_str(&path).to_string(), buf_str(&png).to_string());
                    if Command::new("ffmpeg").args(["-y", "-nostdin", "-loglevel", "quiet", "-i", &ps, "-frames:v", "1", &pngs])
                        .stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).status().map_or(false, |s| s.success())
                    { path = png; }
                }
                store_set_msg_extra(cmid.as_ptr(), path.as_ptr(), ptr::null());
                wa_emit_refresh();
            }
            free(dec as *mut c_void);
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn wa_download_media_async(msg_id: *const c_char, desc: *const WaMediaDesc) {
    let mut adl = 1u8;
    if kv_get(c"cfg:autodl".as_ptr(), &mut adl as *mut u8 as *mut c_void, 1, ptr::null_mut()) == 0 && adl == 0 { return; }
    if msg_id.is_null() || *msg_id == 0 || desc.is_null() || (*desc).has_key == 0 || (*desc).direct_path[0] == 0 { return; }
    let mut st = DL_MU.lock().unwrap();
    if st.q.len() < 32 {
        st.q.push_back(DlJob { msg_id: CStr::from_ptr(msg_id).to_string_lossy().into_owned(), desc: ptr::read(desc) });
        if st.active < 2 {
            st.active += 1;
            std::thread::spawn(|| loop {
                let job = { let mut g = DL_MU.lock().unwrap(); match g.q.pop_front() { Some(j) => j, None => { g.active -= 1; return; } } };
                unsafe { run_dl_job(&job); }
            });
        }
    }
}
