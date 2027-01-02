use gtk4::prelude::*;
use gtk4::{gio, gdk, DropTarget, Widget, Window};
use crate::ui::state::SharedUi;
use super::media_preview;

pub fn attach_drop_target(widget: &impl IsA<Widget>, ui: SharedUi) {
    let dt = DropTarget::new(gio::File::static_type(), gdk::DragAction::COPY);
    let w = widget.as_ref().clone();
    dt.connect_drop(move |_, val, _, _| {
        let Ok(file) = val.get::<gio::File>() else { return false; };
        let Some(path) = file.path() else { return false; };
        let win = w.root().and_then(|r| r.downcast::<Window>().ok());
        media_preview::show(win.as_ref(), ui.clone(), path);
        true
    });
    widget.add_controller(dt);
}
