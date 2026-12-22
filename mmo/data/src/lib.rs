//! The game's parameter tables, for the from-scratch server (docs/mmo-server.md, milestone 1).
//!
//! Read from a base: `base.zip`, made from the admin's disc by `imoq_mmo --build-base` (disc/), or
//! a whole one the game unpacked (`imoq --unpack DIR`, port/assets/text.cpp). Both hold the
//! executable's tables as `TEXT/<unit>.json`, the files IMOQ Studio's mods edit. A mod's
//! `TEXT/<unit>.json` replaces the base's, so `Tables::load` takes the base folder first and then
//! each mod folder in load order. Nothing here comes with the server: it reads the admin's own data.
//!
//! Field names follow the game's structs (the JSON's), converted to the rules' types where the
//! rules use them.

pub mod anims;
pub mod disc;
pub mod event_layout;
pub mod events;
pub mod files;
pub mod mod_weapons;
pub mod story;
pub mod stats;
pub mod world;

use imoq_rules::damage::{Abilities, Attributes};
use serde::Deserialize;
use std::path::{Path, PathBuf};

#[derive(Debug)]
pub enum Error {
    Missing(String),
    Io(PathBuf, std::io::Error),
    Json(PathBuf, serde_json::Error),
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        match self {
            Error::Missing(unit) => write!(f, "TEXT/{unit}.json is in none of the data folders (make the base with `imoq_mmo --build-base DISC`)"),
            Error::Io(p, e) => write!(f, "{}: {e}", p.display()),
            Error::Json(p, e) => write!(f, "{}: {e}", p.display()),
        }
    }
}

impl std::error::Error for Error {}

// ---- the JSON's shapes ----

#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct BattleAbility {
    pub p_atk: i32,
    pub p_def: i32,
    pub p_hit: i32,
    pub p_eva: i32,
    pub m_atk: i32,
    pub m_def: i32,
    pub m_hit: i32,
    pub m_eva: i32,
}

impl From<BattleAbility> for Abilities {
    fn from(b: BattleAbility) -> Abilities {
        Abilities { p_atk: b.p_atk, p_def: b.p_def, p_hit: b.p_hit, p_eva: b.p_eva, m_atk: b.m_atk, m_def: b.m_def, m_hit: b.m_hit, m_eva: b.m_eva }
    }
}

#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq)]
pub struct Attribute {
    pub soil: i32,
    pub water: i32,
    pub fire: i32,
    pub wind: i32,
    pub thunder: i32,
    pub dark: i32,
}

impl From<Attribute> for Attributes {
    fn from(a: Attribute) -> Attributes {
        [a.soil, a.water, a.fire, a.wind, a.thunder, a.dark]
    }
}

#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq)]
pub struct Tolerance {
    pub spirit: i32,
    pub body: i32,
}

/// `ccCharParamElement`.
#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct Element {
    pub battle_ability: BattleAbility,
    pub attribute: Attribute,
    pub tolerance: Tolerance,
}

/// `ccBattleEffect`: the conditions a piece of gear or a monster gives, chances in percent.
#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct BattleEffect {
    #[serde(rename = "drainHP")]
    pub drain_hp: i32,
    #[serde(rename = "drainSP")]
    pub drain_sp: i32,
    pub critical: i32,
    pub dying: i32,
    pub invincible: i32,
}

/// `ccSkillParam`.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct Skill {
    pub name: Option<String>,
    pub filename: Option<String>,
    pub atk: i32,
    pub hit: i32,
    pub attribute: Attribute,
    pub condition: i32,
    pub trigger_range: f32,
    pub target_range: f32,
    pub target_type: i32,
    pub cost: i32,
    #[serde(rename = "type")]
    pub ty: i32,
    pub level: i32,
    #[serde(default = "hundred")]
    pub dmg_rate: i32,
}

fn hundred() -> i32 {
    100
}

impl Skill {
    pub fn rules(&self) -> imoq_rules::damage::Skill {
        imoq_rules::damage::Skill { atk: self.atk, hit: self.hit, attributes: self.attribute.into(), ty: self.ty, cost: self.cost, rate: self.dmg_rate }
    }
}

/// `ccCharBaseParam`.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
pub struct Base {
    pub name: Option<String>,
    pub ccsname: Option<String>,
    #[serde(rename = "type")]
    pub ty: i32,
    pub id: i32,
    pub level: i32,
    pub exp: i32,
    pub gold: i32,
    pub height: f32,
    pub width: f32,
}

/// `ccEnemyParamData` (and `ccBossParamData`, which has the same fields).
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct MonsterParam {
    pub base: Base,
    #[serde(rename = "maxHP")]
    pub max_hp: i32,
    #[serde(rename = "maxSP")]
    pub max_sp: i32,
    pub elm: Element,
    pub beff: BattleEffect,
    #[serde(rename = "maxPP")]
    pub max_pp: i32,
    #[serde(rename = "pDefPP")]
    pub p_def_pp: i32,
    #[serde(rename = "mDefPP")]
    pub m_def_pp: i32,
    pub item: [i32; 3],
    #[serde(rename = "Exdefense")]
    pub exdefense: i32,
}

/// `ccEnemyThinkParam`: how an enemy moves and picks fights (distances in world units, delays in
/// frames).
#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct Think {
    pub area: f32,
    pub territory: f32,
    pub view_range: f32,
    pub atk_range_a: f32,
    pub atk_range_b: f32,
    pub atk_range_c: f32,
    pub attack_delay: i32,
    pub max_spd: f32,
    pub anm_spd: f32,
    pub target_type: i32,
}

/// `ccEnemySkillParam`: two attacks, two spells (skill ids), two skills.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
pub struct MonsterSkills {
    pub atc0: Skill,
    pub atc1: Skill,
    pub mag0: i32,
    pub mag1: i32,
    pub ski0: Skill,
    pub ski1: Skill,
}

#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
pub struct FileList {
    pub category: i32,
    pub name: Option<String>,
}

#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
pub struct Entry {
    #[serde(rename = "fileList")]
    pub file_list: Option<FileList>,
    /// The most of this kind a group holds (`ccEntry::esize`; `entryObject` rolls 1..esize).
    #[serde(default)]
    pub esize: i32,
    /// Its model's animation table (`e1x1AnmTbl`: anims::tables).
    #[serde(default)]
    pub anm: Option<String>,
}

/// `ccEnemyTable`: one kind of enemy.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
pub struct Enemy {
    pub param: MonsterParam,
    #[serde(default)]
    pub entry: Entry,
    pub think: Think,
    pub skill: MonsterSkills,
}

/// `ccEquipmentParam`.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct Equipment {
    pub name: Option<String>,
    /// Its edit code (`H012`: what event data names it by)
    #[serde(default)]
    pub code: Option<String>,
    pub ccsname: Option<String>,
    pub elm: Element,
    pub beff: BattleEffect,
    pub level: i32,
    #[serde(rename = "skillID")]
    pub skill_id: [i32; 3],
    pub price: i32,
}

/// `ccItemParam`.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
pub struct Item {
    pub name: Option<String>,
    /// Its edit code (`E054`)
    #[serde(default)]
    pub code: Option<String>,
    #[serde(rename = "skillID")]
    pub skill_id: i32,
    pub price: i32,
}

/// A row of `LevelUpParamTbl`: what a level adds.
#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct LevelUp {
    #[serde(rename = "maxHP")]
    pub max_hp: i32,
    #[serde(rename = "maxSP")]
    pub max_sp: i32,
    pub battle_ability: BattleAbility,
    pub attribute: Attribute,
    pub tolerance: Tolerance,
}

/// The six weapon tables, by class (`ccGetJobWeaponParam`'s job order: Twin Blade, Blademaster,
/// Heavy Blade, Heavy Axe, Long Arm, Wavemaster).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct EquipmentTables {
    pub head: Vec<Equipment>,
    pub body: Vec<Equipment>,
    pub arm: Vec<Equipment>,
    pub leg: Vec<Equipment>,
    pub weapons: [Vec<Equipment>; 6],
    /// Those the mods add, by class and number (from 1000).
    pub added: mod_weapons::Added,
}

impl EquipmentTables {
    /// A class's weapon (`ccGetEquipParam`, 0-5): the game's, or one a mod adds.
    pub fn weapon(&self, class: i32, id: i32) -> Option<&Equipment> {
        let own = usize::try_from(class).ok().and_then(|c| self.weapons.get(c))?;
        usize::try_from(id).ok().and_then(|i| own.get(i)).or_else(|| self.added.weapons.get(&(class, id)))
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Tables {
    pub skills: Vec<Skill>,
    pub enemies: Vec<Enemy>,
    pub bosses: Vec<MonsterParam>,
    /// `BossSkillTbl` (BossSkilltbl.cpp, `ccGetBossSkillParam`): the bosses' own attacks; empty
    /// in a base unpacked before it was exported.
    pub boss_skills: Vec<Skill>,
    pub equipment: EquipmentTables,
    /// itemTblR, D, U, X, T, E: the item categories.
    pub items: [Vec<Item>; 6],
    pub level_up: Vec<LevelUp>,
    /// The keyword, event-area and enemy-list tables (milestone 4).
    pub world: world::WorldTables,
    /// `ccEntryRaceTbl`: the races, each a run of the enemy table.
    pub races: Vec<Race>,
    /// The folders read, base first (models' animations are read from them as needed).
    pub dirs: Vec<PathBuf>,
}

impl Tables {
    /// `ccGetItemEditCode`: the item (category << 16 | index) an edit code names, four characters
    /// packed (the category's letter, then three digits); None if no row has it.
    pub fn item_by_edit_code(&self, code: u32) -> Option<(i32, String)> {
        const MAP: [(u8, i32); 16] = [
            (b'1', 0), (b'2', 1), (b'3', 2), (b'4', 3), (b'5', 4), (b'6', 5), (b'H', 6), (b'A', 7),
            (b'G', 8), (b'B', 9), (b'R', 10), (b'D', 11), (b'U', 12), (b'X', 13), (b'T', 14), (b'E', 15),
        ];
        let text: String = code.to_be_bytes().iter().map(|&b| b as char).collect();
        let &(_, cat) = MAP.iter().find(|(p, _)| *p as u32 == code >> 24)?;
        let e = &self.equipment;
        let rows: Vec<(Option<&String>, Option<&String>)> = match cat {
            0..=5 => e.weapons[cat as usize].iter().map(|r| (r.code.as_ref(), r.name.as_ref())).collect(),
            6 => e.head.iter().map(|r| (r.code.as_ref(), r.name.as_ref())).collect(),
            7 => e.body.iter().map(|r| (r.code.as_ref(), r.name.as_ref())).collect(),
            8 => e.arm.iter().map(|r| (r.code.as_ref(), r.name.as_ref())).collect(),
            9 => e.leg.iter().map(|r| (r.code.as_ref(), r.name.as_ref())).collect(),
            _ => self.items[cat as usize - 10].iter().map(|r| (r.code.as_ref(), r.name.as_ref())).collect(),
        };
        let i = rows.iter().position(|(c, _)| c.is_some_and(|c| *c == text))?;
        Some(((cat << 16) | i as i32, rows[i].1.cloned().unwrap_or_default()))
    }
}

#[derive(Deserialize)]
struct BossSkillUnit {
    #[serde(rename = "BossSkillTbl")]
    boss_skill_tbl: Vec<Skill>,
}

#[derive(Deserialize)]
struct SkillUnit {
    #[serde(rename = "skillTbl")]
    skill_tbl: Vec<Skill>,
}

#[derive(Deserialize)]
struct EnemyUnit {
    #[serde(rename = "enemyTbl")]
    enemy_tbl: Vec<Enemy>,
    #[serde(rename = "ccEntryRaceTbl", default)]
    race_tbl: Vec<Race>,
}

/// `ccEntryRace`: a race file (`func`, its entry) and how many kinds of the table are its.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct Race {
    #[serde(default)]
    pub func: Option<String>,
    pub race_num: i32,
}

#[derive(Deserialize)]
struct BossUnit {
    #[serde(rename = "bossTbl")]
    boss_tbl: Vec<MonsterParam>,
}

#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct EquipUnit {
    equipment_head_tbl: Vec<Equipment>,
    equipment_body_tbl: Vec<Equipment>,
    equipment_arm_tbl: Vec<Equipment>,
    equipment_leg_tbl: Vec<Equipment>,
    #[serde(rename = "equipmentWeapon1Tbl")]
    w1: Vec<Equipment>,
    #[serde(rename = "equipmentWeapon2Tbl")]
    w2: Vec<Equipment>,
    #[serde(rename = "equipmentWeapon3Tbl")]
    w3: Vec<Equipment>,
    #[serde(rename = "equipmentWeapon4Tbl")]
    w4: Vec<Equipment>,
    #[serde(rename = "equipmentWeapon5Tbl")]
    w5: Vec<Equipment>,
    #[serde(rename = "equipmentWeapon6Tbl")]
    w6: Vec<Equipment>,
}

#[derive(Deserialize)]
#[allow(non_snake_case)]
struct ItemUnit {
    itemTblR: Vec<Item>,
    itemTblD: Vec<Item>,
    itemTblU: Vec<Item>,
    itemTblX: Vec<Item>,
    itemTblT: Vec<Item>,
    itemTblE: Vec<Item>,
}

#[derive(Deserialize)]
struct LevelUnit {
    #[serde(rename = "LevelUpParamTbl")]
    level_up_param_tbl: Vec<LevelUp>,
}

/// The last folder holding TEXT/<unit>.json, parsed.
fn unit<T: for<'de> Deserialize<'de>>(dirs: &[PathBuf], name: &str) -> Result<T, Error> {
    let path = dirs.iter().rev().map(|d| d.join("TEXT").join(format!("{name}.json"))).find(|p| files::is_file(p)).ok_or_else(|| Error::Missing(name.into()))?;
    let text = files::read_to_string(&path).map_err(|e| Error::Io(path.clone(), e))?;
    serde_json::from_str(&text).map_err(|e| Error::Json(path, e))
}

impl Tables {
    /// The tables from `base` (a folder or a `.zip`: it holds TEXT/) and then `mods` in load order.
    pub fn load(base: &Path, mods: &[PathBuf]) -> Result<Tables, Error> {
        let mut dirs = vec![base.to_path_buf()];
        dirs.extend(mods.iter().cloned());
        let eq: EquipUnit = unit(&dirs, "equiptbl")?;
        let it: ItemUnit = unit(&dirs, "itemtbl")?;
        let en: EnemyUnit = unit(&dirs, "enemytbl")?;
        let skills = unit::<SkillUnit>(&dirs, "skilltbl")?.skill_tbl;
        let added = mod_weapons::load(mods, &skills);
        Ok(Tables {
            skills,
            enemies: en.enemy_tbl,
            races: en.race_tbl,
            bosses: unit::<BossUnit>(&dirs, "bosstbl")?.boss_tbl,
            boss_skills: unit::<BossSkillUnit>(&dirs, "BossSkilltbl").map(|u| u.boss_skill_tbl).unwrap_or_default(),
            equipment: EquipmentTables {
                head: eq.equipment_head_tbl,
                body: eq.equipment_body_tbl,
                arm: eq.equipment_arm_tbl,
                leg: eq.equipment_leg_tbl,
                weapons: [eq.w1, eq.w2, eq.w3, eq.w4, eq.w5, eq.w6],
                added,
            },
            items: [it.itemTblR, it.itemTblD, it.itemTblU, it.itemTblX, it.itemTblT, it.itemTblE],
            level_up: unit::<LevelUnit>(&dirs, "LvUpPar")?.level_up_param_tbl,
            world: world::WorldTables::load(&dirs)?,
            dirs,
        })
    }

    pub fn skill(&self, id: i32) -> Option<&Skill> {
        usize::try_from(id).ok().and_then(|i| self.skills.get(i))
    }

    pub fn enemy(&self, id: i32) -> Option<&Enemy> {
        usize::try_from(id).ok().and_then(|i| self.enemies.get(i))
    }

    /// `ccGetEnemyRace`: a kind's race and its place in it (`raceId`: 0 for the race's first
    /// kind, which the AI treats more simply). Past the races (or with none): race 0, the kind.
    pub fn enemy_race(&self, id: i32) -> (i32, i32) {
        let mut total = 0;
        for (i, r) in self.races.iter().enumerate() {
            let old = total;
            total += r.race_num;
            if id < total {
                return (i as i32, id - old);
            }
        }
        (0, id)
    }

    /// `ccCheckDrainEnemy`: a race's first kind (what Data Drain leaves; past the races too,
    /// as the game's `raceId` stays 0 there). It wears no protection and can't be drained.
    /// (Without race tables, as in tests, none is.)
    pub fn drained_kind(&self, id: i32) -> bool {
        let total: i32 = self.races.iter().map(|r| r.race_num).sum();
        total > 0 && (id >= total || self.enemy_race(id).1 == 0)
    }

    /// `ccGetDrainId`: what a kind becomes when drained: a middle boss the kind it is drawn as,
    /// else its race's first kind (0xCB-0xCE all 0xCB).
    pub fn drain_id(&self, id: i32) -> i32 {
        if let Some(e) = self.enemy(id) {
            if e.param.base.ty == 0x40 {
                return e.param.base.gold;
            }
        }
        if (0xCB..=0xCE).contains(&id) {
            return 0xCB;
        }
        let total: i32 = self.races.iter().map(|r| r.race_num).sum();
        if id >= total {
            return 0; // (the game's race stays 0)
        }
        let (race, _) = self.enemy_race(id);
        self.races.iter().take(race as usize).map(|r| r.race_num).sum()
    }

    /// `ccCheckMiddleBoss`: a middle boss (base type 0x40) names the kind it is drawn as in its
    /// gold field; its own entry is empty.
    pub fn middle_boss_of(&self, id: i32) -> Option<i32> {
        let e = self.enemy(id)?;
        (e.param.base.ty == 0x40 && e.param.base.gold != id && self.enemy(e.param.base.gold).is_some()).then_some(e.param.base.gold)
    }

    /// A kind's animations, from the data folders (fallbacks for what isn't there). A middle
    /// boss moves as the kind it copies (`ccAddRequestFileListEntry` copies that kind's `anm`
    /// and model; its own model only draws over it).
    pub fn enemy_anims(&self, id: i32) -> anims::KindAnims {
        let id = self.middle_boss_of(id).unwrap_or(id);
        match self.enemy(id) {
            Some(e) => {
                // (an unpacked base names no table: "?"; the game's own kinds' are known. No name
                // at all: a made-up kind, every animation a fallback)
                let anm = match e.entry.anm.as_deref() {
                    None => None,
                    Some(a) if anims::tables().contains_key(a) => Some(a),
                    Some(_) => anims::kind_table(id),
                };
                anims::KindAnims::load(&self.dirs, anm, e.entry.file_list.as_ref().and_then(|f| f.name.as_deref()))
            }
            None => anims::KindAnims::fallback(),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // Made-up rows in the unpacked format (no game data in the repository).
    fn write(dir: &Path, name: &str, text: &str) {
        std::fs::create_dir_all(dir.join("TEXT")).unwrap();
        std::fs::write(dir.join("TEXT").join(format!("{name}.json")), text).unwrap();
    }

    const BA: &str = r#"{"pAtk":1,"pDef":2,"pHit":3,"pEva":4,"mAtk":5,"mDef":6,"mHit":7,"mEva":8}"#;
    const AT: &str = r#"{"soil":1,"water":0,"fire":0,"wind":0,"thunder":0,"dark":0}"#;

    fn skill(name: &str) -> String {
        format!(
            r#"{{"name":"{name}","filename":null,"atk":10,"hit":20,"attribute":{AT},"condition":0,"triggerRange":1.0,"targetRange":2.0,"targetType":224,"cost":0,"type":1,"level":1,"dmgRate":90,"str":null}}"#
        )
    }

    fn elm() -> String {
        format!(r#"{{"battleAbility":{BA},"attribute":{AT},"tolerance":{{"spirit":1,"body":2}}}}"#)
    }

    fn monster(name: &str) -> String {
        format!(
            r#"{{"base":{{"name":"{name}","ccsname":"X","type":32,"id":0,"level":3,"exp":5,"gold":0,"height":1.0,"width":1.0,"msg":null}},"maxHP":50,"maxSP":0,"elm":{e},"beff":{{"drainHP":0,"drainSP":0,"critical":0,"dying":0,"invincible":0}},"maxPP":10,"pDefPP":20,"mDefPP":30,"item":[0,0,0],"Exdefense":0}}"#,
            e = elm()
        )
    }

    fn equip() -> String {
        format!(
            r#"{{"name":"E","ccsname":null,"auraSW":0,"elm":{e},"beff":{{"drainHP":0,"drainSP":0,"critical":0,"dying":0,"invincible":0}},"code":"x","level":1,"skillID":[0,0,0],"price":1,"str":[]}}"#,
            e = elm()
        )
    }

    fn base(dir: &Path) {
        write(dir, "skilltbl", &format!(r#"{{"skillTbl":[{},{}]}}"#, skill("NOTHING"), skill("ATTACK")));
        let think = r#"{"area":1.0,"territory":2.0,"viewRange":3.0,"atkRangeA":4.0,"atkRangeB":5.0,"atkRangeC":6.0,"attackDelay":60,"maxSpd":7.0,"anmSpd":1.0,"targetType":0}"#;
        let skills = format!(r#"{{"atc0":{s},"atc1":{s},"mag0":0,"mag1":0,"ski0":{s},"ski1":{s}}}"#, s = skill("a"));
        write(dir, "enemytbl", &format!(r#"{{"ccEntryRaceTbl":[],"enemyTbl":[{{"param":{},"entry":{{"fileList":{{"category":13,"name":"X"}}}},"think":{think},"skill":{skills}}}]}}"#, monster("Goblin")));
        write(dir, "bosstbl", &format!(r#"{{"bossTbl":[{}]}}"#, monster("Boss")));
        let e = equip();
        write(
            dir,
            "equiptbl",
            &format!(
                r#"{{"equipmentHeadTbl":[{e}],"equipmentBodyTbl":[{e}],"equipmentArmTbl":[{e}],"equipmentLegTbl":[{e}],"equipmentWeapon1Tbl":[{e}],"equipmentWeapon2Tbl":[],"equipmentWeapon3Tbl":[],"equipmentWeapon4Tbl":[],"equipmentWeapon5Tbl":[],"equipmentWeapon6Tbl":[]}}"#
            ),
        );
        let item = r#"{"name":"Potion","code":"x","skillID":3,"price":10,"str":[]}"#;
        write(dir, "itemtbl", &format!(r#"{{"itemTblR":[{item}],"itemTblD":[],"itemTblU":[],"itemTblX":[],"itemTblT":[],"itemTblE":[]}}"#));
        write(dir, "LvUpPar", &format!(r#"{{"LevelUpParamTbl":[{{"maxHP":18,"maxSP":3,"battleAbility":{BA},"attribute":{AT},"tolerance":{{"spirit":1,"body":1}}}}]}}"#));
        let w = |id: i32| format!(r#"{{"word":"W{id}","ID":{id},"pri":900,"fieldType":255,"dungeonSize":0,"weather":255,"ground":255,"object":255,"areaLevel":2,"enemyOfs":255,"itemOfs":255,"circleOfs":255}}"#);
        let mut wm = String::from("{");
        for (i, n) in ["a1", "b1", "c1", "a2", "b2", "c2", "a3", "b3", "c3", "a4", "b4", "c4"].iter().enumerate() {
            wm += &format!(r#""word_{n}":[{}],"#, if i < 3 { w(i as i32) } else { String::new() });
        }
        wm += r#""eventAreaInfo":[{"code":0,"wordA":null,"wordB":null,"wordC":null,"server":0,"circle":0,"enemy":0,"item":0,"model":0,"flag":0,"type":0,"bgnum":0,"dungeonNum":0,"protect":[0,0,0,0,0,0,0,0]}]}"#;
        write(dir, "world_man", &wm);
        write(dir, "enelist", r#"{"enemyList00":["000 Goblin",0,0],"ccEnemyListInfo":[[{"list":"enemyList00","num":3}]]}"#);
        let o = r#"[{"anmname":null,"clumpname":"CMP_x","type":0,"w":1,"h":1,"rotflag":2,"flat":2}]"#;
        let mut wj = String::from("{");
        for l in ["A", "B", "C", "D", "P", "G", "H", "I", "K", "M"] {
            wj += &format!(r#""EnterObjTBL_{l}":{o},"KeyObjTBL_{l}":{o},"SubObjTBL_{l}":{o},"BaseObjTBL_{l}":{o},"TreeObjTBL_{l}":{o},"LakeObjTBL_{l}":{o},"SmallCoverMesh_{l}":["MDL_a","MDL_b"],"#);
        }
        wj.pop();
        wj += "}";
        write(dir, "world", &wj);
        write(dir, "itemlist", r#"{"ItemBoxList00":["D036 The Death","R000 Health Drink"],"ItemBoxList":["ItemBoxList00"]}"#);
        write(dir, "trapitemlist", r#"{"DangerItemBoxList00":["H000 Bandana"],"DangerItemBoxList":["DangerItemBoxList00"],"SukaItemBoxList0":["X000 Fortune Wire"],"SukaItemBoxList":["SukaItemBoxList0"]}"#);
    }

    fn scratch(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("imoq_data_{name}_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        d
    }

    #[test]
    fn loads_and_converts() {
        let d = scratch("load");
        base(&d);
        let t = Tables::load(&d, &[]).unwrap();
        assert_eq!(t.skills.len(), 2);
        assert_eq!(t.world.enemy_lists, vec![vec![vec![0, 0, 0]]]);
        assert_eq!(t.world.word(1, None).unwrap().word.as_deref(), Some("W1"));
        assert!(t.world.word(1, Some(0)).is_none());
        assert_eq!(t.world.objects.len(), 11);
        assert_eq!(t.world.objects[10].covers, 2);
        // box lists: labels to category << 16 | id ("123456HAGBRDUXTE")
        let b = &t.world.boxes;
        assert_eq!((b.normal[0][0].code, b.normal[0][0].name.as_str()), (11 << 16 | 36, "The Death"));
        assert_eq!(b.normal[0][1].code, 10 << 16);
        assert_eq!(b.danger[0][0].code, 6 << 16);
        assert_eq!(b.suka[0][0].code, 13 << 16);
        assert_eq!(t.skill(1).unwrap().rules().rate, 90);
        let e = t.enemy(0).unwrap();
        assert_eq!(e.param.base.name.as_deref(), Some("Goblin"));
        let a: Abilities = e.param.elm.battle_ability.into();
        assert_eq!((a.p_atk, a.m_eva), (1, 8));
        assert_eq!(t.equipment.weapons[0].len(), 1);
        assert_eq!(t.items[0][0].skill_id, 3);
        assert_eq!(t.level_up[0].max_hp, 18);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_mod_replaces_a_unit() {
        let d = scratch("mod");
        base(&d.join("base"));
        write(&d.join("mod"), "skilltbl", &format!(r#"{{"skillTbl":[{}]}}"#, skill("MODDED")));
        let t = Tables::load(&d.join("base"), &[d.join("mod")]).unwrap();
        assert_eq!(t.skills.len(), 1);
        assert_eq!(t.skills[0].name.as_deref(), Some("MODDED"));
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn missing_unit_says_so() {
        let d = scratch("missing");
        let e = Tables::load(&d, &[]).unwrap_err();
        assert!(e.to_string().contains("--build-base"), "{e}");
    }
}

/// The real tables, when an unpacked base is given (IMOQ_MMO_BASE=<dir holding TEXT/>): every unit
/// parses and the tables have their usual sizes.
#[cfg(test)]
mod real_data {
    #[test]
    fn unpacked_base_loads() {
        let Some(dir) = std::env::var_os("IMOQ_MMO_BASE") else {
            eprintln!("IMOQ_MMO_BASE not set: skipped");
            return;
        };
        let t = super::Tables::load(std::path::Path::new(&dir), &[]).unwrap();
        assert!(t.skills.len() >= 300 && t.enemies.len() >= 300 && !t.bosses.is_empty() && !t.level_up.is_empty(), "{} skills, {} enemies", t.skills.len(), t.enemies.len());
    }
}
