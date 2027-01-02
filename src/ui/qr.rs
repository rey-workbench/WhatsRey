use gtk4::prelude::*;
use gtk4::DrawingArea;
use qrcode::{Color, QrCode};

pub fn bind(area: &DrawingArea, payload: String) {
    area.set_draw_func(move |_, cr, w, h| {
        let Ok(code) = QrCode::new(payload.as_bytes()) else { return; };
        let n = code.width() as f64;
        let pad = 16.0;
        let cell = ((w.min(h) as f64 - pad * 2.0) / n).max(1.0);
        let ox = (w as f64 - cell * n) / 2.0;
        let oy = (h as f64 - cell * n) / 2.0;
        cr.set_source_rgb(1.0, 1.0, 1.0);
        let _ = cr.paint();
        cr.set_source_rgb(0.0, 0.0, 0.0);
        for y in 0..code.width() {
            for x in 0..code.width() {
                if code[(x, y)] == Color::Dark {
                    cr.rectangle(ox + x as f64 * cell, oy + y as f64 * cell, cell, cell);
                }
            }
        }
        let _ = cr.fill();
    });
}
