//! "think" records (docs/mmo-server.md, milestone 4e): one enemy's tick as the game ran it
//! (port/game/oracle.cpp, IMOQ_ORACLE_THINK=1), replayed through imoq_world's enemy with the
//! tick's own ccRand draws.
//!
//! Each record is set up from its "in" state; then the tick (routineEnemy .. action) is compared
//! with "mid", the step (moveEnemy: without the field's walls, which the record doesn't hold, so
//! its differences are counted apart) and the animation with "out", and its notes' deeds with
//! "ev". Only the races ported so far are checked (`imoq_world::enemy::PORTED_RACES`).
//!
//! The enemy table and animations come from an unpacked base: IMOQ_MMO_BASE=<dir> (or --base).

use imoq_data::Tables;
use imoq_world::enemy::{Ally, AnimPos, Enemy, Mark, Pc, View};
use imoq_world::motion::{Body, Surroundings};
use imoq_world::rng::Replay;
use serde_json::Value;
use std::collections::{BTreeMap, HashMap};
use std::sync::Arc;

#[derive(Default)]
pub struct ThinkCheck {
    pub tables: Option<Arc<Tables>>,
    anims: HashMap<i32, Arc<imoq_data::anims::KindAnims>>,
    objs: HashMap<String, u32>,
    pub checked: usize,
    pub same: usize,
    pub differ: usize,
    pub step_differ: usize,
    pub skipped: BTreeMap<String, usize>,
    /// Fields that differed, and how often.
    pub fields: BTreeMap<String, usize>,
    pub coverage: BTreeMap<String, usize>,
    shown: usize,
}

fn f(v: &Value, k: &str) -> f32 {
    v[k].as_f64().unwrap_or(f64::NAN) as f32
}

fn i(v: &Value, k: &str) -> i32 {
    v[k].as_i64().unwrap_or(-999) as i32
}

fn v3(v: &Value, k: &str) -> [f32; 3] {
    let a = &v[k];
    [0, 1, 2].map(|j| a[j].as_f64().unwrap_or(f64::NAN) as f32)
}

/// A float the same as the game's, or as near as the platforms' maths allow.
fn close(a: f32, b: f32) -> bool {
    a == b || (a - b).abs() <= 1e-3 * (1.0 + b.abs()) || (a.is_nan() && b.is_nan())
}

impl ThinkCheck {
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

    fn skip(&mut self, why: &str) {
        *self.skipped.entry(why.to_string()).or_default() += 1;
    }

    pub fn record(&mut self, at: &str, v: &Value, show: usize) {
        let Some(tables) = self.tables.clone() else {
            self.skip("no base (IMOQ_MMO_BASE)");
            return;
        };
        let kind = i(v, "kind");
        // (IMOQ_ORACLE_ANY_RACE=1: every race, the unported as if race 1's: a check of the shared parts)
        // (IMOQ_ORACLE_RACES=2,3: only those races, ported or not)
        let race = i(v, "race");
        let wanted = match std::env::var("IMOQ_ORACLE_RACES") {
            Ok(l) => l.split(',').any(|r| r.trim().parse() == Ok(race)),
            Err(_) => imoq_world::enemy::PORTED_RACES.contains(&race) || std::env::var_os("IMOQ_ORACLE_ANY_RACE").is_some(),
        };
        if !wanted {
            self.skip("a race not ported yet");
            return;
        }
        let Some(table) = tables.enemy(kind).cloned() else {
            self.skip("kind not in the tables");
            return;
        };
        let inn = &v["in"];
        let aff = &inn["aff"];
        let (aff_on, aff_ty) = (aff[0].as_i64().unwrap_or(0) != 0, aff[1].as_i64().unwrap_or(0));
        let cond = &inn["cond"];
        // (before 4g's records: only hits and no conditions)
        let has_ct = inn["ct"].is_array();
        if !has_ct && aff_on && aff_ty != 1 && aff_ty != 0 {
            self.skip("an affect other than a hit (4g)");
            return;
        }
        if !has_ct && (0..5).any(|j| cond[j].as_i64().unwrap_or(0) != 0 && j != 2) {
            self.skip("a condition (4g)");
            return;
        }
        if i(inn, "dead") != 0 && i(inn, "act") < 8 {
            self.skip("drained");
            return;
        }

        // the zone as it saw it
        let pcs: Vec<Pc> = v["pcs"]
            .as_array()
            .map(|a| {
                a.iter()
                    .enumerate()
                    .map(|(j, p)| Pc {
                        id: j as u32 + 1,
                        pos: [0, 1, 2].map(|k| p[k].as_f64().unwrap_or(0.0) as f32),
                        dead: p[3].as_i64().unwrap_or(0) != 0,
                        hp: p[4].as_i64().unwrap_or(0) as i32,
                        level: p[5].as_i64().unwrap_or(0) as i32,
                        width: p[6].as_f64().unwrap_or(0.0) as f32,
                        tolerance: p[7].as_i64().unwrap_or(0) as i32,
                        has: p[9].as_u64().unwrap_or(0) as u8,
                        body: p[10].as_i64().unwrap_or(0) as i32,
                        spirit: p[11].as_i64().unwrap_or(0) as i32,
                    })
                    .collect()
            })
            .unwrap_or_default();
        if v["pcs"].as_array().is_some_and(|a| a.iter().any(|p| p[8].as_i64().unwrap_or(0) != 0)) {
            self.skip("a ccs2 player");
            return;
        }
        let me = self.obj(v["obj"].as_str().unwrap_or(""));
        let mut allies = Vec::new();
        for e in v["enes"].as_array().cloned().unwrap_or_default() {
            let id = self.obj(e[0].as_str().unwrap_or(""));
            allies.push(Ally {
                id,
                pos: [1, 2, 3].map(|k| e[k].as_f64().unwrap_or(0.0) as f32),
                dead: e[4].as_i64().unwrap_or(0) as i32,
                life_rate: e[5].as_f64().unwrap_or(1.0) as f32,
                width: e[6].as_f64().unwrap_or(0.0) as f32,
                has: e[7].as_u64().unwrap_or(0) as u8,
            });
        }
        let view = View { pcs: &pcs, allies: &allies, active: i(v, "active"), frame: v["count"].as_u64().unwrap_or(1) as u32 };

        // the enemy as it stood
        let anims = self.anims.entry(kind).or_insert_with(|| Arc::new(tables.enemy_anims(kind))).clone();
        let mut e = Enemy::new(me, kind, table, &tables, anims, v3(inn, "pos"), 0.0, 0, &mut Replay::default());
        if e.race_id != i(v, "rid") {
            self.skip("its race id differs from the tables'");
            return;
        }
        e.home = v3(inn, "home");
        e.hp = i(inn, "hp");
        e.max_hp = i(inn, "mhp");
        e.sp = i(inn, "sp");
        e.act = i(inn, "act");
        e.act_cnt = i(inn, "cnt");
        e.atk_num = i(inn, "atk");
        e.atk_cnt = i(inn, "acnt");
        e.atk_delay = i(inn, "dly");
        e.damage_cnt = i(inn, "dc");
        e.hit_cnt = i(inn, "hc");
        e.target_flag = i(inn, "tf") != 0;
        let tp = i(inn, "tp");
        e.target_ptr = if has_ct { self.mark(&inn["tg"]) } else { (tp >= 0).then_some(Mark::Player(tp as u32 + 1)) };
        e.target_dist = f(inn, "td");
        e.target_dirc = f(inn, "tdir");
        e.base_dist = f(inn, "bd");
        e.base_dirc = f(inn, "bdir");
        e.crisis_rate = f(inn, "cr");
        e.life_rate = f(inn, "lr");
        e.max_spd = f(inn, "ms");
        // (hitSpd: recorded since "hs"; before, as the tick's maxSpd shows it)
        e.hit_spd = if inn["hs"].is_number() { f(inn, "hs") } else { f(&v["mid"], "ms") / e.table.think.max_spd };
        e.speed = f(inn, "spd");
        e.mdirc = f(inn, "md");
        e.dirc = f(inn, "dir");
        e.action_flag = i(inn, "af") != 0;
        e.opt_flag0 = i(inn, "o0");
        e.opt_flag1 = i(inn, "o1");
        e.ene_rand = i(inn, "er");
        e.anm_num = i(inn, "an");
        e.anm_num_old = i(inn, "ano");
        e.anm_flag = i(inn, "anf") != 0;
        e.move_flag = i(inn, "mf");
        e.anim_pos = AnimPos { now: i(inn, "fn") as u32, cnt: i(inn, "fc") as u32 };
        e.skill_id = i(inn, "sid");
        e.skill_target = self.mark(&inn["st"]);
        e.skill = e.skills.iter().find(|l| l.atk_id as i32 == e.atk_num).map(|l| l.param.clone());
        e.affect = (aff_on && aff_ty != 0).then(|| (aff_ty as i32, aff[2].as_i64().unwrap_or(0) as i32));
        e.dead = i(inn, "dead");
        e.ct.hold = cond[2].as_i64().unwrap_or(0) as i16;
        if has_ct {
            e.ct = cond_state(inn);
            e.mad_flag = i(inn, "mad") != 0;
            e.pp = inn["pp"][0].as_i64().unwrap_or(0) as i32;
            e.pp_count = inn["pp"][1].as_i64().unwrap_or(0) as i32;
        }
        // (race state: recorded since "zo")
        let has_race = inn["zo"].is_number();
        if has_race {
            if i(inn, "et") != e.ene_type {
                self.skip("its model type differs from the port's");
                return;
            }
            e.zoffs = f(inn, "zo");
            e.rad_cnt = f(inn, "rc");
            e.set_race_state(&floats(&inn["rx"]));
        }

        let act_in = e.act;
        let draws: Vec<i32> = v["r"].as_array().map(|a| a.iter().map(|d| d.as_i64().unwrap_or(0) as i32).collect()).unwrap_or_default();
        let cond: Vec<bool> = v["cs"].as_array().map(|a| a.iter().map(|d| d.as_i64().unwrap_or(1) != 0).collect()).unwrap_or_default();
        let mut rng = Replay { draws: draws.clone(), cond, ..Default::default() };
        e.tick(&view, &mut rng);

        let mut diffs: Vec<String> = Vec::new();
        let mid = &v["mid"];
        self.compare("mid", &e, mid, &mut diffs);
        if rng.next != draws.len() || rng.overrun > 0 {
            diffs.push(format!("draws {} (game {})", rng.next + rng.overrun, draws.len()));
            *self.fields.entry("draws".into()).or_default() += 1;
        }

        // the step, without the field's walls
        let out = &v["out"];
        let mut bodies: Vec<Body> = allies.iter().filter(|a| a.dead == 0).map(|a| Body { enemy: a.id, pos: a.pos, radius: a.width, ty: 0x20 }).collect();
        bodies.extend(pcs.iter().filter(|p| !p.dead).map(|p| Body { enemy: 0, pos: p.pos, radius: p.width, ty: 7 }));
        let after: Vec<i32> = v["ra"].as_array().map(|a| a.iter().map(|d| d.as_i64().unwrap_or(0) as i32).collect()).unwrap_or_default();
        e.step_move(&Surroundings { terrain: None, bodies: &bodies }, &mut Replay { draws: after, ..Default::default() });
        let opos = v3(out, "pos");
        // (optFlag1: drawn by a step that met nothing)
        let step_off = (0..2).any(|k| !close(e.pos[k], opos[k])) || !close(e.mdirc, f(out, "md")) || !close(e.speed, f(out, "spd")) || e.opt_flag1 != i(out, "o1");
        if step_off {
            self.step_differ += 1;
        }
        // (from the game's step on, so its walls don't hide what the animation does)
        e.pos = opos;
        e.mdirc = f(out, "md");
        e.speed = f(out, "spd");
        e.hit_cnt = i(out, "hc");
        e.opt_flag1 = i(out, "o1");

        let deeds = e.animate(&view);
        self.compare("out", &e, out, &mut diffs);
        let want: Vec<(i64, Option<Mark>)> = v["ev"]
            .as_array()
            .cloned()
            .unwrap_or_default()
            .iter()
            .filter(|x| x[0].as_i64() != Some(3))
            .map(|x| (x[0].as_i64().unwrap_or(0), self.mark(&x[1])))
            .collect();
        let got: Vec<(i64, Option<Mark>)> = deeds
            .iter()
            .map(|d| match d {
                imoq_world::enemy::Deed::Hit { target, .. } => (1, Some(*target)),
                imoq_world::enemy::Deed::Cast { target, .. } => (2, Some(*target)),
            })
            .collect();
        if got != want {
            diffs.push(format!("deeds {got:?} (game {want:?})"));
            *self.fields.entry("deeds".into()).or_default() += 1;
        }

        self.checked += 1;
        *self.coverage.entry(format!("kind {kind}, act {act_in} -> {}", e.act)).or_default() += 1;
        for (n, what) in [(want.iter().filter(|w| w.0 == 1).count(), "hits"), (want.iter().filter(|w| w.0 == 2).count(), "casts"), (usize::from(!draws.is_empty()), "ticks with draws")] {
            if n > 0 {
                *self.coverage.entry(what.into()).or_default() += n;
            }
        }
        if diffs.is_empty() {
            self.same += 1;
        } else {
            self.differ += 1;
            if self.shown < show {
                self.shown += 1;
                println!("{at}: kind {kind} act {act_in}: {}", diffs.join(", "));
            }
        }
    }

    fn compare(&mut self, stage: &str, e: &Enemy, w: &Value, diffs: &mut Vec<String>) {
        let ints = [
            ("act", e.act, i(w, "act")),
            ("cnt", e.act_cnt, i(w, "cnt")),
            ("atk", e.atk_num, i(w, "atk")),
            ("acnt", e.atk_cnt, i(w, "acnt")),
            ("dly", e.atk_delay, i(w, "dly")),
            ("dc", e.damage_cnt, i(w, "dc")),
            ("tf", e.target_flag as i32, i(w, "tf")),
            ("tp", if w["tg"].is_null() || !w["tg"].is_array() { e.target_ptr.map_or(-1, |p| match p { Mark::Player(p) => p as i32 - 1, Mark::Enemy(_) => -2 }) } else { i(w, "tp") }, i(w, "tp")),
            ("hp", e.hp, i(w, "hp")),
            ("af", e.action_flag as i32, i(w, "af")),
            ("o0", e.opt_flag0, i(w, "o0")),
            ("an", e.anm_num, i(w, "an")),
            ("mf", e.move_flag, i(w, "mf")),
            ("sid", e.skill_id, i(w, "sid")),
            ("sp", e.sp, i(w, "sp")),
            ("dead", e.dead, i(w, "dead")),
        ];
        for (name, ours, theirs) in ints {
            // (targetPtr stays set when the flag drops: only compared while it's on)
            if name == "tp" && i(w, "tf") == 0 {
                continue;
            }
            if ours != theirs {
                diffs.push(format!("{stage}.{name} {ours} (game {theirs})"));
                *self.fields.entry(format!("{stage}.{name}")).or_default() += 1;
            }
        }
        if w["ct"].is_array() {
            let ours = e.target_ptr.filter(|_| e.target_flag);
            let theirs = if i(w, "tf") != 0 { self.mark(&w["tg"]) } else { None };
            if ours != theirs {
                diffs.push(format!("{stage}.tg {ours:?} (game {theirs:?})"));
                *self.fields.entry(format!("{stage}.tg")).or_default() += 1;
            }
            let (ours, theirs) = (e.ct, cond_state(w));
            if ours != theirs || e.mad_flag != (i(w, "mad") != 0) || (e.pp, e.pp_count) != (w["pp"][0].as_i64().unwrap_or(0) as i32, w["pp"][1].as_i64().unwrap_or(0) as i32) {
                diffs.push(format!("{stage}.ct {ours:?} mad {} pp {} {} (game {theirs:?} {})", e.mad_flag, e.pp, e.pp_count, w["mad"]));
                *self.fields.entry(format!("{stage}.ct")).or_default() += 1;
            }
        }
        let mut floats = vec![("td", e.target_dist, f(w, "td")), ("tdir", e.target_dirc, f(w, "tdir")), ("bd", e.base_dist, f(w, "bd")), ("cr", e.crisis_rate, f(w, "cr")), ("lr", e.life_rate, f(w, "lr")), ("dir", e.dirc, f(w, "dir"))];
        if stage == "mid" {
            floats.push(("spd", e.speed, f(w, "spd")));
            floats.push(("md", e.mdirc, f(w, "md")));
        }
        if w["zo"].is_number() {
            floats.push(("zo", e.zoffs, f(w, "zo")));
            floats.push(("rc", e.rad_cnt, f(w, "rc")));
            let (ours, theirs) = (e.race_state(), self::floats(&w["rx"]));
            // (only what the port keeps: race L's is its look)
            if !ours.is_empty() && (ours.len() != theirs.len() || ours.iter().zip(&theirs).any(|(a, b)| !close(*a, *b))) {
                diffs.push(format!("{stage}.rx {ours:?} (game {theirs:?})"));
                *self.fields.entry(format!("{stage}.rx")).or_default() += 1;
            }
        }
        for (name, ours, theirs) in floats {
            let wrapped = (name == "tdir" || name == "dir" || name == "md") && close((ours - theirs).abs(), std::f32::consts::TAU);
            if !close(ours, theirs) && !wrapped {
                diffs.push(format!("{stage}.{name} {ours} (game {theirs})"));
                *self.fields.entry(format!("{stage}.{name}")).or_default() += 1;
            }
        }
        if stage == "out" {
            let (fnow, fc, anf) = (i(w, "fn") as u32, i(w, "fc") as u32, i(w, "anf") != 0);
            if e.anim_pos.now != fnow || e.anim_pos.cnt != fc || e.anm_flag != anf {
                diffs.push(format!("out.anim {}+{} {} (game {fnow}+{fc} {anf})", e.anim_pos.now, e.anim_pos.cnt, e.anm_flag));
                *self.fields.entry("out.anim".into()).or_default() += 1;
            }
        }
        let st = match &w["st"] {
            Value::Array(a) if a.first().and_then(|x| x.as_str()) == Some("p") => a.get(1).and_then(|x| x.as_i64()).map(|n| Mark::Player(n as u32 + 1)),
            Value::Array(a) => a.get(1).and_then(|x| x.as_str()).and_then(|s| self.objs.get(s).copied()).map(Mark::Enemy),
            _ => None,
        };
        if e.skill_target != st && !(st.is_none() && w["st"].is_array()) {
            diffs.push(format!("{stage}.st {:?} (game {st:?})", e.skill_target));
            *self.fields.entry(format!("{stage}.st")).or_default() += 1;
        }
    }

    pub fn print(&self) {
        if self.checked == 0 && self.skipped.is_empty() {
            return;
        }
        println!();
        println!(
            "think: checked {}: {} same, {} different; {} steps off (no walls in the record)",
            self.checked, self.same, self.differ, self.step_differ
        );
        for (k, n) in &self.skipped {
            println!("  skipped, {k}: {n}");
        }
        if !self.fields.is_empty() {
            println!("  differing fields:");
            for (k, n) in &self.fields {
                println!("    {k}: {n}");
            }
        }
        println!("  covered:");
        for (k, n) in &self.coverage {
            println!("    {k}: {n}");
        }
    }
}

/// A record's list of numbers.
fn floats(v: &Value) -> Vec<f32> {
    v.as_array().map(|a| a.iter().map(|x| x.as_f64().unwrap_or(0.0) as f32).collect()).unwrap_or_default()
}

/// A record's `ct`, `tmp` and `tim` (4g): the enemy's condition timers and raised or lowered stats.
fn cond_state(w: &Value) -> imoq_world::cond::State {
    let c = &w["ct"];
    let n = |k: usize| c[k].as_i64().unwrap_or(0) as i16;
    imoq_world::cond::State {
        hold: n(0),
        regene_sp: n(1),
        curse: n(2),
        sleep: n(3),
        confusion: n(4),
        charm: n(5),
        regene_hp: n(6),
        poison: n(7),
        paralysis: n(8),
        speed: n(9),
        speed_value: c[10].as_f64().unwrap_or(1.0) as f32,
        temp: element(&w["tmp"]),
        time: element(&w["tim"]),
    }
}

/// `ccCharParamElement` as its 16 shorts.
fn element(v: &Value) -> imoq_data::Element {
    let n = |k: usize| v[k].as_i64().unwrap_or(0) as i32;
    let mut e = imoq_data::Element::default();
    let b = &mut e.battle_ability;
    (b.p_atk, b.p_def, b.p_hit, b.p_eva, b.m_atk, b.m_def, b.m_hit, b.m_eva) = (n(0), n(1), n(2), n(3), n(4), n(5), n(6), n(7));
    let a = &mut e.attribute;
    (a.soil, a.water, a.fire, a.wind, a.thunder, a.dark) = (n(8), n(9), n(10), n(11), n(12), n(13));
    (e.tolerance.spirit, e.tolerance.body) = (n(14), n(15));
    e
}
