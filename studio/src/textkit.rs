//! The game's text as the game shows it: its codes (`#Y` yellow ... `#W` back to white, `#0` the
//! player character's name, `#1` the player's, `%A` a symbol: game/src/system/font.cpp), its
//! large English font (FONT/ef12x20.png and spacing.json) to preview and measure lines, and the
//! characters it can hold (Shift-JIS, as the port encodes them back: port/assets/text.cpp).

use egui::{Color32, Pos2, Rect, Ui, Vec2};
use std::path::Path;

mod table {
    include!(concat!(env!("OUT_DIR"), "/cp932.rs"));
}

/// Whether the game's text can hold this character.
pub fn encodable(c: char) -> bool {
    table::ENCODABLE.binary_search(&(c as u32)).is_ok()
}

pub const COLOURS: [(char, &str, Color32); 5] = [
    ('W', "white (the usual)", Color32::from_rgb(0xf0, 0xf0, 0xf0)),
    ('R', "red", Color32::from_rgb(0xf0, 0x60, 0x50)),
    ('G', "green", Color32::from_rgb(0x70, 0xe0, 0x70)),
    ('B', "blue", Color32::from_rgb(0x70, 0xb0, 0xff)),
    ('Y', "yellow", Color32::from_rgb(0xf0, 0xe0, 0x50)),
];

/// A piece of a line: text in a colour, or a symbol (`%X`).
#[derive(Debug, PartialEq)]
pub enum Piece {
    Text(String, Color32),
    Symbol(char, Color32),
    /// A code the game fills in elsewhere (`#a`, `#b` in the party's chat: element names), or
    /// draws nothing for.
    Code(String),
}

/// A line split at its codes, the names standing in for #0 and #1.
pub fn pieces(line: &str) -> Vec<Piece> {
    let mut out = Vec::new();
    let mut colour = COLOURS[0].2;
    let mut cur = String::new();
    let mut chars = line.chars().peekable();
    let flush = |cur: &mut String, out: &mut Vec<Piece>, colour| {
        if !cur.is_empty() {
            out.push(Piece::Text(std::mem::take(cur), colour));
        }
    };
    while let Some(c) = chars.next() {
        match (c, chars.peek().copied()) {
            ('#', Some(n)) => {
                chars.next();
                match n {
                    '0' => cur.push_str("Kite"),
                    '1' => cur.push_str("Player"),
                    _ => {
                        flush(&mut cur, &mut out, colour);
                        match COLOURS.iter().find(|(l, _, _)| *l == n) {
                            Some((_, _, col)) => colour = *col,
                            None => out.push(Piece::Code(format!("#{n}"))),
                        }
                    }
                }
            }
            ('%', Some(n)) => {
                chars.next();
                match n {
                    '%' => cur.push('%'),
                    '#' => cur.push('#'),
                    _ => {
                        flush(&mut cur, &mut out, colour);
                        out.push(Piece::Symbol(n, colour));
                    }
                }
            }
            _ => cur.push(c),
        }
    }
    flush(&mut cur, &mut out, colour);
    out
}

/// What's wrong with a line, in words.
pub fn problems(line: &str) -> Vec<String> {
    let mut out = Vec::new();
    let mut chars = line.chars().peekable();
    let mut bad: Vec<char> = Vec::new();
    while let Some(c) = chars.next() {
        if c == '«' {
            // «XX» or «XXXX»: bytes as they are.
            let hex: String = chars.clone().take_while(|&h| h != '»').collect();
            if (hex.len() == 2 || hex.len() == 4) && hex.chars().all(|h| h.is_ascii_hexdigit() && !h.is_ascii_lowercase()) {
                for _ in 0..=hex.len() {
                    chars.next();
                }
                continue;
            }
        }
        if c == '#' {
            // (any #X is a code: colours, names, and ones other parts of the game fill in)
            if chars.next().is_none() {
                out.push("A \"#\" at the end: the game reads the next character with it. \"%#\" shows a #.".into());
            }
            continue;
        }
        if c == '%' {
            if chars.next().is_none() {
                out.push("A \"%\" at the end: the game reads the next character with it. \"%%\" shows a %.".into());
            }
            continue;
        }
        if !encodable(c) && !bad.contains(&c) {
            bad.push(c);
        }
    }
    if !bad.is_empty() {
        let list: String = bad.iter().map(|c| format!("\"{c}\" ")).collect();
        out.push(format!("The game can't show {list}(it holds Shift-JIS characters)."));
    }
    out
}

/// The game's large English font: a sheet of 12×20 glyphs, 16 a row (code: ASCII - 0x20; %0-9 at
/// 0x5F, %A-Z at 0x69), and each glyph's advance.
pub struct GameFont {
    image: egui::ColorImage,
    advance: Vec<f32>,
    texture: Option<egui::TextureHandle>,
}

const CELL: Vec2 = Vec2::new(12.0, 20.0);
const KANJI_ADVANCE: f32 = 20.0;

fn glyph_code(c: char) -> Option<usize> {
    let c = c as u32;
    (0x20..0x7F).contains(&c).then(|| (c - 0x20) as usize)
}

fn symbol_code(c: char) -> Option<usize> {
    match c {
        '0'..='9' => Some(c as usize - '0' as usize + 0x5F),
        'A'..='Z' => Some(c as usize - 'A' as usize + 0x69),
        _ => None,
    }
}

impl GameFont {
    /// From an unpacked tree's FONT folder; None without one.
    pub fn load(base: &Path) -> Option<GameFont> {
        let file = std::fs::File::open(base.join("FONT").join("ef12x20.png")).ok()?;
        let mut dec = png::Decoder::new(std::io::BufReader::new(file));
        dec.set_transformations(png::Transformations::EXPAND);
        let mut reader = dec.read_info().ok()?;
        let mut buf = vec![0; reader.output_buffer_size()];
        let info = reader.next_frame(&mut buf).ok()?;
        let (w, h) = (info.width as usize, info.height as usize);
        let mut pixels = Vec::with_capacity(w * h);
        for i in 0..w * h {
            // Grey glyphs (the palette's brightness, or its alpha): white, by how much ink.
            let (ink, alpha) = match info.color_type {
                png::ColorType::Rgba => (buf[i * 4].max(buf[i * 4 + 1]).max(buf[i * 4 + 2]), buf[i * 4 + 3]),
                png::ColorType::Rgb => (buf[i * 3].max(buf[i * 3 + 1]).max(buf[i * 3 + 2]), 255),
                png::ColorType::GrayscaleAlpha => (buf[i * 2], buf[i * 2 + 1]),
                _ => (buf[i], 255),
            };
            let a = ((ink as u16 * alpha as u16) / 255) as u8;
            pixels.push(Color32::from_rgba_unmultiplied(255, 255, 255, a));
        }
        let spacing = std::fs::read_to_string(base.join("FONT").join("spacing.json")).ok()?;
        let spacing = crate::json::parse(&spacing).ok()?;
        let mut advance = vec![CELL.x; 112];
        if let Some(crate::json::Value::Obj(m)) = spacing.get("ef12x20") {
            for (k, v) in m {
                let code = usize::from_str_radix(&k[..2], 16).ok();
                if let (Some(code), Some(adj)) = (code, v.as_i64()) {
                    if code < advance.len() {
                        advance[code] = (CELL.x - adj as f32).max(1.0);
                    }
                }
            }
        }
        Some(GameFont { image: egui::ColorImage::new([w, h], pixels), advance, texture: None })
    }

    fn texture(&mut self, ctx: &egui::Context) -> egui::TextureId {
        self.texture
            .get_or_insert_with(|| ctx.load_texture("game-font", self.image.clone(), egui::TextureOptions::NEAREST))
            .id()
    }

    /// A code's glyph if the sheet has it: %A-Z run from 0x69, past the sheet's 112 after %G
    /// (the parody board's posts use them; indexing past it crashed the studio).
    fn on_sheet(&self, code: Option<usize>) -> Option<usize> {
        code.filter(|&g| g < self.advance.len())
    }

    /// A line's width in the game's pixels (Japanese characters as a full cell).
    pub fn width(&self, line: &str) -> f32 {
        pieces(line)
            .iter()
            .map(|p| match p {
                Piece::Text(t, _) => t.chars().map(|c| self.on_sheet(glyph_code(c)).map_or(KANJI_ADVANCE, |g| self.advance[g])).sum(),
                Piece::Symbol(s, _) => self.on_sheet(symbol_code(*s)).map_or(KANJI_ADVANCE, |g| self.advance[g]),
                Piece::Code(_) => 0.0,
            })
            .sum()
    }

    /// The lines drawn as the game draws them, in a message box; `limit`: the widest line the game
    /// itself uses here (a mark at that width).
    pub fn preview(&mut self, ui: &mut Ui, lines: &[String], limit: Option<f32>) {
        let scale = 1.0;
        let width = lines.iter().map(|l| self.width(l)).fold(limit.unwrap_or(0.0), f32::max).max(160.0) * scale + 24.0;
        let height = lines.len().max(1) as f32 * 22.0 * scale + 16.0;
        let (rect, _) = ui.allocate_exact_size(Vec2::new(width, height), egui::Sense::hover());
        let painter = ui.painter_at(rect);
        painter.rect_filled(rect, 6.0, Color32::from_rgba_unmultiplied(0x10, 0x30, 0x60, 0xe8));
        painter.rect_stroke(rect, 6.0, egui::Stroke::new(1.5, Color32::from_rgb(0x60, 0xa0, 0xd0)), egui::StrokeKind::Inside);
        let tex = self.texture(ui.ctx());
        let sheet = Vec2::new(self.image.size[0] as f32, self.image.size[1] as f32);
        let origin = rect.min + Vec2::new(12.0, 8.0);
        if let Some(l) = limit {
            let x = origin.x + l * scale;
            painter.line_segment([Pos2::new(x, rect.top() + 4.0), Pos2::new(x, rect.bottom() - 4.0)], egui::Stroke::new(1.0, Color32::from_rgba_unmultiplied(255, 200, 80, 120)));
        }
        let mut mesh = egui::Mesh::with_texture(tex);
        for (row, line) in lines.iter().enumerate() {
            let mut x = origin.x;
            let y = origin.y + row as f32 * 22.0 * scale;
            for p in pieces(line) {
                let (chars, colour, symbol): (Vec<char>, Color32, bool) = match p {
                    Piece::Text(t, c) => (t.chars().collect(), c, false),
                    Piece::Symbol(s, c) => (vec![s], c, true),
                    Piece::Code(code) => {
                        let r = painter.text(Pos2::new(x, y + 4.0), egui::Align2::LEFT_TOP, &code, egui::FontId::monospace(11.0), Color32::from_gray(140));
                        x += r.width() + 2.0;
                        continue;
                    }
                };
                for ch in chars {
                    let code = self.on_sheet(if symbol { symbol_code(ch) } else { glyph_code(ch) });
                    match code {
                        Some(g) => {
                            let (gx, gy) = ((g % 16) as f32 * CELL.x, (g / 16) as f32 * CELL.y);
                            let uv = Rect::from_min_size(Pos2::new(gx / sheet.x, gy / sheet.y), Vec2::new(CELL.x / sheet.x, CELL.y / sheet.y));
                            mesh.add_rect_with_uv(Rect::from_min_size(Pos2::new(x, y), CELL * scale), uv, colour);
                            x += self.advance[g] * scale;
                        }
                        None => {
                            // Japanese and symbols beyond the English sheet: the system font.
                            painter.text(Pos2::new(x, y), egui::Align2::LEFT_TOP, ch, egui::FontId::proportional(18.0 * scale), colour);
                            x += KANJI_ADVANCE * scale;
                        }
                    }
                }
            }
        }
        painter.add(egui::Shape::mesh(mesh));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn codes() {
        assert_eq!(pieces("Hi #0!"), vec![Piece::Text("Hi Kite!".into(), COLOURS[0].2)]);
        assert_eq!(pieces("a #Yb#W c").len(), 3);
        assert!(problems("Fine #Yyellow#W.").is_empty());
        assert!(problems("Filled in #a").is_empty());
        assert_eq!(problems("Ends #").len(), 1);
        assert!(problems("Δ Server «81A0»").is_empty());
        assert_eq!(problems("café").len(), 1);
        assert!(encodable('Δ') && encodable('A') && !encodable('é'));
    }
}

#[cfg(test)]
mod sheet_tests {
    use super::*;

    #[test]
    fn symbols_past_the_sheet_measure_without_a_glyph() {
        // "%I" (and every %H-%Z) is past the 112-glyph sheet: the studio panicked measuring it.
        let f = GameFont { image: egui::ColorImage::new([192, 140], vec![Color32::TRANSPARENT; 192 * 140]), advance: vec![CELL.x; 112], texture: None };
        assert_eq!(f.width("%A"), CELL.x);
        assert_eq!(f.width("%I"), KANJI_ADVANCE);
        assert_eq!(f.width("%Z hi"), KANJI_ADVANCE + 3.0 * CELL.x);
    }
}
