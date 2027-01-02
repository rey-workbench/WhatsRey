use core::ffi::{c_char, c_int, c_uint, c_void, CStr};
use core::ptr;
use std::sync::Mutex;
use crate::noise::{EVP_CIPHER_CTX_free, EVP_CIPHER_CTX_new, EVP_EncryptFinal_ex, EVP_EncryptInit_ex, EVP_EncryptUpdate, EVP_sha256, HMAC, OPENSSL_cleanse, RAND_bytes};
use crate::signal::kdf::signal_hkdf_info;
use crate::signal::EVP_aes_256_cbc;
use crate::store::lmdb::{kv_get, kv_put};
use crate::wire::buf::{pb_buf_free, pb_write_bytes, PbBuf};

const AS_MAX_KEYS: usize = 32;

#[repr(C)]
#[derive(Clone, Copy)]
struct AsKey { id: [u8; 16], id_len: usize, data: [u8; 32] }
#[repr(C)]
struct AsKeyStore { count: usize, keys: [AsKey; AS_MAX_KEYS] }
struct AsState { loaded: bool, store: AsKeyStore }
static AS_MU: Mutex<AsState> = Mutex::new(AsState {
    loaded: false, store: AsKeyStore { count: 0, keys: [AsKey { id: [0; 16], id_len: 0, data: [0; 32] }; AS_MAX_KEYS] },
});

unsafe fn ensure_loaded(st: &mut AsState) {
    if st.loaded { return; }
    st.loaded = true;
    let sz = core::mem::size_of::<AsKeyStore>();
    if kv_get(c"appstate_keys".as_ptr(), &mut st.store as *mut AsKeyStore as *mut c_void, sz, ptr::null_mut()) != 0 || st.store.count > AS_MAX_KEYS {
        st.store.count = 0;
    }
}

pub unsafe fn as_save_keys() {
    let st = AS_MU.lock().unwrap();
    kv_put(c"appstate_keys".as_ptr(), &st.store as *const AsKeyStore as *const c_void, core::mem::size_of::<AsKeyStore>());
}
pub unsafe fn as_key_count() -> usize { let mut st = AS_MU.lock().unwrap(); ensure_loaded(&mut st); st.store.count }

#[no_mangle]
pub unsafe extern "C" fn as_find_key(id: *const u8, id_len: usize) -> *const u8 {
    let mut st = AS_MU.lock().unwrap(); ensure_loaded(&mut st);
    let target = core::slice::from_raw_parts(id, id_len);
    for i in 0..st.store.count { if st.store.keys[i].id_len == id_len && &st.store.keys[i].id[..id_len] == target { return st.store.keys[i].data.as_ptr(); } }
    ptr::null()
}

#[no_mangle]
pub unsafe extern "C" fn as_latest_key(id_out: *mut *const u8, id_len_out: *mut usize) -> *const u8 {
    let mut st = AS_MU.lock().unwrap();
    ensure_loaded(&mut st);
    if st.store.count == 0 { return ptr::null(); }
    let k = &st.store.keys[st.store.count - 1];
    if !id_out.is_null() { *id_out = k.id.as_ptr(); }
    if !id_len_out.is_null() { *id_len_out = k.id_len; }
    k.data.as_ptr()
}

pub unsafe fn as_put_key(id: *const u8, id_len: usize, data: *const u8) -> c_int {
    let mut st = AS_MU.lock().unwrap();
    ensure_loaded(&mut st);
    let target = core::slice::from_raw_parts(id, id_len);
    let slot = (0..st.store.count).find(|&i| st.store.keys[i].id_len == id_len && &st.store.keys[i].id[..id_len] == target).unwrap_or(st.store.count);
    if slot >= AS_MAX_KEYS { return 0; }
    st.store.keys[slot].id[..id_len].copy_from_slice(target);
    st.store.keys[slot].id_len = id_len;
    ptr::copy_nonoverlapping(data, st.store.keys[slot].data.as_mut_ptr(), 32);
    if slot == st.store.count { st.store.count += 1; }
    1
}

#[no_mangle]
pub unsafe extern "C" fn as_encrypt_rec(idx: *const c_char, pt: *const u8, pt_len: usize, rec: *mut PbBuf) -> c_int {
    let (mut kid, mut kl) = (ptr::null(), 0usize);
    let kdata = as_latest_key(&mut kid, &mut kl);
    if kdata.is_null() { return -1; }
    let (mut okm, mut iv, mut imac, mut vmac) = ([0u8; 96], [0u8; 16], [0u8; 32], [0u8; 32]);
    if signal_hkdf_info(ptr::null(), 0, kdata, 32, c"WhatsApp Mutation Keys".as_ptr(), okm.as_mut_ptr(), 96) != 0 || RAND_bytes(iv.as_mut_ptr(), 16) != 1 { return -1; }
    let mut ct = vec![0u8; pt_len + 64];
    ct[..16].copy_from_slice(&iv);
    let (c, mut l1, mut l2) = (EVP_CIPHER_CTX_new(), 0i32, 0i32);
    let ok = !c.is_null() && EVP_EncryptInit_ex(c, EVP_aes_256_cbc(), ptr::null_mut(), okm.as_ptr().add(32), iv.as_ptr()) == 1
        && EVP_EncryptUpdate(c, ct.as_mut_ptr().add(16), &mut l1, pt, pt_len as c_int) == 1
        && EVP_EncryptFinal_ex(c, ct.as_mut_ptr().add(16 + l1 as usize), &mut l2) == 1;
    EVP_CIPHER_CTX_free(c);
    if !ok { OPENSSL_cleanse(okm.as_mut_ptr() as *mut c_void, 96); return -1; }
    let (mut ml, ct_body) = (32 as c_uint, 16 + (l1 + l2) as usize);
    let idx_b = CStr::from_ptr(idx).to_bytes();
    HMAC(EVP_sha256(), okm.as_ptr() as *const c_void, 32, idx_b.as_ptr(), idx_b.len(), imac.as_mut_ptr(), &mut ml);
    HMAC(EVP_sha256(), okm.as_ptr().add(64) as *const c_void, 32, ct.as_ptr(), ct_body, vmac.as_mut_ptr(), &mut ml);
    ct[ct_body..ct_body + 32].copy_from_slice(&vmac);
    let (mut iw, mut vw, mut kw) = (PbBuf::new(), PbBuf::new(), PbBuf::new());
    pb_write_bytes(&mut iw, 1, imac.as_ptr(), 32); pb_write_bytes(&mut vw, 1, ct.as_ptr(), ct_body + 32); pb_write_bytes(&mut kw, 1, kid, kl);
    pb_write_bytes(rec, 1, iw.data, iw.len); pb_write_bytes(rec, 2, vw.data, vw.len); pb_write_bytes(rec, 3, kw.data, kw.len);
    pb_buf_free(&mut iw); pb_buf_free(&mut vw); pb_buf_free(&mut kw); OPENSSL_cleanse(okm.as_mut_ptr() as *mut c_void, 96);
    0
}
