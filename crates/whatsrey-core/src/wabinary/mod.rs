pub mod decode_str;
pub mod decode;
pub mod encode;

use core::ffi::{c_char, c_int, c_ulong, c_void};

pub const TAG_LIST_EMPTY: u8 = 0;
pub const TAG_DICT_0: u8 = 236;
pub const TAG_DICT_3: u8 = 239;
pub const TAG_AD_JID: u8 = 247;
pub const TAG_LIST_8: u8 = 248;
pub const TAG_LIST_16: u8 = 249;
pub const TAG_JID_PAIR: u8 = 250;
pub const TAG_HEX_8: u8 = 251;
pub const TAG_BINARY_8: u8 = 252;
pub const TAG_BINARY_20: u8 = 253;
pub const TAG_BINARY_32: u8 = 254;
pub const TAG_NIBBLE_8: u8 = 255;

#[repr(C)]
pub struct WaNode {
    pub tag: *mut c_char,
    pub attr_keys: *mut *mut c_char,
    pub attr_vals: *mut *mut c_char,
    pub attr_count: usize,
    pub attr_cap: usize,
    pub children: *mut *mut WaNode,
    pub child_count: usize,
    pub child_cap: usize,
    pub content: *mut u8,
    pub content_len: usize,
}

extern "C" {
    pub fn malloc(size: usize) -> *mut c_void;
    pub fn uncompress(dest: *mut u8, dest_len: *mut c_ulong, src: *const u8, src_len: c_ulong) -> c_int;
    pub fn wa_node_new(tag: *const c_char) -> *mut WaNode;
    pub fn wa_node_free(node: *mut WaNode);
    pub fn wa_node_set_attr(node: *mut WaNode, key: *const c_char, val: *const c_char) -> c_int;
    pub fn wa_node_add_child(node: *mut WaNode, child: *mut WaNode) -> c_int;
    pub fn wab_get_single_token(idx: u8) -> *const c_char;
    pub fn wab_get_double_token(dict: u8, idx: u8) -> *const c_char;
    pub fn wab_find_single_token(s: *const c_char) -> c_int;
    pub fn wab_find_double_token(s: *const c_char, dict: *mut u8, idx: *mut u8) -> c_int;
}

pub struct Reader<'a> { pub buf: &'a [u8], pub pos: usize }
impl<'a> Reader<'a> {
    pub fn u8(&mut self) -> Option<u8> { let v = *self.buf.get(self.pos)?; self.pos += 1; Some(v) }
    pub fn u16(&mut self) -> Option<u16> { let s = self.buf.get(self.pos..self.pos + 2)?; self.pos += 2; Some(u16::from_be_bytes([s[0], s[1]])) }
    pub fn u20(&mut self) -> Option<u32> { let s = self.buf.get(self.pos..self.pos + 3)?; self.pos += 3; Some(((s[0] as u32 & 0x0F) << 16) | ((s[1] as u32) << 8) | s[2] as u32) }
    pub fn u32(&mut self) -> Option<u32> { let s = self.buf.get(self.pos..self.pos + 4)?; self.pos += 4; Some(u32::from_be_bytes([s[0], s[1], s[2], s[3]])) }
    pub fn bytes(&mut self, n: usize) -> Option<&'a [u8]> { let s = self.buf.get(self.pos..self.pos.checked_add(n)?)?; self.pos += n; Some(s) }
}
