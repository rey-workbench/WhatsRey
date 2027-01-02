use std::sync::OnceLock;

pub fn is_dev() -> bool {
    static DEV: OnceLock<bool> = OnceLock::new();
    *DEV.get_or_init(|| {
        cfg!(debug_assertions)
            || std::env::var("WHATSREY_DEV").is_ok_and(|v| v == "1" || v.eq_ignore_ascii_case("true"))
    })
}

#[macro_export]
macro_rules! log_dev {
    ($tag:expr, $($arg:tt)*) => {
        if $crate::config::log::is_dev() {
            eprintln!("[{}] {}", $tag, format_args!($($arg)*));
        }
    };
}
