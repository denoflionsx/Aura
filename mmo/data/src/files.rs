//! The data folders' files, read from a folder or from a zip of one (`base.zip`, as
//! `imoq_mmo --build-base` writes it: disc/): a path may go on inside a `.zip` file
//! (`base.zip/TEXT/skilltbl.json`), and everything that reads the base reads through here.

use std::collections::{BTreeMap, HashMap};
use std::io::{Error, ErrorKind, Read, Result, Write};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, OnceLock};

/// A zip read whole, its files found by name (`/` between folders).
pub struct Zip {
    data: Vec<u8>,
    files: BTreeMap<String, Entry>,
}

#[derive(Clone, Copy)]
struct Entry {
    method: u16,
    crc: u32,
    packed: usize,
    size: usize,
    /// Its local header.
    at: usize,
}

fn bad(text: &str) -> Error {
    Error::new(ErrorKind::InvalidData, text)
}

fn le16(d: &[u8], at: usize) -> Option<usize> {
    Some(u16::from_le_bytes(d.get(at..at + 2)?.try_into().ok()?) as usize)
}

fn le32(d: &[u8], at: usize) -> Option<usize> {
    Some(u32::from_le_bytes(d.get(at..at + 4)?.try_into().ok()?) as usize)
}

impl Zip {
    pub fn open(path: &Path) -> Result<Zip> {
        let f = std::fs::File::open(path)?;
        // (the game's own base.zip is gigabytes and holds nothing the server can read)
        if f.metadata()?.len() > 1 << 30 {
            return Err(bad("too large for a server's base (the game's own base.zip? make the server's with imoq_mmo --build-base)"));
        }
        let mut data = Vec::new();
        (&f).read_to_end(&mut data)?;
        Zip::parse(data).ok_or_else(|| bad("not a whole zip file"))
    }

    fn parse(data: Vec<u8>) -> Option<Zip> {
        let last = data.len().checked_sub(22)?;
        let end = (last.saturating_sub(65535)..=last).rev().find(|&i| data[i..].starts_with(b"PK\x05\x06"))?;
        let count = le16(&data, end + 10)?;
        let mut at = le32(&data, end + 16)?;
        let mut files = BTreeMap::new();
        for _ in 0..count {
            if !data.get(at..)?.starts_with(b"PK\x01\x02") {
                return None;
            }
            let (name, extra, comment) = (le16(&data, at + 28)?, le16(&data, at + 30)?, le16(&data, at + 32)?);
            let text = String::from_utf8_lossy(data.get(at + 46..at + 46 + name)?).replace('\\', "/");
            if !text.ends_with('/') {
                let e = Entry { method: le16(&data, at + 10)? as u16, crc: le32(&data, at + 16)? as u32, packed: le32(&data, at + 20)?, size: le32(&data, at + 24)?, at: le32(&data, at + 42)? };
                files.insert(text, e);
            }
            at += 46 + name + extra + comment;
        }
        Some(Zip { data, files })
    }

    pub fn read(&self, name: &str) -> Result<Vec<u8>> {
        let e = self.files.get(name).ok_or_else(|| Error::new(ErrorKind::NotFound, format!("no {name} in the zip")))?;
        let damaged = || bad("damaged in the zip");
        let d = &self.data;
        let from = e.at + 30 + le16(d, e.at + 26).ok_or_else(damaged)? + le16(d, e.at + 28).ok_or_else(damaged)?;
        let packed = d.get(from..from + e.packed).ok_or_else(damaged)?;
        let out = match e.method {
            0 => packed.to_vec(),
            8 => {
                let mut v = Vec::with_capacity(e.size.min(64 << 20));
                flate2::read::DeflateDecoder::new(packed).take(e.size as u64 + 1).read_to_end(&mut v)?;
                v
            }
            _ => return Err(bad("packed in a way this server doesn't read")),
        };
        if out.len() != e.size || crc(&out) != e.crc {
            return Err(damaged());
        }
        Ok(out)
    }

    pub fn names(&self) -> impl Iterator<Item = &str> {
        self.files.keys().map(|k| k.as_str())
    }

    /// The files in or under a folder.
    fn under<'a>(&'a self, dir: &str) -> impl Iterator<Item = &'a str> + 'a {
        let prefix = if dir.is_empty() { String::new() } else { format!("{dir}/") };
        self.files.range(prefix.clone()..).map(|(k, _)| k.as_str()).take_while(move |k| k.starts_with(&prefix))
    }
}

fn crc(d: &[u8]) -> u32 {
    let mut c = flate2::Crc::new();
    c.update(d);
    c.sum()
}

/// Writes a zip of these files (deflated, no dates: the same files make the same zip).
pub fn write_zip(out: &mut impl Write, files: &BTreeMap<String, Vec<u8>>) -> Result<()> {
    let mut index = Vec::new();
    let mut at = 0usize;
    let small = |n: usize| u32::try_from(n).map_err(|_| bad("too large for a zip"));
    for (name, data) in files {
        let mut z = flate2::write::DeflateEncoder::new(Vec::new(), flate2::Compression::best());
        z.write_all(data)?;
        let packed = z.finish()?;
        // version 2.0, UTF-8 names, deflate, 1980-01-01
        let mut head = Vec::new();
        for v in [20u16, 0x800, 8, 0, 0x21] {
            head.extend(v.to_le_bytes());
        }
        for v in [crc(data), small(packed.len())?, small(data.len())?] {
            head.extend(v.to_le_bytes());
        }
        head.extend((name.len() as u16).to_le_bytes());
        head.extend([0, 0]);
        out.write_all(b"PK\x03\x04")?;
        out.write_all(&head)?;
        out.write_all(name.as_bytes())?;
        out.write_all(&packed)?;
        index.extend(b"PK\x01\x02\x14\x00");
        index.extend(&head);
        index.extend([0; 10]);
        index.extend(small(at)?.to_le_bytes());
        index.extend(name.as_bytes());
        at += 4 + head.len() + name.len() + packed.len();
    }
    out.write_all(&index)?;
    let count = u16::try_from(files.len()).map_err(|_| bad("too many files for a zip"))?;
    out.write_all(b"PK\x05\x06\0\0\0\0")?;
    out.write_all(&count.to_le_bytes())?;
    out.write_all(&count.to_le_bytes())?;
    out.write_all(&small(index.len())?.to_le_bytes())?;
    out.write_all(&small(at)?.to_le_bytes())?;
    out.write_all(&[0, 0])
}

fn is_zip_name(p: &Path) -> bool {
    p.extension().is_some_and(|e| e.eq_ignore_ascii_case("zip"))
}

/// The zips opened so far (each kept: it's read again as bosses come in).
fn opened() -> &'static Mutex<HashMap<PathBuf, Arc<Zip>>> {
    static Z: OnceLock<Mutex<HashMap<PathBuf, Arc<Zip>>>> = OnceLock::new();
    Z.get_or_init(Default::default)
}

/// The zip a path goes into and the name inside it; None for a plain path.
fn inside(path: &Path) -> Option<Result<(Arc<Zip>, String)>> {
    for a in path.ancestors().filter(|a| is_zip_name(a)) {
        let mut z = opened().lock().unwrap_or_else(|e| e.into_inner());
        let zip = match z.get(a) {
            Some(zip) => zip.clone(),
            None if a.is_file() => match Zip::open(a) {
                Ok(zip) => {
                    let zip = Arc::new(zip);
                    z.insert(a.to_path_buf(), zip.clone());
                    zip
                }
                Err(e) => return Some(Err(e)),
            },
            None => continue, // (a folder called x.zip)
        };
        let rest = path.strip_prefix(a).unwrap_or(Path::new(""));
        let name: Vec<_> = rest.components().map(|c| c.as_os_str().to_string_lossy()).collect();
        return Some(Ok((zip, name.join("/"))));
    }
    None
}

/// Whether a base can be read at all: a folder, or a zip that opens.
pub fn check(base: &Path) -> Result<()> {
    if base.is_dir() {
        return Ok(());
    }
    if base.is_file() && !is_zip_name(base) {
        return Err(bad("neither a folder nor a .zip"));
    }
    match inside(base) {
        Some(z) => z.map(|_| ()),
        None => Err(Error::new(ErrorKind::NotFound, "not there")),
    }
}

pub fn read(path: &Path) -> Result<Vec<u8>> {
    match inside(path) {
        Some(z) => z.and_then(|(z, name)| z.read(&name)),
        None => std::fs::read(path),
    }
}

pub fn read_to_string(path: &Path) -> Result<String> {
    match inside(path) {
        Some(z) => z.and_then(|(z, name)| z.read(&name)).and_then(|d| String::from_utf8(d).map_err(|_| bad("not UTF-8"))),
        None => std::fs::read_to_string(path),
    }
}

pub fn is_file(path: &Path) -> bool {
    match inside(path) {
        Some(z) => z.is_ok_and(|(z, name)| z.files.contains_key(&name)),
        None => path.is_file(),
    }
}

pub fn is_dir(path: &Path) -> bool {
    match inside(path) {
        Some(z) => z.is_ok_and(|(z, name)| z.under(&name).next().is_some()),
        None => path.is_dir(),
    }
}

/// The files directly in a folder (none if it isn't there).
pub fn list(dir: &Path) -> Vec<PathBuf> {
    match inside(dir) {
        Some(Ok((z, name))) => {
            let skip = if name.is_empty() { 0 } else { name.len() + 1 };
            z.under(&name).map(|f| &f[skip..]).filter(|f| !f.contains('/')).map(|f| dir.join(f)).collect()
        }
        Some(Err(_)) => Vec::new(),
        None => std::fs::read_dir(dir).map(|d| d.flatten().map(|e| e.path()).filter(|p| p.is_file()).collect()).unwrap_or_default(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_zip_reads_as_its_folder_would() {
        let files: BTreeMap<String, Vec<u8>> = [("SYSTEM.CNF", "BOOT2"), ("a/b/one.json", "{}"), ("a/b/c/two.json", ""), ("a/three.txt", "three three three three")].map(|(n, t)| (n.to_string(), t.as_bytes().to_vec())).into();
        let mut z = Vec::new();
        write_zip(&mut z, &files).unwrap();
        let dir = std::env::temp_dir().join(format!("imoq_zip_{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let zip = dir.join("Base.ZIP");
        std::fs::write(&zip, &z).unwrap();
        check(&zip).unwrap();
        assert_eq!(Zip::open(&zip).unwrap().names().count(), 4);
        assert_eq!(read_to_string(&zip.join("a").join("three.txt")).unwrap(), "three three three three");
        assert_eq!(read(&zip.join("a/b/c/two.json")).unwrap(), b"");
        assert!(is_file(&zip.join("SYSTEM.CNF")) && !is_file(&zip.join("a")) && is_dir(&zip.join("a/b")) && !is_dir(&zip.join("a/bb")));
        assert_eq!(list(&zip.join("a/b")), [zip.join("a/b/one.json")]);
        assert_eq!(read(&zip.join("none")).unwrap_err().kind(), ErrorKind::NotFound);
        // a damaged or cut one is refused, not misread
        let mut cut = z.clone();
        cut.truncate(z.len() - 30);
        assert!(Zip::parse(cut).is_none());
        let mut hurt = z.clone();
        let at = 30 + "SYSTEM.CNF".len();
        hurt[at + 2] ^= 0xFF;
        assert!(Zip::parse(hurt).unwrap().read("SYSTEM.CNF").is_err());
        std::fs::write(dir.join("x.zip"), b"nothing").unwrap();
        assert!(check(&dir.join("x.zip")).is_err() && check(&dir.join("y.zip")).is_err());
        let _ = std::fs::remove_dir_all(&dir);
    }
}
