use gtk4::gdk::Display;
use gtk4::CssProvider;

const WA_DARK_CSS: &str = r#"
window { background: #161717; color: #e9edef; font-family: "Segoe UI", "Helvetica Neue", Arial, Ubuntu, "Noto Sans", sans-serif; }
scrolledwindow undershoot, scrolledwindow overshoot { background: none; }
.wa-rail { background: #1d1f1f; border-right: 1px solid #2b2d2d; padding: 10px 6px; }
.rail-btn { background: transparent; color: #aebac1; border: none; box-shadow: none; border-radius: 999px; min-width: 40px; min-height: 40px; padding: 0; }
.rail-btn:hover { background: rgba(255,255,255,0.08); color: #e9edef; }
.rail-active { background: #2e3030; color: #e9edef; }
.wa-sidebar { background: #161717; border-right: 1px solid #2b2d2d; }
.sidebar-title { font-size: 20px; font-weight: 700; color: #e9edef; }
.icon-btn, .icon-btn > button { background: transparent; color: #f7f8fa; border: none; box-shadow: none; border-radius: 999px; min-width: 34px; min-height: 34px; padding: 0; }
.icon-btn:hover, .icon-btn > button:hover, .icon-btn > button:checked { background: rgba(255,255,255,0.08); color: #ffffff; }
.new-chat-btn { background: #25d366; color: #111b21; border: none; border-radius: 999px; min-width: 36px; min-height: 36px; padding: 0; font-weight: 700; }
.new-chat-btn:hover { background: #2fe070; }
.wa-search { background: #242626; color: #e9edef; border: 1.5px solid transparent; border-radius: 20px; padding: 6px 14px; min-height: 34px; }
.wa-search:focus-within { border: 1.5px solid #25d366; }
.wa-chip { background: transparent; color: #9aa0a6; border: 1px solid #2e3030; border-radius: 999px; padding: 4px 12px; font-size: 12px; font-weight: 600; min-height: 28px; }
.wa-chip:hover { background: #242626; color: #e9edef; }
.wa-chip-active { background: #103529; color: #25d366; border-color: transparent; }
.wa-list { background: transparent; }
.wa-list row { background: transparent; border-radius: 12px; margin: 1px 8px; padding: 0; }
.wa-list row:hover { background: #242626; }
.wa-list row:selected { background: #2a2f32; }
.contact-name { font-size: 14px; font-weight: 600; color: #e9edef; }
.contact-preview { font-size: 12px; color: #8696a0; }
.contact-time { font-size: 11px; color: #8696a0; }
.unread-badge { background: #25d366; color: #111b21; font-size: 11px; font-weight: 700; border-radius: 999px; padding: 0 5px; min-width: 18px; min-height: 18px; }
.avatar-circle { background: #2a3942; color: #e9edef; border-radius: 999px; font-weight: 700; }
.wa-chat-hdr { background: #161717; border-bottom: 1px solid #2b2d2d; padding: 6px 16px; min-height: 54px; }
.chat-title { font-size: 15px; font-weight: 600; color: #e9edef; }
.chat-sub { font-size: 12px; color: #8696a0; }
.wa-chat-bg, .wa-chat-bg viewport { background: transparent; }
.date-pill { background: #1d1f1f; color: #aebac1; font-size: 12px; font-weight: 500; border-radius: 8px; padding: 5px 12px; margin: 8px 0; }
.bubble-me { background: #144d37; color: #e9edef; border-radius: 8px 0px 8px 8px; padding: 6px 10px; }
.bubble-them { background: #242626; color: #e9edef; border-radius: 0px 8px 8px 8px; padding: 6px 10px; }
.bubble-text { font-size: 14px; color: #e9edef; }
.msg-deleted { font-size: 14px; font-style: italic; color: #8696a0; }
.bubble-time { font-size: 10px; color: #aebac1; opacity: 0.8; }
.bubble-quote { background: rgba(0,0,0,0.28); border-left: 4px solid #f15c6d; border-radius: 6px; padding: 6px 10px; }
.bubble-quote-peer { border-left-color: #7f66ff; }
.quote-who-me { font-size: 12px; font-weight: 600; color: #f15c6d; }
.quote-who-them { font-size: 12px; font-weight: 600; color: #7f66ff; }
.quote-txt { font-size: 12px; color: #aebac1; }
.react-pill { background: #1d1f1f; border: 1px solid #2b2d2d; border-radius: 999px; padding: 1px 6px; font-size: 13px; }
.wa-composer-wrap { background: #161717; padding: 8px 14px; }
.wa-composer-pill { background: #242626; border-radius: 24px; padding: 4px 10px; min-height: 44px; }
.wa-composer-entry { background: transparent; color: #e9edef; border: none; box-shadow: none; font-size: 14px; }
.wa-reply-bar { background: #1d282f; border-left: 4px solid #25d366; border-radius: 8px; padding: 6px 10px; margin-bottom: 6px; }
.wa-ci { background: #161717; border-left: 1px solid #2b2d2d; }
.ci-act-circle { background: #242626; color: #e9edef; border: none; border-radius: 999px; min-width: 44px; min-height: 44px; padding: 0; }
.ci-act-circle:hover { background: #2e3030; }
.ci-row { background: transparent; border: none; padding: 10px 16px; border-radius: 8px; color: #e9edef; }
.ci-row:hover { background: #242626; }
.ci-danger { color: #f15c6d; }
.auth-bg { background: #fcf5eb; }
.auth-brand { color: #25d366; font-size: 20px; font-weight: 700; }
.auth-card { background: #ffffff; color: #111b21; border: 1px solid #d1d7db; border-radius: 24px; padding: 40px 48px; }
.auth-title { color: #111b21; font-size: 26px; font-weight: 400; margin-bottom: 6px; }
.auth-step { color: #111b21; font-size: 15px; }
.auth-num { background: #f0f2f5; color: #111b21; border: 1px solid #d1d7db; border-radius: 999px; min-width: 24px; min-height: 24px; font-size: 12px; font-weight: 600; }
.auth-link { background: transparent; color: #008069; border: none; box-shadow: none; padding: 4px 0; font-size: 14px; font-weight: 600; }
.auth-entry { background: #ffffff; color: #111b21; border: 1px solid #d1d7db; border-radius: 8px; padding: 6px 10px; }
.auth-btn { background: #25d366; color: #111b21; border: none; border-radius: 8px; padding: 6px 14px; font-weight: 600; }
.auth-foot { color: #54656f; font-size: 12px; }
.load-bg { background: #161717; }
.load-title { font-size: 16px; color: #e9edef; font-weight: 500; }
.sync-pb trough { background: #2a2f32; min-height: 3px; min-width: 0; border-radius: 2px; }
.sync-pb progress { background: #25d366; min-height: 3px; min-width: 0; border-radius: 2px; }
.load-out-btn { background: transparent; color: #25d366; border: 1px solid #2b2d2d; border-radius: 999px; padding: 6px 20px; font-weight: 600; }
@keyframes wa_shim { 0% { opacity: 0.35; } 50% { opacity: 0.85; } 100% { opacity: 0.35; } }
.shimmer-row { background: #242626; border-radius: 10px; animation: wa_shim 1.2s ease-in-out infinite; min-height: 54px; margin: 4px 10px; }
.msg-menu-item { background: transparent; color: #e9edef; border: none; border-radius: 10px; padding: 8px 12px; font-size: 13px; }
.msg-menu-item:hover { background: #242626; }
.msg-pop > contents { background: transparent; border: none; box-shadow: none; padding: 0; }
.wa-pop-box { background: #1d1f1f; border: 1px solid #2e3030; border-radius: 16px; padding: 8px; box-shadow: 0 6px 20px rgba(0,0,0,0.55); }
.att-item { background: transparent; color: #e9edef; border: none; border-radius: 12px; padding: 8px 12px; font-size: 14px; }
.att-item:hover { background: #242626; } .att-item:active { background: #2a2f32; }
.att-doc { color: #7f66ff; } .att-img { color: #007bfc; } .att-cam { color: #ff2e74; } .att-aud { color: #ef6c00; } .att-stk { color: #25d366; }
.emoji-btn { background: transparent; border: none; border-radius: 8px; font-family: "Noto Color Emoji"; font-size: 22px; min-width: 36px; min-height: 36px; padding: 2px; }
.emoji-btn:hover { background: #2e3030; }
.em-tab { background: transparent; color: #8696a0; border: none; border-bottom: 2px solid transparent; border-radius: 0; padding: 6px 4px; }
.em-tab:hover { color: #f7f8fa; }
.em-tab-active { color: #f7f8fa; border-bottom: 2px solid #25d366; }
.bubble-img { border-radius: 10px; }
.wa-preview-win { background: #161717; color: #e9edef; }
.preview-card { background: #111b21; border-radius: 12px; padding: 36px 56px; }
.send-btn-lg { background: #25d366; color: #111b21; border: none; border-radius: 24px; min-width: 44px; min-height: 44px; }
"#;

pub fn install_css() {
    let p = CssProvider::new();
    p.load_from_data(WA_DARK_CSS);
    if let Some(d) = Display::default() {
        gtk4::style_context_add_provider_for_display(&d, &p, gtk4::STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
}
