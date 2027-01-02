use core::ffi::{c_char, c_int, CStr};
use std::sync::Mutex;
use std::time::{SystemTime, UNIX_EPOCH};

const WA_PRES_AVAILABLE: c_int = 1;
const WA_PRES_UNAVAILABLE: c_int = 2;
const WA_PRES_COMPOSING: c_int = 3;
const WA_PRES_RECORDING: c_int = 4;

struct PresEntry { jid: String, state: c_int, last_seen: i64, updated_at: i64 }
static PRES_MU: Mutex<Vec<PresEntry>> = Mutex::new(Vec::new());

fn strip_dev(jid: &str) -> String {
    if let (Some(col), Some(at)) = (jid.find(':'), jid.find('@')) {
        if col < at { return format!("{}{}", &jid[..col], &jid[at..]); }
    }
    jid.to_string()
}

fn now_sec() -> i64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64)
}

#[no_mangle]
pub unsafe extern "C" fn store_set_presence(jid: *const c_char, state: c_int, last_seen: i64) {
    if jid.is_null() || *jid == 0 { return; }
    let norm = strip_dev(CStr::from_ptr(jid).to_str().unwrap_or(""));
    let mut list = PRES_MU.lock().unwrap();
    let now = now_sec();
    if let Some(e) = list.iter_mut().find(|e| e.jid == norm) {
        e.state = state; e.updated_at = now;
        if last_seen > 0 { e.last_seen = last_seen; }
        else if state == WA_PRES_UNAVAILABLE && last_seen == -1 { e.last_seen = 0; }
    } else if list.len() < 1024 {
        let ls = if last_seen > 0 { last_seen } else { 0 };
        list.push(PresEntry { jid: norm, state, last_seen: ls, updated_at: now });
    }
}

#[no_mangle]
pub unsafe extern "C" fn store_get_presence(jid: *const c_char, state_out: *mut c_int, last_seen_out: *mut i64) -> c_int {
    if jid.is_null() || *jid == 0 { return -1; }
    let norm = strip_dev(CStr::from_ptr(jid).to_str().unwrap_or(""));
    let mut list = PRES_MU.lock().unwrap();
    if let Some(e) = list.iter_mut().find(|e| e.jid == norm) {
        if (e.state == WA_PRES_COMPOSING || e.state == WA_PRES_RECORDING) && now_sec() - e.updated_at > 15 {
            e.state = WA_PRES_AVAILABLE;
        }
        if !state_out.is_null() { *state_out = e.state; }
        if !last_seen_out.is_null() { *last_seen_out = e.last_seen; }
        return 0;
    }
    -1
}
