//! The game's pictures: the textures of its model files (`DATA/DATA.BIN/<category>/<file>/` and
//! the cutscenes' `STREAM/<file>/<member>/`: a folder per file, its ccs.json naming each texture's
//! PNG and palette) and its font sheets (`FONT/`). A texture's PNG is indexed: its pixels are
//! palette entries, its own palette the main colours; other palettes (`palettes/*.png`, a row of
//! RGBA) colour the same pixels another way. Edits go into the mod's copy of the folder, which
//! the game packs as a whole.

use crate::json::{self, Value};
use std::path::{Path, PathBuf};

/// A folder of pictures: a model file, a cutscene member, or the fonts.
#[derive(Clone, Debug)]
pub struct Folder {
    /// Relative to the tree: DATA/DATA.BIN/town/TOWN01D.CCS.
    pub rel: PathBuf,
    pub category: String,
    pub file: String,
    /// What it is, when the tables say (an enemy's, a weapon's, a character's name).
    pub title: Option<String>,
}

pub const CATEGORIES: &[(&str, &str)] = &[
    ("town", "Towns"),
    ("field", "Fields"),
    ("dungeon", "Dungeons"),
    ("pc", "Player characters"),
    ("spc", "Party characters"),
    ("npc", "Townspeople"),
    ("enemy", "Enemies"),
    ("boss", "Bosses"),
    ("equip", "Weapons"),
    ("gimmick", "Objects"),
    ("effect", "Effects"),
    ("skill", "Skill effects"),
    ("event", "Events"),
    ("demo", "Demos"),
    ("menu", "Menus"),
    ("desktop", "The desktop"),
    ("toppage", "The title"),
    ("cmn", "Common"),
    ("gcmn", "Common (game)"),
];

pub fn category_title(c: &str) -> String {
    CATEGORIES.iter().find(|(k, _)| *k == c).map(|(_, t)| (*t).to_owned()).unwrap_or_else(|| c.to_owned())
}

/// Every folder of pictures in a tree, with names from the tables (`ccsname`s).
pub fn folders(base: &Path, names: &std::collections::HashMap<String, String>) -> Vec<Folder> {
    let mut out = Vec::new();
    let data = base.join("DATA").join("DATA.BIN");
    for cat in read_dirs(&data) {
        for file in read_dirs(&data.join(&cat)) {
            let stem = file.rsplit_once('.').map_or(file.as_str(), |x| x.0).to_uppercase();
            let title = names.get(&stem).or_else(|| names.get(stem.split('_').next().unwrap_or(""))).cloned();
            out.push(Folder { rel: Path::new("DATA").join("DATA.BIN").join(&cat).join(&file), category: cat.clone(), file, title });
        }
    }
    let stream = base.join("STREAM");
    for f in read_dirs(&stream) {
        for m in read_dirs(&stream.join(&f)) {
            if stream.join(&f).join(&m).join("ccs.json").is_file() {
                out.push(Folder { rel: Path::new("STREAM").join(&f).join(&m), category: "cutscenes".into(), file: format!("{f}/{m}"), title: None });
            }
        }
    }
    if base.join("FONT").is_dir() {
        out.push(Folder { rel: PathBuf::from("FONT"), category: "fonts".into(), file: "FONT".into(), title: Some("The game's fonts".into()) });
    }
    out
}

fn read_dirs(p: &Path) -> Vec<String> {
    let mut v: Vec<String> = std::fs::read_dir(p)
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| e.path().is_dir())
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .filter(|n| !n.starts_with('.') && n != "blender")
        .collect();
    v.sort();
    v
}

/// The names the tables give model files: enemies, bosses, characters, NPCs, equipment, objects.
pub fn names_from_tables(text: &crate::text::Text) -> std::collections::HashMap<String, String> {
    let mut out = std::collections::HashMap::new();
    let mut add = |cc: Option<&Value>, name: Option<&Value>| {
        if let (Some(cc), Some(n)) = (cc.and_then(Value::as_str), name.and_then(crate::editor::first_line)) {
            if !cc.is_empty() && !n.is_empty() {
                out.entry(cc.to_uppercase()).or_insert(n);
            }
        }
    };
    let table = |u: &str, t: &str| text.units.get(u).and_then(|u| u.cur.get(t)).and_then(Value::as_arr).cloned().unwrap_or_default();
    for r in table("enemytbl", "enemyTbl").iter().chain(table("npctbl", "npcTbl").iter()).chain(table("gimtbl", "gimmickTbl").iter()) {
        let b = r.get("param").and_then(|p| p.get("base"));
        add(b.and_then(|b| b.get("ccsname")), b.and_then(|b| b.get("name")));
    }
    for r in table("bosstbl", "bossTbl").iter().chain(table("chartbl", "charTbl").iter()) {
        let b = r.get("base");
        add(b.and_then(|b| b.get("ccsname")), b.and_then(|b| b.get("name")));
    }
    if let Some(Value::Obj(m)) = text.units.get("equiptbl").map(|u| &u.cur) {
        for (_, t) in m {
            for r in t.as_arr().into_iter().flatten() {
                add(r.get("ccsname"), r.get("name"));
            }
        }
    }
    // The root towns: TOWN01 (and its detail file TOWN01D) is Delta's, Mac Anu.
    for (i, t) in table("loaddisp", "townNameTbl").iter().enumerate() {
        if let Some(n) = t.as_arr().and_then(|a| a.get(1)).and_then(Value::as_str) {
            out.insert(format!("TOWN{:02}", i + 1), n.to_owned());
            out.insert(format!("TOWN{:02}D", i + 1), format!("{n} (detail)"));
        }
    }
    out
}

/// A texture of a folder: its images (the mip levels), and its palettes.
#[derive(Clone, Debug)]
pub struct Texture {
    pub name: String,
    /// The images, level 0 first (relative to the folder).
    pub images: Vec<String>,
    /// Other colourings: palette files of Clut chunks sharing this texture's (relative).
    pub other_palettes: Vec<String>,
    /// 16 or 256 colours.
    pub colours: usize,
}

/// The textures a folder holds (a model file's ccs.json; the fonts: each PNG).
pub fn textures(dir: &Path) -> Vec<Texture> {
    let Ok(t) = std::fs::read_to_string(dir.join("ccs.json")) else {
        // The fonts' folder: its sheets.
        let mut v: Vec<Texture> = std::fs::read_dir(dir)
            .into_iter()
            .flatten()
            .flatten()
            .map(|e| e.file_name().to_string_lossy().into_owned())
            .filter(|n| n == "ef12x20.png" || n == "ef8x16.png") // (the English sheets: the ones the game takes from a mod)
            .map(|n| Texture { name: n.trim_end_matches(".png").to_owned(), images: vec![n], other_palettes: vec![], colours: 16 })
            .collect();
        v.sort_by(|a, b| a.name.cmp(&b.name));
        return v;
    };
    let Ok(manifest) = json::parse(&t) else { return vec![] };
    let chunks = manifest.get("chunks").and_then(Value::as_arr).cloned().unwrap_or_default();
    let mut out = Vec::new();
    for c in &chunks {
        if c.get("type").and_then(Value::as_str) != Some("Texture") {
            continue;
        }
        let images: Vec<String> = c
            .get("images")
            .and_then(Value::as_arr)
            .map(|a| a.iter().filter_map(|i| i.get("image").and_then(Value::as_str).map(str::to_owned)).collect())
            .unwrap_or_default();
        let Some(first) = images.first() else { continue };
        let clut = c.get("clut").and_then(Value::as_i64);
        let other_palettes = chunks
            .iter()
            .filter(|k| k.get("type").and_then(Value::as_str) == Some("Clut") && clut.is_some() && k.get("clut").and_then(Value::as_i64) == clut)
            .filter_map(|k| k.get("palette").and_then(Value::as_str).map(str::to_owned))
            .collect();
        let colours = if c.get("psm").and_then(Value::as_i64) == Some(20) { 16 } else { 256 };
        let name = Path::new(first).file_stem().map(|s| s.to_string_lossy().trim_start_matches("TEX_").to_owned()).unwrap_or_default();
        out.push(Texture { name, images, other_palettes, colours });
    }
    out
}

// ---------------------------------------------------------------- images

/// An indexed picture: its entries and its palette (RGBA).
#[derive(Clone, Debug, PartialEq)]
pub struct Indexed {
    pub w: usize,
    pub h: usize,
    pub depth: u8,
    pub pixels: Vec<u8>,
    pub palette: Vec<[u8; 4]>,
}

impl Indexed {
    pub fn rgba(&self, palette: Option<&[[u8; 4]]>) -> Vec<u8> {
        let pal = palette.unwrap_or(&self.palette);
        self.pixels.iter().flat_map(|&i| pal.get(i as usize).copied().unwrap_or([0, 0, 0, 0])).collect()
    }
}

/// Reads an indexed PNG as its entries (and palette); an RGBA one (a palette row) as RGBA.
pub fn read_indexed(path: &Path) -> Result<Indexed, String> {
    let f = std::fs::File::open(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut dec = png::Decoder::new(std::io::BufReader::new(f));
    dec.set_transformations(png::Transformations::IDENTITY);
    let mut r = dec.read_info().map_err(|e| format!("{}: {e}", path.display()))?;
    let mut buf = vec![0; r.output_buffer_size()];
    let info = r.next_frame(&mut buf).map_err(|e| format!("{}: {e}", path.display()))?;
    let (w, h) = (info.width as usize, info.height as usize);
    // 1, 2 and 4-bit entries are packed in their rows: one byte each.
    let bits = info.bit_depth as usize;
    let stride = info.line_size;
    let mut pixels = Vec::with_capacity(w * h);
    for y in 0..h {
        let row = &buf[y * stride..];
        for x in 0..w {
            let v = if bits >= 8 { row[x] } else { (row[x * bits / 8] >> (8 - bits - (x * bits) % 8)) & ((1u8 << bits) - 1) };
            pixels.push(v);
        }
    }
    let meta = r.info();
    if meta.color_type != png::ColorType::Indexed {
        return Err(format!("{}: not an indexed picture", path.display()));
    }
    let plte = meta.palette.as_deref().unwrap_or(&[]);
    let trns = meta.trns.as_deref().unwrap_or(&[]);
    let palette = plte.chunks(3).enumerate().map(|(i, c)| [c[0], c[1], c[2], trns.get(i).copied().unwrap_or(255)]).collect();
    Ok(Indexed { w, h, depth: meta.bit_depth as u8, pixels, palette })
}

/// Writes an indexed PNG (its bit depth kept).
pub fn write_indexed(path: &Path, img: &Indexed) -> Result<(), String> {
    let f = std::fs::File::create(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut enc = png::Encoder::new(std::io::BufWriter::new(f), img.w as u32, img.h as u32);
    enc.set_color(png::ColorType::Indexed);
    let depth = match img.depth {
        1 => png::BitDepth::One,
        2 => png::BitDepth::Two,
        4 => png::BitDepth::Four,
        _ => png::BitDepth::Eight,
    };
    enc.set_depth(depth);
    enc.set_palette(img.palette.iter().flat_map(|c| [c[0], c[1], c[2]]).collect::<Vec<u8>>());
    enc.set_trns(img.palette.iter().map(|c| c[3]).collect::<Vec<u8>>());
    let mut w = enc.write_header().map_err(|e| e.to_string())?;
    let bits = img.depth.max(1) as usize;
    let per = 8 / bits;
    let stride = img.w.div_ceil(per);
    let mut data = vec![0u8; stride * img.h];
    for y in 0..img.h {
        for x in 0..img.w {
            let v = img.pixels[y * img.w + x] & ((1u16 << bits) - 1) as u8;
            data[y * stride + x / per] |= v << (8 - bits * (x % per + 1));
        }
    }
    w.write_image_data(&data).map_err(|e| e.to_string())
}

/// A palette file: a row of RGBA colours.
pub fn read_palette(path: &Path) -> Result<Vec<[u8; 4]>, String> {
    let (w, h, rgba) = read_rgba(path)?;
    Ok(rgba.chunks(4).take(w * h).map(|c| [c[0], c[1], c[2], c[3]]).collect())
}

pub fn write_palette(path: &Path, colours: &[[u8; 4]]) -> Result<(), String> {
    write_rgba(path, colours.len(), 1, &colours.iter().flatten().copied().collect::<Vec<u8>>())
}

/// Any PNG as RGBA.
pub fn read_rgba(path: &Path) -> Result<(usize, usize, Vec<u8>), String> {
    let f = std::fs::File::open(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut dec = png::Decoder::new(std::io::BufReader::new(f));
    dec.set_transformations(png::Transformations::EXPAND | png::Transformations::STRIP_16 | png::Transformations::ALPHA);
    let mut r = dec.read_info().map_err(|e| format!("{}: {e}", path.display()))?;
    let mut buf = vec![0; r.output_buffer_size()];
    let info = r.next_frame(&mut buf).map_err(|e| format!("{}: {e}", path.display()))?;
    let (w, h) = (info.width as usize, info.height as usize);
    let rgba = match info.color_type {
        png::ColorType::Rgba => buf[..w * h * 4].to_vec(),
        png::ColorType::GrayscaleAlpha => buf[..w * h * 2].chunks(2).flat_map(|c| [c[0], c[0], c[0], c[1]]).collect(),
        png::ColorType::Rgb => buf[..w * h * 3].chunks(3).flat_map(|c| [c[0], c[1], c[2], 255]).collect(),
        _ => buf[..w * h].iter().flat_map(|&g| [g, g, g, 255]).collect(),
    };
    Ok((w, h, rgba))
}

pub fn write_rgba(path: &Path, w: usize, h: usize, rgba: &[u8]) -> Result<(), String> {
    let f = std::fs::File::create(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut enc = png::Encoder::new(std::io::BufWriter::new(f), w as u32, h as u32);
    enc.set_color(png::ColorType::Rgba);
    enc.set_depth(png::BitDepth::Eight);
    enc.write_header().and_then(|mut wr| wr.write_image_data(rgba)).map_err(|e| e.to_string())
}

fn distance(a: [u8; 4], b: [u8; 4]) -> u32 {
    // Colours weighted as the eye weighs them; transparency counts as much as a colour.
    let d = |i: usize| (a[i] as i32 - b[i] as i32).pow(2) as u32;
    d(0) * 3 + d(1) * 4 + d(2) * 2 + d(3) * 3
}

/// The nearest entry of the palette for each pixel.
pub fn fit_to_palette(rgba: &[u8], palette: &[[u8; 4]]) -> Vec<u8> {
    let mut cache = std::collections::HashMap::new();
    rgba.chunks(4)
        .map(|c| {
            let px = [c[0], c[1], c[2], c[3]];
            *cache.entry(px).or_insert_with(|| (0..palette.len()).min_by_key(|&i| distance(px, palette[i])).unwrap_or(0) as u8)
        })
        .collect()
}

/// A palette of up to `n` colours for a picture (median cut over its colours).
pub fn make_palette(rgba: &[u8], n: usize) -> Vec<[u8; 4]> {
    let mut colours: Vec<[u8; 4]> = rgba.chunks(4).map(|c| [c[0], c[1], c[2], c[3]]).collect();
    colours.sort_unstable();
    colours.dedup();
    if colours.len() <= n {
        colours.resize(n, [0, 0, 0, 0]);
        return colours;
    }
    let mut boxes = vec![colours];
    while boxes.len() < n {
        // Split the box with the widest channel at its median.
        let (bi, ch, _) = boxes
            .iter()
            .enumerate()
            .filter(|(_, b)| b.len() > 1)
            .flat_map(|(i, b)| (0..4).map(move |c| (i, c, b.iter().map(|p| p[c]).max().unwrap() - b.iter().map(|p| p[c]).min().unwrap())))
            .max_by_key(|x| x.2)
            .unwrap_or((0, 0, 0));
        let mut b = boxes.swap_remove(bi);
        if b.len() < 2 {
            boxes.push(b);
            break;
        }
        b.sort_unstable_by_key(|p| p[ch]);
        let hi = b.split_off(b.len() / 2);
        boxes.push(b);
        boxes.push(hi);
    }
    let mut pal: Vec<[u8; 4]> = boxes
        .iter()
        .map(|b| {
            let mut s = [0u32; 4];
            for p in b {
                for c in 0..4 {
                    s[c] += p[c] as u32;
                }
            }
            let n = b.len().max(1) as u32;
            [(s[0] / n) as u8, (s[1] / n) as u8, (s[2] / n) as u8, (s[3] / n) as u8]
        })
        .collect();
    pal.resize(n, [0, 0, 0, 0]);
    pal
}

/// Half the size (each 2×2 averaged): a texture's next mip level.
pub fn halve(rgba: &[u8], w: usize, h: usize) -> (Vec<u8>, usize, usize) {
    let (nw, nh) = ((w / 2).max(1), (h / 2).max(1));
    let mut out = vec![0u8; nw * nh * 4];
    for y in 0..nh {
        for x in 0..nw {
            for c in 0..4 {
                let mut s = 0u32;
                for (dx, dy) in [(0, 0), (1, 0), (0, 1), (1, 1)] {
                    let (sx, sy) = ((x * 2 + dx).min(w - 1), (y * 2 + dy).min(h - 1));
                    s += rgba[(sy * w + sx) * 4 + c] as u32;
                }
                out[(y * nw + x) * 4 + c] = (s / 4) as u8;
            }
        }
    }
    (out, nw, nh)
}

/// Scaled to a size (each pixel the nearest one's: pictures stay crisp).
pub fn resize(rgba: &[u8], w: usize, h: usize, nw: usize, nh: usize) -> Vec<u8> {
    let mut out = Vec::with_capacity(nw * nh * 4);
    for y in 0..nh {
        for x in 0..nw {
            let (sx, sy) = (x * w / nw, y * h / nh);
            out.extend_from_slice(&rgba[(sy * w + sx) * 4..(sy * w + sx) * 4 + 4]);
        }
    }
    out
}

// ---------------------------------------------------------------- the mod's copy

/// The mod's copy of a folder: made from the base the first time something in it changes.
pub fn mod_folder(base: &Path, mod_dir: &Path, rel: &Path) -> Result<PathBuf, String> {
    let to = mod_dir.join(rel);
    if rel == Path::new("FONT") {
        // (only what the game takes from a mod: the English sheets and their spacing)
        std::fs::create_dir_all(&to).map_err(|e| e.to_string())?;
        for f in ["ef12x20.png", "ef8x16.png", "spacing.json"] {
            if !to.join(f).is_file() {
                std::fs::copy(base.join(rel).join(f), to.join(f)).map_err(|e| format!("copying FONT/{f}: {e}"))?;
            }
        }
        return Ok(to);
    }
    if !to.join("ccs.json").is_file() {
        copy_dir(&base.join(rel), &to).map_err(|e| format!("copying {}: {e}", rel.display()))?;
    }
    Ok(to)
}

fn copy_dir(from: &Path, to: &Path) -> std::io::Result<()> {
    std::fs::create_dir_all(to)?;
    for e in std::fs::read_dir(from)? {
        let e = e?;
        let p = e.path();
        if e.file_name() == "blender" {
            continue; // (Blender's files: milestone 6 makes them in the mod)
        }
        if p.is_dir() {
            copy_dir(&p, &to.join(e.file_name()))?;
        } else {
            std::fs::copy(&p, to.join(e.file_name()))?;
        }
    }
    Ok(())
}

/// Takes the mod's copy of a folder out when nothing in it differs from the base.
pub fn tidy(base: &Path, mod_dir: &Path, rel: &Path) -> std::io::Result<bool> {
    let m = mod_dir.join(rel);
    if !m.is_dir() || !same_dir(&base.join(rel), &m)? {
        return Ok(false);
    }
    std::fs::remove_dir_all(&m)?;
    // Empty parents up to the mod's own folder go too.
    let mut p = m.parent();
    while let Some(d) = p {
        if d == mod_dir || std::fs::remove_dir(d).is_err() {
            break;
        }
        p = d.parent();
    }
    Ok(true)
}

fn same_dir(a: &Path, b: &Path) -> std::io::Result<bool> {
    for e in std::fs::read_dir(b)? {
        let e = e?;
        let (pa, pb) = (a.join(e.file_name()), e.path());
        if pb.is_dir() {
            if !same_dir(&pa, &pb)? {
                return Ok(false);
            }
        } else if std::fs::read(&pa).ok() != Some(std::fs::read(&pb)?) {
            return Ok(false);
        }
    }
    Ok(true)
}

/// Whether a file of the mod's copy differs from the base's.
pub fn changed(base: &Path, mod_dir: &Path, rel_file: &Path) -> bool {
    let m = mod_dir.join(rel_file);
    m.is_file() && std::fs::read(&m).ok() != std::fs::read(base.join(rel_file)).ok()
}

/// Puts a texture picture in, fitted to the colours: `keep` its palette (the other colourings
/// stay right), else a new one made for it. Its mip levels are made from it. Returns the files
/// written (relative to the folder).
pub fn import(folder: &Path, tex: &Texture, rgba: &[u8], w: usize, h: usize, keep: bool) -> Result<Vec<String>, String> {
    let first = read_indexed(&folder.join(&tex.images[0]))?;
    if (w, h) != (first.w, first.h) {
        return Err(format!("The picture is {w}×{h}; this texture is {}×{}.", first.w, first.h));
    }
    let palette = if keep { first.palette.clone() } else { make_palette(rgba, tex.colours.min(first.palette.len().max(tex.colours))) };
    let mut written = Vec::new();
    let (mut cur, mut cw, mut ch) = (rgba.to_vec(), w, h);
    for (level, image) in tex.images.iter().enumerate() {
        if level > 0 {
            (cur, cw, ch) = halve(&cur, cw, ch);
        }
        let old = read_indexed(&folder.join(image))?;
        let (lw, lh) = (old.w, old.h);
        let pixels = if (cw, ch) == (lw, lh) { fit_to_palette(&cur, &palette) } else { fit_to_palette(&resize(&cur, cw, ch, lw, lh), &palette) };
        write_indexed(&folder.join(image), &Indexed { w: lw, h: lh, depth: old.depth, pixels, palette: palette.clone() })?;
        written.push(image.clone());
    }
    Ok(written)
}

/// Sets one colour of a texture's own palette (in every mip level's file).
pub fn set_colour(folder: &Path, tex: &Texture, entry: usize, colour: [u8; 4]) -> Result<(), String> {
    for image in &tex.images {
        let mut img = read_indexed(&folder.join(image))?;
        if entry < img.palette.len() {
            img.palette[entry] = colour;
            write_indexed(&folder.join(image), &img)?;
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn fitting() {
        let pal = vec![[0, 0, 0, 255], [255, 0, 0, 255], [0, 0, 0, 0]];
        assert_eq!(fit_to_palette(&[250, 10, 0, 255, 0, 0, 0, 0, 5, 5, 5, 250], &pal), vec![1, 2, 0]);
        let p = make_palette(&[0, 0, 0, 255, 255, 255, 255, 255, 255, 0, 0, 255], 2);
        assert_eq!(p.len(), 2);
        let (h, w, hh) = halve(&[0, 0, 0, 0, 255, 255, 255, 255, 0, 0, 0, 0, 255, 255, 255, 255], 2, 2);
        assert_eq!((w, hh, h[0]), (1, 1, 127));
    }
}
