use core::ffi::{c_char, CStr};
use std::fs;
use std::os::unix::fs::DirBuilderExt;
use std::path::PathBuf;

pub fn data_dir_path() -> PathBuf {
    let base = if let Ok(xdg) = std::env::var("XDG_DATA_HOME") {
        if !xdg.is_empty() { PathBuf::from(xdg) } else { default_base() }
    } else { default_base() };
    let dir = base.join("whatsrey");
    let _ = fs::DirBuilder::new().recursive(true).mode(0o700).create(&dir);
    dir
}

fn default_base() -> PathBuf {
    if let Ok(home) = std::env::var("HOME") {
        if !home.is_empty() { return PathBuf::from(home).join(".local/share"); }
    }
    PathBuf::from(".")
}

#[no_mangle]
pub unsafe extern "C" fn store_path(name: *const c_char, out: *mut c_char, cap: usize) {
    if out.is_null() || cap == 0 { return; }
    let n = if name.is_null() { "" } else { CStr::from_ptr(name).to_str().unwrap_or("") };
    let full = format!("{}/{n}", data_dir_path().to_string_lossy());
    let b = full.as_bytes();
    let take = b.len().min(cap - 1);
    core::ptr::copy_nonoverlapping(b.as_ptr(), out as *mut u8, take);
    *out.add(take) = 0;
}
