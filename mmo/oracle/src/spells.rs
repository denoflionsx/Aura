//! "spell" and "aff" records (milestone 4g2): each enemy spell the game began, run again in Rust
//! (imoq_world::spell) over the positions the think records show frame by frame, and what it
//! touched compared: who, on which frame, with which hit (`EntryAffect` kind).

use imoq_data::Tables;
use imoq_world::enemy::Mark;
use imoq_world::rng::Replay;
use imoq_world::spell::{Call, Seen, Side, Spell, SpellView, System};
use serde_json::Value;
use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::sync::Arc;

/// Everyone as a frame's think records show them, moved into world coordinates (the records are
/// in P, relative to the lead player; a spell's spots are world ones, `tStartPos`).
#[derive(Clone, Default)]
struct Frame {
    players: BTreeMap<u32, Seen>,
    enemies: BTreeMap<u32, Seen>,
}

impl SpellView for Frame {
    fn seen(&self, m: Mark) -> Option<Seen> {
        match m {
            Mark::Player(p) => self.players.get(&p).copied(),
            Mark::Enemy(e) => self.enemies.get(&e).copied(),
        }
    }
}

struct Begun {
    at: String,
    count: u32,
    by: u32,
    id: i32,
    target: Option<Mark>,
    cpos: [f32; 3],
    tpos: [f32; 3],
}

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Debug)]
struct Touch {
    count: u32,
    to: (u8, u32),
    t: i32,
}

#[derive(Default)]
pub struct SpellCheck {
    objs: HashMap<String, u32>,
    frames: BTreeMap<u32, Frame>,
    /// The lead player's world position (`pw`; records before it had none: taken as 0).
    pw: [f32; 2],
    begun: Vec<Begun>,
    /// Each enemy's touches (not its attacks'), in order.
    touched: HashMap<u32, Vec<(Touch, i32)>>,
    pub checked: usize,
    pub same: usize,
    pub differ: usize,
    /// Spells still going when the record stopped.
    pub cut: usize,
    /// Within 3 frames of the game's: where its libc `rand()` draws (a charge piece's distance,
    /// where rocks fall) move a hit or the end by a frame or two.
    pub near: usize,
    pub coverage: BTreeMap<String, usize>,
}

fn v3(a: &Value) -> [f32; 3] {
    [0, 1, 2].map(|j| a[j].as_f64().unwrap_or(0.0) as f32)
}

fn world(p: [f32; 3], pw: [f32; 2]) -> [f32; 3] {
    [p[0] + pw[0], p[1] + pw[1], p[2]]
}

fn key(m: Mark) -> (u8, u32) {
    match m {
        Mark::Player(p) => (0, p),
        Mark::Enemy(e) => (1, e),
    }
}

impl SpellCheck {
    fn obj(&mut self, s: &str) -> u32 {
        let n = self.objs.len() as u32 + 1000;
        *self.objs.entry(s.to_string()).or_insert(n)
    }

    fn mark(&mut self, v: &Value) -> Option<Mark> {
        let a = v.as_array()?;
        match a.first()?.as_str()? {
            "p" => Some(Mark::Player(a.get(1)?.as_u64()? as u32 + 1)),
            "e" => Some(Mark::Enemy(self.obj(a.get(1)?.as_str()?))),
            _ => None,
        }
    }

    /// A think record's view of everyone, kept for its frame.
    pub fn think(&mut self, v: &Value) {
        let count = v["count"].as_u64().unwrap_or(0) as u32;
        let pw = [0, 1].map(|j| v["pw"][j].as_f64().unwrap_or(0.0) as f32);
        self.pw = pw;
        let mut players = BTreeMap::new();
        for (j, p) in v["pcs"].as_array().into_iter().flatten().enumerate() {
            players.insert(j as u32 + 1, Seen { pos: world(v3(p), pw), width: p[6].as_f64().unwrap_or(0.0) as f32, height: 0.0, dead: p[3].as_i64().unwrap_or(0) as i32 });
        }
        let mut enemies = BTreeMap::new();
        for e in v["enes"].as_array().cloned().unwrap_or_default() {
            let id = self.obj(e[0].as_str().unwrap_or(""));
            enemies.insert(id, Seen { pos: world([1, 2, 3].map(|k| e[k].as_f64().unwrap_or(0.0) as f32), pw), width: e[6].as_f64().unwrap_or(0.0) as f32, height: 0.0, dead: e[4].as_i64().unwrap_or(0) as i32 });
        }
        let f = self.frames.entry(count).or_default();
        f.players.extend(players);
        f.enemies.extend(enemies);
    }

    pub fn spell(&mut self, at: &str, v: &Value) {
        let by = self.obj(v["by"].as_str().unwrap_or(""));
        let target = self.mark(&v["tg"]);
        self.begun.push(Begun {
            at: at.to_string(),
            count: v["count"].as_u64().unwrap_or(0) as u32,
            by,
            id: v["id"].as_i64().unwrap_or(0) as i32,
            target,
            cpos: world(v3(&v["cpos"]), self.pw),
            tpos: world(v3(&v["tpos"]), self.pw),
        });
    }

    pub fn aff(&mut self, v: &Value) {
        let (t, p1) = (v["t"].as_i64().unwrap_or(0) as i32, v["p1"].as_i64().unwrap_or(0) as i32);
        if t == 1 && p1 <= 1 {
            return; // (an attack's hit: the think records check those)
        }
        let by = self.obj(v["by"].as_str().unwrap_or(""));
        let Some(to) = self.mark(&v["to"]) else { return };
        let touch = Touch { count: v["count"].as_u64().unwrap_or(0) as u32, to: key(to), t };
        self.touched.entry(by).or_default().push((touch, p1));
    }

    fn frame_at(&self, count: u32) -> Frame {
        self.frames.range(..=count).next_back().map(|(_, f)| f.clone()).unwrap_or_default()
    }

    /// Those of a side within range of a centre (`DistXY`).
    fn near(f: &Frame, side: Side, centre: [f32; 3], range: f32) -> Vec<Mark> {
        let within = |s: &Seen| s.dead == 0 && ((s.pos[0] - centre[0]).powi(2) + (s.pos[1] - centre[1]).powi(2)).sqrt() - s.width <= range;
        match side {
            Side::Players => f.players.iter().filter(|(_, s)| within(s)).map(|(id, _)| Mark::Player(*id)).collect(),
            Side::Enemies => f.enemies.iter().filter(|(_, s)| within(s)).map(|(id, _)| Mark::Enemy(*id)).collect(),
        }
    }

    /// The touches a call makes (the zone's working out, as far as who and which hit).
    fn touches(f: &Frame, sp: &Spell, c: Call, count: u32, out: &mut Vec<Touch>) {
        let range = sp.param.target_range;
        let side_of = |m: Mark| if matches!(m, Mark::Player(_)) { Side::Players } else { Side::Enemies };
        let centre_of = |t: Option<Mark>, pos: [f32; 3]| if sp.param.ty & 0x2000 != 0 { sp.c_pos } else { t.and_then(|t| f.seen(t)).map_or(pos, |s| s.pos) };
        let mut add = |ms: Vec<Mark>, t: i32| out.extend(ms.into_iter().map(|m| Touch { count, to: key(m), t }));
        match c {
            Call::Damage { target } => {
                if range > 0.0 {
                    add(Self::near(f, side_of(target), centre_of(Some(target), sp.t_pos), range), 1);
                } else if f.seen(target).is_some_and(|s| s.dead == 0) {
                    add(vec![target], 1);
                }
            }
            Call::DamageAt { pos } => {
                if range > 0.0 {
                    add(Self::near(f, sp.side, if sp.param.ty & 0x2000 != 0 { sp.c_pos } else { pos }, range), 1);
                }
            }
            Call::Damage2 { target, pos } => {
                if range > 0.0 {
                    add(Self::near(f, sp.side, if sp.param.ty & 0x2000 != 0 { sp.c_pos } else { pos }, range), 1);
                } else if let Some(t) = target.filter(|t| f.seen(*t).is_some()) {
                    add(vec![t], 1);
                }
            }
            Call::Recovery { target, pos, .. } => {
                let ms = if range > 0.0 { Self::near(f, Side::Enemies, centre_of(target, pos), range) } else { target.into_iter().collect() };
                add(ms, 7);
            }
            Call::ModifyCondition { target } => {
                let ms = if range > 0.0 { Self::near(f, side_of(target), f.seen(target).map_or(sp.t_pos, |s| s.pos), range) } else { vec![target] };
                // (taken, or held already: 0x11, 0x12 or 3; resisted: none)
                add(ms, 0x12);
            }
            Call::Recover { target } => add(vec![target], if sp.id == 180 { 20 } else { 0x10 }),
            Call::Hold { target, pos } => {
                let ms = if range > 0.0 {
                    match target {
                        Some(t) => Self::near(f, side_of(t), centre_of(target, pos), range),
                        None => Self::near(f, sp.side, centre_of(None, pos), range),
                    }
                } else {
                    target.into_iter().collect()
                };
                add(ms, 5);
            }
            Call::PaySp => {}
        }
    }

    /// Runs every spell begun and compares. A caster's spells can overlap (a summons outlasts
    /// its next cast): each of the game's touches goes to the spell of that caster and skill
    /// that expected it then, or else to the latest one going.
    pub fn finish(&mut self, tables: &Arc<Tables>, show: usize) {
        let begun = std::mem::take(&mut self.begun);
        let frames = std::mem::take(&mut self.frames);
        let touched = std::mem::take(&mut self.touched);
        self.objs.clear();
        self.pw = [0.0; 2];
        let this = SpellCheck { frames, ..Default::default() };
        let end_of_record = this.frames.keys().next_back().copied().unwrap_or(0);
        struct Run {
            system: System,
            want: BTreeSet<Touch>,
            last: u32,
            got: BTreeSet<Touch>,
        }
        let mut runs: Vec<Option<Run>> = Vec::new();
        for b in &begun {
            let Some(param) = tables.skill(b.id).cloned() else {
                runs.push(None);
                continue;
            };
            let start = this.frame_at(b.count);
            let target = b.target.map(|t| (t, start.seen(t).map_or(b.tpos, |s| s.pos)));
            let mut sp = Spell::new(b.id, param, Mark::Enemy(b.by), b.cpos, target);
            let system = sp.system();
            let mut want = Vec::new();
            let mut rng = Replay::default();
            let mut last = b.count;
            for k in 0..900u32 {
                let count = b.count + k;
                let f = this.frame_at(count);
                for c in sp.main(&f, &mut rng) {
                    Self::touches(&f, &sp, c, count, &mut want);
                }
                last = count;
                if sp.end {
                    break;
                }
            }
            let cond = matches!(system, System::Condition);
            let want = want.into_iter().map(|t| Touch { t: if cond && t.t == 0x12 { 0x12 } else { t.t }, ..t }).collect();
            runs.push(Some(Run { system, want, last, got: BTreeSet::new() }));
        }
        // the game's touches, to their spells
        for (by, list) in &touched {
            for (t, p1) in list {
                let t = *t;
                let mine = |n: usize| begun[n].by == *by && (*p1 == begun[n].id || matches!(t.t, 5 | 6 | 7)) && runs[n].as_ref().is_some_and(|r| begun[n].count <= t.count && t.count <= r.last);
                let cands: Vec<usize> = (0..begun.len()).filter(|&n| mine(n)).collect();
                let norm = |n: usize| {
                    let cond = matches!(runs[n].as_ref().map(|r| r.system), Some(System::Condition));
                    Touch { t: if cond && matches!(t.t, 0x11 | 3) { 0x12 } else { t.t }, ..t }
                };
                let pick = cands.iter().copied().find(|&n| runs[n].as_ref().is_some_and(|r| r.want.contains(&norm(n)) && !r.got.contains(&norm(n)))).or_else(|| cands.last().copied());
                if let Some(n) = pick {
                    let nt = norm(n);
                    runs[n].as_mut().unwrap().got.insert(nt);
                }
            }
        }
        let mut shown = 0;
        for (b, r) in begun.iter().zip(&runs) {
            let Some(r) = r else { continue };
            if r.last >= end_of_record {
                self.cut += 1;
                continue;
            }
            let cond = matches!(r.system, System::Condition);
            let missing: Vec<&Touch> = r.got.difference(&r.want).collect();
            // (a condition someone resisted is in ours only, as is a cure that found nothing to
            // cure: the game tells one only when it took something off)
            let extra: Vec<&Touch> = r.want.difference(&r.got).filter(|t| !(cond && t.t == 0x12) && t.t != 0x10).collect();
            self.checked += 1;
            *self.coverage.entry(format!("{:?} {}", r.system, b.id)).or_default() += 1;
            *self.coverage.entry(format!("touches {:?}", r.system)).or_default() += r.got.len();
            if missing.is_empty() && extra.is_empty() {
                self.same += 1;
            } else if near(&r.want, &r.got) {
                self.near += 1;
            } else {
                self.differ += 1;
                if shown < show {
                    shown += 1;
                    let rel = |v: &[&Touch]| v.iter().map(|t| format!("+{} {:?} t{:#x}", t.count - b.count, t.to, t.t)).collect::<Vec<_>>().join(" ");
                    println!("{}: spell {} ({:?}) by {}: the game's only [{}], ours only [{}]", b.at, b.id, r.system, b.by, rel(&missing), rel(&extra));
                }
            }
        }
    }

    pub fn print(&self) {
        if self.checked == 0 {
            return;
        }
        println!(
            "spells: checked {}: {} same, {} within 3 frames (the game's rand()), {} different; {} cut off by the record's end",
            self.checked, self.same, self.near, self.differ, self.cut
        );
        for (k, n) in &self.coverage {
            println!("    {k}: {n}");
        }
    }
}

/// The same touches, each kind on each one within 3 frames of the game's (and as many, give or
/// take 3 frames of holding).
fn near(want: &BTreeSet<Touch>, got: &BTreeSet<Touch>) -> bool {
    let group = |s: &BTreeSet<Touch>| {
        let mut m: BTreeMap<((u8, u32), i32), Vec<u32>> = BTreeMap::new();
        for t in s {
            m.entry((t.to, t.t)).or_default().push(t.count);
        }
        m
    };
    let (w, g) = (group(want), group(got));
    w.keys().eq(g.keys())
        && w.iter().all(|(k, a)| {
            let b = &g[k];
            let close = |x: u32, y: u32| x.abs_diff(y) <= 3;
            if k.1 == 5 {
                close(a[0], b[0]) && close(*a.last().unwrap(), *b.last().unwrap())
            } else {
                a.len() == b.len() && a.iter().zip(b).all(|(x, y)| close(*x, *y))
            }
        })
}
