//! Weapons that mods add: each mod folder's `weapons.json`, read as the game reads it
//! (port/assets/mod_weapons.cpp, port/game/weapons.cpp; the site's wiki, New weapons). What's left
//! out and the numbers given must be the same in both: a save keeps a weapon as its class and
//! number.

use crate::{BattleEffect, Element, Equipment, Skill};
use serde_json::{Map, Value};
use std::collections::BTreeMap;
use std::path::PathBuf;

/// The first number an added weapon can have, past the game's own (mod_weapons.h).
pub const FIRST: i32 = 1000;
const MOST: usize = 512;

const CLASSES: [&str; 6] = ["Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster"];
const SERVERS: [&str; 5] = ["Delta", "Theta", "Lambda", "Sigma", "Omega"];
const STATS: [&str; 16] = [
    "Physical attack", "Physical defense", "Physical accuracy", "Physical evade", "Magical attack", "Magical defense", "Magical accuracy", "Magical evade",
    "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness", "Spirit", "Body",
];
const EFFECTS: [&str; 5] = ["Life Drain", "Skill Drain", "Critical Hit", "Death", "No Damage"];
const GLOWS: [&str; 7] = ["Plain", "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness"];

/// The added weapons by class and number, and what to say of them in the log.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Added {
    pub weapons: BTreeMap<(i32, i32), Equipment>,
    pub notes: Vec<String>,
}

struct Weapon {
    key: String,
    class: i32,
    id: i32,
    row: Equipment,
}

/// The number an id gives (FNV-1a). Saves hold it: it can't change.
fn number(key: &str) -> i32 {
    let h = key.bytes().fold(2166136261u32, |h, c| (h ^ c as u32).wrapping_mul(16777619));
    FIRST + (h % 31000) as i32
}

fn pick(s: &str, names: &[&str]) -> Option<usize> {
    names.iter().position(|n| n.eq_ignore_ascii_case(s))
}

fn text<'a>(w: &'a Map<String, Value>, field: &str, required: bool, most: usize) -> Result<&'a str, String> {
    let s = match w.get(field) {
        None if required => return Err(format!("no \"{field}\"")),
        None => return Ok(""),
        Some(Value::String(s)) if !(required && s.is_empty()) => s,
        Some(_) => return Err(format!("\"{field}\" isn't text")),
    };
    if s.len() > most || !s.bytes().all(|c| (0x20..0x7F).contains(&c)) {
        return Err(format!("\"{field}\" can have up to {most} plain characters"));
    }
    Ok(s)
}

fn whole(v: &Value, what: &str, least: i64, most: i64) -> Result<i32, String> {
    // (a number with a fraction loses it, as the game's reader has it)
    v.as_i64().or(v.as_f64().map(|f| f as i64)).filter(|n| (least..=most).contains(n)).map(|n| n as i32).ok_or(format!("\"{what}\" is a whole number from {least} to {most}"))
}

fn whole_in(w: &Map<String, Value>, field: &str, otherwise: i32, least: i64, most: i64) -> Result<i32, String> {
    w.get(field).map_or(Ok(otherwise), |v| whole(v, field, least, most))
}

fn named<const N: usize>(w: &Map<String, Value>, field: &str, names: &[&str; N]) -> Result<[i32; N], String> {
    let mut out = [0; N];
    match w.get(field) {
        None => {}
        Some(Value::Object(m)) => {
            for (name, v) in m {
                let k = pick(name, names).ok_or(format!("\"{field}\" has no \"{name}\""))?;
                out[k] = whole(v, name, -999, 999)?;
            }
        }
        Some(_) => return Err(format!("\"{field}\" isn't a list of names and numbers")),
    }
    Ok(out)
}

/// A skill by its English name or number (weapons.cpp `skill_of`).
fn skill(s: &str, skills: &[Skill]) -> Option<i32> {
    match s.parse::<i32>() {
        Ok(n) => (n > 1 && (n as usize) < skills.len()).then_some(n),
        Err(_) => (2..skills.len()).find(|&i| skills[i].name.as_deref().is_some_and(|n| n.eq_ignore_ascii_case(s))).map(|i| i as i32),
    }
}

fn weapon(v: &Value, skills: &[Skill], notes: &mut Vec<String>) -> Result<Weapon, String> {
    let w = v.as_object().ok_or("not a weapon")?;
    let key = text(w, "id", true, 31)?.to_ascii_lowercase();
    if !key.bytes().all(|c| c.is_ascii_alphanumeric() || b"_-.".contains(&c)) {
        return Err("\"id\" takes letters, digits, _, - and .".into());
    }
    let name = text(w, "name", true, 16)?;
    text(w, "description", false, 30)?;
    let class = match w.get("class") {
        Some(n @ Value::Number(_)) => whole(n, "class", 0, 5)?,
        _ => {
            let c = text(w, "class", true, 31)?;
            pick(c, &CLASSES).ok_or(format!("no class \"{c}\""))? as i32
        }
    };
    let file = text(w, "model", true, 27)?.to_ascii_lowercase();
    let file = file.strip_suffix(".ccs").filter(|f| !f.is_empty()).unwrap_or(&file);
    if file.is_empty() || file.len() > 23 || !file.bytes().all(|c| c.is_ascii_alphanumeric() || c == b'_') {
        return Err("\"model\" isn't a file name (letters, digits and _, up to 23)".into());
    }
    whole_in(w, "level", 1, 1, 99)?;
    let price = whole_in(w, "price", 0, 0, 9_999_999)?;
    let glow = text(w, "glow", false, 31)?;
    if !glow.is_empty() && pick(glow, &GLOWS).is_none() {
        return Err(format!("no glow \"{glow}\""));
    }
    let s = named(w, "stats", &STATS)?.map(|v| v * 10); // (the menus show a tenth)
    let e = named(w, "effects", &EFFECTS)?;
    let mut given = Vec::new();
    match w.get("skills") {
        None => {}
        Some(Value::Array(l)) if l.len() <= 3 => {
            for v in l {
                match v {
                    Value::String(s) => given.push(s.clone()),
                    Value::Number(_) => given.push(v.as_i64().or(v.as_f64().map(|f| f as i64)).unwrap_or(-1).to_string()),
                    _ => return Err("\"skills\" takes names or numbers".into()),
                }
            }
        }
        Some(_) => return Err("\"skills\" is a list of up to 3".into()),
    }
    match w.get("shops") {
        None => {}
        Some(Value::Array(l)) if l.iter().all(|s| s.as_str().is_some_and(|s| pick(s, &SERVERS).is_some())) => {}
        Some(Value::Array(_)) => return Err("\"shops\" takes Delta, Theta, Lambda, Sigma and Omega".into()),
        Some(_) => return Err("\"shops\" is a list of servers".into()),
    }
    let mut skill_id = [-1; 3];
    let mut n = 0;
    for s in given.iter().filter(|s| !s.is_empty()) {
        match skill(s, skills) {
            Some(id) => {
                skill_id[n] = id;
                n += 1;
            }
            None => notes.push(format!("{key}: no skill \"{s}\": left out")),
        }
    }
    let mut elm = Element::default();
    let (a, t, r) = (&mut elm.battle_ability, &mut elm.attribute, &mut elm.tolerance);
    [a.p_atk, a.p_def, a.p_hit, a.p_eva, a.m_atk, a.m_def, a.m_hit, a.m_eva] = [s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7]];
    [t.soil, t.water, t.fire, t.wind, t.thunder, t.dark] = [s[8], s[9], s[10], s[11], s[12], s[13]];
    [r.spirit, r.body] = [s[14], s[15]];
    let beff = BattleEffect { drain_hp: e[0], drain_sp: e[1], critical: e[2], dying: e[3], invincible: e[4] };
    let row = Equipment { name: Some(name.into()), code: None, ccsname: Some(file.into()), elm, beff, level: 0, skill_id, price };
    Ok(Weapon { id: number(&key), key, class, row })
}

/// The mods' weapons, in load order.
pub fn load(mods: &[PathBuf], skills: &[Skill]) -> Added {
    let mut notes = Vec::new();
    let mut list: Vec<Weapon> = Vec::new();
    for m in mods {
        // (any case, as the content fingerprint and the game's Windows builds take it)
        let Some(path) = std::fs::read_dir(m).ok().and_then(|d| d.flatten().map(|e| e.path()).find(|p| p.is_file() && p.file_name().is_some_and(|n| n.eq_ignore_ascii_case("weapons.json")))) else { continue };
        let from = path.display();
        let doc = std::fs::read(&path).map_err(|e| e.to_string()).and_then(|b| serde_json::from_slice::<Value>(&b).map_err(|e| e.to_string()));
        let doc = match doc {
            Ok(d) => d,
            Err(e) => {
                notes.push(format!("{from}: {e}"));
                continue;
            }
        };
        let Some(rows) = doc.get("weapons").and_then(Value::as_array) else {
            notes.push(format!("{from}: no \"weapons\" list"));
            continue;
        };
        for (i, v) in rows.iter().enumerate() {
            let w = match weapon(v, skills, &mut notes) {
                Ok(w) => w,
                Err(e) => {
                    notes.push(format!("{from}: weapon {} left out: {e}", i + 1));
                    continue;
                }
            };
            if let Some(same) = list.iter_mut().find(|o| o.key == w.key) {
                notes.push(format!("{from}: replaces the weapon \"{}\" of a mod before it", w.key));
                *same = w;
            } else if let Some(o) = list.iter().find(|o| (o.class, o.id) == (w.class, w.id)) {
                notes.push(format!("{from}: \"{}\" gets the same number as \"{}\": left out (another \"id\" gives it another)", w.key, o.key));
            } else if list.len() >= MOST {
                notes.push(format!("more than {MOST} weapons: {} left out", w.key));
            } else {
                list.push(w);
            }
        }
    }
    Added { weapons: list.into_iter().map(|w| ((w.class, w.id), w.row)).collect(), notes }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn read(name: &str, mods: &[&str]) -> Added {
        let d = std::env::temp_dir().join(format!("imoq-mod-weapons-{name}-{}", std::process::id()));
        let dirs: Vec<PathBuf> = mods
            .iter()
            .enumerate()
            .map(|(i, text)| {
                let m = d.join(i.to_string());
                std::fs::create_dir_all(&m).unwrap();
                std::fs::write(m.join("weapons.json"), text).unwrap();
                m
            })
            .collect();
        let skills: Vec<Skill> = ["", "", "Tiger Claws", "Gan Break"].iter().map(|n| Skill { name: Some(n.to_string()), ..Default::default() }).collect();
        let a = load(&dirs, &skills);
        std::fs::remove_dir_all(&d).unwrap();
        a
    }

    /// The numbers the game's log gave these ids (2026-12-22): they can't change.
    #[test]
    fn numbers_are_the_games() {
        for (key, id) in [("moonlit_fangs", 29317), ("plain_pair", 12076), ("broken_model", 23922), ("wrong_hands", 19443), ("big_one", 20610), ("moon_great", 2566), ("plain_great", 8741)] {
            assert_eq!(number(key), id, "{key}");
        }
    }

    #[test]
    fn reads_as_the_game() {
        let a = read("reads", &[r#"{"weapons":[
            {"id":"Moonlit_Fangs","name":"Moonlit Fangs","class":"twin blade","level":7,"model":"CWDHMOON.CCS",
             "stats":{"Physical attack":18,"Darkness":3,"Body":1},"effects":{"Critical Hit":10},"glow":"Darkness",
             "skills":["No Such Skill","tiger claws",3],"price":120,"shops":["Delta"]},
            {"id":"bad","name":"Bad","class":"Bard","model":"a"},
            {"id":"far","name":"Far","class":0,"model":"a","stats":{"Luck":1}},
            {"id":"long","name":"Seventeen letters","class":0,"model":"a"}]}"#]);
        assert_eq!(a.weapons.keys().collect::<Vec<_>>(), [&(0, 29317)]);
        let w = &a.weapons[&(0, 29317)];
        assert_eq!((w.name.as_deref(), w.price, w.skill_id), (Some("Moonlit Fangs"), 120, [2, 3, -1]));
        assert_eq!((w.elm.battle_ability.p_atk, w.elm.attribute.dark, w.elm.tolerance.body, w.beff.critical), (180, 30, 10, 10));
        assert_eq!(a.notes.len(), 4, "{:?}", a.notes);
    }

    #[test]
    fn later_mods_replace_and_order_keeps_numbers() {
        let one = r#"{"weapons":[{"id":"a","name":"One","class":1,"model":"x"},{"id":"b","name":"B","class":1,"model":"x"}]}"#;
        let two = r#"{"weapons":[{"id":"A","name":"Two","class":1,"model":"x"}]}"#;
        let (x, y) = (read("ab", &[one, two]), read("ba", &[two, one]));
        assert!(x.weapons.keys().eq(y.weapons.keys()) && x.weapons.len() == 2);
        assert_eq!(x.weapons[&(1, number("a"))].name.as_deref(), Some("Two"));
        assert_eq!(y.weapons[&(1, number("a"))].name.as_deref(), Some("One"));
        assert_eq!(read("bad", &["{"]).notes.len(), 1);
    }
}
