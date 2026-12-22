//! The game data's content fingerprint (milestone 8b), as players' games make it
//! (port/assets/content.cpp `content_id`): the base's disc and layout, then each mod's shared
//! files in load order. A player whose game reads other data than the server's tables is turned
//! away at CONNECT, as a hosting game turns them away (port/net/net.cpp).

use std::path::Path;

/// The unpacked base's layout (port/assets/ccs.h `kBaseFormat`).
const BASE_FORMAT: u32 = 2;

pub struct Content {
    /// Each a player's game may have: a mod's files are hashed one way from a folder (SHA-1) and
    /// another from a zip (its CRC and size), and a player may have either.
    pub fingerprints: Vec<String>,
    /// The mods with shared files (named when a player's differ).
    pub mods: Vec<String>,
}

/// How a mod's file counts (content.cpp `mod_class`): shared files must match between players.
#[derive(Debug, PartialEq)]
pub enum Class {
    Shared,
    Visual,
    Personal,
    Ignored,
}

pub fn class(path: &str) -> Class {
    const VISUAL: [&str; 4] = ["pc", "spc", "equip", "effect"];
    const INTERFACE: [&str; 3] = ["desktop", "menu", "toppage"];
    const WORDING: [&str; 11] = ["msgtbl", "evmsg", "strmsg", "menumsg", "mailtbl", "mailtblp", "bbsmsg", "bbsmsgp", "spcchat", "rtownnpc", "loaddisp"];
    const SHARED_TOP: [&str; 9] = ["data", "stream", "text", "modules", "slus_202.67", "system.cnf", "ioprp243.img", "outside.bin", "weapons.json"];
    const PERSONAL_TOP: [&str; 6] = ["voice", "voice_e", "pss", "textures", "ui", "font"];
    let path = path.to_lowercase().replace('\\', "/");
    let p: Vec<&str> = path.split('/').collect();
    if p[0].is_empty() || p.last().is_none_or(|l| l.is_empty()) {
        return Class::Ignored;
    }
    if PERSONAL_TOP.contains(&p[0]) {
        return Class::Personal;
    }
    if !SHARED_TOP.contains(&p[0]) {
        return Class::Ignored;
    }
    if p[0] == "text" {
        if p.len() != 2 || p[1].len() < 6 || !p[1].ends_with(".json") {
            return Class::Ignored;
        }
        return if WORDING.contains(&&p[1][..p[1].len() - 5]) { Class::Personal } else { Class::Shared };
    }
    if p[0] == "data" && p.len() >= 3 {
        if p[1] == "snddata" {
            return Class::Personal;
        }
        let section = if p[1] == "data.bin" && p.len() >= 4 { p[2] } else { p[1] };
        if VISUAL.contains(&section) {
            return Class::Visual;
        }
        if INTERFACE.contains(&section) {
            return Class::Personal;
        }
    }
    Class::Shared
}

/// The base's boot file (SYSTEM.CNF's BOOT2).
fn boot_file(base: &Path) -> Option<String> {
    imoq_data::disc::boot_file(&imoq_data::files::read(&base.join("SYSTEM.CNF")).ok()?)
}

fn sha1_hex(data: &[u8]) -> String {
    imoq_net::sha1(data).iter().map(|x| format!("{x:02x}")).collect()
}

pub fn crc32(data: &[u8]) -> u32 {
    let mut c = 0xFFFF_FFFFu32;
    for &b in data {
        c ^= b as u32;
        for _ in 0..8 {
            c = if c & 1 != 0 { (c >> 1) ^ 0xEDB8_8320 } else { c >> 1 };
        }
    }
    !c
}

/// A mod folder's shared files: lower-case path, then the file as a folder mod's hash (SHA-1)
/// and as a zip's (`crc%08x:size`), sorted by path.
fn shared_files(dir: &Path) -> Vec<(String, String, String)> {
    let mut out = Vec::new();
    let mut stack = vec![dir.to_path_buf()];
    while let Some(d) = stack.pop() {
        let Ok(rd) = std::fs::read_dir(&d) else { continue };
        for e in rd.flatten() {
            let p = e.path();
            if p.is_dir() {
                if e.file_name() != ".cache" {
                    stack.push(p);
                }
                continue;
            }
            let Ok(rel) = p.strip_prefix(dir) else { continue };
            let rel = rel.to_string_lossy().replace('\\', "/");
            if class(&rel) == Class::Shared {
                if let Ok(bytes) = std::fs::read(&p) {
                    out.push((rel.to_lowercase(), sha1_hex(&bytes), format!("crc{:08x}:{}", crc32(&bytes), bytes.len())));
                }
            }
        }
    }
    out.sort();
    out
}

/// The fingerprint of the server's own data: its base, then its mods (folders, in order).
pub fn of(base: &Path, mods: &[std::path::PathBuf]) -> Option<Content> {
    let boot = boot_file(base)?;
    let mut alls = vec![format!("imoq-content 1\nbase\t{boot}\t{BASE_FORMAT}\n")];
    let mut names = Vec::new();
    for m in mods {
        let files = shared_files(m);
        if files.is_empty() {
            continue;
        }
        let name = m.file_name().map_or_else(|| m.display().to_string(), |n| n.to_string_lossy().into_owned());
        names.push(name);
        let folder: String = files.iter().map(|(p, h, _)| format!("{p}\t{h}\n")).collect();
        let zip: String = files.iter().map(|(p, _, z)| format!("{p}\t{z}\n")).collect();
        // (each mod either way: 2^n, n the server's shared mods, few)
        alls = if alls.len() < 256 {
            alls.iter().flat_map(|a| [format!("{a}mod\n{folder}"), format!("{a}mod\n{zip}")]).collect()
        } else {
            alls.iter().map(|a| format!("{a}mod\n{folder}")).collect()
        };
    }
    Some(Content { fingerprints: alls.iter().map(|a| sha1_hex(a.as_bytes())).collect(), mods: names })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sha1_is_sha1() {
        assert_eq!(sha1_hex(b""), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
        assert_eq!(sha1_hex(b"abc"), "a9993e364706816aba3e25717850c26c9cd0d89d");
        assert_eq!(sha1_hex(&[b'a'; 1000]), "291e9a6c66994949b57ba5e650361e98fc36b1ba");
    }

    #[test]
    fn classes_are_the_games() {
        assert_eq!(class("TEXT/enemyTbl.json"), Class::Shared);
        assert_eq!(class("TEXT/msgtbl.json"), Class::Personal);
        assert_eq!(class("DATA/DATA.BIN/pc/x.ccs"), Class::Visual);
        assert_eq!(class("DATA/menu/x"), Class::Personal);
        assert_eq!(class("readme.txt"), Class::Ignored);
        assert_eq!(class("weapons.json"), Class::Shared);
        assert_eq!(class("textures/a.png"), Class::Personal);
        assert_eq!(class("DATA/DATA.BIN/boss/X11.CCS"), Class::Shared);
    }

    #[test]
    fn the_base_alone_matches_a_players_game() {
        // (the Super-ROM base: a player's game without shared mods logs online content 5a915210725d)
        let dir = std::env::temp_dir().join(format!("imoq_mmo_content_test_{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("SYSTEM.CNF"), "BOOT2 = cdrom0:\\SLUS_205.64;1\r\nVER = 1.00\r\n").unwrap();
        let c = of(&dir, &[]).unwrap();
        assert_eq!(c.fingerprints.len(), 1);
        assert_eq!(&c.fingerprints[0][..12], "5a915210725d");
        // a mod with only looks and personal files changes nothing; a shared file does
        let m = dir.join("mod");
        std::fs::create_dir_all(m.join("textures")).unwrap();
        std::fs::write(m.join("textures/a.png"), "x").unwrap();
        assert_eq!(of(&dir, &[m.clone()]).unwrap().fingerprints, c.fingerprints);
        std::fs::create_dir_all(m.join("TEXT")).unwrap();
        std::fs::write(m.join("TEXT/enemyTbl.json"), "{}").unwrap();
        let with = of(&dir, &[m.clone()]).unwrap();
        assert_eq!(with.fingerprints.len(), 2, "the mod as a folder or a zip");
        assert!(!with.fingerprints.contains(&c.fingerprints[0]));
        assert_eq!(crc32(b"123456789"), 0xCBF43926);
        assert_eq!(with.mods, vec!["mod".to_string()]);
        let _ = std::fs::remove_dir_all(&dir);
    }
}
