pub mod theme;
pub mod qr;
pub mod state;
pub mod views;

use std::sync::mpsc;
use gtk4::prelude::*;
use gtk4::{Application, ApplicationWindow, Box as GtkBox, Orientation, Overlay, Paned};
use crate::config::{APP_ID, APP_NAME};
use crate::store::chat;
use crate::wa::{spawn_worker, WaEvent};
use state::UiState;
use views::{auth, chat_header, chat_view, composer, contact_info, contacts, rail, sidebar};

pub fn run() {
    chat::init();
    let app = Application::builder().application_id(APP_ID).build();
    app.connect_activate(build_ui);
    app.run();
}

fn build_ui(app: &Application) {
    theme::install_css();
    let (ev_tx, ev_rx) = mpsc::channel::<WaEvent>();
    let ui = UiState::new(spawn_worker(ev_tx));

    let win = ApplicationWindow::builder()
        .application(app).title(APP_NAME).default_width(1160).default_height(740).build();

    let center = GtkBox::new(Orientation::Vertical, 0);
    center.set_hexpand(true);
    center.append(&chat_header::build_chat_header(ui.clone()));
    center.append(&chat_view::build_chat_view(ui.clone()));
    center.append(&composer::build_composer(ui.clone()));

    let right_paned = Paned::new(Orientation::Horizontal);
    right_paned.set_start_child(Some(&center));
    right_paned.set_end_child(Some(&contact_info::build_contact_info(ui.clone())));
    right_paned.set_resize_start_child(true);
    right_paned.set_resize_end_child(false);
    ui.borrow_mut().ci_paned = Some(right_paned.clone());

    let main_paned = Paned::new(Orientation::Horizontal);
    main_paned.set_start_child(Some(&sidebar::build_sidebar(ui.clone())));
    main_paned.set_end_child(Some(&right_paned));
    main_paned.set_position(320);
    main_paned.set_resize_start_child(false);
    main_paned.set_resize_end_child(true);

    let shell = GtkBox::new(Orientation::Horizontal, 0);
    shell.append(&rail::build_rail(ui.clone()));
    shell.append(&main_paned);

    let root_overlay = Overlay::new();
    root_overlay.set_child(Some(&shell));
    root_overlay.add_overlay(&auth::build_auth_overlay(ui.clone()));
    win.set_child(Some(&root_overlay));

    let ui_ev = ui.clone();
    gtk4::glib::timeout_add_local(std::time::Duration::from_millis(100), move || {
        while let Ok(ev) = ev_rx.try_recv() {
            let s = ui_ev.borrow();
            match ev {
                WaEvent::State(st, d) => {
                    if let Some(l) = &s.status_lbl { l.set_text(&format!("{st} {d}")); }
                    if st == "CONNECTED" { if let Some(a) = &s.auth_box { a.set_visible(false); } }
                }
                WaEvent::Qr(payload) => {
                    if let Some(qa) = &s.qr_area { qr::bind(qa, payload); qa.queue_draw(); }
                    if let Some(a) = &s.auth_box { a.set_visible(true); }
                }
                WaEvent::Refresh => {
                    drop(s);
                    contacts::refresh_contacts(&ui_ev);
                    chat_view::refresh_messages(&ui_ev);
                }
            }
        }
        gtk4::glib::ControlFlow::Continue
    });

    win.present();
}
