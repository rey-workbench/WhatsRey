use core::ffi::{c_char, c_int, CStr};
use std::net::{TcpStream, ToSocketAddrs};
use std::os::fd::{FromRawFd, IntoRawFd};
use std::time::Duration;

extern "C" { fn close(fd: c_int) -> c_int; }

pub unsafe fn net_socket_close(fd: c_int) { if fd >= 0 { close(fd); } }

pub unsafe fn net_socket_clear_recv_timeout(fd: c_int) {
    if fd < 0 { return; }
    let s = TcpStream::from_raw_fd(fd);
    let _ = s.set_read_timeout(None);
    let _ = s.into_raw_fd();
}

pub unsafe fn net_socket_connect(host: *const c_char, port: u16) -> c_int {
    if host.is_null() { return -1; }
    let Ok(h) = CStr::from_ptr(host).to_str() else { return -1; };
    let Ok(addrs) = (h, port).to_socket_addrs() else { return -1; };
    let t = Duration::from_secs(15);
    for addr in addrs {
        if let Ok(stream) = TcpStream::connect_timeout(&addr, t) {
            let _ = stream.set_read_timeout(Some(t));
            let _ = stream.set_write_timeout(Some(t));
            return stream.into_raw_fd();
        }
    }
    -1
}
