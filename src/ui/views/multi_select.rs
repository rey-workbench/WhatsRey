use std::sync::Mutex;
use gtk4::prelude::*;
use gtk4::CheckButton;

static ACTIVE: Mutex<bool> = Mutex::new(false);
static SELECTED: Mutex<Vec<String>> = Mutex::new(Vec::new());

pub fn is_active() -> bool { *ACTIVE.lock().unwrap() }

pub fn toggle() -> bool {
    let mut a = ACTIVE.lock().unwrap();
    *a = !*a;
    if !*a { SELECTED.lock().unwrap().clear(); }
    *a
}

pub fn selected_ids() -> Vec<String> { SELECTED.lock().unwrap().clone() }

pub fn make_check(msg_id: &str) -> CheckButton {
    let cb = CheckButton::new();
    let id = msg_id.to_string();
    cb.set_active(SELECTED.lock().unwrap().iter().any(|x| x == &id));
    cb.connect_toggled(move |c| {
        let mut s = SELECTED.lock().unwrap();
        if c.is_active() { if !s.contains(&id) { s.push(id.clone()); } }
        else { s.retain(|x| x != &id); }
    });
    cb
}
