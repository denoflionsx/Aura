//! The game's sounds: voice lines (VOICE/ and VOICE_E/: a bank folder of WAVs, one a line, the
//! game's voice tables saying which is which), sound banks (DATA/SNDDATA/<bank>/: samples as WAVs,
//! sequences as MIDI files, bank.json) and cutscene audio (STREAM/<file>/<member>/audio.wav).
//! A replacement is converted to what its place holds (channels, rate, 16-bit PCM).

use crate::json::{self, Value};
use std::path::{Path, PathBuf};

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Kind {
    Voice,
    Bank,
    Cutscene,
}

/// A group of sounds: a voice bank, a sound bank, or a cutscene member's audio.
#[derive(Clone, Debug)]
pub struct Group {
    pub kind: Kind,
    /// Relative to the tree: VOICE/PGUSO.BIN, DATA/SNDDATA/commse, STREAM/STR1.BIN/0123.
    pub rel: PathBuf,
    pub title: String,
}

/// One sound: a WAV (its format) or a MIDI sequence.
#[derive(Clone, Debug)]
pub struct Sound {
    pub file: String,
    pub title: String,
    pub midi: bool,
}

fn dirs(p: &Path) -> Vec<String> {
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

/// The voice tables' names for each bank's lines: bank -> file -> "table, line N".
fn voice_names(base: &Path) -> std::collections::HashMap<String, std::collections::HashMap<String, String>> {
    let mut out: std::collections::HashMap<String, std::collections::HashMap<String, String>> = Default::default();
    for unit in ["voicetbl", "seWavTbl"] {
        let Ok(t) = std::fs::read_to_string(base.join("VOICE").join(format!("{unit}.json"))) else { continue };
        let Ok(Value::Arr(tables)) = json::parse(&t) else { continue };
        for t in tables {
            let (Some(name), Some(bank)) = (t.get("name").and_then(Value::as_str), t.get("bank").and_then(Value::as_str)) else { continue };
            for (i, l) in t.get("lines").and_then(Value::as_arr).into_iter().flatten().enumerate() {
                if let Some(f) = l.as_str() {
                    out.entry(bank.to_owned()).or_default().entry(f.to_owned()).or_insert_with(|| format!("{} {}", table_title(name), i + 1));
                }
            }
        }
    }
    out
}

fn table_title(name: &str) -> String {
    let n = name.trim_end_matches("TblE").trim_end_matches("Tbl").trim_end_matches('E');
    if let Some(ev) = n.strip_prefix("ev") {
        return format!("Event {}", ev.to_uppercase());
    }
    crate::catalog::humanize(n)
}

const BANKS: &[(&str, &str)] = &[
    ("commse", "Common sound effects"),
    ("piroshi", "Piros's sounds"),
    ("sqDataDesktop", "The desktop's music"),
    ("sqData", "Music"),
    ("type", "Enemy sounds"),
];

/// Every group of sounds in a tree.
pub fn groups(base: &Path) -> Vec<Group> {
    let mut out = Vec::new();
    // The party's voices: SPC00.. in the character table's order.
    let chars: Vec<String> = std::fs::read_to_string(base.join("TEXT").join("chartbl.json"))
        .ok()
        .and_then(|t| json::parse(&t).ok())
        .and_then(|v| v.get("charTbl").and_then(Value::as_arr).cloned())
        .map(|a| a.iter().map(|c| c.get("base").and_then(|b| b.get("name")).and_then(crate::editor::first_line).unwrap_or_default()).collect())
        .unwrap_or_default();
    for folder in ["VOICE", "VOICE_E"] {
        for b in dirs(&base.join(folder)) {
            let english = folder == "VOICE_E";
            let stem = b.trim_end_matches(".BIN").trim_end_matches("_E");
            let title = match stem {
                "BGM" => "Background music".to_owned(),
                "FOOD" => "Grunty food".to_owned(),
                "PGUSO" => "Grunties".to_owned(),
                "SPCTALK" => "The party's chat".to_owned(),
                s => match s.strip_prefix("SPC").and_then(|n| n.parse::<usize>().ok()).and_then(|n| chars.get(n)).filter(|n| !n.is_empty()) {
                    Some(name) => format!("{name}'s voice"),
                    None => s.to_owned(),
                },
            };
            out.push(Group { kind: Kind::Voice, rel: Path::new(folder).join(&b), title: if english { format!("{title} (English)") } else { title } });
        }
    }
    for b in dirs(&base.join("DATA").join("SNDDATA")) {
        let title = BANKS.iter().find(|(p, _)| b.starts_with(p)).map_or_else(|| b.clone(), |(p, t)| format!("{t} {}", b.trim_start_matches(p)).trim().to_owned());
        out.push(Group { kind: Kind::Bank, rel: Path::new("DATA").join("SNDDATA").join(&b), title });
    }
    for f in dirs(&base.join("STREAM")) {
        for m in dirs(&base.join("STREAM").join(&f)) {
            if base.join("STREAM").join(&f).join(&m).join("audio.wav").is_file() {
                out.push(Group { kind: Kind::Cutscene, rel: Path::new("STREAM").join(&f).join(&m), title: format!("{f} {m}") });
            }
        }
    }
    out
}

/// A group's sounds.
pub fn sounds(base: &Path, group: &Group) -> Vec<Sound> {
    let dir = base.join(&group.rel);
    match group.kind {
        Kind::Cutscene => vec![Sound { file: "audio.wav".into(), title: "The cutscene's audio".into(), midi: false }],
        _ => {
            let names = if group.kind == Kind::Voice { voice_names(base).remove(&group.rel.to_string_lossy().replace('\\', "/")).unwrap_or_default() } else { Default::default() };
            let mut v: Vec<Sound> = std::fs::read_dir(&dir)
                .into_iter()
                .flatten()
                .flatten()
                .map(|e| e.file_name().to_string_lossy().into_owned())
                .filter(|n| n.ends_with(".wav") || n.ends_with(".mid"))
                .map(|n| {
                    let midi = n.ends_with(".mid");
                    let title = names.get(&n).cloned().unwrap_or_else(|| if midi { format!("Sequence {}", n.trim_end_matches(".mid")) } else { format!("Sample {}", n.trim_end_matches(".wav")) });
                    Sound { file: n, title, midi }
                })
                .collect();
            v.sort_by(|a, b| a.file.cmp(&b.file));
            v
        }
    }
}

// ---------------------------------------------------------------- WAV

/// A WAV's format and its samples (as -1..1, interleaved).
#[derive(Clone, Debug)]
pub struct Wav {
    pub channels: u16,
    pub rate: u32,
    pub samples: Vec<f32>,
}

impl Wav {
    pub fn seconds(&self) -> f32 {
        self.samples.len() as f32 / self.channels.max(1) as f32 / self.rate.max(1) as f32
    }
}

/// Reads a PCM WAV (8, 16, 24 or 32-bit, or 32-bit float).
pub fn read_wav(path: &Path) -> Result<Wav, String> {
    let d = std::fs::read(path).map_err(|e| format!("{}: {e}", path.display()))?;
    if d.len() < 12 || &d[0..4] != b"RIFF" || &d[8..12] != b"WAVE" {
        return Err(format!("{}: not a WAV file", path.display()));
    }
    let (mut at, mut fmt, mut data) = (12usize, None, None);
    while at + 8 <= d.len() {
        let n = u32::from_le_bytes(d[at + 4..at + 8].try_into().unwrap()) as usize;
        let body = &d[at + 8..(at + 8 + n).min(d.len())];
        match &d[at..at + 4] {
            b"fmt " if body.len() >= 16 => fmt = Some(body.to_vec()),
            b"data" => data = Some(body.to_vec()),
            _ => {}
        }
        at += 8 + n + (n & 1);
    }
    let (Some(f), Some(data)) = (fmt, data) else { return Err(format!("{}: no format or data", path.display())) };
    let tag = u16::from_le_bytes([f[0], f[1]]);
    let channels = u16::from_le_bytes([f[2], f[3]]).max(1);
    let rate = u32::from_le_bytes(f[4..8].try_into().unwrap());
    let bits = u16::from_le_bytes([f[14], f[15]]);
    let float = tag == 3 || (tag == 0xFFFE && f.len() >= 26 && bits == 32 && f.get(24) == Some(&3));
    let samples: Vec<f32> = match (bits, float) {
        (8, _) => data.iter().map(|&b| (b as f32 - 128.0) / 128.0).collect(),
        (16, _) => data.chunks_exact(2).map(|c| i16::from_le_bytes([c[0], c[1]]) as f32 / 32768.0).collect(),
        (24, _) => data.chunks_exact(3).map(|c| (i32::from_le_bytes([0, c[0], c[1], c[2]]) >> 8) as f32 / 8_388_608.0).collect(),
        (32, true) => data.chunks_exact(4).map(|c| f32::from_le_bytes(c.try_into().unwrap())).collect(),
        (32, false) => data.chunks_exact(4).map(|c| i32::from_le_bytes(c.try_into().unwrap()) as f32 / 2_147_483_648.0).collect(),
        _ => return Err(format!("{}: {bits}-bit samples aren't supported", path.display())),
    };
    Ok(Wav { channels, rate, samples })
}

/// Converted to a channel count and rate (channels mixed or copied, linear resampling).
pub fn convert(w: &Wav, channels: u16, rate: u32) -> Wav {
    let frames = w.samples.len() / w.channels as usize;
    let frame = |i: usize| -> Vec<f32> {
        let s = &w.samples[i * w.channels as usize..(i + 1) * w.channels as usize];
        match (w.channels, channels) {
            (a, b) if a == b => s.to_vec(),
            (_, 1) => vec![s.iter().sum::<f32>() / s.len() as f32],
            (1, n) => vec![s[0]; n as usize],
            (_, n) => (0..n as usize).map(|c| s[c.min(s.len() - 1)]).collect(),
        }
    };
    let out_frames = if frames == 0 { 0 } else { ((frames as u64 * rate as u64) / w.rate.max(1) as u64).max(1) as usize };
    let mut samples = Vec::with_capacity(out_frames * channels as usize);
    for i in 0..out_frames {
        let pos = i as f64 * w.rate as f64 / rate as f64;
        let (a, t) = (pos.floor() as usize, (pos - pos.floor()) as f32);
        let fa = frame(a.min(frames - 1));
        let fb = frame((a + 1).min(frames - 1));
        samples.extend(fa.iter().zip(&fb).map(|(x, y)| x + (y - x) * t));
    }
    Wav { channels, rate, samples }
}

/// Writes 16-bit PCM (a 44-byte header, as the unpack writes them).
pub fn write_wav(path: &Path, w: &Wav) -> Result<(), String> {
    let data: Vec<u8> = w.samples.iter().flat_map(|s| ((s.clamp(-1.0, 1.0) * 32767.0).round() as i16).to_le_bytes()).collect();
    let mut o = Vec::with_capacity(44 + data.len());
    o.extend_from_slice(b"RIFF");
    o.extend_from_slice(&(36 + data.len() as u32).to_le_bytes());
    o.extend_from_slice(b"WAVEfmt ");
    o.extend_from_slice(&16u32.to_le_bytes());
    o.extend_from_slice(&1u16.to_le_bytes());
    o.extend_from_slice(&w.channels.to_le_bytes());
    o.extend_from_slice(&w.rate.to_le_bytes());
    o.extend_from_slice(&(w.rate * w.channels as u32 * 2).to_le_bytes());
    o.extend_from_slice(&(w.channels * 2).to_le_bytes());
    o.extend_from_slice(&16u16.to_le_bytes());
    o.extend_from_slice(b"data");
    o.extend_from_slice(&(data.len() as u32).to_le_bytes());
    o.extend_from_slice(&data);
    std::fs::write(path, o).map_err(|e| format!("{}: {e}", path.display()))
}

/// Where an edit of this group goes in the mod: voice lines file by file (the game places each),
/// banks and cutscene members as a whole folder (the game packs them whole).
pub fn mod_target(base: &Path, mod_dir: &Path, group: &Group, file: &str) -> Result<PathBuf, String> {
    match group.kind {
        Kind::Voice => {
            let d = mod_dir.join(&group.rel);
            std::fs::create_dir_all(&d).map_err(|e| e.to_string())?;
            Ok(d.join(file))
        }
        _ => {
            let d = mod_dir.join(&group.rel);
            if !d.is_dir() {
                copy_dir(&base.join(&group.rel), &d).map_err(|e| e.to_string())?;
            }
            Ok(d.join(file))
        }
    }
}

fn copy_dir(from: &Path, to: &Path) -> std::io::Result<()> {
    std::fs::create_dir_all(to)?;
    for e in std::fs::read_dir(from)? {
        let e = e?;
        if e.path().is_dir() {
            if e.file_name() != "blender" {
                copy_dir(&e.path(), &to.join(e.file_name()))?;
            }
        } else {
            std::fs::copy(e.path(), to.join(e.file_name()))?;
        }
    }
    Ok(())
}

/// Replaces a sound: a WAV converted to the original's channels and rate; a MIDI file as it is.
pub fn replace(base: &Path, mod_dir: &Path, group: &Group, sound: &Sound, from: &Path) -> Result<(), String> {
    let target = mod_target(base, mod_dir, group, &sound.file)?;
    if sound.midi {
        let d = std::fs::read(from).map_err(|e| e.to_string())?;
        if !d.starts_with(b"MThd") {
            return Err("That isn't a MIDI file.".into());
        }
        return std::fs::write(&target, d).map_err(|e| e.to_string());
    }
    let orig = read_wav(&base.join(&group.rel).join(&sound.file))?;
    let new = read_wav(from)?;
    write_wav(&target, &convert(&new, orig.channels, orig.rate))
}

/// Puts the original back (a voice line's file goes; a folder's copy goes when it's all original).
pub fn restore(base: &Path, mod_dir: &Path, group: &Group, sound: &Sound) -> Result<(), String> {
    let m = mod_dir.join(&group.rel).join(&sound.file);
    match group.kind {
        Kind::Voice => {
            let _ = std::fs::remove_file(&m);
            let _ = std::fs::remove_dir(mod_dir.join(&group.rel));
        }
        _ => {
            std::fs::copy(base.join(&group.rel).join(&sound.file), &m).map_err(|e| e.to_string())?;
            let _ = crate::pictures::tidy(base, mod_dir, &group.rel);
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn conversion() {
        let w = Wav { channels: 2, rate: 44100, samples: vec![0.5, -0.5].repeat(44100) };
        let c = convert(&w, 1, 48000);
        assert_eq!(c.channels, 1);
        assert!((c.samples.len() as i64 - 48000).abs() <= 1);
        assert!(c.samples.iter().all(|s| s.abs() < 1e-6));
    }
}
