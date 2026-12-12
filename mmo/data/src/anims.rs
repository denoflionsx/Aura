//! Enemy animations as the AI reads them (docs/mmo-server.md, milestone 4e): each model's
//! animations (`ccEntry::anm`: 0 atc0, 1 atc1, 2 mag0, 3 mag1, 4 ski0, 5 ski1, 6 standing,
//! 7 moving, 8 and 9 hit, 10 down; races G and T have up to 13, their own after), each its length, whether it loops, and its notes (an attack's
//! hit is note 0x8005, a spell's or skill's start 0x8003).
//!
//! The names come from the race files' tables, and which table each kind uses from the enemy
//! table's source (anm_tables.json, made by mmo/tools/gen_anm_tables.py: an unpacked base can't
//! name a kind's table); the animations from the admin's unpacked base (`imoq --unpack`: DATA/DATA.BIN/enemy/<file>.CCS/animations/<name>.json).

use crate::files;
use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::OnceLock;

#[derive(serde::Deserialize)]
struct AnmTables {
    tables: HashMap<String, Vec<String>>,
    kinds: Vec<Option<String>>,
}

fn anm_tables() -> &'static AnmTables {
    static T: OnceLock<AnmTables> = OnceLock::new();
    T.get_or_init(|| serde_json::from_str(include_str!("anm_tables.json")).expect("anm_tables.json"))
}

/// The animation tables by name (`e1x1AnmTbl`: its chunk names, "" where the model has none).
pub fn tables() -> &'static HashMap<String, Vec<String>> {
    &anm_tables().tables
}

/// The table a kind of the game's own enemy table uses (`entry.anm`).
pub fn kind_table(kind: i32) -> Option<&'static str> {
    usize::try_from(kind).ok().and_then(|k| anm_tables().kinds.get(k)).and_then(|t| t.as_deref())
}

#[derive(Clone, Debug, PartialEq)]
pub struct Note {
    pub frame: u32,
    pub event: u32,
    pub param: u32,
}

/// One animation: `frames` long (`frameMax`), ending on a loop mark (back to frame 0) or an end
/// mark (it stays on its last frame, finished), with its notes in the order the file holds them.
#[derive(Clone, Debug, PartialEq)]
pub struct Anim {
    pub frames: u32,
    pub looped: bool,
    pub notes: Vec<Note>,
}

/// The note that lands an attack or a skill (`ccEnemyCheckNote`: affectSkill).
pub const NOTE_HIT: u32 = 0x8005;
/// The note that starts a spell or a skill (startSkill).
pub const NOTE_START: u32 = 0x8003;

impl Anim {
    /// An animation of a model whose files the server doesn't have: the length milestone 3 used,
    /// an attack's hit and a skill's start 20 frames in.
    pub fn fallback(slot: usize) -> Anim {
        match slot {
            0..=5 => Anim {
                frames: 45,
                looped: false,
                notes: vec![Note { frame: 20, event: NOTE_START, param: 0 }, Note { frame: 20, event: NOTE_HIT, param: 1 }],
            },
            6 | 7 => Anim { frames: 30, looped: true, notes: Vec::new() },
            _ => Anim { frames: 30, looped: false, notes: Vec::new() },
        }
    }

    /// An unpacked animation (`animations/ANM_*.json`): its frame marks and F_Note chunks.
    pub fn parse(text: &str) -> Option<Anim> {
        let v: serde_json::Value = serde_json::from_str(text).ok()?;
        let frames = u32::try_from(v["frames"].as_u64()?).ok()?;
        let mut notes = Vec::new();
        let mut frame: u64 = 0;
        let mut looped = false;
        for c in v["chunks"].as_array()? {
            if let (Some(f), 1) = (c.get("frame").and_then(|f| f.as_u64()), c.as_object().map_or(0, |o| o.len())) {
                frame = f;
                if f == 0xFFFF_FFFE {
                    looped = true;
                }
                continue;
            }
            if c["type"] == "F_Note" {
                let fl = &c["fields"];
                notes.push(Note { frame: frame as u32, event: fl["event"].as_u64()? as u32, param: fl["parameter"].as_u64().unwrap_or(0) as u32 });
            }
        }
        Some(Anim { frames: frames.max(1), looped, notes })
    }
}

/// A model's animations: None where it has none (an empty name in its table).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct KindAnims {
    pub slots: Vec<Option<Anim>>,
    /// How many of them came from files (the rest are fallbacks).
    pub loaded: usize,
}

impl KindAnims {
    /// Which animations exist: bit a for animation a.
    pub fn mask(&self) -> u16 {
        self.slots.iter().enumerate().filter(|(_, a)| a.is_some()).fold(0, |m, (i, _)| m | (1 << i))
    }

    pub fn get(&self, slot: usize) -> Option<&Anim> {
        self.slots.get(slot).and_then(|a| a.as_ref())
    }

    /// Every animation a fallback (no table, no files).
    pub fn fallback() -> KindAnims {
        KindAnims { slots: (0..11).map(|s| Some(Anim::fallback(s))).collect(), loaded: 0 }
    }

    /// A kind's animations from the table `anm` names and the model archive `file`
    /// (`entry.fileList.name`), looked for in `dirs` (the last first).
    pub fn load(dirs: &[PathBuf], anm: Option<&str>, file: Option<&str>) -> KindAnims {
        let Some(names) = anm.and_then(|a| tables().get(a)) else { return KindAnims::fallback() };
        let archive = file.and_then(|f| dirs.iter().rev().map(|d| archive_dir(d, f)).find(|p| files::is_dir(p)));
        let mut loaded = 0;
        let slots = names
            .iter()
            .take(13)
            .enumerate()
            .map(|(slot, name)| {
                if name.is_empty() {
                    return None;
                }
                let read = archive.as_ref().and_then(|a| files::read_to_string(&a.join("animations").join(format!("{name}.json"))).ok()).and_then(|t| Anim::parse(&t));
                if read.is_some() {
                    loaded += 1;
                }
                Some(read.unwrap_or_else(|| Anim::fallback(slot)))
            })
            .collect();
        KindAnims { slots, loaded }
    }
}

impl KindAnims {
    /// A boss's animations (milestone 7f): `names` in the order its thread's table has them
    /// (`Boss01AnmTbl`; "" none), from its archive in DATA.BIN/boss (`X11`) or its effects'
    /// (`XEFFECT`). A missing file is None: a boss's lengths aren't guessed.
    pub fn load_boss(dirs: &[PathBuf], file: &str, names: &[&str]) -> KindAnims {
        let archive = dirs.iter().rev().map(|d| d.join("DATA").join("DATA.BIN").join("boss").join(format!("{file}.CCS"))).find(|p| files::is_dir(p));
        let mut loaded = 0;
        let slots = names
            .iter()
            .map(|name| {
                if name.is_empty() {
                    return None;
                }
                let a = archive.as_ref().and_then(|a| files::read_to_string(&a.join("animations").join(format!("{name}.json"))).ok()).and_then(|t| Anim::parse(&t));
                loaded += a.is_some() as usize;
                a
            })
            .collect();
        KindAnims { slots, loaded }
    }
}

fn archive_dir(base: &Path, file: &str) -> PathBuf {
    base.join("DATA").join("DATA.BIN").join("enemy").join(format!("{file}.CCS"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_marks_and_notes() {
        let a = Anim::parse(
            r#"{"animation":1,"frames":3,"chunks":[{"frame":0},{"type":"Controller","object":1},{"frame":1},
            {"type":"F_Note","fields":{"object":7,"event":32773,"parameter":1}},{"frame":2},{"frame":4294967295}]}"#,
        )
        .unwrap();
        assert_eq!(a, Anim { frames: 3, looped: false, notes: vec![Note { frame: 1, event: NOTE_HIT, param: 1 }] });
        let b = Anim::parse(r#"{"frames":2,"chunks":[{"frame":0},{"frame":1},{"frame":4294967294}]}"#).unwrap();
        assert!(b.looped);
    }

    #[test]
    fn the_tables_name_race_ones_models() {
        let t = &tables()["e1kaAnmTbl"];
        assert_eq!(t[4], "ANM_e1kaski1");
        assert_eq!(t[5], "");
        assert_eq!(kind_table(6), Some("e1kaAnmTbl"));
    }
}
