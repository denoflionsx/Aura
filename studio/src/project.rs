//! Where things are: the game's folder (the executable, base.zip, mods/), the unpacked base data
//! the studio reads (`imoq --unpack`, written once into `<game>/studio/base`), and the mod being
//! edited (`<game>/mods/<name>`, an unpacked tree's layout holding only what the mod changes, as
//! the game reads mods: docs/modernization.md, "Packaging, part 2").

use crate::json::{self, Value};
use std::path::{Path, PathBuf};
use std::process::{Child, Command};

/// The studio's own settings, beside its executable: `imoq_studio.json`.
#[derive(Clone, Default)]
pub struct Settings {
    pub game_dir: Option<PathBuf>,
    pub mod_name: Option<String>,
    pub blender: Option<PathBuf>,
}

fn settings_path() -> PathBuf {
    let exe = std::env::current_exe().unwrap_or_default();
    exe.parent().map(|d| d.join("imoq_studio.json")).unwrap_or_else(|| PathBuf::from("imoq_studio.json"))
}

impl Settings {
    pub fn load() -> Settings {
        let Ok(t) = std::fs::read_to_string(settings_path()) else {
            return Settings::default();
        };
        let Ok(v) = json::parse(&t) else {
            return Settings::default();
        };
        Settings {
            game_dir: v.get("game").and_then(Value::as_str).map(PathBuf::from),
            mod_name: v.get("mod").and_then(Value::as_str).map(str::to_owned),
            blender: v.get("blender").and_then(Value::as_str).map(PathBuf::from),
        }
    }

    pub fn save(&self) {
        let mut m = Vec::new();
        if let Some(g) = &self.game_dir {
            m.push(("game".to_owned(), Value::Str(g.to_string_lossy().into_owned())));
        }
        if let Some(n) = &self.mod_name {
            m.push(("mod".to_owned(), Value::Str(n.clone())));
        }
        if let Some(b) = &self.blender {
            m.push(("blender".to_owned(), Value::Str(b.to_string_lossy().into_owned())));
        }
        let _ = std::fs::write(settings_path(), json::dumps(&Value::Obj(m), None));
    }
}

/// The game's executable in a folder: the windowed game, or its headless build.
pub fn game_exe(game: &Path) -> Option<PathBuf> {
    let names: &[&str] = if cfg!(windows) { &["imoq.exe"] } else { &["imoq"] };
    names.iter().map(|n| game.join(n)).find(|p| p.is_file())
}

/// Whether a folder looks like the game's: its executable is there.
pub fn is_game_dir(game: &Path) -> bool {
    game_exe(game).is_some()
}

pub fn base_dir(game: &Path) -> PathBuf {
    game.join("studio").join("base")
}

/// A base tree that unpacking finished (it writes DATA.BIN.json last of DATA.BIN; TEXT exists).
pub fn base_ready(game: &Path) -> bool {
    let b = base_dir(game);
    b.join("TEXT").is_dir() && b.join("DATA").join("DATA.BIN.json").is_file()
}

pub fn mods_dir(game: &Path) -> PathBuf {
    game.join("mods")
}

/// The folder mods in the mods folder (zips and the game's cache aside).
pub fn list_mods(game: &Path) -> Vec<String> {
    let mut out: Vec<String> = std::fs::read_dir(mods_dir(game))
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| e.path().is_dir())
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .filter(|n| !n.starts_with('.'))
        .collect();
    out.sort_by_key(|n| n.to_lowercase());
    out
}

/// A name a folder can have on every system.
pub fn valid_mod_name(name: &str) -> bool {
    let n = name.trim();
    !n.is_empty() && n.len() <= 64 && !n.starts_with('.') && !n.starts_with('-') && !n.starts_with('+') && !n.starts_with('#')
        && n.chars().all(|c| c.is_alphanumeric() || " -_'()!.".contains(c))
}

/// Starts `imoq --unpack <base>` in the game's folder (it shows its own progress window).
pub fn start_unpack(game: &Path) -> std::io::Result<Child> {
    let exe = game_exe(game).ok_or_else(|| std::io::Error::other("the game's executable isn't in that folder"))?;
    let base = base_dir(game);
    std::fs::create_dir_all(&base)?;
    Command::new(exe).arg("--unpack").arg(&base).current_dir(game).spawn()
}

/// Starts the game, the mods folder's mods loaded as it loads them (load_order.txt: a mod it
/// doesn't list comes after the listed ones, turned on).
pub fn start_game(game: &Path) -> std::io::Result<Child> {
    let exe = game_exe(game).ok_or_else(|| std::io::Error::other("the game's executable isn't in that folder"))?;
    Command::new(exe).current_dir(game).spawn()
}

/// Whether load_order.txt turns this mod off (a line `-name`).
pub fn mod_turned_off(game: &Path, name: &str) -> bool {
    let Ok(t) = std::fs::read_to_string(mods_dir(game).join("load_order.txt")) else {
        return false;
    };
    t.lines().any(|l| l.trim() == format!("-{name}"))
}

/// Turns the mod on in load_order.txt (drops its `-` line).
pub fn turn_mod_on(game: &Path, name: &str) -> std::io::Result<()> {
    let p = mods_dir(game).join("load_order.txt");
    let t = std::fs::read_to_string(&p)?;
    let off = format!("-{name}");
    let kept: Vec<&str> = t.lines().map(|l| if l.trim() == off { &l[1..] } else { l }).collect();
    std::fs::write(&p, kept.join("\n") + "\n")
}
