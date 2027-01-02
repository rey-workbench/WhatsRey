pub mod theme;
pub mod qr;
pub mod state;
pub mod views;

use std::sync::mpsc;
use gtk4::prelude::*;
use gtk4::{Application, ApplicationWindow, Box as GtkBox, Orientation, Paned, Stack};
use crate::config::{APP_ID, APP_NAME};
use crate::store::chat;
use crate::wa::{session::WaSession, spawn_worker, WaEvent};
use state::UiState;
use views::{auth, chat_header, chat_view, composer, contact_info, contacts, loading, rail, settings_menu, settings_sub, side_panels, sidebar};

pub fn run() {
    chat::init();
    let app = Application::builder().application_id(APP_ID).build();
    app.connect_activate(build_ui);
    app.run();
}

fn build_ui(app: &Application) {
    theme::install_css();
    if let Some(d) = gtk4::gdk::Display::default() {
        gtk4::IconTheme::for_display(&d).add_search_path("assets");
    }
    gtk4::Window::set_default_icon_name(APP_ID);
    let (ev_tx, ev_rx) = mpsc::channel::<WaEvent>();
    let ui = UiState::new(spawn_worker(ev_tx));

    let win = ApplicationWindow::builder()
        .application(app).title(APP_NAME).icon_name(APP_ID).default_width(1120).default_height(720).build();

    let center = GtkBox::new(Orientation::Vertical, 0); center.set_hexpand(true);
    center.append(&chat_header::build_chat_header(ui.clone())); center.append(&chat_view::build_chat_view(ui.clone())); center.append(&composer::build_composer(ui.clone()));

    let right_paned = Paned::new(Orientation::Horizontal);
    right_paned.set_start_child(Some(&center)); right_paned.set_end_child(Some(&contact_info::build_contact_info(ui.clone())));
    right_paned.set_resize_start_child(true); right_paned.set_shrink_start_child(false); right_paned.set_resize_end_child(false); right_paned.set_shrink_end_child(false);
    ui.borrow_mut().ci_paned = Some(right_paned.clone());

    let side_stack = Stack::new();
    side_stack.add_named(&sidebar::build_sidebar(ui.clone()), Some("chats"));
    side_stack.add_named(&side_panels::build_calls(ui.clone()), Some("calls"));
    side_stack.add_named(&side_panels::build_status(ui.clone()), Some("status"));
    side_stack.add_named(&side_panels::build_channels(ui.clone()), Some("channels"));
    side_stack.add_named(&side_panels::build_communities(ui.clone()), Some("communities"));
    side_stack.add_named(&settings_menu::build_settings_menu(ui.clone()), Some("settings"));
    side_stack.add_named(&settings_sub::build_settings_sub(ui.clone()), Some("set_sub"));
    ui.borrow_mut().side_stack = Some(side_stack.clone());

    let main_paned = Paned::new(Orientation::Horizontal);
    main_paned.set_start_child(Some(&side_stack)); main_paned.set_end_child(Some(&right_paned));
    main_paned.set_position(340); main_paned.set_resize_start_child(false); main_paned.set_shrink_start_child(false); main_paned.set_resize_end_child(true);

    let shell = GtkBox::new(Orientation::Horizontal, 0); shell.append(&rail::build_rail(ui.clone())); shell.append(&main_paned);
    let root_stack = Stack::new(); root_stack.set_vexpand(true);
    root_stack.add_named(&auth::build_auth_overlay(ui.clone()), Some("auth"));
    root_stack.add_named(&loading::build_loading_view(ui.clone()), Some("loading"));
    root_stack.add_named(&shell, Some("app"));
    let paired = WaSession::load_or_new().username != 0;
    root_stack.set_visible_child_name(if paired { "loading" } else { "auth" });
    ui.borrow_mut().root_stack = Some(root_stack.clone());
    win.set_child(Some(&root_stack));

    let ui_ev = ui.clone();
    crate::log_dev!("ui", "window ready (paired={paired})");
    gtk4::glib::timeout_add_local(std::time::Duration::from_millis(100), move || {
        while let Ok(ev) = ev_rx.try_recv() {
            crate::log_dev!("ui", "event={ev:?}");
            let s = ui_ev.borrow();
            match ev {
                WaEvent::State(st, d) => {
                    if let Some(l) = &s.status_lbl { l.set_text(&format!("{st} {d}")); }
                    if st == "CONNECTED" {
                        if let Some(rs) = &s.root_stack { rs.set_visible_child_name("app"); }
                        drop(s); ui_ev.borrow_mut().connected = true; contacts::refresh_contacts(&ui_ev);
                    } else if st == "AUTH" {
                        if let Some(rs) = &s.root_stack { rs.set_visible_child_name("auth"); }
                        drop(s); ui_ev.borrow_mut().connected = false;
                    }
                }
                WaEvent::Qr(payload) => {
                    if let Some(qa) = &s.qr_area { qr::bind(qa, payload); qa.queue_draw(); }
                    if let Some(rs) = &s.root_stack { rs.set_visible_child_name("auth"); }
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
