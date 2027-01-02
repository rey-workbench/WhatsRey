use std::cell::Cell;
use std::path::Path;
use std::rc::Rc;
use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, Orientation, Picture, ScrolledWindow, Window};

pub fn show(parent: Option<&Window>, path: &Path) {
    let win = Window::builder().title("Pratinjau Gambar").default_width(820).default_height(620).build();
    if let Some(p) = parent { win.set_transient_for(Some(p)); }
    let root = GtkBox::new(Orientation::Vertical, 0);
    let bar = GtkBox::new(Orientation::Horizontal, 6);
    bar.set_margin_start(8); bar.set_margin_end(8); bar.set_margin_top(6); bar.set_margin_bottom(6);

    let pic = Picture::for_filename(path);
    pic.set_can_shrink(true);
    let zoom = Rc::new(Cell::new(1.0f64));
    let zin = Button::with_label("+");
    let zout = Button::with_label("-");
    let zfit = Button::with_label("100%");
    let close = Button::with_label("Tutup");

    let apply = {
        let p = pic.clone();
        move |z: f64| {
            let s = (z * 600.0) as i32;
            p.set_size_request(s, s);
        }
    };
    { let (z, a) = (zoom.clone(), apply.clone()); zin.connect_clicked(move |_| { let v = (z.get() * 1.25).min(4.0); z.set(v); a(v); }); }
    { let (z, a) = (zoom.clone(), apply.clone()); zout.connect_clicked(move |_| { let v = (z.get() / 1.25).max(0.25); z.set(v); a(v); }); }
    { let (z, p) = (zoom.clone(), pic.clone()); zfit.connect_clicked(move |_| { z.set(1.0); p.set_size_request(-1, -1); }); }
    { let w = win.clone(); close.connect_clicked(move |_| w.close()); }

    bar.append(&zin); bar.append(&zout); bar.append(&zfit); bar.append(&close);
    let sc = ScrolledWindow::builder().hexpand(true).vexpand(true).child(&pic).build();
    root.append(&bar); root.append(&sc);
    win.set_child(Some(&root));
    win.present();
}
