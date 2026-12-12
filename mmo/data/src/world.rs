//! The tables that lay a field out from its keywords (docs/mmo-server.md, milestone 4):
//! `TEXT/world_man.json` (the keyword tables `word_a1`..`word_c4` and the event areas),
//! `TEXT/enelist.json` (each server's enemy lists by field attribute) and `TEXT/world.json` (the
//! objects a field of each type places: `EnterObjTBL_X`, `KeyObjTBL_X`, ...).

use crate::{files, unit, Error};
use serde::Deserialize;
use std::collections::HashMap;
use std::path::{Path, PathBuf};

/// A keyword's parameters (`WORDPARAM`, world_man.h). 0xFF (and 0 for `dungeon_size`) means the
/// keyword leaves that one to the roll.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct WordParam {
    pub word: Option<String>,
    #[serde(rename = "ID")]
    pub id: i32,
    pub pri: i32,
    pub field_type: i32,
    pub dungeon_size: i32,
    pub weather: i32,
    pub ground: i32,
    pub object: i32,
    pub area_level: i32,
    pub enemy_ofs: i32,
    pub item_ofs: i32,
    pub circle_ofs: i32,
}

/// An event area (`EVENTAREA_INFO`): a keyword triple on one server with its own values.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct EventArea {
    pub code: i32,
    #[serde(rename = "wordA")]
    pub word_a: Option<String>,
    #[serde(rename = "wordB")]
    pub word_b: Option<String>,
    #[serde(rename = "wordC")]
    pub word_c: Option<String>,
    pub server: i32,
    pub circle: i32,
    pub enemy: i32,
    pub item: i32,
    pub model: i32,
    pub flag: i32,
    #[serde(rename = "type")]
    pub ty: i32,
    pub bgnum: i32,
    pub dungeon_num: i32,
    /// Key items its protect takes when broken: (id, count) four times (0x7c).
    #[serde(default)]
    pub protect: [i32; 8],
}

/// An object a field places (`FOBJECT_INFO_TABLE`, world.cpp): its model and its footprint in chips.
#[derive(Clone, Debug, Default, Deserialize, PartialEq)]
pub struct FieldObject {
    pub anmname: Option<String>,
    pub clumpname: Option<String>,
    pub w: i32,
    pub h: i32,
    /// 2: flattens and hides the ground under it; 4: hides (sub objects); 8: needs level ground.
    pub flat: i32,
    /// How many food points (`OBJ_xgfood0a*`) its model has, in the field's usual archive and in
    /// a hacked field's (`isHacked` 2 loads `FIELD_X` for `FIELD_X1`): read from the unpacked
    /// archives (0 without them).
    #[serde(skip)]
    pub food: [u32; 2],
    /// Its objects' hit meshes, likewise (every placed object carries its own copy at its centre,
    /// unturned: fobject.cpp, docs/mmo-server.md 4d).
    #[serde(skip)]
    pub hits: [Vec<std::sync::Arc<HitMesh>>; 2],
}

/// One field type's objects (world.cpp's `EnterObjTABLE[type]`, ...).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct FieldObjects {
    pub enter: Vec<FieldObject>,
    pub key: Vec<FieldObject>,
    pub sub: Vec<FieldObject>,
    pub base: Vec<FieldObject>,
    pub tree: Vec<FieldObject>,
    /// `LakeObjTABLE[type]`: the lake (types 2, 3, 8, 9 and 10 have one).
    pub lake: Vec<FieldObject>,
    /// How many small cover meshes (`SmallMeshName[type].num`).
    pub covers: u32,
}

/// The field archive an ordinary field of each type loads (`fieldccs2`, world.cpp; type 4 has
/// none), and a hacked one's (`fieldccs`, for `isHacked` 2).
pub const FIELD_ARCHIVES: [Option<&str>; 11] =
    [Some("FIELD_A1"), Some("FIELD_B1"), Some("FIELD_C1"), Some("FIELD_D1"), None, Some("FIELD_G1"), Some("FIELD_H1"), Some("FIELD_I1"), Some("FIELD_K1"), Some("FIELD_M1"), Some("FIELD_P1")];
pub const HACKED_ARCHIVES: [Option<&str>; 11] =
    [Some("FIELD_A"), Some("FIELD_B"), Some("FIELD_C"), Some("FIELD_D"), None, Some("FIELD_G"), Some("FIELD_H"), Some("FIELD_I"), Some("FIELD_K"), Some("FIELD_M"), Some("FIELD_P")];

/// A hit mesh (a CCS `Hit` chunk, `collisions/HIT_*.json` unpacked): its triangles in the
/// object's own space, each with its group's raw attribute (`h->color`: the low bits say whom it
/// stops; the loader adds floor, wall or ceiling from the normal).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct HitMesh {
    pub name: String,
    pub tris: Vec<([[f32; 3]; 3], u32)>,
}

/// What a field archive says about one animation or clump (a table row's `anmname` or
/// `clumpname`): its food points (`OBJ_xgfood0a*` among the objects an animation moves, or a
/// clump's nodes) and the hit meshes of its objects' models.
#[derive(Clone, Debug, Default)]
pub struct ArchiveModel {
    pub food: u32,
    pub hits: Vec<std::sync::Arc<HitMesh>>,
}

/// An unpacked archive's hit meshes, by the model each belongs to (the Hit chunk's parent).
fn hits_by_model(dir: &Path, chunks: &[serde_json::Value], names: &[&str]) -> HashMap<String, std::sync::Arc<HitMesh>> {
    let name = |i: &serde_json::Value| i.as_u64().and_then(|i| names.get(i as usize).copied()).unwrap_or("");
    let empty = Vec::new();
    let mut hit_of = HashMap::new();
    for c in chunks.iter().filter(|c| c["type"] == "Hit") {
        let Some(file) = c["data"].as_str() else { continue };
        let Ok(text) = files::read_to_string(&dir.join(file)) else { continue };
        let Ok(h) = serde_json::from_str::<serde_json::Value>(&text) else { continue };
        let mut mesh = HitMesh { name: name(&h["hit"]).to_string(), tris: Vec::new() };
        for g in h["groups"].as_array().unwrap_or(&empty) {
            let attr = g["attribute"].as_u64().unwrap_or(0) as u32;
            for t in g["triangles"].as_array().unwrap_or(&empty) {
                let v = |i: usize, k: usize| t["vertices"][i][k].as_f64().unwrap_or(0.0) as f32;
                mesh.tris.push(([[v(0, 0), v(0, 1), v(0, 2)], [v(1, 0), v(1, 1), v(1, 2)], [v(2, 0), v(2, 1), v(2, 2)]], attr));
            }
        }
        hit_of.insert(name(&h["parent"]).to_string(), std::sync::Arc::new(mesh));
    }
    hit_of
}

/// Each model's hit mesh in an unpacked archive (a hand-made map's static models, 7e2b).
pub fn model_hits(dir: &Path) -> HashMap<String, std::sync::Arc<HitMesh>> {
    let Ok(text) = files::read_to_string(&dir.join("ccs.json")) else { return HashMap::new() };
    let Ok(ccs) = serde_json::from_str::<serde_json::Value>(&text) else { return HashMap::new() };
    let empty = Vec::new();
    let chunks = ccs["chunks"].as_array().unwrap_or(&empty);
    let names: Vec<&str> = chunks.iter().find(|c| c["type"] == "Index").and_then(|c| c["objects"].as_array()).map(|a| a.iter().map(|o| o["name"].as_str().unwrap_or("")).collect()).unwrap_or_default();
    hits_by_model(dir, chunks, &names)
}

/// Each animation and clump of an unpacked field archive (`imoq --unpack`: `ccs.json`,
/// `animations/`, `collisions/`).
pub fn archive_models(dir: &Path) -> HashMap<String, ArchiveModel> {
    use std::sync::Arc;
    let mut out = HashMap::new();
    let Ok(text) = files::read_to_string(&dir.join("ccs.json")) else { return out };
    let Ok(ccs) = serde_json::from_str::<serde_json::Value>(&text) else { return out };
    let empty = Vec::new();
    let chunks = ccs["chunks"].as_array().unwrap_or(&empty);
    let names: Vec<&str> = chunks.iter().find(|c| c["type"] == "Index").and_then(|c| c["objects"].as_array()).map(|a| a.iter().map(|o| o["name"].as_str().unwrap_or("")).collect()).unwrap_or_default();
    let name = |i: &serde_json::Value| i.as_u64().and_then(|i| names.get(i as usize).copied()).unwrap_or("");
    let is_food = |n: &str| n.starts_with("OBJ_xgfood0a");
    // a model's hit (the Hit chunk's parent), and each object's models (by the object's name,
    // as the game finds an animation's objects)
    let hit_of = hits_by_model(dir, chunks, &names);
    let mut models_of: HashMap<&str, Vec<&str>> = HashMap::new();
    for c in chunks.iter().filter(|c| c["type"] == "Obj") {
        if let Some(n) = c["name"].as_str() {
            models_of.entry(n).or_default().push(name(&c["model"]));
        }
    }
    let hits = |objs: &mut dyn Iterator<Item = &str>| {
        let mut v: Vec<Arc<HitMesh>> = Vec::new();
        for o in objs {
            for m in models_of.get(o).into_iter().flatten() {
                if let Some(h) = hit_of.get(*m) {
                    if !v.iter().any(|x| Arc::ptr_eq(x, h)) {
                        v.push(h.clone());
                    }
                }
            }
        }
        v
    };
    for c in chunks.iter().filter(|c| c["type"] == "Clump") {
        let nodes: Vec<&str> = c["nodes"].as_array().map(|a| a.iter().map(|o| name(o)).collect()).unwrap_or_default();
        if let Some(cn) = c["name"].as_str() {
            let food = nodes.iter().filter(|n| is_food(n)).count() as u32;
            out.insert(cn.to_string(), ArchiveModel { food, hits: hits(&mut nodes.iter().copied()) });
        }
    }
    for path in files::list(&dir.join("animations")) {
        let Ok(text) = files::read_to_string(&path) else { continue };
        let Ok(a) = serde_json::from_str::<serde_json::Value>(&text) else { continue };
        let anm = name(&a["animation"]);
        if anm.is_empty() {
            continue;
        }
        let mut moved = std::collections::BTreeSet::new();
        for c in a["chunks"].as_array().unwrap_or(&empty) {
            if c["type"] == "Controller" {
                moved.insert(name(&c["object"]));
            }
        }
        let food = moved.iter().filter(|n| is_food(n)).count() as u32;
        out.insert(anm.to_string(), ArchiveModel { food, hits: hits(&mut moved.iter().copied()) });
    }
    out
}

/// The letter of each field type's tables (types 4 and 10 share P's).
pub const FIELD_TYPE_LETTERS: [&str; 11] = ["A", "B", "C", "D", "P", "G", "H", "I", "K", "M", "P"];

#[derive(Clone, Debug, Default, PartialEq)]
pub struct WorldTables {
    /// The keyword tables in the game's order (`wordTables`, world_man.cpp): a1, b1, c1, a2, ...,
    /// each with its part (0 the first word, 1 the second, 2 the third).
    pub words: Vec<(u8, Vec<WordParam>)>,
    pub event_areas: Vec<EventArea>,
    /// world_man.cpp `FindEventAreaInfo`'s stand-ins: area 71 once event 217 is complete, area 47
    /// from Vol. 3 on.
    pub event_area_alt71: Option<EventArea>,
    pub event_area_alt47: Option<EventArea>,
    /// `ccEnemyListInfo[server][attribute]`: enemy kinds (enemyTbl indices).
    pub enemy_lists: Vec<Vec<Vec<i32>>>,
    /// Each field type's objects, by type (0-10).
    pub objects: Vec<FieldObjects>,
    /// What boxes hold (itemlist, trapitemlist; empty when a base lacks them).
    pub boxes: BoxLists,
    /// The Zeit Statue's starting best times (`timeIdolRankDefStr`, menumsg): each place's
    /// name and time in frames (60 a second), fastest first. Empty without the text.
    pub time_ranks: Vec<(String, u32)>,
    /// The room model lists `ROOM_INFO` names (`TEXT/dungeon.json`: "sroom_obj_infoA0", ...).
    pub room_lists: HashMap<String, Vec<String>>,
    /// Each dungeon type's room models (0-9, `DungeonName`: SD1, SD2, SD3, SD5, SD6, SD7, SD8,
    /// SDA, SD4, SD9), from the unpacked archives (empty without them).
    pub dungeon_rooms: Vec<HashMap<String, RoomModel>>,
    /// Event dungeons' special rooms' models (`SPECIAL_ROOM_ARCHIVES`), by animation.
    pub event_rooms: HashMap<String, RoomModel>,
    /// Hand-made maps' static models' hit meshes (`HAND_MADE_ARCHIVES`), by model.
    pub map_hits: HashMap<String, std::sync::Arc<HitMesh>>,
}

/// The event archives of the hand-made maps the server runs (world_man.cpp `eventAreaCCS`; the
/// boss stages, areas 1-12, are 7f's).
pub const HAND_MADE_ARCHIVES: [&str; 7] = ["SE1_1", "SE1_2", "SE1_7_1", "SE1_7_2", "SE2_1", "SE2_6", "SE3_5_1"];

/// The event archives an event dungeon's special rooms are in (dungeon.cpp `MakeRoom`'s `spccs`).
pub const SPECIAL_ROOM_ARCHIVES: [&str; 9] = ["SE1_3", "SE1_4", "SE1_7_2", "SE3_5_2", "SE2_2", "SE3_1", "SE3_3", "SE4_2", "SE4_6"];

/// The archive each dungeon type's rooms are in (`DungeonName`, world_man.cpp).
pub const DUNGEON_ARCHIVES: [&str; 10] = ["SD1", "SD2", "SD3", "SD5", "SD6", "SD7", "SD8", "SDA", "SD4", "SD9"];

/// A room model (an animation in a dungeon archive): the objects it places, in its order, each
/// at its first frame's place (`OBJ_0ppi*` boxes, `OBJ_0ppm*` circles, `OBJ_0ppg` the statue,
/// `OBJ_0ppp` the stairs' start, `OBJ_0ps0*`-`OBJ_0ps3*` forest spots, ...).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct RoomModel {
    pub markers: Vec<Marker>,
    /// Its walls and floors: each of `markers` (by index) whose model has a hit mesh, with it
    /// (`OBJ_x_01` and on are copies of `OBJ_x_`, with its model). The game turns each by its
    /// object's matrix and the room's (`SetHitMatrix`).
    pub hits: Vec<(usize, std::sync::Arc<HitMesh>)>,
}

/// An object a room model places: its name and its first frame's position, rotation (degrees,
/// X Y Z) and scale, in the room's own space.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Marker {
    pub name: String,
    pub pos: [f32; 3],
    pub rot: [f32; 3],
    pub scale: [f32; 3],
}

impl RoomModel {
    /// Its markers whose names start with `prefix` (`GetSubstAdrs("prefix*")`), or are exactly
    /// `prefix` when `exact`.
    pub fn markers<'a>(&'a self, prefix: &'a str, exact: bool) -> impl Iterator<Item = &'a Marker> + 'a {
        self.markers.iter().filter(move |m| if exact { m.name == prefix } else { m.name.starts_with(prefix) })
    }
}

/// Each room model (animation) of an unpacked dungeon archive.
pub fn dungeon_room_models(dir: &Path) -> HashMap<String, RoomModel> {
    let mut out = HashMap::new();
    let Ok(text) = files::read_to_string(&dir.join("ccs.json")) else { return out };
    let Ok(ccs) = serde_json::from_str::<serde_json::Value>(&text) else { return out };
    let empty = Vec::new();
    let chunks = ccs["chunks"].as_array().unwrap_or(&empty);
    let names: Vec<&str> = chunks.iter().find(|c| c["type"] == "Index").and_then(|c| c["objects"].as_array()).map(|a| a.iter().map(|o| o["name"].as_str().unwrap_or("")).collect()).unwrap_or_default();
    let name = |i: &serde_json::Value| i.as_u64().and_then(|i| names.get(i as usize).copied()).unwrap_or("");
    // each model's hit, and each object's model (a copy, `OBJ_x_01`, has `OBJ_x_`'s)
    let mut hit_of: HashMap<&str, std::sync::Arc<HitMesh>> = HashMap::new();
    for c in chunks.iter().filter(|c| c["type"] == "Hit") {
        let Some(file) = c["data"].as_str() else { continue };
        let Ok(text) = files::read_to_string(&dir.join(file)) else { continue };
        let Ok(h) = serde_json::from_str::<serde_json::Value>(&text) else { continue };
        let mut mesh = HitMesh { name: name(&h["hit"]).to_string(), tris: Vec::new() };
        for g in h["groups"].as_array().unwrap_or(&empty) {
            let attr = g["attribute"].as_u64().unwrap_or(0) as u32;
            for t in g["triangles"].as_array().unwrap_or(&empty) {
                let v = |i: usize, k: usize| t["vertices"][i][k].as_f64().unwrap_or(0.0) as f32;
                mesh.tris.push(([[v(0, 0), v(0, 1), v(0, 2)], [v(1, 0), v(1, 1), v(1, 2)], [v(2, 0), v(2, 1), v(2, 2)]], attr));
            }
        }
        hit_of.insert(name(&h["parent"]), std::sync::Arc::new(mesh));
    }
    let model_of: HashMap<&str, &str> = chunks.iter().filter(|c| c["type"] == "Obj").filter_map(|c| Some((c["name"].as_str()?, name(&c["model"])))).collect();
    // A copy (`OBJ_x_09`) is an ExtObj: under each room's root object it links to the object
    // whose model it shows, which differs from room to room (`OBJ_w_2s10_09` is `OBJ_w_2s14_`'s
    // wider wall in ANM_sd1m2n00, `OBJ_w_2s17_`'s in ANM_sd1m2n99).
    let linked: HashMap<(&str, &str), &str> = chunks
        .iter()
        .filter(|c| c["type"] == "ExtObj")
        .map(|c| &c["fields"])
        .map(|f| ((name(&f["object"]), name(&f["parent"])), name(&f["linked_object"])))
        .collect();
    let hit_of_object = |n: &str, root: &str| {
        let base = match (linked.get(&(n, root)), n.rsplit_once('_')) {
            (Some(l), _) => l,
            (None, Some((b, d))) if !d.is_empty() && d.bytes().all(|c| c.is_ascii_digit()) && !model_of.contains_key(n) => &n[..b.len() + 1],
            _ => n,
        };
        model_of.get(base).and_then(|m| hit_of.get(m)).cloned()
    };
    for path in files::list(&dir.join("animations")) {
        let Ok(text) = files::read_to_string(&path) else { continue };
        let Ok(a) = serde_json::from_str::<serde_json::Value>(&text) else { continue };
        let anm = name(&a["animation"]);
        if anm.is_empty() {
            continue;
        }
        let mut m = RoomModel::default();
        let root = anm.replacen("ANM_", "OBJ_", 1); // (the room's root object, its copies' parent)
        for c in a["chunks"].as_array().unwrap_or(&empty) {
            if c["type"] != "Controller" {
                continue;
            }
            let n = name(&c["object"]);
            if m.markers.iter().any(|x| x.name == n) {
                continue; // (a later frame's)
            }
            let v = |k: &str, d: f32| -> [f32; 3] {
                // a still track's value, or a keyed one's first key ([frame, x, y, z])
                let t = &c["tracks"][k];
                let (t, at) = if t["keys"].is_array() { (&t["keys"][0], 1) } else { (t, 0) };
                [0, 1, 2].map(|i| t[i + at].as_f64().map_or(d, |x| x as f32))
            };
            if let Some(h) = hit_of_object(n, &root) {
                m.hits.push((m.markers.len(), h));
            }
            m.markers.push(Marker { name: n.to_string(), pos: v("position", 0.0), rot: v("rotation", 0.0), scale: v("scale", 1.0) });
        }
        out.insert(anm.to_string(), m);
    }
    out
}

/// A box list's item: category << 16 | id, and its name from the list's label.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct BoxItem {
    pub code: i32,
    pub name: String,
}

/// The lists `AreaItem` (menu.cpp) rolls a box's item from, each 130 long.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct BoxLists {
    /// `ItemBoxList[server * 6 + attribute]`: a Treasure box's.
    pub normal: Vec<Vec<BoxItem>>,
    /// `DangerItemBoxList[server * 6 + attribute]`: a trapped box's, and 1 Treasure in 8.
    pub danger: Vec<Vec<BoxItem>>,
    /// `SukaItemBoxList[server]`: a Risky Treasure box's.
    pub suka: Vec<Vec<BoxItem>>,
    /// `idolItemList[server * 6 + attribute]`: a dungeon statue's first item.
    pub idol: Vec<Vec<BoxItem>>,
    /// `idolSubItemList[server]`: its other two.
    pub idol_sub: Vec<Vec<BoxItem>>,
    /// `areaItemList[server * 6 + attribute]`: what a broken barrel or pot gives (1 in 3).
    pub area: Vec<Vec<BoxItem>>,
}

/// The item categories' letters in labels ("D036 The Death").
const ITEM_LETTERS: &str = "123456HAGBRDUXTE";

impl BoxItem {
    fn parse(v: &serde_json::Value) -> Option<BoxItem> {
        if let Some(n) = v.as_i64() {
            return Some(BoxItem { code: n as i32, name: String::new() });
        }
        let s = v.as_str()?;
        let category = ITEM_LETTERS.find(s.get(..1)?)? as i32;
        let digits = s.get(1..4)?;
        if !digits.bytes().all(|b| b.is_ascii_digit()) {
            return None;
        }
        let id: i32 = digits.parse().ok()?;
        Some(BoxItem { code: category << 16 | id, name: s.get(4..).unwrap_or("").trim().to_string() })
    }
}

/// The lists `index` names in `unit` (`ItemBoxList`: "ItemBoxList00", ...), each parsed.
fn box_lists(unit_json: &serde_json::Map<String, serde_json::Value>, index: &str, file: &str) -> Result<Vec<Vec<BoxItem>>, Error> {
    let bad = |what: &str| Error::Missing(format!("{file} ({what})"));
    let Some(names) = unit_json.get(index).and_then(|v| v.as_array()) else { return Err(bad(index)) };
    names
        .iter()
        .map(|n| {
            let name = n.as_str().ok_or_else(|| bad(index))?;
            let list = unit_json.get(name).and_then(|v| v.as_array()).ok_or_else(|| bad(name))?;
            list.iter().map(|e| BoxItem::parse(e).ok_or_else(|| bad(name))).collect()
        })
        .collect()
}

/// `timeIdolRankDefStr` as (name, frames): "HH:MM:SS" as `CheckTimeIdolRankIn` reads it.
fn time_ranks(dirs: &[PathBuf]) -> Vec<(String, u32)> {
    let Ok(u) = unit::<serde_json::Map<String, serde_json::Value>>(dirs, "menumsg") else { return Vec::new() };
    let Some(v) = u.get("timeIdolRankDefStr").and_then(|v| v.as_array()) else { return Vec::new() };
    v.chunks(2)
        .filter_map(|p| {
            let (name, time) = (p.first()?.as_str()?, p.get(1)?.as_str()?);
            let n: Vec<u32> = time.split(':').map(|x| x.trim().parse().ok()).collect::<Option<_>>()?;
            (n.len() == 3).then(|| (name.to_string(), n[0] * 216_000 + n[1] * 3600 + n[2] * 60))
        })
        .collect()
}

impl BoxLists {
    fn load(dirs: &[PathBuf]) -> Result<BoxLists, Error> {
        let get = |name: &str| match unit::<serde_json::Map<String, serde_json::Value>>(dirs, name) {
            Ok(u) => Ok(Some(u)),
            Err(Error::Missing(_)) => Ok(None),
            Err(e) => Err(e),
        };
        let mut b = BoxLists::default();
        if let Some(u) = get("itemlist")? {
            b.normal = box_lists(&u, "ItemBoxList", "itemlist")?;
            if u.contains_key("idolItemList") {
                b.idol = box_lists(&u, "idolItemList", "itemlist")?;
                b.idol_sub = box_lists(&u, "idolSubItemList", "itemlist")?;
            }
        }
        if let Some(u) = get("trapitemlist")? {
            b.danger = box_lists(&u, "DangerItemBoxList", "trapitemlist")?;
            b.suka = box_lists(&u, "SukaItemBoxList", "trapitemlist")?;
            if u.contains_key("areaItemList") {
                b.area = box_lists(&u, "areaItemList", "trapitemlist")?;
            }
        }
        Ok(b)
    }
}

#[derive(Deserialize)]
#[allow(non_snake_case)]
struct WorldManUnit {
    word_a1: Vec<WordParam>,
    word_b1: Vec<WordParam>,
    word_c1: Vec<WordParam>,
    word_a2: Vec<WordParam>,
    word_b2: Vec<WordParam>,
    word_c2: Vec<WordParam>,
    word_a3: Vec<WordParam>,
    word_b3: Vec<WordParam>,
    word_c3: Vec<WordParam>,
    word_a4: Vec<WordParam>,
    word_b4: Vec<WordParam>,
    word_c4: Vec<WordParam>,
    eventAreaInfo: Vec<EventArea>,
    #[serde(default)]
    eventAreaInfoAlt71: Vec<EventArea>,
    #[serde(default)]
    eventAreaInfoAlt47: Vec<EventArea>,
}

#[derive(Deserialize)]
struct ListRef {
    list: String,
}

/// An enemy list's entry: "130 Goblin" (the asset tools' text) or a bare number.
#[derive(Deserialize)]
#[serde(untagged)]
enum ListEntry {
    Num(i32),
    Text(String),
}

impl ListEntry {
    fn kind(&self) -> Option<i32> {
        match self {
            ListEntry::Num(n) => Some(*n),
            ListEntry::Text(t) => t.split_whitespace().next()?.parse().ok(),
        }
    }
}

impl WorldTables {
    /// world_man.cpp `FindEventAreaInfo`: an event area by code, with its stand-ins (`alt71`: event
    /// 217 is complete; `vol`: the game's volume).
    pub fn event_area(&self, code: i32, alt71: bool, vol: i32) -> Option<&EventArea> {
        if code == 71 && alt71 {
            if let Some(a) = &self.event_area_alt71 {
                return Some(a);
            }
        }
        if code == 47 && vol >= 3 {
            if let Some(a) = &self.event_area_alt47 {
                return Some(a);
            }
        }
        self.event_areas.iter().find(|a| a.code == code)
    }

    /// world_man.cpp `GetWordParamFromEvCode`: an event area's keyword `part` (0 A, 1 B, 2 C),
    /// the first table's of that part to hold the word.
    pub fn event_area_word(&self, area: &EventArea, part: u8) -> Option<&WordParam> {
        let word = match part {
            0 => area.word_a.as_deref(),
            1 => area.word_b.as_deref(),
            _ => area.word_c.as_deref(),
        }?;
        self.words.iter().filter(|(p, _)| *p == part).find_map(|(_, list)| list.iter().find(|w| w.word.as_deref() == Some(word)))
    }

    pub fn load(dirs: &[PathBuf]) -> Result<WorldTables, Error> {
        let w: WorldManUnit = unit(dirs, "world_man")?;
        let words = vec![
            (0, w.word_a1),
            (1, w.word_b1),
            (2, w.word_c1),
            (0, w.word_a2),
            (1, w.word_b2),
            (2, w.word_c2),
            (0, w.word_a3),
            (1, w.word_b3),
            (2, w.word_c3),
            (0, w.word_a4),
            (1, w.word_b4),
            (2, w.word_c4),
        ];
        let lists: serde_json::Map<String, serde_json::Value> = unit(dirs, "enelist")?;
        let bad = |what: &str| Error::Missing(format!("enelist ({what})"));
        let info: Vec<Vec<ListRef>> = lists.get("ccEnemyListInfo").cloned().map(serde_json::from_value).transpose().map_err(|_| bad("ccEnemyListInfo"))?.ok_or_else(|| bad("ccEnemyListInfo"))?;
        let mut enemy_lists = Vec::new();
        for server in info {
            let mut by_attr = Vec::new();
            for r in server {
                let v = lists.get(&r.list).ok_or_else(|| bad(&r.list))?;
                let entries: Vec<ListEntry> = serde_json::from_value(v.clone()).map_err(|_| bad(&r.list))?;
                by_attr.push(entries.iter().map(|e| e.kind().ok_or_else(|| bad(&r.list))).collect::<Result<Vec<_>, _>>()?);
            }
            enemy_lists.push(by_attr);
        }
        let wj: serde_json::Map<String, serde_json::Value> = unit(dirs, "world")?;
        let table = |name: String, need: bool| -> Result<Vec<FieldObject>, Error> {
            match wj.get(&name) {
                Some(v) => serde_json::from_value(v.clone()).map_err(|_| Error::Missing(format!("world ({name})"))),
                None if need => Err(Error::Missing(format!("world ({name})"))),
                None => Ok(Vec::new()),
            }
        };
        let mut objects = Vec::new();
        for (ty, l) in FIELD_TYPE_LETTERS.iter().enumerate() {
            // the archive's food points, from the last data folder that has it unpacked
            let archive = |name: Option<&str>| {
                name.and_then(|a| dirs.iter().rev().map(|d| d.join("DATA").join("DATA.BIN").join("field").join(format!("{a}.CCS"))).find(|p| files::is_file(&p.join("ccs.json"))))
                    .map(|p| archive_models(&p))
                    .unwrap_or_default()
            };
            let foods = [archive(FIELD_ARCHIVES[ty]), archive(HACKED_ARCHIVES[ty])];
            let fed = |mut v: Vec<FieldObject>| {
                for o in &mut v {
                    let model = o.anmname.as_deref().or(o.clumpname.as_deref()).unwrap_or("");
                    o.food = [0, 1].map(|k| foods[k].get(model).map_or(0, |m| m.food));
                    o.hits = [0, 1].map(|k| foods[k].get(model).map(|m| m.hits.clone()).unwrap_or_default());
                }
                v
            };
            let lake = if matches!(ty, 2 | 3 | 8 | 9 | 10) { table(format!("LakeObjTBL_{l}"), true)? } else { table(format!("KeyObjTBL_{l}"), true)? };
            let covers = wj.get(&format!("SmallCoverMesh_{l}")).and_then(|v| v.as_array()).map_or(0, |a| a.len() as u32);
            objects.push(FieldObjects {
                enter: fed(table(format!("EnterObjTBL_{l}"), true)?),
                key: fed(table(format!("KeyObjTBL_{l}"), true)?),
                sub: fed(table(format!("SubObjTBL_{l}"), true)?),
                base: fed(table(format!("BaseObjTBL_{l}"), true)?),
                tree: fed(table(format!("TreeObjTBL_{l}"), true)?),
                lake: fed(lake),
                covers,
            });
        }
        let room_lists = match unit::<HashMap<String, Vec<String>>>(dirs, "dungeon") {
            Ok(l) => l,
            Err(Error::Missing(_)) => HashMap::new(),
            Err(e) => return Err(e),
        };
        let dungeon_rooms = DUNGEON_ARCHIVES
            .iter()
            .map(|a| dirs.iter().rev().map(|d| d.join("DATA").join("DATA.BIN").join("dungeon").join(format!("{a}.CCS"))).find(|p| files::is_file(&p.join("ccs.json"))).map(|p| dungeon_room_models(&p)).unwrap_or_default())
            .collect();
        let mut event_rooms = HashMap::new();
        for a in SPECIAL_ROOM_ARCHIVES {
            if let Some(p) = dirs.iter().rev().map(|d| d.join("DATA").join("DATA.BIN").join("event").join(format!("{a}.CCS"))).find(|p| files::is_file(&p.join("ccs.json"))) {
                event_rooms.extend(dungeon_room_models(&p));
            }
        }
        let mut map_hits = HashMap::new();
        for a in HAND_MADE_ARCHIVES {
            if let Some(p) = dirs.iter().rev().map(|d| d.join("DATA").join("DATA.BIN").join("event").join(format!("{a}.CCS"))).find(|p| files::is_file(&p.join("ccs.json"))) {
                map_hits.extend(model_hits(&p));
            }
        }
        Ok(WorldTables { words, event_areas: w.eventAreaInfo, event_area_alt71: w.eventAreaInfoAlt71.into_iter().next(), event_area_alt47: w.eventAreaInfoAlt47.into_iter().next(), enemy_lists, objects, boxes: BoxLists::load(dirs)?, time_ranks: time_ranks(dirs), room_lists, dungeon_rooms, event_rooms, map_hits })
    }

    /// `FindWord(id, part)`: the first keyword with this id, in that part (or any, for `None`).
    pub fn word(&self, id: i32, part: Option<u8>) -> Option<&WordParam> {
        self.words.iter().filter(|(p, _)| part.is_none_or(|q| q == *p)).flat_map(|(_, t)| t.iter()).find(|w| w.id == id)
    }
}

/// A dummy's position (`ccDummyPosChunk`: a `DummyPos` chunk) in an unpacked archive of
/// DATA.BIN/`folder` (`event`, `SE1_5`), as the game reads `DMY_center01` (milestone 7f).
pub fn dummy_pos(dirs: &[std::path::PathBuf], folder: &str, archive: &str, name: &str) -> Option<[f32; 3]> {
    let path = dirs.iter().rev().map(|d| d.join("DATA").join("DATA.BIN").join(folder).join(format!("{archive}.CCS")).join("ccs.json")).find(|p| files::is_file(p))?;
    let v: serde_json::Value = serde_json::from_str(&files::read_to_string(&path).ok()?).ok()?;
    let c = v["chunks"].as_array()?.iter().find(|c| c["type"] == "DummyPos" && c["name"] == name)?;
    let p = c["position"].as_array()?;
    Some([p.first()?.as_f64()? as f32, p.get(1)?.as_f64()? as f32, p.get(2)?.as_f64()? as f32])
}

/// An object's place through an animation (a `Controller` chunk's position keys), with the
/// animation's length: the Kyvia stage's disc (`OBJ_dummy2_4` in `ANM_se2_4_1_c`, milestone 7f).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Track {
    pub frames: u32,
    pub keys: Vec<(u32, [f32; 3])>,
}

impl Track {
    /// Where it is at `frame` (between keys, a straight line; past the last, the last).
    pub fn at(&self, frame: u32) -> [f32; 3] {
        let Some(&(f0, p0)) = self.keys.first() else { return [0.0; 3] };
        if frame <= f0 {
            return p0;
        }
        for w in self.keys.windows(2) {
            let ((fa, a), (fb, b)) = (w[0], w[1]);
            if frame <= fb {
                let t = (frame - fa) as f32 / (fb - fa).max(1) as f32;
                return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];
            }
        }
        self.keys.last().map_or(p0, |k| k.1)
    }
}

/// Object `object` (by name: `OBJ_dummy2_4`)'s track in animation `anim` of an unpacked archive
/// of DATA.BIN/`folder`.
pub fn anim_track(dirs: &[std::path::PathBuf], folder: &str, archive: &str, anim: &str, object: &str) -> Option<Track> {
    let dir = dirs.iter().rev().map(|d| d.join("DATA").join("DATA.BIN").join(folder).join(format!("{archive}.CCS"))).find(|p| files::is_dir(p))?;
    let ccs: serde_json::Value = serde_json::from_str(&files::read_to_string(&dir.join("ccs.json")).ok()?).ok()?;
    let id = ccs["chunks"].as_array()?.iter().find(|c| c["type"] == "Obj" && c["name"] == object)?["object"].as_u64()?;
    let a: serde_json::Value = serde_json::from_str(&files::read_to_string(&dir.join("animations").join(format!("{anim}.json"))).ok()?).ok()?;
    let frames = a["frames"].as_u64()? as u32;
    let c = a["chunks"].as_array()?.iter().find(|c| c["type"] == "Controller" && c["object"].as_u64() == Some(id))?;
    let keys = c["tracks"]["position"]["keys"]
        .as_array()?
        .iter()
        .filter_map(|k| {
            let k = k.as_array()?;
            Some((k.first()?.as_u64()? as u32, [k.get(1)?.as_f64()? as f32, k.get(2)?.as_f64()? as f32, k.get(3)?.as_f64()? as f32]))
        })
        .collect();
    Some(Track { frames, keys })
}
