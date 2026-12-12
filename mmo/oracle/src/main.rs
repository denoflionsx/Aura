//! imoq_oracle: checks imoq_rules against the engine's own decisions (docs/mmo-server.md,
//! milestone 0).
//!
//!   imoq_oracle diff [--show N] [--base DIR] <trace.jsonl>...
//!
//! Each trace is what a game wrote with IMOQ_ORACLE=<file> (port/game/oracle.cpp): one JSON
//! object a line. Every record a rule exists for is run through that rule with the record's own
//! random draws, and compared: the outputs, and the number of draws taken. Prints the
//! differences (the first N, default 20), what the traces covered, and exits 1 on any difference.
//!
//! "think" records (enemies' ticks, milestone 4e: think.rs) need the game's tables: an unpacked
//! base, by --base or IMOQ_MMO_BASE.

mod spells;
mod think;

use imoq_rules::damage::{self, Abilities, Attacker, Attributes, Conditions, Hit, Kind, Skill, Table, Target};
use imoq_rules::Recorded;
use serde_json::Value;
use std::collections::BTreeMap;
use std::process::ExitCode;

fn usage() -> ExitCode {
    eprintln!("usage: imoq_oracle diff [--show N] [--base DIR] <trace.jsonl>...");
    ExitCode::from(2)
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if args.first().map(String::as_str) != Some("diff") {
        return usage();
    }
    let mut show = 20usize;
    let mut files = Vec::new();
    let mut base = std::env::var("IMOQ_MMO_BASE").ok();
    let mut it = args[1..].iter();
    while let Some(a) = it.next() {
        if a == "--base" {
            match it.next() {
                Some(d) => base = Some(d.clone()),
                None => return usage(),
            }
        } else if a == "--show" {
            match it.next().and_then(|n| n.parse().ok()) {
                Some(n) => show = n,
                None => return usage(),
            }
        } else {
            files.push(a.clone());
        }
    }
    if files.is_empty() {
        return usage();
    }

    let mut report = Report::default();
    if let Some(b) = &base {
        match imoq_data::Tables::load(b.as_ref(), &[]) {
            Ok(t) => report.think.tables = Some(std::sync::Arc::new(t)),
            Err(e) => {
                eprintln!("{b}: {e}");
                return ExitCode::from(2);
            }
        }
    }
    for f in &files {
        let text = match std::fs::read_to_string(f) {
            Ok(t) => t,
            Err(e) => {
                eprintln!("{f}: {e}");
                return ExitCode::from(2);
            }
        };
        for (i, line) in text.lines().enumerate() {
            if line.trim().is_empty() {
                continue;
            }
            let at = format!("{f}:{}", i + 1);
            match serde_json::from_str::<Value>(line) {
                Ok(v) => report.record(&at, &v, show),
                // (a game killed mid-write leaves its last line short)
                Err(e) => report.bad(&at, &format!("not JSON: {e}"), show),
            }
        }
        if let Some(t) = report.think.tables.clone() {
            report.spells.finish(&t, show);
        }
    }
    report.print();
    if report.differ + report.bad + report.think.differ + report.spells.differ > 0 {
        ExitCode::from(1)
    } else {
        ExitCode::SUCCESS
    }
}

#[derive(Default)]
struct Report {
    checked: usize,
    same: usize,
    differ: usize,
    bad: usize,
    skipped_debug: usize,
    unknown: BTreeMap<String, usize>,
    /// What the checked records covered: "attacker -> target, branch" and outcome features.
    coverage: BTreeMap<String, usize>,
    shown: usize,
    think: think::ThinkCheck,
    spells: spells::SpellCheck,
}

impl Report {
    fn bad(&mut self, at: &str, why: &str, show: usize) {
        self.bad += 1;
        if self.shown < show {
            self.shown += 1;
            println!("{at}: unreadable record: {why}");
        }
    }

    fn record(&mut self, at: &str, v: &Value, show: usize) {
        let kind = v["k"].as_str().unwrap_or("");
        match kind {
            "trace" => {}
            "dmg" => {
                if v["dbg"].as_i64().unwrap_or(0) != 0 {
                    self.skipped_debug += 1;
                    return;
                }
                match parse_hit(v) {
                    Ok((hit, draws, want)) => self.check_hit(at, v, &hit, &draws, &want, show),
                    Err(e) => self.bad(at, &e, show),
                }
            }
            "think" => {
                self.spells.think(v);
                self.think.record(at, v, show)
            }
            "spell" => self.spells.spell(at, v),
            "aff" => self.spells.aff(v),
            other => *self.unknown.entry(other.to_string()).or_default() += 1,
        }
    }

    fn check_hit(&mut self, at: &str, v: &Value, hit: &Hit, draws: &[i32], want: &Want, show: usize) {
        self.checked += 1;
        let mut d = Recorded::new(draws);
        let got = damage::calc(hit, &mut d);
        let mut diffs = Vec::new();
        if got.dmg != want.dmg {
            diffs.push(format!("dmg {} (engine {})", got.dmg, want.dmg));
        }
        if got.rec != want.rec {
            diffs.push(format!("rec {} (engine {})", got.rec, want.rec));
        }
        if want.pp.is_some() && got.pp != want.pp {
            diffs.push(format!("pp {:?} (engine {:?})", got.pp, want.pp));
        }
        if d.used != draws.len() || d.overrun > 0 {
            diffs.push(format!("draws {} (engine {})", d.used + d.overrun, draws.len()));
        }

        let branch = if hit.skill.ty & 1 != 0 { "physical" } else if hit.skill.ty & 2 != 0 { "magic" } else { "neither" };
        *self.coverage.entry(format!("{:?} -> {:?}, {branch}", Kind::of(hit.by.ty), Kind::of(hit.to.ty))).or_default() += 1;
        let outcome = match want.dmg {
            -1 => "miss",
            0 => "blocked",
            _ => "hit",
        };
        *self.coverage.entry(format!("outcome: {outcome}")).or_default() += 1;
        for (on, name) in [
            (got.critical, "critical"),
            (got.drain_hp.is_some(), "drain HP"),
            (got.drain_sp.is_some(), "drain SP"),
            (got.protect, "protection broken"),
            (want.rec > 0, "element absorbed"),
        ] {
            if on {
                *self.coverage.entry(format!("outcome: {name}")).or_default() += 1;
            }
        }

        if diffs.is_empty() {
            self.same += 1;
        } else {
            self.differ += 1;
            if self.shown < show {
                self.shown += 1;
                println!("{at}: {}", diffs.join(", "));
                println!("    {v}");
            }
        }
    }

    fn print(&self) {
        println!();
        println!("checked {}: {} same, {} different; {} unreadable; {} skipped (--debug-strong)", self.checked, self.same, self.differ, self.bad, self.skipped_debug);
        for (k, n) in &self.unknown {
            println!("no rule yet for \"{k}\": {n} records");
        }
        if !self.coverage.is_empty() {
            println!("covered:");
            for (k, n) in &self.coverage {
                println!("  {k}: {n}");
            }
        }
        self.think.print();
        self.spells.print();
    }
}

struct Want {
    dmg: i32,
    rec: i32,
    pp: Option<(i32, i32)>,
}

fn int(v: &Value, key: &str) -> Result<i32, String> {
    v[key].as_i64().map(|n| n as i32).ok_or_else(|| format!("no \"{key}\""))
}

fn ints<const N: usize>(v: &Value, key: &str) -> Result<[i32; N], String> {
    let a = v[key].as_array().ok_or_else(|| format!("no \"{key}\""))?;
    if a.len() != N {
        return Err(format!("\"{key}\" has {} values, not {N}", a.len()));
    }
    let mut out = [0; N];
    for (o, x) in out.iter_mut().zip(a) {
        *o = x.as_i64().ok_or_else(|| format!("\"{key}\" isn't numbers"))? as i32;
    }
    Ok(out)
}

fn abilities(v: &Value, key: &str) -> Result<Abilities, String> {
    let [p_atk, p_def, p_hit, p_eva, m_atk, m_def, m_hit, m_eva] = ints::<8>(v, key)?;
    Ok(Abilities { p_atk, p_def, p_hit, p_eva, m_atk, m_def, m_hit, m_eva })
}

fn attributes(v: &Value, key: &str) -> Result<Attributes, String> {
    ints::<6>(v, key)
}

fn parse_hit(v: &Value) -> Result<(Hit, Vec<i32>, Want), String> {
    let b = &v["by"];
    let bty = int(b, "ty")?;
    let by_abilities = if Kind::of(bty) == Kind::None { None } else { Some((abilities(b, "bt")?, attributes(b, "at")?)) };
    let [critical, dying, drain_hp, drain_sp, invincible] = ints::<5>(b, "con")?;
    let by = Attacker {
        ty: bty,
        abilities: by_abilities,
        conditions: Conditions { critical, dying, drain_hp, drain_sp, invincible },
        no_death: int(b, "nodeath")? != 0,
    };

    let t = &v["to"];
    let tty = int(t, "ty")?;
    let tk = Kind::of(tty);
    let (tbt, tat) = if tk == Kind::None { (Abilities::default(), [0; 6]) } else { (abilities(t, "bt")?, attributes(t, "at")?) };
    let (table, pp, pp_count) = if matches!(tk, Kind::Enemy | Kind::Boss) {
        let [pp, count] = ints::<2>(t, "pp")?;
        let [max_pp, p_def_pp, m_def_pp] = ints::<3>(t, "ppd")?;
        let table = Table {
            abilities: abilities(t, "ebt")?,
            attributes: attributes(t, "eat")?,
            exdefense: int(t, "ex")?,
            max_pp,
            p_def_pp,
            m_def_pp,
            drain_check: tk == Kind::Enemy && int(t, "cde")? != 0,
        };
        (Some(table), pp, count)
    } else {
        (None, 0, 0)
    };
    let to = Target {
        ty: tty,
        hp: int(t, "hp")?,
        sp: int(t, "sp")?,
        abilities: tbt,
        attributes: tat,
        invincible: int(t, "inv")?,
        ent: int(t, "ent")? != 0,
        table,
        pp,
        pp_count,
    };

    let s = &v["sk"];
    let skill = Skill {
        atk: int(s, "atk")?,
        hit: int(s, "hit")?,
        attributes: attributes(s, "at")?,
        ty: int(s, "type")?,
        cost: int(s, "cost")?,
        rate: int(s, "rate")?,
    };

    let hit = Hit {
        by,
        to,
        skill,
        mag: v["mag"].as_f64().ok_or("no \"mag\"")? as f32,
        h: int(v, "h")?,
        forbid: int(v, "forbid")? != 0,
        plcol: int(v, "plcol")? != 0,
    };
    let draws: Vec<i32> = v["r"].as_array().ok_or("no \"r\"")?.iter().map(|x| x.as_i64().unwrap_or(-1) as i32).collect();
    let pp = if v["pp"].is_array() { Some(ints::<2>(v, "pp").map(|[a, b]| (a, b))?) } else { None };
    let want = Want { dmg: int(v, "dmg")?, rec: int(v, "rec")?, pp };
    Ok((hit, draws, want))
}
