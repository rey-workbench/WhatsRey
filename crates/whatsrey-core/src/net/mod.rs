pub mod socket;
pub mod tls;
pub mod http;
pub mod ws_client;
pub mod ws_frame;

use core::ffi::{c_char, c_int, c_long, c_void};

pub const WS_OP_CONT: u8 = 0x0;
pub const WS_OP_BINARY: u8 = 0x2;
pub const WS_OP_CLOSE: u8 = 0x8;
pub const WS_OP_PING: u8 = 0x9;
pub const WS_OP_PONG: u8 = 0xA;
pub const SSL_VERIFY_PEER: c_int = 1;
pub const SSL_ERROR_WANT_READ: c_int = 2;
pub const SSL_ERROR_WANT_WRITE: c_int = 3;
pub const SSL_CTRL_SET_TLSEXT_HOSTNAME: c_int = 55;
pub const TLSEXT_NAMETYPE_HOST_NAME: c_long = 0;

#[repr(C)]
pub struct WsTls {
    pub sock: c_int,
    pub ctx: *mut c_void,
    pub ssl: *mut c_void,
    pub rx_buf: [u8; 4096],
    pub rx_pos: usize,
    pub rx_len: usize,
}

#[link(name = "ssl")]
extern "C" {
    pub fn TLS_client_method() -> *const c_void;
    pub fn SSL_CTX_new(meth: *const c_void) -> *mut c_void;
    pub fn SSL_CTX_free(ctx: *mut c_void);
    pub fn SSL_CTX_set_default_verify_paths(ctx: *mut c_void) -> c_int;
    pub fn SSL_CTX_set_verify(ctx: *mut c_void, mode: c_int, cb: *const c_void);
    pub fn SSL_new(ctx: *mut c_void) -> *mut c_void;
    pub fn SSL_free(ssl: *mut c_void);
    pub fn SSL_ctrl(ssl: *mut c_void, cmd: c_int, larg: c_long, parg: *mut c_void) -> c_long;
    pub fn SSL_get0_param(ssl: *mut c_void) -> *mut c_void;
    pub fn SSL_set_fd(ssl: *mut c_void, fd: c_int) -> c_int;
    pub fn SSL_connect(ssl: *mut c_void) -> c_int;
    pub fn SSL_shutdown(ssl: *mut c_void) -> c_int;
    pub fn SSL_read(ssl: *mut c_void, buf: *mut c_void, num: c_int) -> c_int;
    pub fn SSL_write(ssl: *mut c_void, buf: *const c_void, num: c_int) -> c_int;
    pub fn SSL_get_error(ssl: *const c_void, ret: c_int) -> c_int;
}

#[link(name = "crypto")]
extern "C" {
    pub fn X509_VERIFY_PARAM_set1_host(param: *mut c_void, name: *const c_char, namelen: usize) -> c_int;
    pub fn EVP_EncodeBlock(t: *mut u8, f: *const u8, n: c_int) -> c_int;
}
