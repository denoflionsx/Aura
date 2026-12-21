//! Makes the server's base from the admin's own disc (`imoq_mmo --build-base`): a small zip laid
//! out as the game's unpacked base, holding only what the server reads. The disc is the US .hack//
//! Quarantine: its tables and archives cover all four volumes.
//!
//! What goes in: `SYSTEM.CNF` (the content fingerprint), `TEXT/<unit>.json` (the executable's
//! tables, the fields the server has: tables.txt says where they lie), and of the models'
//! archives the hit meshes, places and animation marks (ccs.rs). No pictures, sounds or text.

pub mod ccs;

use serde_json::{json, Map, Value};
use std::collections::{BTreeMap, HashMap};
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

const SECTOR: usize = 2048;

/// The disc's boot file: the US Quarantine.
pub const BOOT: &str = "SLUS_205.64";

/// What a made base holds, as a number in `MARK`: raise it when the server reads more from the
/// disc (another table, field or archive), so that a base made before is asked to be made again.
pub const VERSION: u32 = 1;
/// The file that says it.
pub const MARK: &str = "imoq_mmo-base.json";

/// Whether the base (a made zip) is one this server can use; a folder the game unpacked has
/// everything.
pub fn check(base: &Path) -> Result<(), String> {
    crate::files::check(base).map_err(|e| e.to_string())?;
    if base.is_dir() {
        return Ok(());
    }
    let mark = crate::files::read_to_string(&base.join(MARK)).ok().and_then(|t| serde_json::from_str::<Value>(&t).ok());
    match mark.and_then(|m| m["version"].as_u64()) {
        Some(v) if v == VERSION as u64 => Ok(()),
        Some(_) => Err("made by another version of the server".into()),
        None => Err("not a base made for this server".into()),
    }
}

/// An ISO 9660 image's files by path (`DATA/DATA.BIN`).
pub struct Iso {
    f: std::fs::File,
    files: BTreeMap<String, (u64, usize)>,
}

fn le32(d: &[u8], at: usize) -> Option<u32> {
    Some(u32::from_le_bytes(d.get(at..at + 4)?.try_into().ok()?))
}

impl Iso {
    pub fn open(path: &Path) -> Result<Iso, String> {
        let named = |e: std::io::Error| format!("{}: {e}", path.display());
        let mut iso = Iso { f: std::fs::File::open(path).map_err(named)?, files: BTreeMap::new() };
        let not = || format!("{} isn't a disc image (.iso)", path.display());
        let d = iso.at(16, SECTOR).map_err(|_| not())?;
        if d[1..6] != *b"CD001" {
            return Err(not());
        }
        let root = (le32(&d, 158).ok_or_else(not)?, le32(&d, 166).ok_or_else(not)?);
        let mut folders = vec![(root, String::new())];
        let mut seen = 0;
        while let Some(((sector, size), prefix)) = folders.pop() {
            seen += 1;
            if seen > 10_000 || size > 16 << 20 {
                return Err(not());
            }
            let d = iso.at(sector as u64, size as usize).map_err(named)?;
            let mut p = 0;
            while p < d.len() {
                let len = d[p] as usize;
                if len == 0 {
                    p = (p / SECTOR + 1) * SECTOR; // (entries don't cross sectors)
                    continue;
                }
                let e = d.get(p..p + len).filter(|e| e.len() > 33).ok_or_else(not)?;
                let name = e.get(33..33 + e[32] as usize).ok_or_else(not)?;
                if name != [0] && name != [1] {
                    let name = String::from_utf8_lossy(name);
                    let path = format!("{prefix}{}", name.split(';').next().unwrap_or(""));
                    let place = (le32(e, 2).ok_or_else(not)?, le32(e, 10).ok_or_else(not)?);
                    if e[25] & 2 != 0 {
                        folders.push((place, path + "/"));
                    } else {
                        iso.files.insert(path, (place.0 as u64, place.1 as usize));
                    }
                }
                p += len;
            }
        }
        Ok(iso)
    }

    fn at(&mut self, sector: u64, size: usize) -> std::io::Result<Vec<u8>> {
        let mut d = vec![0; size];
        self.f.seek(SeekFrom::Start(sector * SECTOR as u64))?;
        self.f.read_exact(&mut d)?;
        Ok(d)
    }

    pub fn read(&mut self, path: &str) -> Result<Vec<u8>, String> {
        let &(sector, size) = self.files.get(path).ok_or_else(|| format!("the disc has no {path}"))?;
        self.at(sector, size).map_err(|e| format!("the disc's {path}: {e}"))
    }

    /// The program it boots (`SLUS_205.64`).
    pub fn boot(&mut self) -> Option<String> {
        boot_file(&self.read("SYSTEM.CNF").ok()?)
    }
}

/// The game's own base (base.zip, unpacked from the same disc: port/host's), read a file at a time:
/// it's gigabytes, past what a plain zip's 32-bit places hold.
pub struct GameBase {
    f: std::fs::File,
    /// By path: how it's packed, its two sizes, its checksum, and its local header's place.
    files: BTreeMap<String, (u16, u64, u64, u32, u64)>,
}

impl GameBase {
    /// None for any other file.
    pub fn open(path: &Path) -> Option<GameBase> {
        let mut f = std::fs::File::open(path).ok()?;
        let long = f.metadata().ok()?.len();
        let tail = long.min(65557 + 20);
        let mut d = vec![0; tail as usize];
        f.seek(SeekFrom::Start(long - tail)).ok()?;
        f.read_exact(&mut d).ok()?;
        let end = (0..=d.len().checked_sub(22)?).rev().find(|&i| d[i..].starts_with(b"PK\x05\x06"))?;
        let (mut size, mut at) = (le32(&d, end + 12)? as u64, le32(&d, end + 16)? as u64);
        let locator = end.checked_sub(20).filter(|&l| d[l..].starts_with(b"PK\x06\x07"));
        if let Some(l) = locator {
            let mut e = [0; 56];
            f.seek(SeekFrom::Start(le64(&d, l + 8)?)).ok()?;
            f.read_exact(&mut e).ok()?;
            if !e.starts_with(b"PK\x06\x06") {
                return None;
            }
            (size, at) = (le64(&e, 40)?, le64(&e, 48)?);
        }
        if size > 64 << 20 {
            return None;
        }
        let mut d = vec![0; size as usize];
        f.seek(SeekFrom::Start(at)).ok()?;
        f.read_exact(&mut d).ok()?;
        let mut files = BTreeMap::new();
        let mut p = 0;
        while d.get(p..)?.starts_with(b"PK\x01\x02") {
            let short = |at: usize| Some(u16::from_le_bytes(d.get(at..at + 2)?.try_into().ok()?));
            let (name, extra, comment) = (short(p + 28)? as usize, short(p + 30)? as usize, short(p + 32)? as usize);
            let text = String::from_utf8_lossy(d.get(p + 46..p + 46 + name)?).replace('\\', "/");
            // (what doesn't fit in 32 bits is in the zip64 extra, in this order)
            let mut places = [le32(&d, p + 24)? as u64, le32(&d, p + 20)? as u64, le32(&d, p + 42)? as u64];
            let more = d.get(p + 46 + name..p + 46 + name + extra)?;
            let mut x = 0;
            while x + 4 <= more.len() {
                let (id, n) = (u16::from_le_bytes([more[x], more[x + 1]]), u16::from_le_bytes([more[x + 2], more[x + 3]]) as usize);
                if id == 1 {
                    let mut v = x + 4;
                    for q in places.iter_mut().filter(|q| **q == 0xFFFF_FFFF) {
                        *q = le64(more, v)?;
                        v += 8;
                    }
                }
                x += 4 + n;
            }
            files.insert(text, (short(p + 10)?, places[1], places[0], le32(&d, p + 16)?, places[2]));
            p += 46 + name + extra + comment;
        }
        files.contains_key(GAME_MARK).then_some(GameBase { f, files })
    }

    fn read(&mut self, path: &str) -> Result<Vec<u8>, String> {
        let &(method, packed, size, crc, at) = self.files.get(path).ok_or_else(|| format!("the game's base has no {path}"))?;
        let bad = |e: &dyn std::fmt::Display| format!("the game's base: {path}: {e}");
        if size > 64 << 20 || packed > 64 << 20 {
            return Err(bad(&"too large"));
        }
        let mut head = [0; 30];
        self.f.seek(SeekFrom::Start(at)).and_then(|_| self.f.read_exact(&mut head)).map_err(|e| bad(&e))?;
        let skip = u16::from_le_bytes([head[26], head[27]]) as i64 + u16::from_le_bytes([head[28], head[29]]) as i64;
        let mut d = vec![0; packed as usize];
        self.f.seek(SeekFrom::Current(skip)).and_then(|_| self.f.read_exact(&mut d)).map_err(|e| bad(&e))?;
        if method == 8 {
            let mut v = Vec::with_capacity(size as usize);
            flate2::read::DeflateDecoder::new(&d[..]).take(size + 1).read_to_end(&mut v).map_err(|e| bad(&e))?;
            d = v;
        }
        let mut c = flate2::Crc::new();
        c.update(&d);
        if !matches!(method, 0 | 8) || d.len() as u64 != size || c.sum() != crc {
            return Err(bad(&"damaged"));
        }
        Ok(d)
    }
}

fn le64(d: &[u8], at: usize) -> Option<u64> {
    Some(u64::from_le_bytes(d.get(at..at + 8)?.try_into().ok()?))
}

/// The file that says a zip is the game's own base.
const GAME_MARK: &str = "imoq-base.json";

/// Where the server's base is made from: the disc, or the game's own base made from it.
pub enum Source {
    /// The image, with DATA.BIN and where its archives are once one is asked for.
    Disc(Iso, Option<(Vec<u8>, HashMap<String, usize>)>),
    Game(GameBase),
}

impl Source {
    /// The disc image (or a folder with it), or the game's base.zip.
    pub fn find(path: &Path) -> Result<(PathBuf, Source), String> {
        if let Some(mut g) = path.is_file().then(|| GameBase::open(path)).flatten() {
            return match boot_file(&g.read("SYSTEM.CNF")?) {
                Some(b) if b == BOOT => Ok((path.to_path_buf(), Source::Game(g))),
                b => Err(format!("{} is another disc's ({})", path.display(), b.unwrap_or_default())),
            };
        }
        find(path).map(|(p, iso)| (p, Source::Disc(iso, None)))
    }

    fn read(&mut self, path: &str) -> Result<Vec<u8>, String> {
        match self {
            Source::Disc(iso, _) => iso.read(path),
            Source::Game(g) => g.read(path),
        }
    }

    /// An archive (`enemy/E1F1`), unpacked.
    fn archive(&mut self, path: &str) -> Result<Vec<u8>, String> {
        let mut ccs = Vec::new();
        let packed = match self {
            Source::Game(g) => &g.read(&format!("DATA/{path}.CCS"))?[..],
            Source::Disc(iso, data) => {
                if data.is_none() {
                    let d = iso.read("DATA/DATA.BIN")?;
                    let m = members(&d);
                    *data = Some((d, m));
                }
                let (d, members) = data.as_ref().unwrap();
                let name = path.rsplit('/').next().unwrap_or(path);
                &d[*members.get(&name.to_uppercase()).ok_or_else(|| format!("the disc's DATA.BIN has no {path}"))?..]
            }
        };
        flate2::read::GzDecoder::new(packed).read_to_end(&mut ccs).map_err(|e| format!("{path}: {e}"))?;
        Ok(ccs)
    }
}

/// SYSTEM.CNF's BOOT2, as `cdvd_boot_file` has it: without the device, its backslashes and spaces,
/// up to the `;`.
pub fn boot_file(system_cnf: &[u8]) -> Option<String> {
    let text = String::from_utf8_lossy(system_cnf);
    let rest = &text[text.find("BOOT2")?..];
    let colon = rest.find(':')?;
    Some(rest[colon + 1..].chars().take_while(|&c| c != ';' && c != '\r' && c != '\n').filter(|&c| c != '\\' && c != ' ').collect())
}

/// The Quarantine disc at `path`: the image itself, or a folder with it among its `.iso` files.
pub fn find(path: &Path) -> Result<(PathBuf, Iso), String> {
    const NEEDED: &str = "the server's base is made from the US .hack//Quarantine (Vol. 4, SLUS-20564): it holds all four volumes' tables";
    if !path.is_dir() {
        let mut iso = Iso::open(path)?;
        return match iso.boot() {
            Some(b) if b == BOOT => Ok((path.to_path_buf(), iso)),
            b => Err(format!("{} is another disc ({}): {NEEDED}", path.display(), b.unwrap_or_else(|| "no boot file".into()))),
        };
    }
    let mut isos: Vec<PathBuf> = std::fs::read_dir(path).map_err(|e| format!("{}: {e}", path.display()))?.flatten().map(|e| e.path()).filter(|p| p.extension().is_some_and(|e| e.eq_ignore_ascii_case("iso"))).collect();
    isos.sort();
    for p in &isos {
        if let Ok(mut iso) = Iso::open(p) {
            if iso.boot().as_deref() == Some(BOOT) {
                return Ok((p.clone(), iso));
            }
        }
    }
    Err(format!("none of the {} .iso files in {} is the disc: {NEEDED}", isos.len(), path.display()))
}

/// What the server reads from one archive of DATA.BIN.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Needs {
    /// Its hit meshes.
    pub hits: bool,
    /// Which object shows which model, and every animation's objects with where each starts
    /// (the fields' objects and the dungeons' rooms).
    pub places: bool,
    /// Dummies' positions, by name.
    pub dummies: Vec<String>,
    /// Animations' lengths, loops and notes, by name (monsters and bosses).
    pub notes: Vec<String>,
    /// An object's way through an animation: (animation, object).
    pub tracks: Vec<(String, String)>,
}

/// Archives by `folder/NAME` (`enemy/E1F1`).
pub type Archives = BTreeMap<String, Needs>;

/// What the tables' own loading reads (world.rs): the fields', dungeons' and events' archives.
pub fn map_archives() -> Archives {
    use crate::world::{DUNGEON_ARCHIVES, FIELD_ARCHIVES, HACKED_ARCHIVES, HAND_MADE_ARCHIVES, SPECIAL_ROOM_ARCHIVES};
    let mut out = Archives::new();
    let rooms = FIELD_ARCHIVES.iter().chain(&HACKED_ARCHIVES).flatten().map(|a| ("field", *a));
    let rooms = rooms.chain(DUNGEON_ARCHIVES.map(|a| ("dungeon", a))).chain(SPECIAL_ROOM_ARCHIVES.map(|a| ("event", a)));
    for (folder, a) in rooms {
        let n = out.entry(format!("{folder}/{a}")).or_default();
        (n.hits, n.places) = (true, true);
    }
    for a in HAND_MADE_ARCHIVES {
        out.entry(format!("event/{a}")).or_default().hits = true;
    }
    out
}

// ---- the tables ----

/// The executable's memory: the program, then the overlay that holds most tables.
struct Memory(Vec<(u32, Vec<u8>)>);

impl Memory {
    fn get(&self, at: u32, n: usize) -> Result<&[u8], String> {
        self.0.iter().find_map(|(base, d)| d.get(at.checked_sub(*base)? as usize..)?.get(..n)).ok_or_else(|| format!("nothing at {at:#x}"))
    }

    fn word(&self, at: u32) -> Result<u32, String> {
        Ok(le32(self.get(at, 4)?, 0).unwrap_or(0))
    }

    /// The text a pointer leads to; null for none.
    fn text(&self, at: u32) -> Result<Value, String> {
        let p = self.word(at)?;
        if p == 0 {
            return Ok(Value::Null);
        }
        let (base, d) = self.0.iter().find(|(base, d)| p >= *base && ((p - base) as usize) < d.len()).ok_or_else(|| format!("a text at {p:#x}"))?;
        let d = &d[(p - base) as usize..];
        let end = d.iter().take(4096).position(|&c| c == 0).ok_or_else(|| format!("an endless text at {p:#x}"))?;
        Ok(shift_jis(&d[..end]).into())
    }
}

/// The game's text (Shift JIS): ASCII and the full-width letters, digits and star (some monsters'
/// names: `He{dhu&ｔer`). Other Japanese comes out as U+FFFD: only the monsters' attacks have it,
/// and of those the server only asks whether there is a name.
pub fn shift_jis(d: &[u8]) -> String {
    let mut out = String::new();
    let mut d = d.iter();
    while let Some(&c) = d.next() {
        out.push(match c {
            0..=0x7F => c as char,
            0xA0..=0xDF => '\u{FFFD}', // (half-width kana: one byte)
            _ => match (c, d.next().copied().unwrap_or(0)) {
                (0x81, 0x96) => '＊',
                (0x82, c @ (0x4F..=0x58 | 0x60..=0x79)) => char::from_u32(0xFF10 + (c as u32 - 0x4F)).unwrap_or('\u{FFFD}'),
                (0x82, c @ 0x81..=0x9A) => char::from_u32(0xFF41 + (c as u32 - 0x81)).unwrap_or('\u{FFFD}'),
                _ => '\u{FFFD}',
            },
        });
    }
    out
}

/// A field of a row: name, offset, kind, and how many (0: not an array).
struct Field<'a>(&'a str, u32, &'a str, u32);

struct Type<'a> {
    size: u32,
    fields: Vec<Field<'a>>,
}

struct Table<'a> {
    unit: &'a str,
    name: &'a str,
    kind: &'a str,
    at: u32,
    count: u32,
}

/// tables.txt (mmo/tools/gen_disc_tables.py).
#[derive(Default)]
struct Spec<'a> {
    /// (file, where it goes in memory, its header's size, its size)
    files: Vec<(&'a str, u32, usize, usize)>,
    types: HashMap<&'a str, Type<'a>>,
    tables: Vec<Table<'a>>,
}

impl<'a> Spec<'a> {
    fn parse(text: &'a str) -> Option<Spec<'a>> {
        let mut s = Spec::default();
        let hex = |t: &str| u32::from_str_radix(t.strip_prefix("0x")?, 16).ok();
        for line in text.lines().filter(|l| !l.starts_with('#') && !l.is_empty()) {
            let w: Vec<&str> = line.split(' ').collect();
            match w[0] {
                "program" => s.files.push((w.get(1)?, hex(w.get(2)?)?, hex(w.get(3)?)? as usize, hex(w.get(4)?)? as usize)),
                "overlay" => s.files.push((w.get(1)?, hex(w.get(2)?)?, 0, usize::MAX)),
                "type" => {
                    let field = |f: &&'a str| {
                        let mut p = f.split(':');
                        let (name, at, kind) = (p.next()?, p.next()?.parse().ok()?, p.next()?);
                        let (kind, n) = kind.split_once('*').unwrap_or((kind, "0"));
                        Some(Field(name, at, kind, n.parse().ok()?))
                    };
                    s.types.insert(w.get(1)?, Type { size: w.get(2)?.parse().ok()?, fields: w[3..].iter().map(field).collect::<Option<_>>()? });
                }
                "table" => s.tables.push(Table { unit: w.get(1)?, name: w.get(2)?, kind: w.get(3)?, at: hex(w.get(4)?)?, count: w.get(5)?.parse().ok()? }),
                _ => return None,
            }
        }
        Some(s)
    }

    fn row(&self, m: &Memory, kind: &str, at: u32) -> Result<Value, String> {
        let t = self.types.get(kind).ok_or_else(|| format!("no type {kind}"))?;
        let mut o = Map::new();
        for &Field(name, off, kind, n) in &t.fields {
            let one = |at: u32| match kind {
                "h" => Ok(half(m.get(at, 2)?).into()),
                "i" => Ok((m.word(at)? as i32).into()),
                "f" => number(f32::from_bits(m.word(at)?)).ok_or_else(|| format!("no number at {at:#x}")),
                "s" => m.text(at),
                "c" => Ok(String::from_utf8_lossy(&m.word(at)?.to_be_bytes()).into()),
                "?" => Ok(if m.word(at)? == 0 { Value::Null } else { "?".into() }),
                t => self.row(m, t, at),
            };
            let step = if kind == "h" { 2 } else { 4 };
            let v = if n == 0 { one(at + off)? } else { Value::Array((0..n).map(|i| one(at + off + i * step)).collect::<Result<_, _>>()?) };
            o.insert(name.into(), v);
        }
        Ok(Value::Object(o))
    }
}

fn half(d: &[u8]) -> i16 {
    i16::from_le_bytes([d[0], d[1]])
}

/// A float as short as it reads back the same; None for what JSON can't hold.
fn number(f: f32) -> Option<Value> {
    serde_json::Number::from_f64(f.to_string().parse().ok()?).map(Value::Number)
}

/// The item categories' letters in edit codes, and the tables their rows are in.
const ITEMS: [(char, &str, &str); 16] = [
    ('1', "equiptbl", "equipmentWeapon1Tbl"),
    ('2', "equiptbl", "equipmentWeapon2Tbl"),
    ('3', "equiptbl", "equipmentWeapon3Tbl"),
    ('4', "equiptbl", "equipmentWeapon4Tbl"),
    ('5', "equiptbl", "equipmentWeapon5Tbl"),
    ('6', "equiptbl", "equipmentWeapon6Tbl"),
    ('H', "equiptbl", "equipmentHeadTbl"),
    ('A', "equiptbl", "equipmentBodyTbl"),
    ('G', "equiptbl", "equipmentArmTbl"),
    ('B', "equiptbl", "equipmentLegTbl"),
    ('R', "itemtbl", "itemTblR"),
    ('D', "itemtbl", "itemTblD"),
    ('U', "itemtbl", "itemTblU"),
    ('X', "itemtbl", "itemTblX"),
    ('T', "itemtbl", "itemTblT"),
    ('E', "itemtbl", "itemTblE"),
];

type Units = BTreeMap<String, Map<String, Value>>;

fn tables(s: &Spec, m: &Memory) -> Result<Units, String> {
    // where each list is, for the tables of pointers to them
    let lists: HashMap<(&str, u32), &str> = s.tables.iter().map(|t| ((t.unit, t.at), t.name)).collect();
    let mut out = Units::new();
    for t in &s.tables {
        let each = |step: u32, f: &dyn Fn(u32) -> Result<Value, String>| (0..t.count).map(|i| f(t.at + i * step)).collect::<Result<Vec<_>, _>>();
        // (a pointer: its list's name, with `[k]` for a script that starts k shorts in)
        let list = |at: u32| -> Result<Value, String> {
            let p = m.word(at)?;
            if p == 0 {
                return Ok(Value::Null);
            }
            if let Some(n) = lists.get(&(t.unit, p)) {
                return Ok((*n).into());
            }
            let inside = s.tables.iter().find(|x| x.unit == t.unit && x.kind == "short" && p > x.at && p < x.at + x.count * 2).ok_or_else(|| format!("a list at {p:#x}"))?;
            Ok(format!("{}[{}]", inside.name, (p - inside.at) / 2).into())
        };
        let rows = match t.kind {
            "short" => each(2, &|a| Ok(half(m.get(a, 2)?).into())),
            "num" => each(4, &|a| Ok((m.word(a)? as i32).into())),
            "text" => each(4, &|a| m.text(a)),
            "names" => each(4, &list),
            "scripts" => each(8, &|a| Ok(json!({ "tbl": list(a)?, "str": m.text(a + 4)? }))),
            // (seven lists to a server: game/include/source/enelist.h)
            "lists" => each(8, &|a| Ok(json!({ "list": list(a)?, "num": m.word(a + 4)? }))).map(|v| v.chunks(7).map(|c| c.to_vec().into()).collect()),
            "item" => each(4, &|a| {
                let v = m.word(a)?;
                let label = || {
                    let (letter, unit, table) = ITEMS.get((v >> 16) as usize)?;
                    let row = out.get(*unit)?.get(*table)?.get((v & 0xFFFF) as usize)?;
                    Some(format!("{letter}{:03} {}", v & 0xFFFF, row["name"].as_str().unwrap_or("")).into())
                };
                label().ok_or_else(|| format!("no item {v:#x}"))
            }),
            kind => each(s.types.get(kind).map_or(0, |t| t.size), &|a| s.row(m, kind, a)),
        };
        let rows = rows.map_err(|e| format!("the disc's {} isn't as expected ({e}): is it a changed image?", t.name))?;
        out.entry(t.unit.into()).or_default().insert(t.name.into(), rows.into());
    }
    // The two event areas the story changes: each volume's disc has its own row, and the game
    // (all four volumes in one) keeps the earlier one beside Quarantine's
    // (world_man.cpp eventAreaInfoAlt71, eventAreaInfoAlt47).
    let w = out.entry("world_man".into()).or_default();
    for (code, name, changes) in [(71, "eventAreaInfoAlt71", &[("enemy", 119), ("item", 119)][..]), (47, "eventAreaInfoAlt47", &[("item", 122)][..])] {
        let row = w.get("eventAreaInfo").and_then(|v| v.as_array()).and_then(|v| v.iter().find(|r| r["code"] == code)).cloned();
        let Some(Value::Object(mut row)) = row else { return Err(format!("the disc's event areas have no {code}")) };
        for (k, v) in changes {
            row.insert((*k).into(), (*v).into());
        }
        w.insert(name.into(), json!([row]));
    }
    Ok(out)
}

/// Archives the game's tables name that no volume's disc has.
const NOWHERE: [&str; 1] = ["event/SE4_6"];

/// Every archive in DATA.BIN by its name (`E1F1`): gzip members, each on a sector with its
/// file's name in it (`e1f1.cmp`).
fn members(data: &[u8]) -> HashMap<String, usize> {
    let mut out = HashMap::new();
    for at in (0..data.len()).step_by(SECTOR) {
        let d = &data[at..data.len().min(at + 300)];
        if d.starts_with(&[0x1F, 0x8B, 8, 8]) && d.len() > 10 {
            if let Some(end) = d[10..].iter().position(|&c| c == 0) {
                let name = String::from_utf8_lossy(&d[10..10 + end]).to_uppercase();
                if let Some(name) = name.strip_suffix(".CMP") {
                    out.entry(name.to_string()).or_insert(at);
                }
            }
        }
    }
    out
}

/// The base's files from the disc: the tables and what `archives` asks for. `bosses` is what the
/// rules read beside the tables' own (imoq_world::boss::archives). `say` gets a line now and then.
pub fn build(from: &mut Source, bosses: &Archives, say: &mut dyn FnMut(&str)) -> Result<BTreeMap<String, Vec<u8>>, String> {
    let spec = Spec::parse(include_str!("tables.txt")).ok_or("tables.txt")?;
    let mut out = BTreeMap::new();
    out.insert("SYSTEM.CNF".to_string(), from.read("SYSTEM.CNF")?);
    out.insert(MARK.to_string(), json!({ "version": VERSION }).to_string().into_bytes());
    let mut memory = Memory(Vec::new());
    for &(file, at, skip, size) in &spec.files {
        let d = from.read(file)?;
        memory.0.push((at, d.get(skip..).unwrap_or(&[]).iter().take(size).copied().collect()));
    }
    let units = tables(&spec, &memory)?;
    say(&format!("{} tables", spec.tables.len()));

    // the monsters' archives: what the enemy table names, any animation a kind's table names
    let mut archives = map_archives();
    let mut names: Vec<String> = crate::anims::tables().values().flatten().filter(|n| !n.is_empty()).cloned().collect();
    names.sort();
    names.dedup();
    for e in units["enemytbl"]["enemyTbl"].as_array().into_iter().flatten() {
        if let Some(f) = e["entry"]["fileList"]["name"].as_str().filter(|f| !f.is_empty()) {
            archives.entry(format!("enemy/{f}")).or_insert_with(|| Needs { notes: names.clone(), ..Default::default() });
        }
    }
    for (name, n) in bosses {
        let a = archives.entry(name.clone()).or_default();
        a.hits |= n.hits;
        a.places |= n.places;
        a.dummies.extend(n.dummies.iter().cloned());
        a.notes.extend(n.notes.iter().cloned());
        a.tracks.extend(n.tracks.iter().cloned());
    }
    for (unit, t) in units {
        out.insert(format!("TEXT/{unit}.json"), serde_json::to_vec(&t).map_err(|e| e.to_string())?);
    }

    archives.retain(|path, _| !NOWHERE.contains(&path.as_str()));
    for (path, needs) in &archives {
        let ccs = from.archive(path)?;
        let files = ccs::extract(&ccs, needs).ok_or_else(|| format!("the disc's {path} doesn't read: is it a damaged image?"))?;
        for (file, v) in files {
            out.insert(format!("DATA/DATA.BIN/{path}.CCS/{file}"), serde_json::to_vec(&v).map_err(|e| e.to_string())?);
        }
    }
    say(&format!("{} archives", archives.len()));
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_spec_reads() {
        let s = Spec::parse(include_str!("tables.txt")).unwrap();
        assert!(s.tables.len() > 600 && s.files.len() == 2);
        for t in &s.tables {
            assert!(s.types.contains_key(t.kind) || ["short", "num", "item", "text", "names", "scripts", "lists"].contains(&t.kind), "{}", t.name);
        }
    }

    #[test]
    fn rows_come_from_memory() {
        let s = Spec::parse("type T 12 name:0:s n:4:h*2 f:8:f\ntable u list short 0x1010 2\ntable u rows T 0x1000 1\ntable u refs scripts 0x1018 1").unwrap();
        let mut d = vec![0; 0x28];
        d[..4].copy_from_slice(&0x1014u32.to_le_bytes());
        d[4..8].copy_from_slice(&[0xFF, 0xFF, 2, 0]);
        d[8..12].copy_from_slice(&0.1f32.to_le_bytes());
        d[0x10..0x17].copy_from_slice(b"\x01\0\x02\0Hi\0");
        d[0x18..0x1C].copy_from_slice(&0x1012u32.to_le_bytes());
        let m = Memory(vec![(0x1000, d)]);
        assert_eq!(s.row(&m, "T", 0x1000).unwrap(), json!({ "name": "Hi", "n": [-1, 2], "f": 0.1 }));
        assert!(s.row(&m, "T", 0x1020).is_err()); // (past the end)
        // (the event areas are missing here)
        assert!(tables(&s, &m).unwrap_err().contains("event areas"));
    }

    #[test]
    fn full_width_letters_read() {
        assert_eq!(shift_jis(b"He{dhu&\x82\x94er"), "He{dhu&ｔer");
        assert_eq!(shift_jis(b"\x81\x96\x82\x4F\x82\x60\x92\xCA\xB1!"), "＊０Ａ\u{FFFD}\u{FFFD}!");
    }

    #[test]
    fn the_wrong_file_is_refused() {
        let p = std::env::temp_dir().join(format!("imoq_disc_{}.iso", std::process::id()));
        std::fs::write(&p, vec![0; 40_000]).unwrap();
        assert!(Iso::open(&p).err().unwrap().contains("isn't a disc image"));
        let _ = std::fs::remove_file(&p);
        assert_eq!(boot_file(b"BOOT2 = cdrom0:\\SLUS_205.64;1\r\nVER = 1.00").as_deref(), Some(BOOT));
    }
}
