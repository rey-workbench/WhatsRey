use core::ffi::{c_char, c_int, CStr};
use core::ptr;

use super::tokens_table::DOUBLE_BYTE_TOKENS;
use super::{TAG_DICT_0, TAG_DICT_3};

static SINGLE_BYTE_TOKENS: &[&CStr] = &[
    c"", c"xmlstreamstart", c"xmlstreamend", c"s.whatsapp.net", c"type", c"participant",
    c"from", c"receipt", c"id", c"notification", c"disappearing_mode", c"status", c"jid",
    c"broadcast", c"user", c"devices", c"device_hash", c"to", c"offline", c"message",
    c"result", c"class", c"xmlns", c"duration", c"notify", c"iq", c"t", c"ack", c"g.us",
    c"enc", c"urn:xmpp:whatsapp:push", c"presence", c"config_value", c"picture",
    c"verified_name", c"config_code", c"key-index-list", c"contact", c"mediatype",
    c"routing_info", c"edge_routing", c"get", c"read", c"urn:xmpp:ping",
    c"fallback_hostname", c"0", c"chatstate", c"business_hours_config", c"unavailable",
    c"download_buckets", c"skmsg", c"verified_level", c"composing", c"handshake",
    c"device-list", c"media", c"text", c"fallback_ip4", c"media_conn", c"device",
    c"creation", c"location", c"config", c"item", c"fallback_ip6", c"count",
    c"w:profile:picture", c"image", c"business", c"2", c"hostname", c"call-creator",
    c"display_name", c"relaylatency", c"platform", c"abprops", c"success", c"msg",
    c"offline_preview", c"prop", c"key-index", c"v", c"day_of_week", c"pkmsg",
    c"version", c"1", c"ping", c"w:p", c"download", c"video", c"set", c"specific_hours",
    c"props", c"primary", c"unknown", c"hash", c"commerce_experience", c"last",
    c"subscribe", c"max_buckets", c"call", c"profile", c"member_since_text",
    c"close_time", c"call-id", c"sticker", c"mode", c"participants", c"value", c"query",
    c"profile_options", c"open_time", c"code", c"list", c"host", c"ts", c"contacts",
    c"upload", c"lid", c"preview", c"update", c"usync", c"w:stats", c"delivery",
    c"auth_ttl", c"context", c"fail", c"cart_enabled", c"appdata", c"category", c"atn",
    c"direct_connection", c"decrypt-fail", c"relay_id", c"mmg-fallback.whatsapp.net",
    c"target", c"available", c"name", c"last_id", c"mmg.whatsapp.net", c"categories",
    c"401", c"is_new", c"index", c"tctoken", c"ip4", c"token_id", c"latency",
    c"recipient", c"edit", c"ip6", c"add", c"thumbnail-document", c"26", c"paused",
    c"true", c"identity", c"stream:error", c"key", c"sidelist", c"background", c"audio",
    c"3", c"thumbnail-image", c"biz-cover-photo", c"cat", c"gcm", c"thumbnail-video",
    c"error", c"auth", c"deny", c"serial", c"in", c"registration", c"thumbnail-link",
    c"remove", c"00", c"gif", c"thumbnail-gif", c"tag", c"capability", c"multicast",
    c"item-not-found", c"description", c"business_hours", c"config_expo_key",
    c"md-app-state", c"expiration", c"fallback", c"ttl", c"300", c"md-msg-hist",
    c"device_orientation", c"out", c"w:m", c"open_24h", c"side_list", c"token",
    c"inactive", c"01", c"document", c"te2", c"played", c"encrypt", c"msgr", c"hide",
    c"direct_path", c"12", c"state", c"not-authorized", c"url", c"terminate",
    c"signature", c"status-revoke-delay", c"02", c"te", c"linked_accounts",
    c"trusted_contact", c"timezone", c"ptt", c"kyc-id", c"privacy_token",
    c"readreceipts", c"appointment_only", c"address", c"expected_ts", c"privacy", c"7",
    c"android", c"interactive", c"device-identity", c"enabled", c"attribute_padding",
    c"1080", c"03", c"screen_height",
];

#[no_mangle]
pub extern "C" fn wab_get_single_token(idx: u8) -> *const c_char {
    SINGLE_BYTE_TOKENS.get(idx as usize).map_or(ptr::null(), |s| s.as_ptr())
}

#[no_mangle]
pub extern "C" fn wab_get_double_token(dict_tag: u8, idx: u8) -> *const c_char {
    if !(TAG_DICT_0..=TAG_DICT_3).contains(&dict_tag) { return ptr::null(); }
    DOUBLE_BYTE_TOKENS[(dict_tag - TAG_DICT_0) as usize][idx as usize]
        .map_or(ptr::null(), |s| s.as_ptr())
}

#[no_mangle]
pub unsafe extern "C" fn wab_find_single_token(s: *const c_char) -> c_int {
    if s.is_null() { return -1; }
    let target = CStr::from_ptr(s);
    for (i, tok) in SINGLE_BYTE_TOKENS.iter().enumerate().skip(1) {
        if *tok == target { return i as c_int; }
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn wab_find_double_token(s: *const c_char, dict_out: *mut u8, idx_out: *mut u8) -> c_int {
    if s.is_null() { return -1; }
    let target = CStr::from_ptr(s);
    for (d, table) in DOUBLE_BYTE_TOKENS.iter().enumerate() {
        for (i, entry) in table.iter().enumerate() {
            if let Some(tok) = entry {
                if *tok == target {
                    *dict_out = TAG_DICT_0 + d as u8;
                    *idx_out = i as u8;
                    return 0;
                }
            }
        }
    }
    -1
}
