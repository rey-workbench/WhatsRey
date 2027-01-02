use gtk4::prelude::*;
use gtk4::DrawingArea;

pub fn build_chat_bg() -> DrawingArea {
    let area = DrawingArea::new();
    area.set_hexpand(true);
    area.set_vexpand(true);
    area.set_draw_func(|_, cr, w, h| {
        cr.set_source_rgb(0.043, 0.078, 0.102);
        let _ = cr.paint();
        cr.set_source_rgba(1.0, 1.0, 1.0, 0.035);
        cr.set_line_width(1.2);
        let step = 72;
        let mut y = 24;
        while y < h + step {
            let mut x = 24;
            while x < w + step {
                let (fx, fy) = (x as f64, y as f64);
                cr.arc(fx, fy, 9.0, 0.0, std::f64::consts::TAU);
                let _ = cr.stroke();
                cr.rectangle(fx + 28.0, fy - 7.0, 16.0, 12.0);
                let _ = cr.stroke();
                x += step;
            }
            y += step;
        }
    });
    area
}
