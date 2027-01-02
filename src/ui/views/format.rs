use gtk4::glib::markup_escape_text;

fn wrap_delim(s: &str, ch: char, open: &str, close: &str) -> String {
    let mut out = String::with_capacity(s.len());
    let chars: Vec<char> = s.chars().collect();
    let mut i = 0;
    while i < chars.len() {
        if chars[i] == ch {
            if let Some(rel) = chars[i + 1..].iter().position(|&c| c == ch) {
                if rel > 0 {
                    out.push_str(open);
                    for &c in &chars[i + 1..i + 1 + rel] { out.push(c); }
                    out.push_str(close);
                    i += rel + 2;
                    continue;
                }
            }
        }
        out.push(chars[i]);
        i += 1;
    }
    out
}

pub fn to_pango(text: &str) -> String {
    let esc = markup_escape_text(text).to_string();
    let s = wrap_delim(&esc, '`', "<tt>", "</tt>");
    let s = wrap_delim(&s, '*', "<b>", "</b>");
    let s = wrap_delim(&s, '_', "<i>", "</i>");
    wrap_delim(&s, '~', "<s>", "</s>")
}
