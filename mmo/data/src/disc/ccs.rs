//! What the server reads of a model archive (a CCS file), written as the game's own unpacker
//! writes it (port/assets/ccs.cpp `ccs_unpack`) with everything else left out.

use super::{number, Needs};
use serde_json::{json, Map, Value};
use std::collections::{HashMap, HashSet};

const INDEX: u16 = 0x0002;
const FRAME: u16 = 0x0005;
const OBJ: u16 = 0x0100;
const TEXTURE: u16 = 0x0300;
const ANIME: u16 = 0x0700;
const MODEL: u16 = 0x0800;
const CLUMP: u16 = 0x0900;
const EXT_OBJ: u16 = 0x0A00;
const HIT: u16 = 0x0B00;
const DUMMY_POS: u16 = 0x1300;
// inside an animation
const CONTROLLER: u16 = 0x0102;
const F_NOTE: u16 = 0x0108;
const F_TOP: u16 = 0xFF01;
/// The frame marks that end an animation: back to its start, or staying on its last frame.
const LOOP: u32 = 0xFFFF_FFFE;
const END: u32 = 0xFFFF_FFFF;

fn u16(d: &[u8], at: usize) -> Option<u16> {
    Some(u16::from_le_bytes(d.get(at..at + 2)?.try_into().ok()?))
}

fn u32(d: &[u8], at: usize) -> Option<u32> {
    Some(u32::from_le_bytes(d.get(at..at + 4)?.try_into().ok()?))
}

fn size(d: &[u8], at: usize) -> Option<usize> {
    Some(u32(d, at)? as usize)
}

fn pad4(n: usize) -> usize {
    n.div_ceil(4) * 4
}

/// Three floats.
fn vector(d: &[u8], at: usize) -> Option<Value> {
    (0..3).map(|i| number(f32::from_bits(u32(d, at + i * 4)?))).collect::<Option<Vec<_>>>().map(Value::Array)
}

/// The chunks up to the first frame: (kind, payload).
fn chunks(d: &[u8]) -> Option<Vec<(u16, &[u8])>> {
    let mut out = Vec::new();
    let mut at = 0;
    while at + 8 <= d.len() {
        let kind = u16(d, at)?;
        // (a texture's and a model's word counts don't cover them)
        let end = match kind {
            FRAME => break,
            TEXTURE => {
                let mut p = at + 36 + size(d, at + 32)? * 4;
                for _ in 0..*d.get(at + 22)? {
                    p += 8 + size(d, p + 4)? * 4;
                }
                p
            }
            MODEL => model_end(d, at)?,
            _ => at + 8 + size(d, at + 4)? * 4,
        };
        out.push((kind, d.get(at + 8..end.min(d.len()))?));
        at = end;
    }
    Some(out)
}

fn model_end(d: &[u8], at: usize) -> Option<usize> {
    let mut p = at + 28;
    for _ in 0..u16(d, at + 18)? {
        p += match u16(d, at + 16)? & 0xFFFE {
            kind @ (0 | 0x600) => {
                let n = size(d, p + 8)?;
                12 + pad4(n * 6) + n * if kind == 0 { 12 } else { 4 }
            }
            8 => 8 + pad4(size(d, p)? * 6) + size(d, p + 4)? * 4,
            4 => match (size(d, p + 4)?, size(d, p + 8)?) {
                (n, 0) => 16 + pad4(n * 6) + n * 8,
                (n, skinned) => 12 + skinned * 12 + n * 4,
            },
            _ => return None,
        };
    }
    Some(p)
}

/// The archive's names, by index.
fn index(p: &[u8]) -> Option<Vec<String>> {
    let (files, objects) = (size(p, 0)?, size(p, 4)?);
    let names = p.get(8 + files * 32..)?.get(..objects.checked_mul(32)?)?;
    Some(names.chunks(32).map(|n| n.iter().take_while(|&&c| c != 0).map(|&c| c as char).collect()).collect())
}

/// A hit mesh: its model and its triangles in groups by attribute.
fn hit(p: &[u8]) -> Option<Value> {
    let mut groups = Vec::new();
    let mut at = 16;
    for _ in 0..u16(p, 8)? {
        let (count, attribute) = (size(p, at)?, u32(p, at + 4)?);
        at += 8;
        p.get(at..at.checked_add(count.checked_mul(24)?)?)?;
        let tri = |t: usize| (0..3).map(|v| vector(p, at + t * 36 + v * 12)).collect::<Option<Vec<_>>>().map(|v| json!({ "vertices": v }));
        groups.push(json!({ "attribute": attribute, "triangles": (0..count / 3).map(tri).collect::<Option<Vec<_>>>()? }));
        at += count * 24;
    }
    Some(json!({ "hit": u32(p, 0)?, "parent": u32(p, 4)?, "groups": groups }))
}

/// An object's movement: its position, rotation and scale, each still or keyed; `all` the keys,
/// or only the first of each.
fn controller(p: &[u8], all: bool) -> Option<Value> {
    let modes = u32(p, 4)?;
    let mut at = 8;
    let mut tracks = Map::new();
    for (slot, name) in ["position", "rotation", "scale", "alpha"].iter().enumerate() {
        let width = if slot == 3 { 4 } else { 12 };
        let value = match modes >> (slot * 3) & 7 {
            0 => continue,
            1 => {
                at += width;
                if slot == 3 { Value::Null } else { vector(p, at - width)? }
            }
            2 => {
                let n = size(p, at)?;
                at += 4;
                let from = at;
                at = at.checked_add(n.checked_mul(4 + width)?)?;
                if n == 0 || at > p.len() {
                    return None;
                }
                let key = |k: usize| {
                    let k = from + k * (4 + width);
                    let mut v = vec![u32(p, k)?.into()];
                    v.extend(vector(p, k + 4)?.as_array()?.iter().cloned());
                    Some(Value::Array(v))
                };
                if slot == 3 { Value::Null } else { json!({ "keys": (0..if all { n } else { 1 }).map(key).collect::<Option<Vec<_>>>()? }) }
            }
            _ => return None,
        };
        if !value.is_null() {
            tracks.insert(name.to_string(), value);
        }
    }
    (at == p.len()).then(|| json!({ "type": "Controller", "object": u32(p, 0).unwrap_or(0), "tracks": tracks }))
}

/// An animation: its length and how it ends, its notes (`notes`), where its objects start
/// (`places`), and one object's whole way (`track`).
fn animation(p: &[u8], notes: bool, places: bool, track: Option<u32>) -> Option<Value> {
    let mut out = Vec::new();
    let (mut at, stop) = (12, 12 + size(p, 8)? * 4);
    let (mut frame, mut told) = (0, None);
    let mut seen = HashSet::new();
    while at < stop {
        let (kind, n) = (u16(p, at)?, size(p, at + 4)?);
        let body = p.get(at + 8..at.checked_add(8 + n.checked_mul(4)?)?)?;
        at += 8 + n * 4;
        match kind {
            F_TOP if n == 1 => {
                frame = u32(body, 0)?;
                if notes && (frame == LOOP || frame == END) {
                    out.push(json!({ "frame": frame }));
                }
            }
            F_NOTE if notes && n == 3 => {
                if told.replace(frame) != Some(frame) {
                    out.push(json!({ "frame": frame }));
                }
                out.push(json!({ "type": "F_Note", "fields": { "event": u32(body, 4)?, "parameter": u32(body, 8)? } }));
            }
            CONTROLLER => {
                let object = u32(body, 0);
                let whole = track.is_some() && object == track;
                // (an object's first is where it starts)
                if whole || places && seen.insert(object) {
                    out.push(controller(body, whole).unwrap_or(json!({ "type": "Controller" })));
                }
            }
            _ => {}
        }
    }
    Some(json!({ "animation": u32(p, 0)?, "frames": u32(p, 4)?, "chunks": out }))
}

/// A name as a file's: letters, digits, `_`, `-` and `.` kept, `~2` on the second of a name.
fn file_name(name: &str, used: &mut HashMap<String, u32>) -> String {
    let name: String = name.chars().map(|c| if c.is_ascii_alphanumeric() || "_-.".contains(c) { c } else { '_' }).collect();
    let n = used.entry(name.to_lowercase()).or_insert(0);
    *n += 1;
    if *n == 1 { name } else { format!("{name}~{n}") }
}

/// The archive's files the server reads, by path in its folder; None if it doesn't parse.
pub fn extract(d: &[u8], needs: &Needs) -> Option<Vec<(String, Value)>> {
    let found = chunks(d)?;
    let names = found.iter().find(|c| c.0 == INDEX).map(|c| index(c.1))??;
    let name = |p: &[u8]| u32(p, 0).and_then(|i| names.get(i as usize)).map_or("", |n| n.as_str());
    let words = |p: &[u8]| (0..p.len() / 4).filter_map(|i| u32(p, i * 4)).collect::<Vec<_>>();
    let mut files = Vec::new();
    let mut list = Vec::new();
    if needs.hits || needs.places {
        list.push(json!({ "type": "Index", "objects": names.iter().map(|n| json!({ "name": n })).collect::<Vec<_>>() }));
    }
    let (mut hits, mut anims) = (HashMap::new(), HashMap::new());
    for &(kind, p) in &found {
        match kind {
            HIT if needs.hits => {
                let file = format!("collisions/{}.json", file_name(name(p), &mut hits));
                list.push(json!({ "type": "Hit", "data": file }));
                files.push((file, hit(p)?));
            }
            OBJ if p.len() >= 12 && (needs.places || needs.tracks.iter().any(|t| t.1 == name(p))) => {
                list.push(json!({ "type": "Obj", "name": name(p), "object": u32(p, 0)?, "model": u32(p, 8)? }));
            }
            CLUMP if needs.places && p.len() >= 8 => list.push(json!({ "type": "Clump", "name": name(p), "nodes": words(&p[8..]) })),
            EXT_OBJ if needs.places && p.len() == 12 => {
                list.push(json!({ "type": "ExtObj", "fields": { "object": u32(p, 0)?, "parent": u32(p, 4)?, "linked_object": u32(p, 8)? } }));
            }
            DUMMY_POS if needs.dummies.iter().any(|n| n == name(p)) => {
                list.push(json!({ "type": "DummyPos", "name": name(p), "position": vector(p, 4)? }));
            }
            ANIME => {
                let n = name(p);
                let file = format!("animations/{}.json", file_name(n, &mut anims));
                let notes = needs.notes.iter().any(|x| x == n);
                let track = needs.tracks.iter().find(|t| t.0 == n).map(|t| &t.1);
                if notes || needs.places || track.is_some() {
                    let track = track.and_then(|o| names.iter().position(|n| n == o)).map(|i| i as u32);
                    files.push((file, animation(p, notes, needs.places, track)?));
                }
            }
            _ => {}
        }
    }
    if !list.is_empty() {
        files.push(("ccs.json".into(), json!({ "chunks": list })));
    }
    Some(files)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn chunk(kind: u16, words: &[u32]) -> Vec<u8> {
        let mut v = kind.to_le_bytes().to_vec();
        v.extend([0xCC, 0xCC]);
        v.extend((words.len() as u32).to_le_bytes());
        v.extend(words.iter().flat_map(|w| w.to_le_bytes()));
        v
    }

    fn words(d: Vec<u8>) -> Vec<u32> {
        d.chunks(4).map(|c| u32::from_le_bytes(c.try_into().unwrap())).collect()
    }

    /// A made-up archive: a room's object with a hit, a dummy and an animation.
    fn archive() -> Vec<u8> {
        let names = ["ANM_a", "OBJ_a", "MDL_a", "HIT_a", "DMY_a"];
        let mut i = vec![0, names.len() as u32];
        for n in names {
            let mut b = [0u8; 32];
            b[..n.len()].copy_from_slice(n.as_bytes());
            i.extend(words(b.to_vec()));
        }
        let f = |x: f32| x.to_bits();
        let mut d = chunk(INDEX, &i);
        d.extend(chunk(OBJ, &[1, 0, 2]));
        let mut h = vec![3, 2, 1, 3, 3, 7];
        h.extend((0..9).map(|x| f(x as f32)));
        h.extend([0; 9]);
        d.extend(chunk(HIT, &h));
        d.extend(chunk(DUMMY_POS, &[4, f(1.5), f(2.0), f(-3.0)]));
        let mut a = chunk(CONTROLLER, &[1, 2 | 1 << 3, 2, 0, f(1.0), f(2.0), f(3.0), 5, f(4.0), f(5.0), f(6.0), 0, f(90.0), 0]);
        for (k, w) in [(F_TOP, &[0][..]), (F_TOP, &[1]), (F_NOTE, &[1, 0x8005, 1]), (F_TOP, &[END])] {
            a.extend(chunk(k, w));
        }
        let a = words(a);
        let mut p = vec![0, 6, a.len() as u32];
        p.extend(a);
        d.extend(chunk(ANIME, &p));
        d.extend(chunk(FRAME, &[6]));
        d
    }

    #[test]
    fn only_what_is_asked_for_comes_out() {
        let d = archive();
        assert!(extract(&d, &Needs::default()).unwrap().is_empty());
        let notes = extract(&d, &Needs { notes: vec!["ANM_a".into()], ..Default::default() }).unwrap();
        assert_eq!(notes.len(), 1);
        let a = crate::anims::Anim::parse(&notes[0].1.to_string()).unwrap();
        assert_eq!((a.frames, a.looped, a.notes[0].frame, a.notes[0].event), (6, false, 1, crate::anims::NOTE_HIT));
        let all = extract(&d, &Needs { hits: true, places: true, dummies: vec!["DMY_a".into()], tracks: vec![("ANM_a".into(), "OBJ_a".into())], ..Default::default() }).unwrap();
        let get = |n: &str| &all.iter().find(|f| f.0 == n).unwrap().1;
        assert_eq!(get("collisions/HIT_a.json")["groups"][0]["triangles"][0]["vertices"][2], json!([6.0, 7.0, 8.0]));
        let t = &get("animations/ANM_a.json")["chunks"][0]["tracks"];
        assert_eq!((&t["position"]["keys"][1], &t["rotation"]), (&json!([5, 4.0, 5.0, 6.0]), &json!([0.0, 90.0, 0.0])));
        assert_eq!(get("ccs.json")["chunks"].as_array().unwrap().last().unwrap()["position"], json!([1.5, 2.0, -3.0]));
        // a cut one doesn't parse
        assert!(extract(&d[..d.len() - 60], &Needs { places: true, ..Default::default() }).is_none());
    }
}
