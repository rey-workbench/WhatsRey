use core::ffi::c_void;
use core::ptr;
use std::fs;
use crate::noise::dh::noise_x25519_keygen;
use crate::noise::{NoiseKeypair, OPENSSL_cleanse};
use crate::signal::WaPrekey;
use super::lmdb::{kv_del, kv_get, kv_put};
use super::lmdb_scan::kv_del_prefix;
use super::path::data_dir_path;
use super::{WaPrekeyStore, WA_PREKEY_COUNT};

extern "C" { fn store_clear(); }

const EMPTY_PK: WaPrekey = WaPrekey { id: 0, kp: NoiseKeypair { priv_key: [0; 32], pub_key: [0; 32] } };

#[no_mangle]
pub static mut g_prekeys: WaPrekeyStore = WaPrekeyStore { uploaded: 0, keys: [EMPTY_PK; WA_PREKEY_COUNT] };

#[no_mangle]
pub unsafe extern "C" fn session_save_prekeys() {
    kv_put(c"prekeys".as_ptr(), ptr::addr_of!(g_prekeys) as *const c_void, core::mem::size_of::<WaPrekeyStore>());
}

#[no_mangle]
pub unsafe extern "C" fn session_load_or_init_prekeys() {
    let p = ptr::addr_of_mut!(g_prekeys);
    if kv_get(c"prekeys".as_ptr(), p as *mut c_void, core::mem::size_of::<WaPrekeyStore>(), ptr::null_mut()) == 0 { return; }
    ptr::write_bytes(p, 0, 1);
    for i in 0..WA_PREKEY_COUNT {
        (*p).keys[i].id = (i + 1) as u32;
        noise_x25519_keygen(&mut (*p).keys[i].kp);
    }
    session_save_prekeys();
}

#[no_mangle]
pub unsafe extern "C" fn session_clear() {
    for k in [c"session", c"prekeys", c"adv_acc", c"appstate_keys", c"store", c"book", c"lid_map"] {
        kv_del(k.as_ptr());
    }
    kv_del_prefix(c"sig_".as_ptr());
    kv_del_prefix(c"sk_".as_ptr());
    if let Ok(rd) = fs::read_dir(data_dir_path()) {
        for ent in rd.flatten() {
            let name = ent.file_name();
            let s = name.to_string_lossy();
            if s.starts_with("pp_") || s.starts_with("media_") { let _ = fs::remove_file(ent.path()); }
        }
    }
    OPENSSL_cleanse(ptr::addr_of_mut!(g_prekeys) as *mut c_void, core::mem::size_of::<WaPrekeyStore>());
    store_clear();
}
