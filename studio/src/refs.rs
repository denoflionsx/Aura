//! What the tables refer to by number or code, by name: items (`R000 Health Drink`, a category
//! letter and a number; the game reads the code, the name after it is for people), skills (a
//! skill table index), enemies (`219 Mad Grass`, an enemy table index). Read from the data being
//! edited, so a renamed item shows its new name everywhere.

use crate::json::Value;
use crate::text::Text;

/// The item categories in code order (`parse_code` in port/assets/text.cpp): the letter, the name.
pub const CATEGORIES: [(char, &str); 16] = [
    ('1', "Twin Blade weapons"),
    ('2', "Blademaster weapons"),
    ('3', "Heavy Blade weapons"),
    ('4', "Heavy Axeman weapons"),
    ('5', "Long Arm weapons"),
    ('6', "Wavemaster weapons"),
    ('H', "Head"),
    ('A', "Body"),
    ('G', "Hands"),
    ('B', "Legs"),
    ('R', "Recovery items"),
    ('D', "Scrolls"),
    ('U', "Books"),
    ('X', "Special items"),
    ('T', "Dolls and cards"),
    ('E', "Key items"),
];

const ITEM_TABLES: [(&str, &str); 16] = [
    ("equiptbl", "equipmentWeapon1Tbl"),
    ("equiptbl", "equipmentWeapon2Tbl"),
    ("equiptbl", "equipmentWeapon3Tbl"),
    ("equiptbl", "equipmentWeapon4Tbl"),
    ("equiptbl", "equipmentWeapon5Tbl"),
    ("equiptbl", "equipmentWeapon6Tbl"),
    ("equiptbl", "equipmentHeadTbl"),
    ("equiptbl", "equipmentBodyTbl"),
    ("equiptbl", "equipmentArmTbl"),
    ("equiptbl", "equipmentLegTbl"),
    ("itemtbl", "itemTblR"),
    ("itemtbl", "itemTblD"),
    ("itemtbl", "itemTblU"),
    ("itemtbl", "itemTblX"),
    ("itemtbl", "itemTblT"),
    ("itemtbl", "itemTblE"),
];

/// The units whose strings are item codes (and whose empty slots hold items).
pub const ITEM_UNITS: &[&str] = &["shoplist", "charitem", "itemlist", "trapitemlist", "fetbl", "tradelst"];

#[derive(Default, Clone)]
pub struct Index {
    /// The talk tables a character's dialogue (`msg`) can name (msgtbl's).
    pub talk: Vec<String>,
    pub items: Vec<Vec<String>>,
    pub skills: Vec<String>,
    pub enemies: Vec<String>,
}

fn names(v: Option<&Value>, name: impl Fn(&Value) -> Option<&Value>) -> Vec<String> {
    v.and_then(Value::as_arr)
        .map(|a| a.iter().map(|r| name(r).and_then(crate::editor::first_line).unwrap_or_default()).collect())
        .unwrap_or_default()
}

impl Index {
    pub fn build(text: &Text) -> Index {
        let table = |unit: &str, t: &str| text.units.get(unit).and_then(|u| u.cur.get(t));
        let talk = match text.units.get("msgtbl").map(|u| &u.cur) {
            Some(Value::Obj(m)) => m.iter().map(|(k, _)| k.clone()).collect(),
            _ => vec![],
        };
        Index {
            talk,
            items: ITEM_TABLES.iter().map(|(u, t)| names(table(u, t), |r| r.get("name"))).collect(),
            skills: names(table("skilltbl", "skillTbl"), |r| r.get("name")),
            enemies: names(table("enemytbl", "enemyTbl"), |r| r.get("param")?.get("base")?.get("name")),
        }
    }

    pub fn item_name(&self, cat: usize, idx: usize) -> Option<&str> {
        self.items.get(cat)?.get(idx).map(String::as_str)
    }

    pub fn skill_name(&self, id: i64) -> String {
        if id < 0 {
            return "(none)".into();
        }
        match self.skills.get(id as usize) {
            Some(n) if !n.is_empty() => n.clone(),
            _ => format!("Skill {id}"),
        }
    }
}

/// An item reference as written in the lists: `R000`, `R000 Name`, `R000 x5 Name`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ItemRef {
    pub cat: usize,
    pub idx: usize,
    pub count: Option<u32>,
}

impl ItemRef {
    pub fn parse(s: &str) -> Option<ItemRef> {
        let mut parts = s.splitn(2, ' ');
        let code = parts.next()?;
        let rest = parts.next().unwrap_or("");
        let b = code.as_bytes();
        if b.len() != 4 || !b[1..].iter().all(u8::is_ascii_digit) {
            return None;
        }
        let cat = CATEGORIES.iter().position(|(c, _)| *c as u8 == b[0])?;
        let idx = code[1..].parse().ok()?;
        let count = rest.strip_prefix('x').and_then(|r| r.split(' ').next()).and_then(|n| n.parse().ok());
        Some(ItemRef { cat, idx, count })
    }

    /// Written back with the item's name after the code (as the unpack writes it).
    pub fn write(&self, index: &Index) -> String {
        self.write_keeping(index, None)
    }

    /// As write, with a name to use when the index has none for it (an item past its table's rows).
    pub fn write_keeping(&self, index: &Index, kept: Option<String>) -> String {
        let mut s = format!("{}{:03}", CATEGORIES[self.cat].0, self.idx);
        if let Some(c) = self.count {
            s.push_str(&format!(" x{c}"));
        }
        match index.item_name(self.cat, self.idx).filter(|n| !n.is_empty()).map(str::to_owned).or(kept) {
            Some(n) => {
                s.push(' ');
                s.push_str(&n);
            }
            None => {}
        }
        s
    }

    /// A packed code (category << 16 | index; bosses' drops): -1 for none.
    pub fn from_packed(v: i64) -> Option<ItemRef> {
        if v < 0 {
            return None;
        }
        let cat = (v >> 16) as usize;
        (cat < 16).then_some(ItemRef { cat, idx: (v & 0xFFFF) as usize, count: None })
    }

    pub fn packed(&self) -> i64 {
        ((self.cat as i64) << 16) | self.idx as i64
    }
}

/// The name a reference's string carries after its code (and count).
pub fn name_in(s: &str) -> Option<String> {
    let rest = s.split_once(' ')?.1;
    let rest = match rest.strip_prefix('x') {
        Some(r) if r.split(' ').next().is_some_and(|n| n.parse::<u32>().is_ok()) => r.split_once(' ').map_or("", |x| x.1),
        _ => rest,
    };
    (!rest.is_empty()).then(|| rest.to_owned())
}

/// An enemy reference as the area lists write it: `219 Mad Grass`.
pub fn parse_enemy(s: &str) -> Option<usize> {
    let code = s.split(' ').next()?;
    (code.len() == 3 && code.bytes().all(|b| b.is_ascii_digit())).then(|| code.parse().ok()).flatten()
}

pub fn write_enemy(idx: usize, index: &Index) -> String {
    match index.enemies.get(idx) {
        Some(n) if !n.is_empty() => format!("{idx:03} {n}"),
        _ => format!("{idx:03}"),
    }
}

/// Bits with names: a skill's kind and its targets (the game's checks: ui_mods_game.cpp
/// skill_kind, ui_actions.cpp target_listed; the characters' kinds: chartbl 7, enemies 32 and 64,
/// bosses 128, NPCs 256, objects 0x4000 and up).
pub fn flag_names(key: &str, unit: &str) -> Option<&'static [(i64, &'static str)]> {
    match (unit, key) {
        ("skilltbl" | "BossSkilltbl", "type") => Some(&[(0x2, "Magic"), (0x10000, "Strengthens"), (0x20000, "Weakens"), (0x40000, "Heals")]),
        ("skilltbl" | "BossSkilltbl", "targetType") | ("chartbl" | "enemytbl" | "bosstbl" | "npctbl" | "gimtbl", "type") => Some(&[
            (0x1, "Kite"),
            (0x2, "Party member"),
            (0x4, "Party member (2)"),
            (0x20, "Enemy"),
            (0x40, "Enemy (2)"),
            (0x80, "Boss"),
            (0x100, "NPC"),
            (0x4000, "Object"),
        ]),
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn item_codes() {
        let r = ItemRef::parse("R000 x5 Health Drink").unwrap();
        assert_eq!((r.cat, r.idx, r.count), (10, 0, Some(5)));
        let w = ItemRef::parse("1004 Spark Blades").unwrap();
        assert_eq!((w.cat, w.idx, w.count), (0, 4, None));
        assert!(ItemRef::parse("219 Mad Grass").is_none());
        assert_eq!(parse_enemy("219 Mad Grass"), Some(219));
        assert_eq!(ItemRef::from_packed(983045).unwrap().cat, 15);
        let mut idx = Index::default();
        idx.items = vec![vec![]; 16];
        idx.items[10] = vec!["Health Drink".into()];
        assert_eq!(r.write(&idx), "R000 x5 Health Drink");
    }
}
