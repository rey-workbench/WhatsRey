pub mod path;
pub mod lmdb;
pub mod lmdb_scan;
pub mod session_io;
pub mod prekeys;
pub mod chat_state;
pub mod chat_pack;
pub mod chat_contacts;
pub mod chat_messages;
pub mod chat_actions;
pub mod chat_merge;
pub mod chat_presence;
pub mod chat_book;

use core::ffi::{c_char, c_int, c_uint, c_void};
use crate::noise::NoiseKeypair;
use crate::signal::WaPrekey;

pub const WA_SESSION_MAGIC: u32 = 0x5342_4157;
pub const WA_PREKEY_COUNT: usize = 16;
pub const WA_DB_MAPSIZE: usize = 256 * 1024 * 1024;
pub const MDB_NOSUBDIR: c_uint = 0x4000;
pub const MDB_NOMETASYNC: c_uint = 0x40000;
pub const MDB_RDONLY: c_uint = 0x20000;
pub const MDB_NOTFOUND: c_int = -30798;
pub const MDB_NEXT: c_int = 8;
pub const MDB_SET_RANGE: c_int = 17;

#[repr(C)]
pub struct MdbVal { pub mv_size: usize, pub mv_data: *mut c_void }

#[repr(C)]
pub struct WaSession {
    pub magic: u32,
    pub version: u32,
    pub noise_kp: NoiseKeypair,
    pub ident_kp: NoiseKeypair,
    pub skey_kp: NoiseKeypair,
    pub adv_secret: [u8; 32],
    pub reg_id: u32,
    pub skey_id: u32,
    pub username: u64,
    pub device: u32,
}

#[repr(C)]
pub struct WaPrekeyStore {
    pub uploaded: c_int,
    pub keys: [WaPrekey; WA_PREKEY_COUNT],
}

#[link(name = "lmdb")]
extern "C" {
    pub fn mdb_env_create(env: *mut *mut c_void) -> c_int;
    pub fn mdb_env_set_mapsize(env: *mut c_void, size: usize) -> c_int;
    pub fn mdb_env_open(env: *mut c_void, path: *const c_char, flags: c_uint, mode: u32) -> c_int;
    pub fn mdb_env_close(env: *mut c_void);
    pub fn mdb_txn_begin(env: *mut c_void, parent: *mut c_void, flags: c_uint, txn: *mut *mut c_void) -> c_int;
    pub fn mdb_txn_commit(txn: *mut c_void) -> c_int;
    pub fn mdb_txn_abort(txn: *mut c_void);
    pub fn mdb_dbi_open(txn: *mut c_void, name: *const c_char, flags: c_uint, dbi: *mut c_uint) -> c_int;
    pub fn mdb_get(txn: *mut c_void, dbi: c_uint, key: *mut MdbVal, data: *mut MdbVal) -> c_int;
    pub fn mdb_put(txn: *mut c_void, dbi: c_uint, key: *mut MdbVal, data: *mut MdbVal, flags: c_uint) -> c_int;
    pub fn mdb_del(txn: *mut c_void, dbi: c_uint, key: *mut MdbVal, data: *mut MdbVal) -> c_int;
    pub fn mdb_cursor_open(txn: *mut c_void, dbi: c_uint, cur: *mut *mut c_void) -> c_int;
    pub fn mdb_cursor_close(cur: *mut c_void);
    pub fn mdb_cursor_get(cur: *mut c_void, key: *mut MdbVal, data: *mut MdbVal, op: c_int) -> c_int;
    pub fn mdb_cursor_del(cur: *mut c_void, flags: c_uint) -> c_int;
}
