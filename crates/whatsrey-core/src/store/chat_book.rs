use core::ffi::{c_char, c_void};
use core::ptr;
use std::sync::Mutex;
use super::chat_state::{buf_str, set_buf, WaContact};
use super::lmdb::{kv_get, kv_put};

const BOOK_MAX: usize = 512;

#[repr(C)]
#[derive(Clone, Copy)]
struct BookEnt { jid: [c_char; 96], name: [c_char; 96] }

#[repr(C)]
struct BookData { n: usize, e: [BookEnt; BOOK_MAX] }

struct BookState { loaded: bool, dirty: bool, data: BookData }
static BOOK_MU: Mutex<BookState> = Mutex::new(BookState {
    loaded: false, dirty: false,
    data: BookData { n: 0, e: [BookEnt { jid: [0; 96], name: [0; 96] }; BOOK_MAX] },
});

unsafe fn ensure_loaded(st: &mut BookState) {
    if st.loaded { return; }
    st.loaded = true;
    let sz = core::mem::size_of::<BookData>();
    if kv_get(c"book".as_ptr(), &mut st.data as *mut BookData as *mut c_void, sz, ptr::null_mut()) != 0 || st.data.n > BOOK_MAX {
        st.data.n = 0;
    }
}

pub unsafe fn book_put(jid: &str, name: &str, immediate: bool) {
    if jid.is_empty() || name.is_empty() { return; }
    let mut st = BOOK_MU.lock().unwrap();
    ensure_loaded(&mut st);
    let n = st.data.n;
    if let Some(ent) = st.data.e[..n].iter_mut().find(|e| buf_str(&e.jid) == jid) {
        if buf_str(&ent.name) == name { return; }
        set_buf(&mut ent.name, name);
    } else if n < BOOK_MAX {
        set_buf(&mut st.data.e[n].jid, jid);
        set_buf(&mut st.data.e[n].name, name);
        st.data.n += 1;
    } else { return; }
    st.dirty = true;
    if immediate { kv_put(c"book".as_ptr(), &st.data as *const BookData as *const c_void, core::mem::size_of::<BookData>()); st.dirty = false; }
}

pub unsafe fn book_flush() {
    let mut st = BOOK_MU.lock().unwrap();
    if !st.dirty { return; }
    kv_put(c"book".as_ptr(), &st.data as *const BookData as *const c_void, core::mem::size_of::<BookData>());
    st.dirty = false;
}

pub unsafe fn book_get(jid: &str) -> Option<String> {
    if jid.is_empty() { return None; }
    let mut st = BOOK_MU.lock().unwrap();
    ensure_loaded(&mut st);
    st.data.e[..st.data.n].iter().find(|e| buf_str(&e.jid) == jid).map(|e| buf_str(&e.name).to_string())
}

#[no_mangle]
pub unsafe extern "C" fn store_get_book(out: *mut WaContact, max_out: usize) -> usize {
    if out.is_null() || max_out == 0 { return 0; }
    let mut st = BOOK_MU.lock().unwrap();
    ensure_loaded(&mut st);
    let n = st.data.n.min(max_out);
    for i in 0..n {
        let mut c: WaContact = core::mem::zeroed();
        set_buf(&mut c.jid, buf_str(&st.data.e[i].jid));
        set_buf(&mut c.name, buf_str(&st.data.e[i].name));
        *out.add(i) = c;
    }
    n
}
