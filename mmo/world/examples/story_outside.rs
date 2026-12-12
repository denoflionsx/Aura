//! Which story changes a player's game makes outside events (milestone 7d2): over recordings
//! (IMOQ_LOG_EVENTS), each change between two records the steps between them don't explain, by
//! field. Those are what the client must tell the server.
//!
//!   cargo run -p imoq_world --example story_outside -- <base> <recording>...
use imoq_data::events::Events;
use imoq_data::story::{Story, REGIONS};
use imoq_data::world::WorldTables;
use imoq_world::story::{execute, Ctx, Facts, Level};
use std::collections::BTreeMap;
use std::path::PathBuf;

#[derive(serde::Deserialize)]
struct Record {
    frame: i64,
    open: Option<(i32, usize)>,
    #[serde(default)]
    facts: Facts,
    story: Option<String>,
}

/// A save file offset's field.
fn name(off: usize) -> String {
    let fields: &[(usize, usize, &str, usize)] = &[
        (0xCFC, 0x140, "key items", 1),
        (0x2220, 4, "members joined", 4),
        (0x2224, 4, "member addresses", 4),
        (0x2228, 4, "member addresses kept", 4),
        (0x222C, 4, "member exp", 4),
        (0x2230, 4, "members saved", 4),
        (0x2234, 2, "towns open", 2),
        (0x2238, 0xC, "wallpapers", 4),
        (0x2244, 0xC, "BGMs", 4),
        (0x2250, 0x14, "movies", 4),
        (0x2264, 512, "mail", 1),
        (0x2464, 1024, "mail order", 2),
        (0x2864, 128, "news", 1),
        (0x28E4, 128 * 48, "BBS", 48),
        (0x4FE4, 100, "gate list", 4),
        (0x5048, 100, "gate mark", 4),
        (0x5278, 640, "gate order", 2),
        (0x523C, 60, "word list", 4),
        (0x54F8, 4096, "event flags", 8),
        (0x64F8, 80, "event statuses", 1),
        (0x6548, 128, "area bans", 4),
        (0x65C8, 20, "protects", 4),
        (0x676E, 2, "erosion", 2),
        (0x842A, 1, "clear flag", 1),
    ];
    for &(at, len, n, unit) in fields {
        if off >= at && off < at + len {
            return format!("{n} [{}]", (off - at) / unit);
        }
    }
    format!("other {off:#x}")
}

/// A capture's byte (past the 4-byte magic) as a save file offset, if it's in the regions.
fn file_offset(i: usize) -> Option<usize> {
    let mut at = 4;
    for &(off, len) in &REGIONS {
        if i >= at && i < at + len {
            return Some(off + i - at);
        }
        at += len;
    }
    None
}

fn main() {
    let mut a = std::env::args().skip(1);
    let base = PathBuf::from(a.next().expect("base"));
    let dirs = [base];
    let world = WorldTables::load(&dirs).unwrap();
    let (events, _) = Events::load(&dirs).unwrap();
    let hex = |s: &str| (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap()).collect::<Vec<u8>>();
    let mut by_field: BTreeMap<String, (usize, Vec<String>)> = BTreeMap::new();
    for log in a {
        let text = std::fs::read_to_string(&log).unwrap();
        let records: Vec<Record> = text.lines().filter_map(|l| serde_json::from_str(l).ok()).collect();
        let mut story: Option<Story> = None;
        let mut predicted: Option<Story> = None;
        for (n, r) in records.iter().enumerate() {
            if let Some(h) = &r.story {
                let s = Story::from_capture(&hex(h)).unwrap();
                if let Some(p) = &predicted {
                    let (x, y) = (p.capture(), s.capture());
                    let n_x = x.len().min(y.len());
                    for i in 0..n_x {
                        if x[i] != y[i] {
                            let f = file_offset(i).map_or(format!("extension byte {i}"), name);
                            let e = by_field.entry(f.split(" [").next().unwrap().to_string()).or_default();
                            e.0 += 1;
                            if e.1.len() < 8 {
                                e.1.push(format!("{log}:{} frame {} status {} {}: {:#04x} -> {:#04x}", n + 1, r.frame, r.facts.status, f, x[i], y[i]));
                            }
                        }
                    }
                }
                story = Some(s);
            }
            let Some(s) = &story else { continue };
            let mut p = s.clone();
            if let Some((grp, ev)) = r.open {
                let ctx = Ctx { world: &world, parody: r.facts.parody };
                execute(&mut p, &ctx, grp, ev, &events.scripts[&(grp as usize)].steps[ev].actions, Level::Play);
            }
            story = Some(p.clone());
            predicted = Some(p);
        }
    }
    for (f, (count, examples)) in by_field {
        println!("{f}: {count} bytes changed outside events");
        for e in examples {
            println!("    {e}");
        }
    }
}
