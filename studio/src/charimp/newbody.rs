//! An import as a new body (docs/online.md: New bodies) instead of over the one it was made
//! from: that body's folder copied under a new file name with its names changed as the game's
//! `--swap` changes them (port/assets/mods.cpp: make_swap_mod: the motions' prefix in file
//! names and JSON, the file's own name in its Header), its Blender export and kept original
//! with it, and the body listed in the mod's `bodies.json`. The copy keeps all the motions of
//! the body it came from, renamed, so the new body moves as that one does with its own file.

use crate::json::{self, Value};
use std::path::{Path, PathBuf};

pub const CAST: [&str; 18] = [
    "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros", "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia",
    "Terajima Ryoko", "BlackRose", "Mistral", "Helba",
];
pub const CLASSES: [&str; 6] = ["Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster"];
/// The cast's classes (indices of CLASSES), by cast member (port/assets/mod_bodies.cpp: kCastClass).
pub const CAST_CLASS: [usize; 18] = [0, 1, 1, 1, 2, 4, 1, 0, 3, 5, 5, 0, 1, 4, 3, 2, 5, 5];

/// What to say when stand-in `base` has no voice for class `class` (None: the base's): a cast
/// member's skill lines are only for their own class's skills.
pub fn silent_skills(base: usize, class: Option<usize>) -> Option<String> {
    let c = class.filter(|&c| c != CAST_CLASS[base])?;
    let who: Vec<&str> = (0..CAST.len()).filter(|&i| CAST_CLASS[i] == c).map(|i| CAST[i]).collect();
    Some(format!("{} only has skill lines for a {}, so a {} says nothing when using skills. Voices for a {}: {}.", CAST[base], CLASSES[CAST_CLASS[base]], CLASSES[c], CLASSES[c], who.join(", ")))
}
/// The cast's body files, by cast member (port/game/body.cpp: kBodies).
pub const CAST_FILES: [&str; 18] = [
    "ctu1body", "cbu3body", "cbu4body", "cbu2body", "chb2body", "cla1body", "cbu1body", "ctu3body", "cha1body", "cwm3body", "cwm1body", "ctu2body", "cbu5body",
    "cla2body", "cha2body", "chb1body", "cwm4body", "cwm2body",
];

/// The cast member whose body a folder is (`CTU1BODY.CCS`: Kite), if it's one.
pub fn cast_of(ccs_folder: &Path) -> Option<usize> {
    let n = ccs_folder.file_name()?.to_str()?.to_ascii_lowercase();
    CAST_FILES.iter().position(|f| n.strip_suffix(".ccs").unwrap_or(&n) == *f)
}

/// A body file's name prefix: its motions' (`ANM_ctu1atc0`: `ctu1`), else its name's before
/// "body".
fn prefix(folder: &Path) -> Option<String> {
    for e in std::fs::read_dir(folder.join("animations")).into_iter().flatten().flatten() {
        let n = e.path().file_stem()?.to_str()?.to_owned();
        if let Some(p) = n.strip_prefix("ANM_").and_then(|r| r.strip_suffix("atc0")) {
            if !p.is_empty() {
                return Some(p.to_owned());
            }
        }
    }
    let n = folder.file_name()?.to_str()?.to_ascii_lowercase();
    n.find("body").filter(|&i| i > 0).map(|i| n[..i].to_owned())
}

fn read_bodies(mod_root: &Path) -> Value {
    std::fs::read_to_string(mod_root.join("bodies.json")).ok().and_then(|t| json::parse(&t).ok()).unwrap_or(Value::Obj(vec![("bodies".into(), Value::Arr(Vec::new()))]))
}

/// The file a new body named `name` gets: the one the mod's `bodies.json` already gives that
/// name (writing again replaces it), else "c" and the name's first three letters and "body"
/// (the motions are named after a body file's first four letters), changed until no file of
/// the mod's or the game's (`taken`) has it.
pub fn file_for(name: &str, mod_root: &Path, taken: &dyn Fn(&str) -> bool) -> String {
    if let Some(list) = read_bodies(mod_root).get("bodies").and_then(Value::as_arr) {
        for b in list {
            if b.get("name").and_then(Value::as_str) == Some(name) {
                if let Some(f) = b.get("file").and_then(Value::as_str) {
                    return f.to_ascii_lowercase();
                }
            }
        }
    }
    let letters: String = name.chars().filter(|c| c.is_ascii_alphanumeric()).map(|c| c.to_ascii_lowercase()).chain("xxx".chars()).take(3).collect();
    let mut stem = format!("c{letters}");
    for n in 0..100 {
        let file = format!("{stem}body");
        if !taken(&file) && !CAST_FILES.contains(&file.as_str()) {
            return file;
        }
        stem = format!("c{}{}", &letters[..2], n % 10);
        if n >= 10 {
            stem = format!("c{}{:02}", &letters[..1], n);
        }
    }
    "cnewbody".into()
}

fn rename(s: &str, from: &str, to: &str) -> String {
    s.replace(from, to)
}

/// Copies the body folder `from` (`.../spc/CTU1BODY.CCS`, Blender export included) as `file`
/// beside it, lists it in `mod_root`'s `bodies.json` as `name` standing in for cast member
/// `base` in class `class` (None: the base's), and returns the copy's Blender export.
pub fn make(from: &Path, mod_root: &Path, file: &str, name: &str, base: usize, class: Option<usize>) -> Result<PathBuf, String> {
    let to = from.parent().ok_or("no folder")?.join(format!("{}.CCS", file.to_ascii_uppercase()));
    let fp = prefix(from).ok_or("the body's motions' name prefix isn't known")?;
    let tp = file[..4.min(file.len())].to_owned();
    if to.exists() {
        std::fs::remove_dir_all(&to).map_err(|e| format!("{}: {e}", to.display()))?;
    }
    let mut gltf = None;
    let mut stack = vec![from.to_path_buf()];
    while let Some(d) = stack.pop() {
        for e in std::fs::read_dir(&d).map_err(|e| format!("{}: {e}", d.display()))?.flatten() {
            let p = e.path();
            if p.is_dir() {
                stack.push(p);
                continue;
            }
            let rel = p.strip_prefix(from).unwrap().to_string_lossy().replace('\\', "/");
            let out = to.join(rename(&rel, &fp, &tp));
            std::fs::create_dir_all(out.parent().unwrap()).map_err(|e| e.to_string())?;
            let ext = p.extension().and_then(|x| x.to_str()).unwrap_or("").to_ascii_lowercase();
            if ext == "json" || ext == "gltf" {
                let t = std::fs::read_to_string(&p).map_err(|e| format!("{}: {e}", p.display()))?;
                std::fs::write(&out, rename(&t, &fp, &tp)).map_err(|e| format!("{}: {e}", out.display()))?;
            }
            else {
                std::fs::copy(&p, &out).map_err(|e| format!("{}: {e}", p.display()))?;
            }
            if ext == "gltf" && out.parent().is_some_and(|q| q.file_name().is_some_and(|n| n == "blender")) {
                gltf = Some(out);
            }
        }
    }
    // The file's own name, in its Header: the game finds a loaded file by it.
    let manifest = to.join("ccs.json");
    let mut m = json::parse(&std::fs::read_to_string(&manifest).map_err(|e| format!("{}: {e}", manifest.display()))?)?;
    if let Some(Value::Arr(chunks)) = m.get_mut("chunks") {
        for c in chunks {
            if c.get("type").and_then(Value::as_str) == Some("Header") {
                if let Value::Obj(fields) = c {
                    match fields.iter_mut().find(|(k, _)| k == "name") {
                        Some((_, v)) => *v = Value::Str(file.to_owned()),
                        None => fields.push(("name".into(), Value::Str(file.to_owned()))),
                    }
                }
            }
        }
    }
    std::fs::write(&manifest, json::dump(&m)).map_err(|e| format!("{}: {e}", manifest.display()))?;
    // Listed in bodies.json (an entry for the same file replaced).
    let mut doc = read_bodies(mod_root);
    let mut entry = vec![("file".to_string(), Value::Str(file.to_owned())), ("name".into(), Value::Str(name.to_owned())), ("base".into(), Value::Str(CAST[base].into()))];
    if let Some(c) = class {
        entry.push(("class".into(), Value::Str(CLASSES[c].into())));
    }
    if doc.get("bodies").and_then(Value::as_arr).is_none() {
        doc = Value::Obj(vec![("bodies".into(), Value::Arr(Vec::new()))]);
    }
    if let Some(Value::Arr(list)) = doc.get_mut("bodies") {
        match list.iter().position(|b| b.get("file").and_then(Value::as_str).is_some_and(|f| f.eq_ignore_ascii_case(file))) {
            Some(i) => list[i] = Value::Obj(entry),
            None => list.push(Value::Obj(entry)),
        }
    }
    std::fs::write(mod_root.join("bodies.json"), json::dump(&doc)).map_err(|e| e.to_string())?;
    gltf.ok_or_else(|| "the body has no Blender export to import into".into())
}

/// The mod's root from a body's Blender export (`<mod>/DATA/DATA.BIN/spc/X.CCS/blender/X.gltf`).
pub fn mod_root_of(gltf: &Path) -> Option<PathBuf> {
    gltf.ancestors().nth(6).map(Path::to_path_buf)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_stand_in_of_another_class_has_no_skill_lines() {
        let at = |n: &str, l: &[&str]| l.iter().position(|x| *x == n).unwrap();
        assert_eq!(silent_skills(at("BlackRose", &CAST), Some(at("Heavy Blade", &CLASSES))), None);
        assert_eq!(silent_skills(at("Mia", &CAST), None), None);
        let s = silent_skills(at("Mia", &CAST), Some(at("Heavy Blade", &CLASSES))).unwrap();
        assert!(s.contains("Mia only has skill lines for a Blademaster") && s.ends_with("Sanjuro, BlackRose."), "{s}");
    }
}
