//! The game's text and tables (`TEXT/<unit>.json`: items, enemies, shops, messages, mail ...):
//! each unit as the base data has it and as the mod has it. A mod holds a unit only when it
//! differs from the base (the game reads a mod's unit as a whole: two mods editing one unit, the
//! later wins).

use crate::json::{self, Key, Value};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

pub struct Unit {
    pub base: Value,
    pub cur: Value,
    /// What the mod's file holds now (or the base, without one): changes since are unsaved.
    pub saved: Value,
    layout: Option<usize>,
}

impl Unit {
    pub fn modified(&self) -> bool {
        self.cur != self.base
    }

    pub fn unsaved(&self) -> bool {
        self.cur != self.saved
    }
}

#[derive(Default)]
pub struct Text {
    pub units: BTreeMap<String, Unit>,
}

fn unit_path(root: &Path, name: &str) -> PathBuf {
    root.join("TEXT").join(format!("{name}.json"))
}

impl Text {
    /// Every unit of the base, with the mod's version where it has one.
    pub fn load(base: &Path, mod_dir: &Path) -> Result<Text, String> {
        let mut units = BTreeMap::new();
        let dir = base.join("TEXT");
        let entries = std::fs::read_dir(&dir).map_err(|e| format!("{}: {e}", dir.display()))?;
        for e in entries.flatten() {
            let p = e.path();
            if p.extension().is_none_or(|x| x != "json") {
                continue;
            }
            let name = p.file_stem().unwrap().to_string_lossy().into_owned();
            let t = std::fs::read_to_string(&p).map_err(|e| format!("{}: {e}", p.display()))?;
            let base_v = json::parse(&t).map_err(|e| format!("{}: {e}", p.display()))?;
            let layout = json::layout_of(&t, &base_v).flatten();
            let mut cur = base_v.clone();
            let mp = unit_path(mod_dir, &name);
            if let Ok(mt) = std::fs::read_to_string(&mp) {
                cur = json::parse(&mt).map_err(|e| format!("{}: {e}", mp.display()))?;
            }
            units.insert(name, Unit { saved: cur.clone(), cur, base: base_v, layout });
        }
        Ok(Text { units })
    }

    pub fn unsaved(&self) -> bool {
        self.units.values().any(Unit::unsaved)
    }

    /// Writes the changed units into the mod (and takes out the ones changed back to the base's).
    pub fn save(&mut self, mod_dir: &Path) -> Result<usize, String> {
        let mut n = 0;
        for (name, u) in &mut self.units {
            if !u.unsaved() {
                continue;
            }
            let p = unit_path(mod_dir, name);
            if u.modified() {
                std::fs::create_dir_all(p.parent().unwrap()).map_err(|e| e.to_string())?;
                std::fs::write(&p, json::dumps(&u.cur, u.layout)).map_err(|e| format!("{}: {e}", p.display()))?;
            } else if p.exists() {
                std::fs::remove_file(&p).map_err(|e| format!("{}: {e}", p.display()))?;
            }
            u.saved = u.cur.clone();
            n += 1;
        }
        Ok(n)
    }

    /// Back to the last save.
    pub fn discard(&mut self) {
        for u in self.units.values_mut() {
            u.cur = u.saved.clone();
        }
    }

    pub fn value(&self, unit: &str, path: &[Key]) -> Option<&Value> {
        self.units.get(unit)?.cur.at(path)
    }

    pub fn base_value(&self, unit: &str, path: &[Key]) -> Option<&Value> {
        self.units.get(unit)?.base.at(path)
    }
}
