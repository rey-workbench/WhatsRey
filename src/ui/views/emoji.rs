use gtk4::prelude::*;
use gtk4::{Button, FlowBox, Popover};
use crate::ui::state::SharedUi;

const EMOJIS: &[&str] = &[
    "😀", "😂", "🥹", "😍", "🥰", "😘", "😎", "🤔",
    "😢", "😭", "😡", "😱", "🤯", "😴", "🥳", "🤗",
    "👍", "👎", "👏", "🙏", "🤝", "❤️", "🔥", "✨",
    "💯", "🎉", "✅", "❌", "⚡", "🚀", "👀", "💀",
];

pub fn build_emoji_popover(ui: SharedUi) -> Popover {
    let pop = Popover::new();
    let grid = FlowBox::builder().max_children_per_line(8).selection_mode(gtk4::SelectionMode::None).build();
    for &em in EMOJIS {
        let btn = Button::with_label(em);
        btn.add_css_class("icon-btn");
        let ui_c = ui.clone();
        let p_c = pop.clone();
        btn.connect_clicked(move |_| {
            if let Some(e) = ui_c.borrow().entry.as_ref() {
                let mut pos = e.position();
                e.insert_text(em, &mut pos);
                e.set_position(pos);
            }
            p_c.popdown();
        });
        grid.insert(&btn, -1);
    }
    pop.set_child(Some(&grid));
    pop
}
