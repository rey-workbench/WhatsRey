use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, FileChooserAction, FileChooserNative, FileFilter, Image, Label, Orientation, Popover, ResponseType, Window};
use crate::ui::state::SharedUi;
use super::media_preview;

fn open_picker(pop: &Popover, btn: &Button, ui: SharedUi, kind: u8) {
    pop.popdown();
    if ui.borrow().active_jid.is_empty() { return; }
    let titles = ["Pilih Dokumen", "Pilih Foto & Video", "Pilih Audio"];
    let win = btn.root().and_then(|r| r.downcast::<Window>().ok());
    let dlg = FileChooserNative::new(Some(titles[(kind % 3) as usize]), win.as_ref(), FileChooserAction::Open, Some("Pilih"), Some("Batal"));
    if kind == 1 || kind == 2 {
        let flt = FileFilter::new();
        if kind == 1 { flt.set_name(Some("Foto & Video")); flt.add_mime_type("image/*"); flt.add_mime_type("video/*"); }
        else { flt.set_name(Some("Audio")); flt.add_mime_type("audio/*"); }
        dlg.add_filter(&flt);
    }
    let p_win = win.clone();
    dlg.connect_response(move |d, resp| {
        if resp == ResponseType::Accept {
            if let Some(path) = d.file().and_then(|f| f.path()) { media_preview::show(p_win.as_ref(), ui.clone(), path); }
        }
        d.destroy();
    });
    dlg.show();
}

fn make_item(pop: &Popover, ui: &SharedUi, icon: &str, cls: &str, label: &str, kind: u8) -> Button {
    let b = Button::new(); b.add_css_class("att-item");
    let hb = GtkBox::new(Orientation::Horizontal, 12);
    let ico = Image::from_icon_name(icon); ico.set_pixel_size(18); ico.add_css_class(cls);
    let lbl = Label::new(Some(label)); lbl.set_xalign(0.0);
    hb.append(&ico); hb.append(&lbl); b.set_child(Some(&hb));
    let (p, u) = (pop.clone(), ui.clone());
    b.connect_clicked(move |btn| open_picker(&p, btn, u.clone(), kind));
    b
}

pub fn build_attach_popover(ui: SharedUi) -> Popover {
    let pop = Popover::new(); pop.set_has_arrow(false); pop.add_css_class("msg-pop");
    let vb = GtkBox::new(Orientation::Vertical, 2); vb.add_css_class("wa-pop-box"); vb.set_size_request(190, -1);
    for (ico, cls, lbl, k) in [
        ("text-x-generic-symbolic", "att-doc", "Dokumen", 0),
        ("image-x-generic-symbolic", "att-img", "Foto & Video", 1),
        ("camera-photo-symbolic", "att-cam", "Kamera", 1),
        ("audio-x-generic-symbolic", "att-aud", "Audio", 2),
        ("face-smile-symbolic", "att-stk", "Stiker baru", 1),
    ] { vb.append(&make_item(&pop, &ui, ico, cls, lbl, k)); }
    pop.set_child(Some(&vb));
    pop
}
