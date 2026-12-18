// The ALTIMIT colour themes (the style guide: the main orange one, and its blue, red and neutral
// variations).

use eframe::egui::Color32;

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Orange,
    Blue,
    Red,
    Neutral,
}

impl Kind {
    pub const ALL: [Kind; 4] = [Kind::Orange, Kind::Blue, Kind::Red, Kind::Neutral];

    pub fn name(self) -> &'static str {
        match self {
            Kind::Orange => "Orange",
            Kind::Blue => "Blue",
            Kind::Red => "Red",
            Kind::Neutral => "Neutral",
        }
    }

    pub fn from_name(s: &str) -> Kind {
        Kind::ALL.into_iter().find(|k| k.name().eq_ignore_ascii_case(s)).unwrap_or(Kind::Orange)
    }
}

#[derive(Clone, Copy)]
pub struct Theme {
    pub primary: Color32,       // the darkest of the theme: backgrounds' top
    pub secondary: Color32,     // backgrounds' middle; the native border
    pub tertiary: Color32,      // dividers and borders; selected text
    pub complementary: Color32, // shape elements; unselected text
    pub passive: Color32,       // navigation: a bar not chosen
    pub active: Color32,        // ... the chosen one
    pub window: Color32,        // a window's body (translucent)
    pub title: Color32,         // a window's title bar
    pub taskbar: Color32,
    pub text: Color32,          // body text in windows
}

const fn rgb(v: u32) -> Color32 {
    Color32::from_rgb((v >> 16) as u8, (v >> 8) as u8, v as u8)
}

const fn rgba(v: u32, a: u8) -> Color32 {
    Color32::from_rgba_premultiplied(
        ((v >> 16 & 0xFF) * a as u32 / 255) as u8,
        ((v >> 8 & 0xFF) * a as u32 / 255) as u8,
        ((v & 0xFF) * a as u32 / 255) as u8,
        a,
    )
}

pub fn get(kind: Kind) -> Theme {
    match kind {
        Kind::Orange => Theme {
            primary: rgb(0x663300),
            secondary: rgb(0xCC6633),
            tertiary: rgb(0xCC9966),
            complementary: rgb(0xE0C9A8),
            passive: rgb(0x993300),
            active: rgb(0xFF9900),
            window: rgba(0x2A1206, 235),
            title: rgb(0x3D1A08),
            taskbar: rgb(0x4A1E06),
            text: rgb(0xE8D5B8),
        },
        Kind::Blue => Theme {
            primary: rgb(0x0A0A3C),
            secondary: rgb(0x3A3AB0),
            tertiary: rgb(0x7FD3D3),
            complementary: rgb(0xC8F0F0),
            passive: rgb(0x26266E),
            active: rgb(0x8FE8E8),
            window: rgba(0x05052A, 235),
            title: rgb(0x0C0C40),
            taskbar: rgb(0x14145A),
            text: rgb(0xB8E8E8),
        },
        Kind::Red => Theme {
            primary: rgb(0x5C0000),
            secondary: rgb(0xCC1111),
            tertiary: rgb(0xE07070),
            complementary: rgb(0xF5D0D0),
            passive: rgb(0x880000),
            active: rgb(0xFF5555),
            window: rgba(0x380000, 235),
            title: rgb(0x4C0000),
            taskbar: rgb(0x600000),
            text: rgb(0xF5D8D8),
        },
        Kind::Neutral => Theme {
            primary: rgb(0x1E1E1E),
            secondary: rgb(0x5A5A5A),
            tertiary: rgb(0xA0A0A0),
            complementary: rgb(0xE6E6E6),
            passive: rgb(0x383838),
            active: rgb(0xD8D8D8),
            window: rgba(0x141414, 235),
            title: rgb(0x262626),
            taskbar: rgb(0x2C2C2C),
            text: rgb(0xE0E0E0),
        },
    }
}
