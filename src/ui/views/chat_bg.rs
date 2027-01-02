use gtk4::cairo::{Context, LineCap, LineJoin};
use gtk4::prelude::*;
use gtk4::DrawingArea;

fn draw_tile(cr: &Context, ox: f64, oy: f64) {
    cr.new_sub_path(); cr.arc(ox + 22.0, oy + 22.0, 10.0, 0.0, std::f64::consts::TAU);
    cr.move_to(ox + 15.0, oy + 30.0); cr.line_to(ox + 10.0, oy + 35.0);
    cr.move_to(ox + 64.0, oy + 16.0); cr.line_to(ox + 82.0, oy + 22.0); cr.line_to(ox + 68.0, oy + 30.0); cr.close_path();
    cr.move_to(ox + 114.0, oy + 18.0); cr.line_to(ox + 114.0, oy + 32.0);
    cr.move_to(ox + 107.0, oy + 25.0); cr.line_to(ox + 121.0, oy + 25.0);
    cr.new_sub_path(); cr.arc(ox + 42.0, oy + 72.0, 11.0, 0.0, std::f64::consts::TAU);
    cr.new_sub_path(); cr.arc(ox + 42.0, oy + 73.0, 5.5, 0.25, 2.89);
    cr.move_to(ox + 96.0, oy + 82.0); cr.line_to(ox + 96.0, oy + 62.0); cr.line_to(ox + 110.0, oy + 58.0); cr.line_to(ox + 110.0, oy + 76.0);
    cr.new_sub_path(); cr.arc(ox + 92.0, oy + 82.0, 4.0, 0.0, std::f64::consts::TAU);
    cr.new_sub_path(); cr.arc(ox + 106.0, oy + 76.0, 4.0, 0.0, std::f64::consts::TAU);
    cr.new_sub_path(); cr.arc(ox + 24.0, oy + 118.0, 9.0, 0.6, 2.5);
    cr.move_to(ox + 78.0, oy + 106.0); cr.line_to(ox + 86.0, oy + 114.0); cr.line_to(ox + 78.0, oy + 122.0); cr.line_to(ox + 70.0, oy + 114.0); cr.close_path();
    cr.rectangle(ox + 112.0, oy + 108.0, 18.0, 12.0);
    cr.move_to(ox + 112.0, oy + 108.0); cr.line_to(ox + 121.0, oy + 115.0); cr.line_to(ox + 130.0, oy + 108.0);
}

pub fn build_chat_bg() -> DrawingArea {
    let area = DrawingArea::new();
    area.set_hexpand(true); area.set_vexpand(true);
    area.set_draw_func(|_, cr, w, h| {
        cr.set_source_rgb(0.067, 0.071, 0.071);
        let _ = cr.paint();
        cr.set_source_rgba(0.90, 0.92, 0.92, 0.045);
        cr.set_line_width(1.35);
        cr.set_line_cap(LineCap::Round);
        cr.set_line_join(LineJoin::Round);
        let mut y = 0;
        while y < h + 140 {
            let mut x = 0;
            while x < w + 140 {
                draw_tile(cr, x as f64 + if (y / 140) % 2 != 0 { 70.0 } else { 0.0 }, y as f64);
                x += 140;
            }
            y += 140;
        }
        let _ = cr.stroke();
    });
    area
}
