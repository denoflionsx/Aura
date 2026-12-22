//! Gap 4: an uploaded save judged as the engine server judges it (port/game/net_saves.cpp
//! `PC_CharacterCheck`): what the game itself keeps in range, and, against the save the server
//! keeps, the same character. The bounds are the game's tables' fixed sizes (net_valid.cpp), not
//! the loaded tables, as the engine's.

use imoq_data::mod_weapons::Added;

/// Equipment categories 0-5 (a class's weapons) and 6-9 (head, body, arm, leg) (kEquipCount).
const EQUIP_COUNT: [i32; 10] = [82, 77, 97, 75, 74, 76, 69, 68, 67, 68];
/// Item categories 10-15; 15 is the key items (kItemCount).
const ITEM_COUNT: [i32; 6] = [24, 72, 34, 3, 22, 291];
const CLASSES: i32 = 6;

// The save file's layout (the PS2's; sdmng.cpp PC_SaveDataUnpack): before spcParam the struct's.
const NAME: usize = 0x00; // char plName[24]
const ITEMS: usize = 0x30; // ccItemList itemList[18][40]: short id, char category, char num
const STORAGE: usize = 0xB70; // ccItemList plItemList[99]: the Elf's Haven
const KEY_ITEMS: usize = 0xCFC; // char impItemList[320]
const SPC: usize = 0x7488; // spcParam[18], 0xDC each in the file
const SPC_SIZE: usize = 0xDC;
// within one (the file's: the base's pointers are 4 bytes)
const LEVEL: usize = 0x0E; // short
const EXP: usize = 0x10; // int
const GOLD: usize = 0x14; // int
const MAX_HP: usize = 0x24; // short
const MAX_SP: usize = 0x26; // short
const EQUIPMENT: usize = 0xC8; // short head, body, arm, leg, weapon
const JOB: usize = 0xD8; // short

fn i16_at(f: &[u8], at: usize) -> i32 {
    i16::from_le_bytes([f[at], f[at + 1]]) as i32
}

fn i32_at(f: &[u8], at: usize) -> i32 {
    i32::from_le_bytes([f[at], f[at + 1], f[at + 2], f[at + 3]])
}

/// net_valid.cpp PC_NetItemValid.
pub fn item_valid(category: i32, id: i32) -> bool {
    id >= 0
        && match category {
            0..=9 => id < EQUIP_COUNT[category as usize],
            10..=15 => id < ITEM_COUNT[category as usize - 10],
            _ => false,
        }
}

/// `item_valid`, or a weapon a mod adds.
fn known(added: &Added, category: i32, id: i32) -> bool {
    item_valid(category, id) || added.weapons.contains_key(&(category, id))
}

/// The added weapons a save holds, whatever mods there are now: the bag's, the storage's, worn.
fn held(f: &[u8]) -> Vec<(i32, i32)> {
    let bags = (0..18 * 40).map(|i| ITEMS + i * 4);
    let items = bags.chain((0..99).map(|i| STORAGE + i * 4)).map(|at| (f[at + 2] as i8 as i32, i16_at(f, at)));
    let worn = (i16_at(f, SPC + JOB), i16_at(f, SPC + EQUIPMENT + 8));
    items.chain([worn]).filter(|&(c, id)| (0..CLASSES).contains(&c) && id >= imoq_data::mod_weapons::FIRST).collect()
}

fn weapon_valid(job: i32, weapon: i32) -> bool {
    weapon == -1 || ((0..CLASSES).contains(&job) && weapon >= 0 && weapon < EQUIP_COUNT[job as usize])
}

fn armour_valid(slot: usize, id: i32) -> bool {
    id == -1 || (id >= 0 && id < EQUIP_COUNT[6 + slot])
}

fn name(f: &[u8]) -> &[u8] {
    let n = &f[NAME..NAME + 24];
    &n[..n.iter().position(|&b| b == 0).unwrap_or(24)]
}

/// Whose save it is: the name (what isn't ASCII in it as it decodes), level and class.
pub fn who(f: &[u8]) -> Option<(String, i32, i32)> {
    let kite = SPC;
    (f.len() >= imoq_data::story::SAVE_SIZE).then(|| (imoq_data::disc::shift_jis(name(f)), i16_at(f, kite + LEVEL), i16_at(f, kite + JOB)))
}

/// A character's name as a person may choose it: the characters and length of the game's own name
/// entry (NameEntry.cpp PC_NameChar, 14), spaces only between others.
pub fn name_allowed(n: &str) -> Result<(), String> {
    if n.is_empty() || n.len() > NAME_LONGEST || n.trim() != n {
        return Err(format!("a name is 1 to {NAME_LONGEST} characters"));
    }
    match n.chars().find(|&c| !(c.is_ascii_alphanumeric() || c == ' ' || ".,&<>()+-*/:;$|=?!{}'\"~^".contains(c))) {
        Some(c) => Err(format!("the game's names can't have {c}")),
        None => Ok(()),
    }
}

const NAME_LONGEST: usize = 14;

/// The save with another name for its character (`name_allowed`).
pub fn renamed(f: &[u8], to: &str) -> Vec<u8> {
    let mut f = f.to_vec();
    f[NAME..NAME + 24].fill(0);
    f[NAME..NAME + to.len()].copy_from_slice(to.as_bytes());
    f
}

/// What a save says of its character, for the admin panel.
pub struct Sheet {
    pub gold: i32,
    pub max_hp: i32,
    pub max_sp: i32,
    /// head, body, arm, leg, weapon (table indices; -1 none).
    pub gear: [i32; 5],
    /// The bag: category, id, count.
    pub items: Vec<(i32, i32, i32)>,
    /// Key items: id, count.
    pub key_items: Vec<(i32, i32)>,
}

pub fn sheet(f: &[u8]) -> Option<Sheet> {
    (f.len() >= imoq_data::story::SAVE_SIZE).then(|| Sheet {
        gold: i32_at(f, SPC + GOLD),
        max_hp: i16_at(f, SPC + MAX_HP),
        max_sp: i16_at(f, SPC + MAX_SP),
        gear: std::array::from_fn(|k| i16_at(f, SPC + EQUIPMENT + 2 * k)),
        items: (0..40).map(|i| ITEMS + i * 4).filter(|&at| i16_at(f, at) >= 0).map(|at| (f[at + 2] as i8 as i32, i16_at(f, at), f[at + 3] as i32)).collect(),
        key_items: (0..320).filter(|&i| f[KEY_ITEMS + i] > 0).map(|i| (i as i32, f[KEY_ITEMS + i] as i32)).collect(),
    })
}

/// Whether a save (at least the PS2 layout's size) may be a server's character; given the one the
/// server keeps (`before`), also that it's the same character (the player's name). Why not.
pub fn check(added: &Added, file: &[u8], before: Option<&[u8]>) -> Result<(), String> {
    if file.len() < imoq_data::story::SAVE_SIZE {
        return Err("the save isn't whole".into());
    }
    // (an added weapon whose mod this server no longer has stays with whoever had it: their game
    // shows it as "Missing weapon")
    let had = before.filter(|b| b.len() >= imoq_data::story::SAVE_SIZE).map(held).unwrap_or_default();
    for p in 0..18 {
        for i in 0..40 {
            let at = ITEMS + (p * 40 + i) * 4;
            let id = i16_at(file, at);
            if id < 0 {
                continue; // (an empty slot)
            }
            let (category, num) = (file[at + 2] as i8 as i32, file[at + 3] as i32);
            if !known(added, category, id) && !had.contains(&(category, id)) {
                return Err(format!("an item the game doesn't have ({category}:{id})"));
            }
            if !(1..=99).contains(&num) {
                return Err(format!("{num} of an item ({category}:{id}): the game keeps 1 to 99"));
            }
        }
    }
    for i in 0..320 {
        let n = file[KEY_ITEMS + i] as i32;
        if n > 99 || (n > 0 && !item_valid(15, i as i32)) {
            return Err(format!("{n} of a key item (15:{i}): the game keeps up to 99 of those it has"));
        }
    }
    for p in 0..18 {
        let c = SPC + p * SPC_SIZE;
        let level = i16_at(file, c + LEVEL);
        let gold = i32_at(file, c + GOLD);
        if !(0..=99).contains(&level) || (p == 0 && level < 1) {
            return Err(format!("a level out of the game's range ({level})"));
        }
        if !(0..=9_999_999).contains(&gold) {
            return Err(format!("more GP than the game allows ({gold})"));
        }
        if i16_at(file, c + MAX_HP) < 0 || i16_at(file, c + MAX_SP) < 0 {
            return Err("a character's HP or SP out of range".into());
        }
    }
    let kite = SPC;
    let e = |k: usize| i16_at(file, kite + EQUIPMENT + 2 * k);
    let worn = (i16_at(file, kite + JOB), e(4));
    if !(weapon_valid(worn.0, worn.1) || added.weapons.contains_key(&worn) || had.contains(&worn)) || !(0..4).all(|s| armour_valid(s, e(s))) {
        return Err("equipment the game doesn't have".into());
    }
    if let Some(was) = before.filter(|b| b.len() >= NAME + 24) {
        if name(file) != name(was) {
            return Err("a different character than the one this server keeps".into());
        }
    }
    Ok(())
}

/// What a New Game starts with (charitem.cpp playerDefaultItemListVol, the first volume's): category,
/// id, the most of it. The bag is empty until the first login fills it.
const START_ITEMS: [(i32, i32, i32); 8] = [(10, 0, 5), (10, 3, 5), (10, 4, 5), (10, 5, 5), (10, 18, 5), (13, 0, 5), (13, 2, 5), (11, 56, 2)];
const START_GOLD: i32 = 1000;
const START_ARMOUR: i32 = 20;

/// `--fresh-characters`: whether a first save is a New Game's that has gone nowhere yet: level 1
/// with no EXP, the starting gear, GP and items, nothing stored, and none of the story's events past
/// its opening done. The player's game asks the same (net_saves.cpp `imoq_save_fresh`) to say so
/// before they choose: keep the two alike.
pub fn fresh(file: &[u8], story: &imoq_data::story::Story) -> bool {
    let item = |at: usize| (i16_at(file, at) >= 0).then(|| (file[at + 2] as i8 as i32, i16_at(file, at), file[at + 3] as i32));
    let gear = |k: usize| i16_at(file, SPC + EQUIPMENT + 2 * k);
    file.len() >= imoq_data::story::SAVE_SIZE
        && i16_at(file, SPC + LEVEL) == 1
        && i32_at(file, SPC + EXP) == 0
        && i32_at(file, SPC + GOLD) <= START_GOLD
        && (0..4).all(|k| [-1, START_ARMOUR].contains(&gear(k)))
        && gear(4) <= 0
        && (0..40).filter_map(|i| item(ITEMS + i * 4)).all(|(c, id, n)| START_ITEMS.iter().any(|s| (s.0, s.1) == (c, id) && n <= s.2))
        && (0..99).all(|i| item(STORAGE + i * 4).is_none())
        && file[KEY_ITEMS..KEY_ITEMS + 320].iter().all(|&n| n == 0)
        && imoq_data::story::stored_past(file) == 0
        && story.key_items.iter().all(|&n| n == 0)
        && story.completed().iter().all(|&g| g <= 1)
}

/// An item of a trade, as kTrade writes it: category i8, id i16, count i16.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Item {
    pub category: i32,
    pub id: i32,
    pub num: i32,
}

/// A trade's offer (kTrade, kind 3): the item wanted, then those given for it.
pub fn parse_offer(added: &Added, d: &[u8]) -> Option<(Item, Vec<Item>)> {
    let item = |at: usize| {
        let b = d.get(at..at + 5)?;
        let i = Item { category: b[0] as i8 as i32, id: i16_at(b, 1), num: i16_at(b, 3) };
        (known(added, i.category, i.id) && i.category != 15 && (1..=99).contains(&i.num)).then_some(i)
    };
    let want = item(2)?;
    let n = *d.get(7)? as usize;
    let give = (0..n).map(|i| item(8 + 5 * i)).collect::<Option<Vec<_>>>()?;
    (1..=3).contains(&n).then_some((want, give))
}

/// One player's half of a trade, on the save the server keeps: `out` leaves their bag, `into` goes
/// in, as the game's DelItem and AddItem. Nothing is changed unless all of it can be.
pub fn trade(file: &[u8], out: &[Item], into: &[Item]) -> Result<Vec<u8>, String> {
    if file.len() < imoq_data::story::SAVE_SIZE {
        return Err("the save isn't whole".into());
    }
    let mut f = file.to_vec();
    let find = |f: &[u8], i: &Item| (0..40).map(|k| ITEMS + k * 4).find(|&at| i16_at(f, at) == i.id && f[at + 2] as i8 as i32 == i.category);
    for i in out {
        let at = find(&f, i).filter(|&at| f[at + 3] as i32 >= i.num).ok_or_else(|| format!("{} of {}:{} aren't in the save kept here", i.num, i.category, i.id))?;
        f[at + 3] -= i.num as u8;
        if f[at + 3] == 0 {
            f[at..at + 4].copy_from_slice(&[0xFF, 0xFF, 0xFF, 0]);
        }
    }
    for i in into {
        let at = match find(&f, i) {
            Some(at) => at,
            None => {
                let at = (0..40).map(|k| ITEMS + k * 4).find(|&at| i16_at(&f, at) < 0).ok_or("no room in the bag of the save kept here")?;
                f[at..at + 2].copy_from_slice(&(i.id as i16).to_le_bytes());
                f[at + 2] = i.category as u8;
                f[at + 3] = 0;
                at
            }
        };
        f[at + 3] = (f[at + 3] as i32 + i.num).min(99) as u8;
    }
    Ok(f)
}

/// Tests: a save the check passes: the player at level 1 with nothing, the rest of the party empty.
#[cfg(test)]
pub fn valid_save(name: &str) -> Vec<u8> {
    {
        let mut f = vec![0u8; imoq_data::story::SAVE_SIZE];
        f[..name.len()].copy_from_slice(name.as_bytes());
        for i in 0..18 * 40 {
            f[ITEMS + i * 4..ITEMS + i * 4 + 2].copy_from_slice(&(-1i16).to_le_bytes());
        }
        f[SPC + LEVEL..SPC + LEVEL + 2].copy_from_slice(&1i16.to_le_bytes());
        for k in 0..5 {
            f[SPC + EQUIPMENT + 2 * k..SPC + EQUIPMENT + 2 * k + 2].copy_from_slice(&(-1i16).to_le_bytes());
        }
        f
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn save(name: &str) -> Vec<u8> {
        valid_save(name)
    }

    fn set16(f: &mut [u8], at: usize, v: i16) {
        f[at..at + 2].copy_from_slice(&v.to_le_bytes());
    }

    #[test]
    fn only_a_new_game_is_a_fresh_character() {
        let is = |f: &[u8]| fresh(f, &imoq_data::story::Story::from_file(f).unwrap());
        let new = {
            let mut f = save("Kite");
            (0..99).for_each(|i| set16(&mut f, STORAGE + i * 4, -1));
            (0..4).for_each(|k| set16(&mut f, SPC + EQUIPMENT + 2 * k, 20));
            set16(&mut f, SPC + EQUIPMENT + 8, 0);
            f[SPC + GOLD..SPC + GOLD + 4].copy_from_slice(&1000i32.to_le_bytes());
            f
        };
        assert!(is(&new));
        // what the first login puts in the bag
        let mut f = new.clone();
        set16(&mut f, ITEMS, 3);
        (f[ITEMS + 2], f[ITEMS + 3]) = (10, 5);
        assert!(is(&f));
        f[ITEMS + 3] = 6;
        assert!(!is(&f), "more than a New Game's");
        let with = |change: &dyn Fn(&mut Vec<u8>)| {
            let mut f = new.clone();
            change(&mut f);
            is(&f)
        };
        assert!(!with(&|f| set16(f, SPC + LEVEL, 2)), "a level");
        assert!(!with(&|f| f[SPC + EXP] = 180), "EXP");
        assert!(!with(&|f| f[SPC + GOLD..SPC + GOLD + 4].copy_from_slice(&1001i32.to_le_bytes())), "GP");
        assert!(!with(&|f| set16(f, SPC + EQUIPMENT, 21)), "armour");
        assert!(!with(&|f| set16(f, SPC + EQUIPMENT + 8, 1)), "a weapon");
        assert!(!with(&|f| { set16(f, ITEMS + 4, 1); f[ITEMS + 6] = 0; f[ITEMS + 7] = 1 }), "an item of its own");
        assert!(!with(&|f| { set16(f, STORAGE + 98 * 4, 0); f[STORAGE + 98 * 4 + 2] = 10; f[STORAGE + 98 * 4 + 3] = 1 }), "something stored");
        assert!(!with(&|f| f[KEY_ITEMS + 12] = 1), "a key item");
        assert!(with(&|f| f[0x54F8 + 8 + 7] = 0xC0), "the opening done");
        assert!(!with(&|f| f[0x54F8 + 16 + 7] = 0xC0), "the story under way");
        // ... and an extension: with nothing in it, then with storage past the save's own
        let ext = |storage: u32| {
            let mut f = new.clone();
            f.resize(imoq_data::story::SLOT_SIZE, 0);
            let mut words = vec![0x5851_4D49u32, 8, 0, 0, storage];
            words.extend(vec![0x0105_0003; storage as usize]);
            words.extend([0; 5]);
            words.iter().for_each(|w| f.extend_from_slice(&w.to_le_bytes()));
            is(&f)
        };
        assert!(ext(0));
        assert!(!ext(1), "something stored past the save's own places");
    }

    /// A mod's weapons (weapons.json) are the server's too; one whose mod is gone stays with whoever
    /// had it, but can't come in from elsewhere.
    #[test]
    fn a_mods_weapons() {
        let mut added = Added::default();
        added.weapons.insert((0, 29317), Default::default());
        let none = Added::default();
        let mut f = save("Kite");
        f[ITEMS..ITEMS + 4].copy_from_slice(&[0x85, 0x72, 0, 1]); // (29317, category 0, one)
        assert_eq!(check(&added, &f, None), Ok(()));
        assert!(check(&none, &f, None).unwrap_err().contains("doesn't have (0:29317)"));
        assert_eq!(check(&none, &f, Some(&f)), Ok(()));
        assert!(check(&none, &f, Some(&save("Kite"))).is_err());
        f[ITEMS + 2] = 1; // (another class's)
        assert!(check(&added, &f, None).unwrap_err().contains("(1:29317)"));
        // worn, then taken off
        let mut w = save("Kite");
        w[SPC + JOB..SPC + JOB + 2].copy_from_slice(&0i16.to_le_bytes());
        w[SPC + EQUIPMENT + 8..SPC + EQUIPMENT + 10].copy_from_slice(&29317i16.to_le_bytes());
        assert_eq!(check(&added, &w, None), Ok(()));
        assert_eq!(check(&none, &w, None).unwrap_err(), "equipment the game doesn't have");
        assert_eq!(check(&none, &w, Some(&w)), Ok(()));
        // a trade of one: category i8, id i16, count i16
        let d = [16, 3, 0, 0x85, 0x72, 1, 0, 1, 10, 3, 0, 1, 0];
        assert_eq!(parse_offer(&added, &d).unwrap().0.id, 29317);
        assert_eq!(parse_offer(&none, &d), None);
    }

    #[test]
    fn a_save_is_judged_as_the_engine_server_judges_it() {
        let ok = save("Kite");
        assert_eq!(check(&Added::default(), &ok, None), Ok(()));
        assert_eq!(check(&Added::default(), &ok[..100], None).unwrap_err(), "the save isn't whole");
        // items: one the game has, 1 to 99
        let mut f = ok.clone();
        set16(&mut f, ITEMS, 3);
        f[ITEMS + 2] = 10;
        f[ITEMS + 3] = 5;
        assert_eq!(check(&Added::default(), &f, None), Ok(()));
        f[ITEMS + 3] = 100;
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("100 of an item (10:3)"));
        f[ITEMS + 3] = 1;
        set16(&mut f, ITEMS, 24);
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("an item the game doesn't have (10:24)"));
        f[ITEMS + 2] = 0xF0; // (category -16)
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("doesn't have (-16:24)"));
        // key items
        let mut f = ok.clone();
        f[KEY_ITEMS + 290] = 99;
        assert_eq!(check(&Added::default(), &f, None), Ok(()));
        f[KEY_ITEMS + 291] = 1;
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("key item (15:291)"));
        // a member's level, GP, HP; Kite's level
        let mut f = ok.clone();
        set16(&mut f, SPC + 3 * SPC_SIZE + LEVEL, 100);
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("level out of the game's range (100)"));
        let mut f = ok.clone();
        set16(&mut f, SPC + LEVEL, 0);
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("(0)"));
        let mut f = ok.clone();
        f[SPC + GOLD..SPC + GOLD + 4].copy_from_slice(&10_000_000i32.to_le_bytes());
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("GP"));
        let mut f = ok.clone();
        set16(&mut f, SPC + 2 * SPC_SIZE + MAX_SP, -1);
        assert!(check(&Added::default(), &f, None).unwrap_err().contains("HP or SP"));
        // Kite's equipment: a weapon of their class, armour the game has
        let mut f = ok.clone();
        set16(&mut f, SPC + JOB, 2);
        set16(&mut f, SPC + EQUIPMENT + 8, 96);
        set16(&mut f, SPC + EQUIPMENT + 2, 67);
        assert_eq!(check(&Added::default(), &f, None), Ok(()));
        set16(&mut f, SPC + EQUIPMENT + 8, 97);
        assert_eq!(check(&Added::default(), &f, None).unwrap_err(), "equipment the game doesn't have");
        let mut f = ok.clone();
        set16(&mut f, SPC + EQUIPMENT + 6, 68);
        assert_eq!(check(&Added::default(), &f, None).unwrap_err(), "equipment the game doesn't have");
        let mut f = ok.clone();
        set16(&mut f, SPC + JOB, 6);
        set16(&mut f, SPC + EQUIPMENT + 8, 0);
        assert_eq!(check(&Added::default(), &f, None).unwrap_err(), "equipment the game doesn't have");
        // the same character as the one kept
        assert_eq!(check(&Added::default(), &ok, Some(&save("Kite"))), Ok(()));
        assert_eq!(check(&Added::default(), &ok, Some(&save("Kites"))).unwrap_err(), "a different character than the one this server keeps");
    }

    #[test]
    fn a_trade_is_made_whole_or_not_at_all() {
        let item = |category, id, num| Item { category, id, num };
        let bag = |f: &[u8]| -> Vec<Item> {
            (0..40).map(|k| ITEMS + k * 4).filter(|&at| i16_at(f, at) >= 0).map(|at| item(f[at + 2] as i32, i16_at(f, at), f[at + 3] as i32)).collect()
        };
        let a = trade(&save("Kite"), &[], &[item(10, 3, 5), item(6, 300 % 69, 1)]).unwrap();
        assert_eq!(bag(&a), [item(10, 3, 5), item(6, 24, 1)]);
        let b = trade(&a, &[item(10, 3, 2), item(6, 24, 1)], &[item(11, 7, 1)]).unwrap();
        assert_eq!(bag(&b), [item(10, 3, 3), item(11, 7, 1)], "what's gone leaves its place free");
        assert_eq!(bag(&trade(&b, &[], &[item(10, 3, 98)]).unwrap())[0].num, 99, "as the game: 99 at most");
        assert_eq!(check(&Added::default(), &b, Some(&a)), Ok(()));
        assert!(trade(&b, &[item(10, 3, 4)], &[]).is_err());
        // the offer as the game writes it
        let d = [16, 3, 10, 3, 0, 2, 0, 2, 6, 24, 0, 1, 0, 11, 7, 0, 1, 0];
        assert_eq!(parse_offer(&Added::default(), &d), Some((item(10, 3, 2), vec![item(6, 24, 1), item(11, 7, 1)])));
        assert_eq!(parse_offer(&Added::default(), &d[..17]), None);
        assert_eq!(parse_offer(&Added::default(), &[16, 3, 15, 3, 0, 2, 0, 1, 6, 24, 0, 1, 0]), None, "no key items");
    }

    /// Real saves (`IMOQ_MMO_SAVES=DIR`: every file under it the size of a save or more, with a
    /// player's name, e.g. the story runner's cards, build/story-saves-full): none refused.
    #[test]
    fn real_saves_pass() {
        let Some(dir) = std::env::var_os("IMOQ_MMO_SAVES") else { return };
        let mut stack = vec![std::path::PathBuf::from(dir)];
        let (mut seen, mut bad) = (0, Vec::new());
        while let Some(d) = stack.pop() {
            for e in std::fs::read_dir(&d).unwrap().flatten() {
                let p = e.path();
                if p.is_dir() {
                    stack.push(p);
                    continue;
                }
                let Ok(f) = std::fs::read(&p) else { continue };
                if f.len() < imoq_data::story::SAVE_SIZE || f[0] == 0 {
                    continue;
                }
                seen += 1;
                if let Err(why) = check(&Added::default(), &f, None) {
                    bad.push(format!("{}: {why}", p.display()));
                }
            }
        }
        eprintln!("{seen} saves checked");
        assert!(seen > 0);
        assert!(bad.is_empty(), "{} refused:\n{}", bad.len(), bad.join("\n"));
    }
}
