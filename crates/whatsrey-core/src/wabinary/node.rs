use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use super::WaNode;

extern "C" {
    fn calloc(nmemb: usize, size: usize) -> *mut c_void;
    fn realloc(ptr: *mut c_void, size: usize) -> *mut c_void;
    fn free(ptr: *mut c_void);
    fn strlen(s: *const c_char) -> usize;
    fn strcmp(a: *const c_char, b: *const c_char) -> c_int;
}

unsafe fn xstrdup(s: *const c_char) -> *mut c_char {
    let n = strlen(s);
    let p = super::malloc(n + 1) as *mut c_char;
    if !p.is_null() { ptr::copy_nonoverlapping(s, p, n + 1); }
    p
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_new(tag: *const c_char) -> *mut WaNode {
    let n = calloc(1, core::mem::size_of::<WaNode>()) as *mut WaNode;
    if n.is_null() { return ptr::null_mut(); }
    (*n).tag = xstrdup(if tag.is_null() { c"".as_ptr() } else { tag });
    if (*n).tag.is_null() { free(n as *mut c_void); return ptr::null_mut(); }
    n
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_free(node: *mut WaNode) {
    if node.is_null() { return; }
    free((*node).tag as *mut c_void);
    for i in 0..(*node).attr_count { free(*(*node).attr_keys.add(i) as *mut c_void); free(*(*node).attr_vals.add(i) as *mut c_void); }
    free((*node).attr_keys as *mut c_void); free((*node).attr_vals as *mut c_void);
    for i in 0..(*node).child_count { wa_node_free(*(*node).children.add(i)); }
    free((*node).children as *mut c_void); free((*node).content as *mut c_void); free(node as *mut c_void);
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_set_attr(n: *mut WaNode, k: *const c_char, v: *const c_char) -> c_int {
    if (*n).attr_count >= (*n).attr_cap {
        let ncap = if (*n).attr_cap != 0 { (*n).attr_cap * 2 } else { 4 };
        let sz = ncap * core::mem::size_of::<*mut c_char>();
        let nk = realloc((*n).attr_keys as *mut c_void, sz) as *mut *mut c_char;
        let nv = if nk.is_null() { ptr::null_mut() } else { (*n).attr_keys = nk; realloc((*n).attr_vals as *mut c_void, sz) as *mut *mut c_char };
        if nv.is_null() { return -1; }
        (*n).attr_vals = nv;
        (*n).attr_cap = ncap;
    }
    let (ks, vs) = (xstrdup(k), xstrdup(v));
    *(*n).attr_keys.add((*n).attr_count) = ks;
    *(*n).attr_vals.add((*n).attr_count) = vs;
    if ks.is_null() || vs.is_null() { return -1; }
    (*n).attr_count += 1;
    0
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_add_child(n: *mut WaNode, child: *mut WaNode) -> c_int {
    if (*n).child_count >= (*n).child_cap {
        let ncap = if (*n).child_cap != 0 { (*n).child_cap * 2 } else { 4 };
        let nc = realloc((*n).children as *mut c_void, ncap * core::mem::size_of::<*mut WaNode>()) as *mut *mut WaNode;
        if nc.is_null() { return -1; }
        (*n).children = nc;
        (*n).child_cap = ncap;
    }
    *(*n).children.add((*n).child_count) = child;
    (*n).child_count += 1;
    0
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_get_attr(n: *const WaNode, key: *const c_char) -> *const c_char {
    if n.is_null() { return ptr::null(); }
    for i in 0..(*n).attr_count { if strcmp(*(*n).attr_keys.add(i), key) == 0 { return *(*n).attr_vals.add(i); } }
    ptr::null()
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_find_child(n: *const WaNode, tag: *const c_char) -> *const WaNode {
    if n.is_null() { return ptr::null(); }
    for i in 0..(*n).child_count { let c = *(*n).children.add(i); if strcmp((*c).tag, tag) == 0 { return c; } }
    ptr::null()
}

#[no_mangle]
pub unsafe extern "C" fn wa_node_dump(n: *const WaNode, indent: c_int) {
    if n.is_null() { return; }
    let (pad, tag) = (" ".repeat(indent.max(0) as usize), CStr::from_ptr((*n).tag).to_string_lossy());
    print!("{pad}<{tag}");
    for i in 0..(*n).attr_count { print!(" {}=\"{}\"", CStr::from_ptr(*(*n).attr_keys.add(i)).to_string_lossy(), CStr::from_ptr(*(*n).attr_vals.add(i)).to_string_lossy()); }
    if (*n).child_count == 0 && (*n).content_len == 0 { println!("/>"); return; }
    print!(">");
    if (*n).child_count > 0 { println!(); for i in 0..(*n).child_count { wa_node_dump(*(*n).children.add(i), indent + 2); } print!("{pad}"); }
    else if (*n).content_len > 0 { print!("[{} bytes]", (*n).content_len); }
    println!("</{tag}>");
}
