pub mod tokens_table;
pub mod tokens;
pub mod decode;
pub mod encode;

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

#[derive(Debug, Clone, Default)]
pub struct Node {
    pub tag: String,
    pub attrs: Vec<(String, String)>,
    pub children: Vec<Node>,
    pub content: Vec<u8>,
}

impl Node {
    pub fn new(tag: &str) -> Self { Self { tag: tag.to_string(), ..Default::default() } }
    pub fn bin(tag: &str, data: Vec<u8>) -> Self { Self { tag: tag.to_string(), content: data, ..Default::default() } }
    pub fn with_attr(mut self, k: &str, v: &str) -> Self { self.attrs.push((k.into(), v.into())); self }
    pub fn set_attr(&mut self, k: &str, v: &str) {
        match self.attrs.iter_mut().find(|(ak, _)| ak == k) {
            Some(slot) => slot.1 = v.into(),
            None => self.attrs.push((k.into(), v.into())),
        }
    }
    pub fn add_child(&mut self, c: Node) { self.children.push(c); }
    pub fn attr(&self, k: &str) -> Option<&str> { self.attrs.iter().find(|(ak, _)| ak == k).map(|(_, v)| v.as_str()) }
    pub fn child(&self, tag: &str) -> Option<&Node> { self.children.iter().find(|c| c.tag == tag) }
}
