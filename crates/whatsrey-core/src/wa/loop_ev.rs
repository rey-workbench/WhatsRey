use core::ffi::{c_int, c_void};
use core::ptr;
use std::sync::atomic::{AtomicBool, AtomicI32, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};
use crate::net::WsTls;
use crate::noise::frame::noise_recv;
use crate::noise::{free, NoiseCtx};
use crate::store::chat_pack::store_clear;
use crate::store::prekeys::session_clear;
use crate::store::WaSession;
use crate::wabinary::decode::wa_node_decode;
use crate::wabinary::node::wa_node_free;
use super::dispatch::wa_handle_node;
use super::events::{wa_emit_state, wa_send_ping};
use super::outbox::wa_process_outbox;
use super::prefetch::wa_prefetch_pending;

#[repr(C)] struct PollFd { fd: c_int, events: i16, revents: i16 }
#[link(name = "ssl")] extern "C" { fn SSL_pending(ssl: *const c_void) -> c_int; }
extern "C" {
    fn pipe(fds: *mut c_int) -> c_int;
    fn fcntl(fd: c_int, cmd: c_int, ...) -> c_int;
    fn write(fd: c_int, buf: *const c_void, count: usize) -> isize;
    fn read(fd: c_int, buf: *mut c_void, count: usize) -> isize;
    fn poll(fds: *mut PollFd, nfds: usize, timeout: c_int) -> c_int;
}

static RESET_REQ: AtomicBool = AtomicBool::new(false);
static WAKE_RD: AtomicI32 = AtomicI32::new(-1);
static WAKE_WR: AtomicI32 = AtomicI32::new(-1);

unsafe fn init_wake_pipe() {
    if WAKE_RD.load(Ordering::Relaxed) >= 0 { return; }
    let mut fds = [-1i32; 2];
    if pipe(fds.as_mut_ptr()) == 0 {
        fcntl(fds[0], 4, 0o4000); fcntl(fds[1], 4, 0o4000);
        WAKE_RD.store(fds[0], Ordering::Relaxed); WAKE_WR.store(fds[1], Ordering::Relaxed);
    }
}

#[no_mangle]
pub extern "C" fn wa_wake_loop() {
    let fd = WAKE_WR.load(Ordering::Relaxed);
    if fd >= 0 { let c = 1u8; unsafe { write(fd, &c as *const u8 as *const c_void, 1); } }
}

#[no_mangle]
pub extern "C" fn wa_request_reset() { RESET_REQ.store(true, Ordering::Relaxed); wa_wake_loop(); }

fn now_sec() -> u64 { SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs()) }

#[no_mangle]
pub unsafe extern "C" fn wa_run_event_loop(noise: *mut NoiseCtx, ws: *mut WsTls, sess: *mut WaSession) -> c_int {
    let (mut last_ping, mut last_rx) = (now_sec(), now_sec());
    init_wake_pipe();
    loop {
        if RESET_REQ.swap(false, Ordering::Relaxed) { session_clear(); store_clear(); return 1; }
        wa_process_outbox(noise, ws as *mut c_void, sess);
        let now = now_sec();
        if now.saturating_sub(last_ping) >= 20 { wa_send_ping(noise, ws as *mut c_void); last_ping = now; }
        if now.saturating_sub(last_rx) >= 60 { wa_emit_state(c"DISCONNECTED".as_ptr(), c"ping timeout, retrying".as_ptr()); return 0; }

        if (*noise).in_pos >= (*noise).in_len && (*ws).rx_pos >= (*ws).rx_len && SSL_pending((*ws).ssl) == 0 {
            let wfd = WAKE_RD.load(Ordering::Relaxed);
            let mut pfds = [PollFd { fd: (*ws).sock, events: 1, revents: 0 }, PollFd { fd: wfd, events: 1, revents: 0 }];
            let nfds = if wfd >= 0 { 2 } else { 1 };
            let timeout = if wa_prefetch_pending() != 0 { 100 } else { 20000 };
            let sel = poll(pfds.as_mut_ptr(), nfds, timeout);
            if sel > 0 && wfd >= 0 && (pfds[1].revents & 1) != 0 {
                let mut buf = [0u8; 64]; while read(wfd, buf.as_mut_ptr() as *mut c_void, 64) > 0 {}
                if (pfds[0].revents & 1) == 0 { continue; }
            }
            if sel == 0 { continue; }
            if sel < 0 { return 0; }
        }
        let (mut pt, mut pt_len) = (ptr::null_mut(), 0usize);
        if noise_recv(noise, ws as *mut c_void, &mut pt, &mut pt_len) != 0 {
            wa_emit_state(c"DISCONNECTED".as_ptr(), c"stream closed, retrying".as_ptr()); return 0;
        }
        last_rx = now_sec();
        let mut node = ptr::null_mut();
        if wa_node_decode(pt, pt_len, &mut node) == 0 {
            let act = wa_handle_node(noise, ws as *mut c_void, node, sess);
            wa_node_free(node);
            if act != 0 { free(pt as *mut c_void); return act; }
        }
        free(pt as *mut c_void);
    }
}
