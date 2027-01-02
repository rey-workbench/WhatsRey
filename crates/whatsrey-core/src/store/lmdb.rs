use core::ffi::{c_char, c_int, c_uint, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use std::sync::Mutex;
use crate::noise::malloc;
use super::path::data_dir_path;
use super::*;

pub struct MdbState { pub env: *mut c_void, pub dbi: c_uint, pub path: String }
unsafe impl Send for MdbState {}
pub static MDB_MU: Mutex<MdbState> = Mutex::new(MdbState { env: ptr::null_mut(), dbi: 0, path: String::new() });

pub unsafe fn begin_tx(st: &mut MdbState, flags: c_uint, txn: *mut *mut c_void) -> c_int {
    let p = data_dir_path().join("whatsrey.mdb").to_string_lossy().into_owned();
    if st.env.is_null() || st.path != p {
        if !st.env.is_null() { mdb_env_close(st.env); st.env = ptr::null_mut(); }
        if mdb_env_create(&mut st.env) != 0 { st.env = ptr::null_mut(); return -1; }
        mdb_env_set_mapsize(st.env, WA_DB_MAPSIZE);
        let cp = CString::new(p.as_str()).unwrap_or_default();
        if mdb_env_open(st.env, cp.as_ptr(), MDB_NOSUBDIR | MDB_NOMETASYNC, 0o600) != 0 {
            mdb_env_close(st.env); st.env = ptr::null_mut(); return -1;
        }
        let mut t = ptr::null_mut();
        if mdb_txn_begin(st.env, ptr::null_mut(), 0, &mut t) != 0 || mdb_dbi_open(t, ptr::null(), 0, &mut st.dbi) != 0 || mdb_txn_commit(t) != 0 {
            if !t.is_null() { mdb_txn_abort(t); }
            mdb_env_close(st.env); st.env = ptr::null_mut(); return -1;
        }
        st.path = p;
    }
    if mdb_txn_begin(st.env, ptr::null_mut(), flags, txn) == 0 { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn kv_get(key: *const c_char, dst: *mut c_void, cap: usize, out_len: *mut usize) -> c_int {
    if key.is_null() || dst.is_null() { return -1; }
    let mut st = MDB_MU.lock().unwrap();
    let (mut txn, mut k, mut v, mut rc) = (ptr::null_mut(), MdbVal { mv_size: CStr::from_ptr(key).to_bytes().len(), mv_data: key as *mut c_void }, MdbVal { mv_size: 0, mv_data: ptr::null_mut() }, -1);
    if begin_tx(&mut st, MDB_RDONLY, &mut txn) == 0 {
        if mdb_get(txn, st.dbi, &mut k, &mut v) == 0 && (if !out_len.is_null() { v.mv_size <= cap } else { v.mv_size == cap }) {
            if v.mv_size > 0 { ptr::copy_nonoverlapping(v.mv_data as *const u8, dst as *mut u8, v.mv_size); }
            if !out_len.is_null() { *out_len = v.mv_size; }
            rc = 0;
        }
        mdb_txn_abort(txn);
    }
    rc
}

#[no_mangle]
pub unsafe extern "C" fn kv_get_alloc(key: *const c_char, out: *mut *mut c_void, out_len: *mut usize) -> c_int {
    if key.is_null() || out.is_null() || out_len.is_null() { return -1; }
    let mut st = MDB_MU.lock().unwrap();
    let (mut txn, mut k, mut v, mut rc) = (ptr::null_mut(), MdbVal { mv_size: CStr::from_ptr(key).to_bytes().len(), mv_data: key as *mut c_void }, MdbVal { mv_size: 0, mv_data: ptr::null_mut() }, -1);
    if begin_tx(&mut st, MDB_RDONLY, &mut txn) == 0 {
        if mdb_get(txn, st.dbi, &mut k, &mut v) == 0 {
            let b = malloc(v.mv_size.max(1));
            if !b.is_null() {
                if v.mv_size > 0 { ptr::copy_nonoverlapping(v.mv_data as *const u8, b as *mut u8, v.mv_size); }
                *out = b; *out_len = v.mv_size; rc = 0;
            }
        }
        mdb_txn_abort(txn);
    }
    rc
}

#[no_mangle]
pub unsafe extern "C" fn kv_put(key: *const c_char, src: *const c_void, len: usize) -> c_int {
    if key.is_null() { return -1; }
    let mut st = MDB_MU.lock().unwrap();
    let (mut txn, mut k, mut v, mut rc) = (ptr::null_mut(), MdbVal { mv_size: CStr::from_ptr(key).to_bytes().len(), mv_data: key as *mut c_void }, MdbVal { mv_size: len, mv_data: src as *mut c_void }, -1);
    if begin_tx(&mut st, 0, &mut txn) == 0 {
        if mdb_put(txn, st.dbi, &mut k, &mut v, 0) == 0 && mdb_txn_commit(txn) == 0 { rc = 0; } else { mdb_txn_abort(txn); }
    }
    rc
}

#[no_mangle]
pub unsafe extern "C" fn kv_del(key: *const c_char) -> c_int {
    if key.is_null() { return -1; }
    let mut st = MDB_MU.lock().unwrap();
    let (mut txn, mut k, mut rc) = (ptr::null_mut(), MdbVal { mv_size: CStr::from_ptr(key).to_bytes().len(), mv_data: key as *mut c_void }, -1);
    if begin_tx(&mut st, 0, &mut txn) == 0 {
        let r = mdb_del(txn, st.dbi, &mut k, ptr::null_mut());
        if (r == 0 || r == MDB_NOTFOUND) && mdb_txn_commit(txn) == 0 { rc = 0; } else { mdb_txn_abort(txn); }
    }
    rc
}
