//! Corbenik (boss 7, boss08.cpp `ccBoss08` and boss08_b.cpp `ccBoss08_b`: Vol. 4's group 313,
//! event 15). One thread runs two stages: the first (`ccBoss08`, boss table 7) and, once it has
//! died and its scene has played, the second (`ccBoss08_b`, table 8) where the first stood's
//! player is. Neither has a protection gauge: no Data Drain here. Its last stage (boss08_c.cpp,
//! event 19) is boss_corbenik_c.rs.
//!
//! The first stage shoots seeds (`ccBoss08Seed`, table 44: the boss's parts, `BOSS + 1 + n`):
//! each flies up and out, bounces to a stop, counts 150 ticks down (held while the boss pauses
//! them) and bursts (boss skill 31 about it), setting off the seeds near it; a player can break
//! one first (250 HP). Also its magic (252), its waves (three jumps, boss skill 27 at each
//! landing) and escape. Hits take its HP straight (no cheat).
//!
//! The second stage: its wave (28), body press (its body's pieces fly through the target, boss
//! skill 29 each), star dust (30), magic (0xF4), the 0x9D spell on everyone, escape, and its root
//! drain (boss skill 57 on the nearest player, drawing HP and SP, eleven times). At a fifth of
//! its HP it raises a barrier (table 48's defences) whose life is its HP left: below 4000 the
//! barrier cracks (scene 94, everyone's game plays it) and 3630 ticks later it dies anyway; at 0
//! it dies.

use super::{dist, hint, ticks, Aim, Boss, Deed, Pc};
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use imoq_data::anims::KindAnims;
use std::f32::consts::{FRAC_PI_2, PI, TAU};
use std::sync::Arc;

/// `boss08ActNormalTbl`.
pub(super) static NORMAL_A: [i32; 15] = [2, 60, 3, 15, 8, 2, 150, 14, 2, 150, 1, 15, 8, 3, -1];
/// `boss08BNormalActTbl`.
pub(super) static NORMAL_B: [i32; 21] = [2, 60, 4, 1, 2, 90, 17, 2, 120, 16, 3, 18, 2, 150, 4, 1, 3, 14, 2, 150, -1];
/// `boss08BSuperActTbl`.
pub(super) static SUPER_B: [i32; 18] = [2, 60, 4, 1, 2, 90, 17, 3, 18, 2, 150, 4, 1, 3, 15, 2, 150, -1];

/// The second stage's animations (`boss08bAnmTbl`, and its root drain's past it).
pub const B_ANIMS: [(usize, &str); 6] = [(0, "ANM_ex8nut2"), (2, "ANM_ex8bdmg0"), (3, "ANM_ex8act3"), (25, "ANM_ex8natc0"), (26, "ANM_ex8nnut0"), (27, "ANM_ex8nend0")];
const ROOT_ATC: usize = 25;
const ROOT_NUT: usize = 26;
const ROOT_END: usize = 27;

pub const SEED_TABLE: i32 = 44;
const STAGE_B_TABLE: i32 = 8;
const BARRIER_TABLE: i32 = 48;
pub(super) const SEEDS: usize = 8;
/// Its last stage's Seekers (`m_killerEyeTbl`).
pub const KILLERS: usize = 3;

/// A seed's launch, told to the copies (`Leaf { n, what }`): the order in the low 4 bits, its
/// rise (`r[1]`, in thousandths) and its way round (`r[2] + pi`, in thousandths) above.
pub mod seed_order {
    pub const LAUNCH: i32 = 3;
    pub const BURST: i32 = 5;
    pub const DEAD: i32 = 14;
}

#[derive(Clone, Debug, Default)]
pub(super) struct Seed {
    live: bool,
    /// 3 flying, 4 counting down, 5 bursting, 14 broken (fading).
    act: u8,
    pub(super) pos: [f32; 3],
    vel: [f32; 3],
    pub(super) hp: i32,
    exp_count: i32,
    exploded: bool,
    range_out: bool,
    fade: i32,
    proc: u8,
    count: i32,
}

#[derive(Clone, Debug, Default)]
pub(super) struct Corbenik {
    /// 0 the first stage, 1 the second, 2 the last (boss_corbenik_c.rs).
    pub(super) stage: u8,
    pub(super) seeds: [Seed; SEEDS],
    seed_hp: i32,
    burst_range: f32,
    pause: bool,
    jump: ([f32; 3], [f32; 3], [f32; 3], f32),
    anims_b: Option<Arc<KindAnims>>,
    hp_b: i32,
    barrier: bool,
    reserve_barrier: bool,
    life: i32,
    weak: bool,
    timer: i32,
    time_up: bool,
    /// The body press's pieces: the tick each crosses its target, and whether it has.
    pieces: Vec<(i32, bool)>,
    press_tick: i32,
    told_shown: Option<bool>,
    told_target: Option<Option<crate::PlayerId>>,
    act_pos: [f32; 3],
    act_dirc: f32,
    /// Its waves' hits to come (the first stage's jumps): ticks left and where.
    wave_hits: Vec<(i32, [f32; 3])>,
    /// The last stage's animations, HP and Seekers' HP; its state once there.
    pub(super) anims_c: Option<Arc<KindAnims>>,
    pub(super) hp_c: i32,
    pub(super) killer_hp: [i32; KILLERS],
    pub(super) c: Option<super::corbenik_c::StageC>,
}

fn wrap(mut a: f32) -> f32 {
    if a > PI {
        a -= TAU;
    } else if a < -PI {
        a += TAU;
    }
    a
}

/// `GetOffsetPos(out, p, d, l, h)`: `l` along way `d` from `p` (the game's `RotZ(-pi/2)`, `RotZ(d)`).
fn offset_pos(p: [f32; 3], d: f32, l: f32) -> [f32; 3] {
    [p[0] + l * d.sin(), p[1] - l * d.cos(), p[2]]
}

impl Boss {
    fn cor(&mut self) -> &mut Corbenik {
        self.corbenik.as_mut().expect("Corbenik's state")
    }

    fn cor_ref(&self) -> &Corbenik {
        self.corbenik.as_ref().expect("Corbenik's state")
    }

    /// Its second stage's animations and HP, its seeds' HP and their burst's reach (boss skill
    /// 31's `targetRange`).
    /// The last stage's animations, HP (table 9) and Seekers' HP (tables 45-47).
    #[allow(clippy::too_many_arguments)]
    pub fn corbenik_init(&mut self, anims_b: Arc<KindAnims>, hp_b: i32, seed_hp: i32, burst_range: f32, anims_c: Arc<KindAnims>, hp_c: i32, killer_hp: [i32; KILLERS]) {
        if let Some(c) = self.corbenik.as_mut() {
            c.anims_b = Some(anims_b);
            c.hp_b = hp_b;
            c.seed_hp = seed_hp;
            c.burst_range = burst_range;
            c.anims_c = Some(anims_c);
            c.hp_c = hp_c;
            c.killer_hp = killer_hp;
        }
    }

    pub(super) fn corbenik_table_code(&self) -> i32 {
        let c = self.cor_ref();
        match (c.stage, c.barrier) {
            (0, _) => self.code,
            (2, _) => super::corbenik_c::C_TABLE,
            (_, true) => BARRIER_TABLE,
            _ => STAGE_B_TABLE,
        }
    }

    /// Whether it is in its second stage (`hint::STAGE`).
    pub fn corbenik_stage(&self) -> u8 {
        self.corbenik.as_ref().map_or(0, |c| c.stage)
    }

    /// `SetPatternMode`.
    pub(super) fn corbenik_table(&mut self, mode: i32, pcs: &[Pc]) {
        if self.cor_ref().stage == 2 {
            return self.corbenik_c_table(mode, pcs);
        }
        self.pat = match (self.cor_ref().stage, mode) {
            (0, _) => &NORMAL_A,
            (_, 0) => &NORMAL_B,
            _ => &SUPER_B,
        };
        self.pat_mode = mode;
        let t = self.pat;
        self.pat_index = self.exec_pattern_index(t, 0, pcs);
    }

    /// `ccBoss08::ExecPatternIndex`, `ccBoss08_b::ExecPatternIndex`.
    pub(super) fn corbenik_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
        let mut index = start;
        let mut pattern = tbl[index];
        index += 1;
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        if pattern == -1 {
            pattern = tbl[0];
            index = 1;
        }
        self.pat_num = pattern;
        if self.cor_ref().stage == 2 {
            return self.corbenik_c_pattern(tbl, start, pcs);
        }
        if self.cor_ref().stage == 0 {
            match pattern {
                15 => {
                    index += 1; // (SetEntrySeedNum: unused)
                    self.change_action(21, 3, true);
                }
                14 => {
                    self.cor().pause = true;
                    self.change_action(20, 3, true);
                }
                1 => self.change_action(6, 3, true),
                _ => return self.base_pattern(tbl, start, pcs),
            }
        } else {
            match pattern {
                19 => self.change_action(23, 3, true),
                18 => self.change_action(22, 3, true),
                17 => self.change_action(21, 3, true),
                15 => self.change_action(5, 3, true),
                16 => self.change_action(4, 3, true),
                14 => self.change_action(6, 3, true),
                1 => self.change_action(3, 3, true),
                _ => return self.base_pattern(tbl, start, pcs),
            }
        }
        index
    }

    /// `ccBoss08::ChangeNextPattern` (the seeds go on counting), `ccBoss08_b::ChangeNextPattern`
    /// (its barrier first, when due; its death when the cracked barrier's time is up).
    pub(super) fn corbenik_next(&mut self, pcs: &[Pc]) -> bool {
        let c = self.cor();
        if c.stage == 2 {
            return false;
        }
        if c.stage == 0 {
            c.pause = false;
            return false;
        }
        if c.reserve_barrier && !c.barrier {
            c.reserve_barrier = false;
            self.exec_pattern(19, 0, pcs);
            return true;
        }
        if c.barrier && c.time_up {
            c.time_up = false;
            self.change_action(14, 2, true);
            return true;
        }
        false
    }

    /// One tick of its `Think` (and the seeds', `Slave`).
    pub(super) fn corbenik_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        if self.cor_ref().stage == 2 {
            return self.corbenik_c_tick(pcs, rng);
        }
        if self.cor_ref().stage == 0 {
            match self.act {
                0 => self.think_neutral_plain(pcs),
                1 | 2 => self.change_action(0, 0, false),
                6 => self.cor_wave_jumps(pcs),
                14 => self.cor_die_a(pcs),
                20 => self.cor_magic(pcs, 252, 60, 160),
                16 => self.cor_escape(pcs, 20.0, 90),
                21 => self.cor_shoot(rng, pcs),
                _ => self.change_action(0, 1, true),
            }
            self.cor_seeds(pcs);
            let mut due = vec![];
            self.cor().wave_hits.retain_mut(|w| {
                w.0 -= 1;
                if w.0 <= 0 {
                    due.push(w.1);
                }
                w.0 > 0
            });
            for at in due {
                self.deeds.push(Deed::Damage { skill: 27, aim: Aim::At(at), atk: None, drain: [0, 0] });
            }
        } else {
            // (Main: the cracked barrier's time)
            let act = self.act;
            let c = self.cor();
            if act != 14 && c.barrier && !c.time_up && c.weak {
                c.timer -= 1;
                if c.timer < 0 {
                    c.time_up = true;
                }
            }
            match self.act {
                0 => self.think_neutral(pcs),
                1 | 2 => self.change_action(0, 1, false),
                3 => self.cor_wave_b(pcs),
                4 => self.cor_press(pcs),
                5 => self.cor_star_dust(pcs),
                6 => self.cor_magic(pcs, 0xF4, 15, 150),
                14 => self.cor_die_b(),
                16 => self.cor_escape(pcs, 30.0, 300),
                21 => self.cor_sybly(pcs),
                22 => self.cor_root_drain(pcs),
                23 => self.cor_setup_barrier(pcs),
                24 => self.cor_crack(pcs),
                _ => self.change_action(0, 1, true),
            }
        }
    }

    /// After its move: its target and whether it is a target, told to the copies; holds go
    /// (its `Main`).
    pub(super) fn corbenik_after(&mut self) {
        let target = self.target;
        if self.cor().told_target != Some(target) {
            self.cor().told_target = Some(target);
            self.deeds.push(Deed::Hint { kind: hint::TARGET, a: target.map_or(-1, |p| p as i32) });
        }
        let shown = !self.erased;
        if self.cor().told_shown != Some(shown) {
            self.cor().told_shown = Some(shown);
            self.deeds.push(Deed::Hint { kind: hint::SHOWN, a: shown as i32 });
        }
        if self.cor_ref().stage == 2 {
            self.corbenik_c_after();
        }
    }

    /// `ccBoss08::Affect`, `ccBoss08_b::Affect` 1, 3.
    pub(super) fn corbenik_struck(&mut self, t: i32, dmg: i32, pcs: &[Pc], parity: bool) {
        if self.cor_ref().stage == 2 {
            return self.corbenik_c_struck(t, dmg, pcs, parity);
        }
        if self.forbid == 2 || self.lock || dmg < 0 {
            return;
        }
        if self.cor_ref().stage == 0 {
            if self.party_annihilated(pcs) {
                return;
            }
            self.hp = (self.hp - dmg).max(0);
            if self.hp == 0 {
                self.cor().pause = true;
                for n in 0..SEEDS {
                    if self.cor_ref().seeds[n].live {
                        self.seed_break(n);
                    }
                }
                self.move_spd = 0.0;
                self.move_vec = [0.0; 3];
                self.change_action(14, 2, true);
            } else if t == 1 {
                self.change_action(if parity { 1 } else { 2 }, 0, true);
            }
            return;
        }
        if self.cor_ref().barrier {
            let c = self.cor();
            c.life -= dmg;
            if c.life <= 0 {
                c.timer = -1;
                self.change_action(14, 2, true);
                return;
            }
            if c.life < 4000 && !c.weak {
                c.weak = true;
                c.timer = 3630;
                self.change_action(24, 3, true);
            }
            return;
        }
        // (its HP is the game's signed short: a hit past 0 leaves it below, and later hits wrap it
        // round to the top again, so a 9999 hit from just over a fifth still finds its barrier)
        let hp = (self.hp - dmg) as i16 as i32;
        if hp > 0 {
            if self.pat_mode == 0 && hp <= self.max_hp / 2 {
                self.corbenik_table(1, pcs);
            }
            if hp <= self.max_hp / 5 && !self.cor_ref().barrier {
                let before = self.hp;
                let c = self.cor();
                c.reserve_barrier = true;
                c.life = before; // (m_lifeCounter = HP: before this hit)
            }
        }
        self.hp = hp;
    }

    // ---- the first stage ----

    /// Neutral without turning (the first stage's `OnThinkNeutral`).
    fn think_neutral_plain(&mut self, pcs: &[Pc]) {
        let yaw = self.yaw;
        self.think_neutral(pcs);
        if self.act == 0 {
            self.yaw = yaw;
        }
    }

    /// `OnThinkSeed`: from frame 50 a seed every other tick until its animation ends.
    fn cor_shoot(&mut self, rng: &mut impl CcRand, pcs: &[Pc]) {
        if self.frame_now() < 50 {
            return;
        }
        let count = self.count;
        self.count += 1;
        if count & 1 == 1 {
            self.shoot_seed(rng);
            self.proc += 1;
        }
        if self.proc >= 3 && self.anm_status {
            self.change_next_pattern(pcs);
        }
    }

    /// `ShotSeed(1)`, `Order(3)`, `LaunchSeed`: the first free seed, from 500 over it, at 60 a
    /// tick, rising about 72 degrees (less up to 18), any way round.
    fn shoot_seed(&mut self, rng: &mut impl CcRand) {
        let Some(n) = self.cor_ref().seeds.iter().position(|s| !s.live) else { return };
        let r1 = 1.256_637_1 - super::innis::rand_f(rng, 0.314_159_27);
        let r2 = super::innis::rand_f(rng, PI);
        let pos = [self.pos[0], self.pos[1], self.pos[2] + 500.0];
        let hp = self.cor_ref().seed_hp;
        let s = &mut self.cor().seeds[n];
        *s = Seed { live: true, act: 3, pos, vel: [60.0 * r1.cos() * r2.cos(), 60.0 * r1.cos() * r2.sin(), 60.0 * r1.sin()], hp, ..Default::default() };
        let q1 = (r1 * 1000.0).round() as i32 & 0x7FF;
        let q2 = ((r2 + PI) * 1000.0).round() as i32 & 0x1FFF;
        self.deeds.push(Deed::Leaf { n: n as i32, what: seed_order::LAUNCH | q1 << 4 | q2 << 15 });
    }

    fn seed_break(&mut self, n: usize) {
        let s = &mut self.cor().seeds[n];
        s.act = 14;
        s.proc = 0;
        s.fade = 30;
        self.deeds.push(Deed::Leaf { n: n as i32, what: seed_order::DEAD });
    }

    fn seed_burst(&mut self, n: usize) {
        let s = &mut self.cor().seeds[n];
        if s.exploded {
            return;
        }
        s.exploded = true;
        s.act = 5;
        s.proc = 0;
        s.count = 0;
        self.deeds.push(Deed::Leaf { n: n as i32, what: seed_order::BURST });
    }

    /// A seed, if it is a target (counting down), and its HP.
    pub(super) fn seed(&self, n: usize) -> Option<([f32; 3], i32)> {
        let s = self.corbenik.as_ref()?.seeds.get(n)?;
        (s.live && s.act == 4).then_some((s.pos, s.hp))
    }

    /// `ccBoss08Seed::Affect` 1, 3: no cheat, broken at 0.
    pub(super) fn seed_struck(&mut self, n: usize, dmg: i32) -> bool {
        if self.lock || dmg < 0 || self.seed(n).is_none() {
            return false;
        }
        let s = &mut self.cor().seeds[n];
        s.hp -= dmg;
        if s.hp <= 0 {
            s.hp = 0;
            self.seed_break(n);
        }
        true
    }

    /// The seeds' `Main`: their flight (`OnThinkFly`, then `Move`), countdown, burst and fade.
    fn cor_seeds(&mut self, _pcs: &[Pc]) {
        let (center, pause, range) = (self.center, self.cor_ref().pause, self.cor_ref().burst_range);
        let mut bursts = vec![];
        let mut set_off = vec![];
        let mut hits = vec![];
        for n in 0..SEEDS {
            let s = &mut self.corbenik.as_mut().unwrap().seeds[n];
            if !s.live {
                continue;
            }
            match s.act {
                3 => {
                    let mut skip_gravity = false;
                    if !s.range_out && s.vel[2] < -7.0 {
                        if s.pos[2] <= 75.0 {
                            s.pos[2] = 50.0;
                            // (ccHitCheckLM: ground under it, the stage's square)
                            if (s.pos[0] - center[0]).abs() > ticks::CORBENIK_STAGE || (s.pos[1] - center[1]).abs() > ticks::CORBENIK_STAGE {
                                s.range_out = true;
                                skip_gravity = true;
                            } else {
                                s.vel[0] *= 0.8;
                                s.vel[1] *= 0.8;
                                s.vel[2] *= -0.5;
                                for k in 0..2 {
                                    if s.vel[k].abs() < 4.0 {
                                        s.vel[k] = 0.0;
                                    }
                                }
                                if s.vel[2].abs() < 16.0 {
                                    s.vel = [0.0; 3];
                                    s.act = 4;
                                    s.exp_count = 150;
                                    continue;
                                }
                            }
                        }
                    } else if s.range_out {
                        s.fade += 1;
                        if s.fade >= 15 {
                            s.live = false;
                            continue;
                        }
                    }
                    if !skip_gravity {
                        s.vel[2] -= 4.0;
                    }
                    for k in 0..3 {
                        s.pos[k] += s.vel[k];
                    }
                }
                4 => {
                    if !pause {
                        s.exp_count -= 1;
                        if s.exp_count < 0 {
                            bursts.push(n);
                        }
                    }
                }
                5 => match s.proc {
                    0 => {
                        s.count = 0;
                        s.proc = 1;
                    }
                    1 => {
                        s.count += 1;
                        if s.count >= ticks::SEED_FLUSH {
                            set_off.push(n);
                            s.count = 0;
                            s.proc = 2;
                        }
                    }
                    _ => {
                        let c = s.count;
                        s.count += 1;
                        if c == 15 {
                            hits.push(s.pos);
                            s.live = false;
                        }
                    }
                },
                _ => {
                    s.fade -= 1;
                    if s.fade <= 0 {
                        s.live = false;
                    }
                }
            }
        }
        for n in bursts {
            self.seed_burst(n);
        }
        // (SendMessage 0: the seeds within the burst's reach go too)
        for n in set_off {
            let p = self.cor_ref().seeds[n].pos;
            for m in 0..SEEDS {
                let o = &self.cor_ref().seeds[m];
                if m != n && o.live && !o.exploded && dist(p, o.pos) <= range {
                    self.seed_burst(m);
                }
            }
        }
        for at in hits {
            self.deeds.push(Deed::DamageAs { skill: 31, aim: Aim::At(at), table: SEED_TABLE });
        }
    }

    /// `OnThinkWave` (the first stage): 60 ticks, then three jumps (1000 along, 1000 up, 25
    /// ticks each), boss skill 27 where each lands (its wave's frame 8).
    fn cor_wave_jumps(&mut self, pcs: &[Pc]) {
        self.yaw = self.move_dirc;
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.erase_target();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c >= 60 {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, -1, pcs);
                        return;
                    }
                    self.calc_target_info(pcs);
                    self.erase_target();
                    let d = wrap(2.094_395_2 + self.center_dirc);
                    self.move_dirc = d;
                    self.begin_jump(d);
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2..=4 => {
                let c = self.cor();
                c.jump.3 += 0.04;
                if c.jump.3 >= 1.0 {
                    let d = wrap(2.094_395_2 + self.move_dirc);
                    self.move_dirc = d;
                    self.begin_jump(d);
                    let at = self.pos;
                    self.cor().wave_hits.push((ticks::CORBENIK_WAVE_HIT, at));
                    self.proc += 1;
                }
                let (sp, cp, ep, t) = self.cor_ref().jump;
                let u = 1.0 - t;
                let b = [u * u * u, 3.0 * u * u * t, 3.0 * u * t * t, t * t * t];
                for k in 0..3 {
                    self.pos[k] = sp[k] * b[0] + cp[k] * (b[1] + b[2]) + ep[k] * b[3];
                }
            }
            _ => {
                self.entry_target();
                self.change_next_pattern(pcs);
            }
        }
    }

    /// `BeginJump`: 1000 along `d` (as the game's P space: `cos`, `sin`), peaking 1000 up.
    fn begin_jump(&mut self, d: f32) {
        let p = self.pos;
        let ep = [p[0] + 1000.0 * d.cos(), p[1] + 1000.0 * d.sin(), p[2]];
        let cp = [p[0] + 500.0 * d.cos(), p[1] + 500.0 * d.sin(), p[2] + 1000.0];
        self.cor().jump = (p, cp, ep, 0.0);
    }

    /// The first stage's `OnThinkMagic` and the second's: the spell on the target at `at`
    /// ticks, `wait` more, then 15.
    fn cor_magic(&mut self, pcs: &[Pc], id: i32, at: i32, wait: i32) {
        let cnt = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.erase_target();
                self.lock_player();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if cnt == at {
                    self.deeds.push(Deed::Skill { on: self.target, id });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                if cnt == wait {
                    self.count = 0;
                    self.proc = 3;
                }
            }
            3 => {
                if cnt == 15 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                    self.proc = 4;
                }
            }
            _ => {}
        }
    }

    fn cor_escape(&mut self, pcs: &[Pc], spd: f32, len: i32) {
        let cnt = self.count;
        self.count += 1;
        self.move_spd = spd;
        if cnt & 31 == 0 {
            let d = (self.target_dirc - self.center_dirc).abs();
            let mut md = if d < FRAC_PI_2 { self.target_dirc - FRAC_PI_2 } else { FRAC_PI_2 + self.target_dirc };
            if md < -PI {
                md += TAU;
            }
            self.cor().act_dirc = md;
        }
        self.move_dirc = set_dirc(self.move_dirc, self.cor_ref().act_dirc, 0x100);
        if !self.corbenik_valid_area() {
            self.cor().act_dirc = self.center_dirc;
        }
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                if !self.corbenik_valid_area() {
                    self.move_dirc = self.center_dirc;
                }
                self.proc = 1;
            }
            _ => {
                if cnt == len {
                    self.change_next_pattern(pcs);
                    return;
                }
                if self.stop {
                    self.move_spd = 0.0;
                }
            }
        }
        self.yaw = self.move_dirc;
    }

    /// `OnThinkDie` (the first stage): 250 ticks, its scene (stream 106, everyone's game plays
    /// it), then the second stage where the first player is.
    fn cor_die_a(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.erased = true;
                self.lock_player();
                self.yaw = self.center_dirc;
                self.cor().pause = true;
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                self.count += 1;
                if self.count >= 250 {
                    self.effect_left = ticks::CORBENIK_SCENE;
                    self.proc = 2;
                }
            }
            _ => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.cor_stage_b(pcs);
                }
            }
        }
    }

    /// `ccThBoss08b_Main`: the second stage's boss, 500 back from the (first) player, facing
    /// their way, its own table and animations.
    fn cor_stage_b(&mut self, pcs: &[Pc]) {
        self.unlock_player();
        let at = pcs.iter().find(|p| !p.dead).or(pcs.first()).map_or(self.pos, |p| p.pos);
        self.pos = [at[0], at[1] - 500.0, at[2] + 10.0];
        let c = self.cor();
        c.stage = 1;
        c.seeds = Default::default();
        c.pause = false;
        let hp = c.hp_b;
        if let Some(a) = c.anims_b.take() {
            self.anims = a;
        }
        self.max_hp = hp;
        self.hp = hp;
        self.erased = false;
        self.forbid = 0;
        self.set_stop_time(0);
        self.deeds.push(Deed::Hint { kind: hint::STAGE, a: 1 });
        self.change_action(0, 0, true);
        self.corbenik_table(0, pcs);
    }

    // ---- the second stage ----

    /// `OnThinkWave` (the second): from frame 105 its wave; boss skill 28 at frame 110; done with
    /// its own animation and the wave's.
    fn cor_wave_b(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                if self.frame_now() == 1 {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, -1, pcs);
                        return;
                    }
                    self.calc_target_info(pcs);
                    self.set_anim(3);
                    self.wave = Some(crate::enemy::AnimPos::default());
                    self.proc = 1;
                }
            }
            _ => {
                let f = self.frame_now();
                if f >= 105 {
                    if f == 110 && self.count == 0 {
                        self.count = 1;
                        self.deeds.push(Deed::Damage { skill: 28, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                    }
                    let done = self.forward_wave();
                    if done && self.anm_status {
                        self.wave = None;
                        self.change_next_pattern(pcs);
                    }
                }
            }
        }
    }

    /// `OnThinkBodyPress`: to 500 short of the target (toward the middle) at 100 a tick, 45
    /// ticks, 120 more (its pieces round them), then a piece every 8 ticks for 90, each crossing
    /// them 1000 at 133 a tick (boss skill 29 as it reaches them); 15 ticks after the last fades.
    fn cor_press(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                if count == 0 {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, -1, pcs);
                        return;
                    }
                    self.calc_target_info(pcs);
                    self.lock_player();
                    self.erase_target();
                    let d = get_dirc(self.target_pos, self.center);
                    self.cor().act_pos = offset_pos(self.target_pos, d, 500.0);
                    self.count = 0;
                    self.proc = 1;
                }
            }
            1 => {
                self.move_dirc = get_dirc(self.pos, self.cor_ref().act_pos);
                self.move_spd = 100.0;
                if dist(self.pos, self.cor_ref().act_pos) <= 130.0 {
                    self.move_spd = 0.0;
                    self.count = 0;
                    self.proc = 2;
                }
                self.yaw = self.move_dirc;
            }
            2 => {
                self.yaw = self.target_dirc;
                if count == 45 {
                    self.count = 0;
                    self.proc = 3;
                }
            }
            3 => {
                if count >= 120 {
                    self.count = 0;
                    self.proc = 4;
                    let c = self.cor();
                    c.pieces.clear();
                    c.press_tick = 0;
                }
            }
            4 => {
                let c = self.cor();
                c.press_tick += 1;
                let now = c.press_tick;
                if count < 90 && count & 7 == 0 {
                    // (1000 at 133.3 a tick: past its target on the 8th; gone 8 later)
                    c.pieces.push((now + 8, false));
                }
                let mut hits = 0;
                for p in c.pieces.iter_mut().filter(|p| !p.1 && now >= p.0) {
                    p.1 = true;
                    hits += 1;
                }
                let last = c.pieces.iter().map(|p| p.0).max().unwrap_or(0);
                if let Some(t) = self.target.filter(|_| self.alive_target(pcs, self.target)) {
                    for _ in 0..hits {
                        self.deeds.push(Deed::Damage { skill: 29, aim: Aim::Player(t), atk: None, drain: [0, 0] });
                    }
                }
                if count >= 90 && now > last + 8 {
                    self.count = 0;
                    self.proc = 5;
                }
            }
            5 => {
                self.count = 0;
                self.proc = 6;
            }
            _ => {
                if count == 15 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkStarDust`: on the player with the least HP; its effect (`ticks::STAR_DUST`), then
    /// boss skill 30 where they stood, then 30 ticks.
    fn cor_star_dust(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 3, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.lock_player();
                self.erase_target();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.effect_left = ticks::STAR_DUST;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.deeds.push(Deed::Damage { skill: 30, aim: Aim::At(self.target_pos), atk: None, drain: [0, 0] });
                    self.count = 0;
                    self.proc = 3;
                }
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c == 30 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkSybly`: 0x9D on every standing player at 15 ticks; 60 more.
    fn cor_sybly(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.erase_target();
                self.lock_player();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    for p in pcs.iter().filter(|p| !p.dead) {
                        self.deeds.push(Deed::Skill { on: Some(p.id), id: 0x9D });
                    }
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            _ => {
                self.count += 1;
                if self.count == 60 {
                    self.entry_target();
                    self.unlock_player();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkRootDrain`: on the nearest player: to 1500 from them (toward the middle) at 100 a
    /// tick, 60 ticks, its roots (its animations), then boss skill 57 on them every 5 ticks from
    /// 45 to 95 while its effect lasts, drawing HP and SP; its roots fade and it rises.
    fn cor_root_drain(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 1, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.lock_player();
                self.erase_target();
                let d = get_dirc(self.target_pos, self.center);
                self.cor().act_pos = offset_pos(self.target_pos, d, 1500.0);
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                self.move_spd = 100.0;
                self.move_dirc = get_dirc(self.pos, self.cor_ref().act_pos);
                self.yaw = self.move_dirc;
                if dist(self.pos, self.cor_ref().act_pos) <= 120.0 {
                    self.move_spd = 0.0;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                if count >= 60 {
                    self.pos = [self.cor_ref().act_pos[0], self.cor_ref().act_pos[1], self.pos[2]];
                    self.move_spd = 0.0;
                    self.yaw = self.center_dirc;
                    self.count = 0;
                    self.proc = 3;
                }
            }
            3 => {
                self.yaw = self.center_dirc;
                if self.frame_now() == 1 {
                    self.set_anim(ROOT_ATC);
                    self.proc = 4;
                }
            }
            4 => {
                if self.anm_status {
                    self.set_anim(ROOT_NUT);
                    self.count = 0;
                    self.proc = 5;
                }
            }
            5 => {
                if count == 40 {
                    self.count = 0;
                    self.proc = 6;
                }
            }
            6 => {
                // (its root under the target, ANM_ex8natc4, is long over by 90)
                if count == 90 {
                    self.effect_left = ticks::ROOT_DRAIN;
                    self.count = 0;
                    self.proc = 7;
                }
            }
            7 => {
                if self.effect_left > 0 {
                    self.effect_left -= 1;
                    if (45..96).contains(&count) && count % 5 == 0 {
                        if let Some(t) = self.target {
                            self.deeds.push(Deed::Damage { skill: 57, aim: Aim::Player(t), atk: None, drain: [100, 100] });
                        }
                        if self.party_annihilated(pcs) {
                            self.cor_root_finish(pcs);
                            return;
                        }
                    }
                    if self.effect_left == 0 {
                        self.count = 0;
                    }
                } else if count == 75 {
                    // (its roots fade, 30 ticks; then 45)
                    self.count = 0;
                    self.proc = 8;
                }
            }
            _ => {
                if count == 30 {
                    self.set_anim(ROOT_END);
                }
                if count > 30 && self.anm_status {
                    self.cor_root_finish(pcs);
                }
            }
        }
    }

    fn cor_root_finish(&mut self, pcs: &[Pc]) {
        self.unlock_player();
        self.entry_target();
        self.change_next_pattern(pcs);
    }

    /// `OnThinkSetupBarrier`: at 30 ticks its change (`ticks::TRANSFORM`), then its barrier
    /// (table 48's defences); 30 more.
    fn cor_setup_barrier(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                if count == 0 {
                    self.lock_player();
                    self.erase_target();
                }
                if count >= 30 {
                    self.effect_left = ticks::TRANSFORM;
                    self.count = 0;
                    self.proc = 1;
                }
            }
            1 => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.cor().barrier = true;
                    self.deeds.push(Deed::Hint { kind: hint::BARRIER, a: 1 });
                    self.count = 0;
                    self.proc = 2;
                }
            }
            _ => {
                if count >= 30 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkBarrierCrack`: its scene (stream 94, everyone's game plays it).
    fn cor_crack(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                if self.party_annihilated(pcs) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.lock_player();
                self.erase_target();
                self.effect_left = ticks::CRACK_SCENE;
                self.proc = 1;
            }
            _ => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkDie` (the second stage): it leaves (no scene of its own).
    fn cor_die_b(&mut self) {
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        match self.proc {
            0 => {
                self.erased = true;
                self.lock_player();
                self.proc = 1;
            }
            1 => {
                self.unlock_player();
                self.proc = 2;
                self.exit = true;
                self.deeds.push(Deed::Exit);
            }
            _ => {}
        }
    }

    /// `IsValidArea`: the first stage the base's (2500 each way), the second its own (2000).
    pub(super) fn corbenik_valid_area(&self) -> bool {
        if self.corbenik.as_ref().is_some_and(|c| c.stage == 2) {
            return self.corbenik_c_valid_area();
        }
        let r = if self.corbenik.as_ref().is_some_and(|c| c.stage == 1) { 2000.0 } else { 2500.0 };
        (self.pos[0] - self.center[0]).abs() <= r && (self.pos[1] - self.center[1]).abs() <= r
    }
}
