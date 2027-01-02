use std::cell::RefCell;
use std::rc::Rc;
use std::sync::mpsc::Sender;
use gtk4::{Box as GtkBox, DrawingArea, Entry, Label, ListBox, Paned, ScrolledWindow, Stack};
use crate::wa::UiCmd;

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum FilterMode { All, Unread, Group }

#[derive(Clone, Default)]
pub struct ReplyTarget {
    pub id: String,
    pub sender: String,
    pub text: String,
}

pub struct UiState {
    pub active_jid: String,
    pub filter: FilterMode,
    pub search_query: String,
    pub rendering_contacts: bool,
    pub contact_info_open: bool,
    pub privacy_blur: bool,
    pub connected: bool,
    pub reply: Option<ReplyTarget>,
    pub cmd_tx: Sender<UiCmd>,
    pub contacts_list: Option<ListBox>,
    pub chat_box: Option<GtkBox>,
    pub chat_scroll: Option<ScrolledWindow>,
    pub chat_title: Option<Label>,
    pub chat_sub: Option<Label>,
    pub chat_avatar: Option<Label>,
    pub reply_bar: Option<GtkBox>,
    pub reply_title: Option<Label>,
    pub reply_preview: Option<Label>,
    pub entry: Option<Entry>,
    pub ci_box: Option<GtkBox>,
    pub ci_paned: Option<Paned>,
    pub side_stack: Option<Stack>,
    pub set_sub_box: Option<GtkBox>,
    pub root_stack: Option<Stack>,
    pub qr_area: Option<DrawingArea>,
    pub status_lbl: Option<Label>,
}

pub type SharedUi = Rc<RefCell<UiState>>;

impl UiState {
    pub fn new(cmd_tx: Sender<UiCmd>) -> SharedUi {
        Rc::new(RefCell::new(Self {
            active_jid: String::new(),
            filter: FilterMode::All,
            search_query: String::new(),
            rendering_contacts: false,
            contact_info_open: false,
            privacy_blur: false,
            connected: false,
            reply: None,
            cmd_tx,
            contacts_list: None,
            chat_box: None,
            chat_scroll: None,
            chat_title: None,
            chat_sub: None,
            chat_avatar: None,
            reply_bar: None,
            reply_title: None,
            reply_preview: None,
            entry: None,
            ci_box: None,
            ci_paned: None,
            side_stack: None,
            set_sub_box: None,
            root_stack: None,
            qr_area: None,
            status_lbl: None,
        }))
    }
}
