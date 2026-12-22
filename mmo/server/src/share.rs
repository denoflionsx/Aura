//! The mods this server plays with, made ready for players who haven't them (docs/online.md: mods
//! sent by a server): one zip holding, for each mod in load order (`0/`, `1/`, ...), the files that
//! must match and the looks and wording that go with them, and `share.json`. Never a UI mod's
//! scripts, sounds, movies or texture packs, and never the disc's own packed files or programs: a
//! mod that needs those can't be sent, and players put it in by hand.

use crate::content::{class, crc32, Class};
use imoq_net::share::Share;
use sha2::{Digest, Sha256};
use std::io::Write;
use std::path::{Path, PathBuf};

/// The largest archive sent (the game takes no larger).
const MOST: usize = 256 << 20;

#[derive(Debug, PartialEq)]
enum Send {
    Yes,
    No,
    /// One of the disc's files, packed, or a program.
    Never,
}

/// `path`: lower case, `/` between.
fn sends(path: &str) -> Send {
    let p: Vec<&str> = path.split('/').collect();
    let wording = p[0] == "text" && p.len() == 2 && p[1].ends_with(".json");
    match class(path) {
        Class::Ignored if path == "bodies.json" => Send::Yes,
        Class::Personal if wording => Send::Yes,
        Class::Ignored | Class::Personal => Send::No,
        Class::Shared | Class::Visual => {
            // an unpacked member's files (DATA/DATA.BIN/section/NAME.CCS/..., STREAM/file/member/...)
            let unpacked = (p[0] == "data" && p[1..].first() == Some(&"data.bin") && p.len() >= 5) || (p[0] == "stream" && p.len() >= 4);
            if p[0] == "text" || path == "weapons.json" || unpacked { Send::Yes } else { Send::Never }
        }
    }
}

fn files(dir: &Path) -> Vec<(String, PathBuf)> {
    let mut out = Vec::new();
    let mut stack = vec![dir.to_path_buf()];
    while let Some(d) = stack.pop() {
        for e in std::fs::read_dir(&d).into_iter().flatten().flatten() {
            let (p, kind) = (e.path(), e.file_type());
            // (a link could lead out of the mod)
            if kind.as_ref().is_ok_and(|k| k.is_dir()) {
                if e.file_name() != ".cache" {
                    stack.push(p);
                }
            } else if kind.is_ok_and(|k| k.is_file()) {
                if let Some(rel) = p.strip_prefix(dir).ok().and_then(|r| r.to_str()) {
                    out.push((rel.replace('\\', "/"), p));
                }
            }
        }
    }
    out.sort();
    out
}

/// A zip written from the start (no crate for it here).
#[derive(Default)]
struct Zip {
    out: Vec<u8>,
    central: Vec<u8>,
    count: u16,
}

impl Zip {
    fn add(&mut self, name: &str, data: &[u8]) -> Result<(), String> {
        let mut z = flate2::write::DeflateEncoder::new(Vec::new(), flate2::Compression::default());
        let packed = z.write_all(data).and_then(|_| z.finish()).map_err(|e| e.to_string())?;
        let (method, body) = if packed.len() < data.len() { (8u16, &packed[..]) } else { (0, data) };
        let at = self.out.len() as u32;
        let mut h = Vec::new(); // (the fields both headers have; UTF-8 names, 1980-01-01)
        for v in [20u16, 0x800, method, 0, 0x21] {
            h.extend_from_slice(&v.to_le_bytes());
        }
        for v in [crc32(data), body.len() as u32, data.len() as u32] {
            h.extend_from_slice(&v.to_le_bytes());
        }
        h.extend_from_slice(&(name.len() as u16).to_le_bytes());
        h.extend_from_slice(&[0, 0]);
        self.out.extend_from_slice(b"PK\x03\x04");
        self.out.extend_from_slice(&h);
        self.out.extend_from_slice(name.as_bytes());
        self.out.extend_from_slice(body);
        self.central.extend_from_slice(b"PK\x01\x02\x14\x00");
        self.central.extend_from_slice(&h);
        self.central.extend_from_slice(&[0; 10]);
        self.central.extend_from_slice(&at.to_le_bytes());
        self.central.extend_from_slice(name.as_bytes());
        self.count = self.count.checked_add(1).ok_or("more than 65,535 files")?;
        if self.out.len() > MOST { Err(format!("more than {} MB", MOST >> 20)) } else { Ok(()) }
    }

    fn finish(mut self) -> Vec<u8> {
        let at = self.out.len() as u32;
        self.out.extend_from_slice(&self.central);
        self.out.extend_from_slice(b"PK\x05\x06\0\0\0\0");
        for _ in 0..2 {
            self.out.extend_from_slice(&self.count.to_le_bytes());
        }
        self.out.extend_from_slice(&(self.central.len() as u32).to_le_bytes());
        self.out.extend_from_slice(&at.to_le_bytes());
        self.out.extend_from_slice(&[0, 0]);
        self.out
    }
}

/// The archive, `None` when the mods hold nothing players need; `fingerprint`: a game's with them.
/// The notes are for the log. Err: they can't be sent, and why.
pub fn pack(mods: &[PathBuf], fingerprint: &str, speed: u64) -> Result<(Option<Share>, Vec<String>), String> {
    let (mut zip, mut names, mut notes) = (Zip::default(), Vec::new(), Vec::new());
    for m in mods {
        let list: Vec<(String, PathBuf, Send)> = files(m).into_iter().map(|(rel, p)| (sends(&rel.to_lowercase()), rel, p)).map(|(s, r, p)| (r, p, s)).collect();
        // (a mod with no file that must match isn't the players' business, as in the fingerprint)
        if !list.iter().any(|(rel, ..)| class(rel) == Class::Shared) {
            continue;
        }
        let name = m.file_name().map_or_else(|| m.display().to_string(), |n| n.to_string_lossy().into_owned());
        let mut left = 0;
        for (rel, path, s) in list {
            match s {
                Send::No => {}
                Send::Never if class(&rel) == Class::Shared => return Err(format!("{name} changes {rel} as a whole packed file: only unpacked files are sent")),
                Send::Never => left += 1,
                Send::Yes => {
                    let data = std::fs::read(&path).map_err(|e| format!("{}: {e}", path.display()))?;
                    zip.add(&format!("{}/{rel}", names.len()), &data)?;
                }
            }
        }
        if left > 0 {
            notes.push(format!("{name}: {left} packed files of looks aren't sent (only unpacked ones are)"));
        }
        names.push(name);
    }
    if names.is_empty() {
        return Ok((None, notes));
    }
    zip.add("share.json", serde_json::json!({ "format": 1, "fingerprint": fingerprint, "mods": names }).to_string().as_bytes())?;
    let archive = zip.finish();
    Ok((Some(Share { sha256: Sha256::digest(&archive).into(), archive, fingerprint: fingerprint.into(), mods: names.join(", "), speed }), notes))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn what_is_sent() {
        for (p, s) in [
            ("weapons.json", Send::Yes),
            ("bodies.json", Send::Yes),
            ("text/enemytbl.json", Send::Yes),
            ("text/msgtbl.json", Send::Yes),
            ("data/data.bin/equip/cwdhmoon.ccs/ccs.json", Send::Yes),
            ("stream/str1.bin/00a/ccs.json", Send::Yes),
            ("ui/hud.lua", Send::No),
            ("mod.json", Send::No),
            ("textures/a.png", Send::No),
            ("voice/a.wav", Send::No),
            ("readme.txt", Send::No),
            ("slus_202.67", Send::Never),
            ("modules/x.irx", Send::Never),
            ("data/data.bin", Send::Never),
            ("data/equip/cwdhsw00.ccs", Send::Never),
            ("data/data.bin/boss/x11.ccs", Send::Never),
            ("stream/str1.bin", Send::Never),
        ] {
            assert_eq!(sends(p), s, "{p}");
        }
    }

    #[test]
    fn packs_only_that() {
        let d = std::env::temp_dir().join(format!("imoq-share-{}", std::process::id()));
        let put = |p: &str, text: &str| {
            let p = d.join(p);
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, text).unwrap();
        };
        put("a/weapons.json", "{\"weapons\":[]}");
        put("a/ui/x.lua", "secret_script");
        put("a/notes.txt", "secret_notes");
        put("hud/ui/x.lua", "secret_script");
        put("b/TEXT/enemyTbl.json", &"x".repeat(5000));
        put("c/DATA/BOSS/X11.CCS", "disc");
        let (share, _) = pack(&[d.join("a"), d.join("hud"), d.join("b")], "abc", 1).unwrap();
        let s = share.unwrap();
        assert_eq!(s.mods, "a, b");
        let has = |t: &str| s.archive.windows(t.len()).any(|w| w == t.as_bytes());
        assert!(has("0/weapons.json") && has("1/TEXT/enemyTbl.json") && has("share.json"));
        assert!(!has("secret") && !has("x.lua") && !has("notes") && s.archive.len() < 2000);
        assert!(pack(&[d.join("a"), d.join("c")], "abc", 1).err().unwrap().contains("X11.CCS"));
        assert!(pack(&[d.join("hud")], "abc", 1).unwrap().0.is_none());
        // (kept for a look by another reader: python's zipfile, the game's)
        if let Ok(to) = std::env::var("IMOQ_SHARE_OUT") {
            std::fs::write(to, &s.archive).unwrap();
        }
        std::fs::remove_dir_all(&d).unwrap();
    }
}
