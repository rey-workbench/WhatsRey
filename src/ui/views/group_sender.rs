use gtk4::Label;

const COLORS: &[&str] = &[
    "#53bdeb", "#25d366", "#f0a500", "#e96d71", "#b48ead", "#66d9ef", "#a6e22e", "#fd971f",
];

fn hash_str(s: &str) -> usize {
    let mut h = 2166136261u32;
    for b in s.bytes() { h ^= b as u32; h = h.wrapping_mul(16777619); }
    h as usize
}

pub fn sender_label(sender: &str) -> Label {
    let disp = sender.split('@').next().unwrap_or(sender);
    let col = COLORS[hash_str(disp) % COLORS.len()];
    let esc = gtk4::glib::markup_escape_text(disp);
    let lbl = Label::new(None);
    lbl.set_markup(&format!("<span foreground=\"{col}\" weight=\"bold\" size=\"small\">{esc}</span>"));
    lbl.set_xalign(0.0);
    lbl
}
