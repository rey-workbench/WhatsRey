use core::ffi::{c_char, c_void, CStr};
use core::ptr;
use super::lmdb::{begin_tx, MDB_MU};
use super::*;

#[no_mangle]
pub unsafe extern "C" fn kv_del_prefix(prefix: *const c_char) {
    if prefix.is_null() || *prefix == 0 { return; }
    let mut st = MDB_MU.lock().unwrap();
    let p = CStr::from_ptr(prefix).to_bytes();
    let (mut txn, mut cur, mut k, mut v) = (
        ptr::null_mut(), ptr::null_mut(),
        MdbVal { mv_size: p.len(), mv_data: p.as_ptr() as *mut c_void },
        MdbVal { mv_size: 0, mv_data: ptr::null_mut() },
    );
    if begin_tx(&mut st, 0, &mut txn) == 0 {
        if mdb_cursor_open(txn, st.dbi, &mut cur) == 0 {
            let mut r = mdb_cursor_get(cur, &mut k, &mut v, MDB_SET_RANGE);
            while r == 0 && k.mv_size >= p.len() && core::slice::from_raw_parts(k.mv_data as *const u8, p.len()) == p {
                mdb_cursor_del(cur, 0);
                r = mdb_cursor_get(cur, &mut k, &mut v, MDB_NEXT);
            }
            mdb_cursor_close(cur);
        }
        mdb_txn_commit(txn);
    }
}

#[no_mangle]
pub unsafe extern "C" fn kv_scan_prefix(
    prefix: *const c_char,
    cb: Option<unsafe extern "C" fn(*const c_char, usize, *const c_void, usize, *mut c_void)>,
    ctx: *mut c_void,
) {
    let Some(cb) = cb else { return; };
    if prefix.is_null() { return; }
    let mut st = MDB_MU.lock().unwrap();
    let p = CStr::from_ptr(prefix).to_bytes();
    let (mut txn, mut cur, mut k, mut v) = (
        ptr::null_mut(), ptr::null_mut(),
        MdbVal { mv_size: p.len(), mv_data: p.as_ptr() as *mut c_void },
        MdbVal { mv_size: 0, mv_data: ptr::null_mut() },
    );
    if begin_tx(&mut st, MDB_RDONLY, &mut txn) == 0 {
        if mdb_cursor_open(txn, st.dbi, &mut cur) == 0 {
            let mut r = mdb_cursor_get(cur, &mut k, &mut v, MDB_SET_RANGE);
            while r == 0 && k.mv_size >= p.len() && core::slice::from_raw_parts(k.mv_data as *const u8, p.len()) == p {
                cb(k.mv_data as *const c_char, k.mv_size, v.mv_data, v.mv_size, ctx);
                r = mdb_cursor_get(cur, &mut k, &mut v, MDB_NEXT);
            }
            mdb_cursor_close(cur);
        }
        mdb_txn_abort(txn);
    }
}
