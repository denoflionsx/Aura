//! Corbenik's last stage (boss08_c.cpp `ccBoss08_c`, boss table 9: Vol. 4's group 313, event
//! 19, which starts the thread there once event status 55 is 1). No protection gauge: it falls to
//! its HP (27000, no cheat).
//!
//! Its moves: its wave (boss skill 59), its laser (its sixteen eyes ring the target and its beams
//! bounce between them: boss skill 58 where the target stood once they're done), its tera laser
//! (it rises behind the target, the beam falls from above the middle: boss skill 56 where they
//! stood), its Data Drain on a player (their scene, stream 107, then `Affect` 13: every condition,
//! HP and SP halved), and its Seekers: three eyes (`ccBoss08KillerEye`, tables 45 Hell, 46 Varias
//! and 47 Repth Seeker: the boss's parts `BOSS + 1 + n`) it summons when none is left. They are
//! flung out, bounce to rest, rise and then circle their player (240, 480, 960 ticks) and dive on
//! them (boss skill 60, made with their own table); the boss has one cast for it (Hell a spell,
//! Repth heals the boss, Varias a condition). Its tera laser takes them all away. Half its HP:
//! its scene (stream 88) and its second table.
//!
//! The Seekers' places go to the copies each other tick (`Deed::PartPos`), their orders as
//! `Deed::Leaf` (`killer_order`).

use super::corbenik::KILLERS;
use super::{dist, ticks, Aim, Boss, Deed, Pc};
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use crate::PlayerId;
use std::f32::consts::{FRAC_PI_2, FRAC_PI_6, PI, TAU};

/// `boss08CNormalActTbl`.
static NORMAL_C: [i32; 44] = [
    2, 90, 17, 7, 18, 45, 2, 150, 1, 2, 300, 18, 47, 7, 2, 150, 2, -3, 14, 2, 150, 1, 2, 150, 18, 45, 2, 150, 18, 46, 7, 2, 150, 2, -3, 16, 2, 150, 17, 7, 2, -3, 15, -1,
];
/// `boss08CSuperActTbl`.
static SUPER_C: [i32; 41] = [2, 60, 17, 7, 18, 45, 1, 2, 90, 18, 47, 7, 2, 150, 2, -3, 14, 2, 150, 1, 2, 150, 2, -3, 16, 2, 150, 17, 18, 45, 2, 150, 18, 46, 7, 2, 150, 2, -3, 15, -1];

/// The Seekers' tables (`boss08KillerEyeActTbl`, `boss08DownnerEyeActTbl`, `boss08RipsEyeActTbl`):
/// wait 30, circle their player so long, dive.
static KILLER_PATS: [[i32; 6]; 3] = [[2, 30, 7, 240, 17, -1], [2, 30, 7, 480, 17, -1], [2, 30, 7, 960, 17, -1]];

/// The last stage's animations (`boss08cAnmTbl`).
pub const C_ANIMS: [(usize, &str); 2] = [(0, "ANM_ex8lnut1"), (6, "ANM_ex8tea1")];
pub const C_TABLE: i32 = 9;
/// Seeker `n`'s table (`ccGetBossParam(slaveID % 3 + 45)`).
pub const KILLER_TABLES: [i32; KILLERS] = [45, 46, 47];
/// Its eye (`DMY_dummy1`: 77 ahead, 500 up), where its Seekers come from.
const EYE_AHEAD: f32 = 77.0;
const EYE_UP: f32 = 500.0;
/// A player's height, for a Seeker's dive at their middle (`base->height`).
const PC_HEIGHT: f32 = 170.0;

/// A Seeker's order, told to the copies (`Leaf { n, what }`): the order in the low 4 bits, an
/// action above (bits 4-11) and its player's number plus one (bits 12-).
pub mod killer_order {
    /// `Generate`: it comes out of the boss's eye.
    pub const GENERATE: i32 = 1;
    /// `ChangeAction`: 0 waiting, 8 circling, 4 its dive.
    pub const ACT: i32 = 2;
    /// Its `Attack` (the boss's order): its cast comes as a `kBossSkill` from it.
    pub const DEAD: i32 = 14;
}

#[derive(Clone, Debug, Default)]
pub(super) struct Killer {
    /// Out (not `CheckExit`).
    pub(super) live: bool,
    /// In the command list (a target), and not hidden by the boss or its dive.
    pub(super) listed: bool,
    pub(super) hidden: bool,
    pub(super) act: u8,
    proc: i32,
    count: i32,
    pub(super) pos: [f32; 3],
    vel: [f32; 3],
    yaw: f32,
    pub(super) hp: i32,
    max_hp: i32,
    target: Option<PlayerId>,
    pat_index: usize,
    stop_time: i32,
    stop_counter: i32,
    wander_len: i32,
    move_spd: f32,
    move_dirc: f32,
    drift: bool,
    home: [f32; 3],
    press_spd: f32,
    press_accel: f32,
    hit_pos: [f32; 3],
    forbid: bool,
    fade: i32,
}

#[derive(Clone, Debug, Default)]
pub(super) struct StageC {
    pub(super) killers: [Killer; KILLERS],
    pub(super) killer_hp: [i32; KILLERS],
    super_mode: bool,
    pause: bool,
    attack_slave: i32,
    old_pos: [f32; 3],
    laser_at: [f32; 3],
    pos_tick: u32,
}

fn wrap(mut a: f32) -> f32 {
    if a > PI {
        a -= TAU;
    } else if a < -PI {
        a += TAU;
    }
    a
}

/// `GetOffsetPos(out, p, d, l, h)`.
fn offset_pos(p: [f32; 3], d: f32, l: f32) -> [f32; 3] {
    [p[0] + l * d.sin(), p[1] - l * d.cos(), p[2]]
}

fn dist3(a: [f32; 3], b: [f32; 3]) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2) + (a[2] - b[2]).powi(2)).sqrt()
}

/// `spd` along from `from` toward `to` in 3D.
fn toward(from: [f32; 3], to: [f32; 3], spd: f32) -> [f32; 3] {
    let d = dist3(from, to);
    if d <= 0.0 {
        return [0.0; 3];
    }
    [(to[0] - from[0]) * spd / d, (to[1] - from[1]) * spd / d, (to[2] - from[2]) * spd / d]
}

impl Boss {
    fn cc(&mut self) -> &mut StageC {
        self.corbenik.as_mut().expect("Corbenik's state").c.get_or_insert_with(Default::default)
    }

    fn cc_ref(&self) -> &StageC {
        self.corbenik.as_ref().and_then(|c| c.c.as_ref()).expect("Corbenik's last stage")
    }

    /// `ccThBoss08c_Main`: the thread starts at its last stage (event status 55 is 1): 500 back
    /// from the player, facing them, its own table and animations.
    pub fn corbenik_last_stage(&mut self, at: [f32; 3]) {
        let Some(c) = self.corbenik.as_mut() else { return };
        c.stage = 2;
        let (hp, anims, killer_hp) = (c.hp_c, c.anims_c.take(), c.killer_hp);
        if let Some(a) = anims {
            self.anims = a;
        }
        self.cc().killer_hp = killer_hp;
        self.max_hp = hp;
        self.hp = hp;
        self.cheat_hp = false;
        self.pos = [at[0], at[1] - 500.0, at[2]];
        self.yaw = get_dirc(self.pos, at);
        self.erased = false;
        self.forbid = 0;
        self.cc().attack_slave = 45;
        self.change_action(0, 0, true);
        self.corbenik_table(0, &[]);
        self.deeds.clear();
    }

    pub(super) fn corbenik_c_table(&mut self, mode: i32, pcs: &[Pc]) {
        self.pat = if mode == 0 { &NORMAL_C } else { &SUPER_C };
        self.pat_mode = mode;
        let t = self.pat;
        self.pat_index = self.exec_pattern_index(t, 0, pcs);
    }

    /// `ccBoss08_c::ExecPatternIndex`.
    pub(super) fn corbenik_c_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
        let mut index = start;
        loop {
            let mut pattern = tbl[index];
            index += 1;
            self.move_spd = 0.0;
            self.move_vec = [0.0; 3];
            if pattern == -1 {
                pattern = tbl[0];
                index = 1;
            }
            self.pat_num = pattern;
            self.cc().pause = false;
            match pattern {
                18 => {
                    let slave = tbl[index];
                    index += 1;
                    self.cc().attack_slave = slave;
                    self.change_action(21, 3, true);
                }
                16 => {
                    self.cc().pause = true;
                    self.change_action(5, 3, true);
                }
                14 => {
                    self.cc().pause = true;
                    self.change_action(3, 3, true);
                }
                15 => {
                    self.cc().pause = true;
                    self.change_action(4, 3, true);
                }
                17 => {
                    // (no summons while a Seeker is out)
                    if self.cc_ref().killers.iter().any(|k| k.live) {
                        continue;
                    }
                    self.change_action(20, 3, true);
                }
                1 => self.change_action(6, 3, true),
                _ => return self.base_pattern(tbl, index - 1, pcs),
            }
            return index;
        }
    }

    /// One tick of its `Think` and its Seekers' (`Slave`).
    pub(super) fn corbenik_c_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.act {
            0 => self.cc_neutral(pcs),
            1 | 2 => self.change_action(0, 1, false),
            14 => self.cc_die(),
            3 => self.cc_laser(pcs),
            4 => self.cc_drain(pcs),
            5 => self.cc_tera_laser(pcs),
            6 => self.cc_wave(pcs),
            20 => self.cc_entry_eye(pcs),
            21 => self.cc_slave_attack(pcs, rng),
            8 => self.cc_wander(pcs),
            _ => {}
        }
        self.killers_tick(pcs);
    }

    /// The Seekers' places to the copies, each other tick.
    pub(super) fn corbenik_c_after(&mut self) {
        let c = self.cc();
        c.pos_tick = c.pos_tick.wrapping_add(1);
        if c.pos_tick % 2 != 0 {
            return;
        }
        let out: Vec<(usize, [f32; 3])> = c.killers.iter().enumerate().filter(|(_, k)| k.live).map(|(n, k)| (n, k.pos)).collect();
        for (n, pos) in out {
            self.deeds.push(Deed::PartPos { n: n as i32, pos });
        }
    }

    /// `ccBoss08_c::Affect` 1, 3: the base's (no cheat), its second table and scene (88) at half
    /// its HP, its death at 0.
    pub(super) fn corbenik_c_struck(&mut self, t: i32, dmg: i32, pcs: &[Pc], parity: bool) {
        if self.forbid == 2 || self.lock || dmg < 0 || self.party_annihilated(pcs) {
            return;
        }
        let mut hp = self.hp - dmg;
        if hp <= 0 {
            hp = 0;
            self.change_action(14, 2, true);
        } else if t == 1 {
            self.change_action(if parity { 1 } else { 2 }, 0, true);
        }
        self.hp = hp;
        if !self.exit && !self.cc_ref().super_mode && self.hp <= self.max_hp / 2 {
            for p in pcs {
                self.deeds.push(Deed::Scene(p.id, 88));
            }
            self.scene_hold = super::ticks::CORBENIK_SUPER_SCENE;
            self.cc().super_mode = true;
            self.corbenik_c_table(1, pcs);
        }
        if !self.exit && self.hp <= 0 {
            self.change_action(14, 2, true);
        }
    }

    /// `IsValidArea`: within 1000 of the middle.
    pub(super) fn corbenik_c_valid_area(&self) -> bool {
        super::dist(self.pos, self.center) < 1000.0
    }

    // ---- its moves ----

    /// `OnThinkNeutral`: its target first, then the wait (-3: while a Seeker is busy).
    fn cc_neutral(&mut self, pcs: &[Pc]) {
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        self.target = self.select_target(pcs, 0, 999999.0);
        self.calc_target_info(pcs);
        if self.stop_time == -3 {
            if self.cc_ref().killers.iter().any(|k| k.live && k.act != 0 && k.act != 8) {
                return;
            }
        } else if self.waiting() {
            return;
        }
        self.change_next_pattern(pcs);
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
    }

    fn hide_all(&mut self) {
        self.erase_target();
        for k in self.cc().killers.iter_mut().filter(|k| k.live) {
            k.hidden = true;
        }
    }

    fn show_all(&mut self) {
        self.entry_target();
        for k in self.cc().killers.iter_mut().filter(|k| k.live) {
            k.hidden = false;
        }
    }

    /// `OnThinkDie`: its end (about 240 ticks), its Seekers with it.
    fn cc_die(&mut self) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.lock_player();
                self.hide_all();
                for k in self.cc().killers.iter_mut() {
                    k.listed = false;
                }
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                self.count = 0;
                self.proc = 2;
            }
            2 if count == 35 => {
                self.count = 0;
                self.proc = 3;
            }
            3 if count == 60 => {
                self.count = 0;
                self.proc = 4;
            }
            4 if count + 1 == 140 => {
                for n in 0..KILLERS {
                    if self.cc_ref().killers[n].live {
                        self.cc().killers[n].live = false;
                        self.deeds.push(Deed::Leaf { n: n as i32, what: killer_order::DEAD });
                    }
                }
                self.unlock_player();
                self.exit = true;
                self.proc = 5;
                self.deeds.push(Deed::Exit);
            }
            _ => {}
        }
    }

    /// `OnThinkDataDrain`: on its target: 45 ticks, their scene (107), then `Affect` 13 on them.
    fn cc_drain(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.lock_player();
                self.hide_all();
                self.cc().pause = true;
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if count == 45 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Scene(t, 107));
                    }
                    self.effect_left = ticks::CORBENIK_DRAIN_SCENE;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            _ => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.cc().pause = false;
                    if let Some(t) = self.target.filter(|_| self.alive_target(pcs, self.target)) {
                        self.deeds.push(Deed::Drained(t));
                    }
                    self.unlock_player();
                    self.show_all();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkEntryEye`: its Seekers come (`EntryKiller`), 220 ticks of its camera.
    fn cc_entry_eye(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.lock_player();
                self.hide_all();
                self.yaw = self.center_dirc;
                for n in 0..KILLERS {
                    if !self.cc_ref().killers[n].live {
                        self.killer_generate(n, pcs);
                    }
                }
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if count == 220 {
                    self.count = 0;
                    self.proc = 2;
                }
            }
            _ => {
                self.unlock_player();
                self.show_all();
                self.change_next_pattern(pcs);
            }
        }
    }

    /// `OnThinkWave`: its wave from frame 70, boss skill 59 about it at 85; done with its own
    /// animation and the wave's.
    fn cc_wave(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.wave = Some(crate::enemy::AnimPos::default());
                self.count = 0;
                self.proc = 1;
            }
            _ => {
                let f = self.frame_now();
                if f >= 70 {
                    if f >= 85 && self.count == 0 {
                        self.count = 1;
                        self.deeds.push(Deed::Damage { skill: 59, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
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

    /// `OnThinkTeraLaser`: it goes 1500 from the target toward the middle, fades in (60 ticks;
    /// its Seekers go), rises (30, then 51), and 30 later the beam starts over the middle: boss
    /// skill 56 where the target stood (`ccBossEffTeraLaser`: its callback 242 ticks in), the
    /// beam done at 379; then back where it was.
    fn cc_tera_laser(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.cc().old_pos = self.pos;
                self.pos = offset_pos(self.target_pos, get_dirc(self.target_pos, self.center), 1500.0);
                self.lock_player();
                self.hide_all();
                self.cc().pause = true;
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if count >= 30 {
                    self.yaw = self.target_dirc;
                }
                if count >= 60 {
                    for n in 0..KILLERS {
                        if self.cc_ref().killers[n].live {
                            let k = &mut self.cc().killers[n];
                            k.live = false;
                            k.listed = false;
                            self.deeds.push(Deed::Leaf { n: n as i32, what: killer_order::DEAD });
                        }
                    }
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                if count >= 30 {
                    let rise = 100.0 - 2.0 * (count - 30) as f32;
                    if rise < 0.0 {
                        self.count = 0;
                        self.proc = 3;
                    } else {
                        self.pos[2] += rise;
                    }
                }
            }
            3 => {
                if count == 30 {
                    self.cc().laser_at = self.target_pos;
                    self.pos = [0.0, 0.0, 3000.0];
                    self.yaw = 0.0;
                    self.count = 0;
                    self.proc = 4;
                }
            }
            4 => {
                if count == ticks::TERA_LASER_HIT {
                    let at = self.cc_ref().laser_at;
                    self.deeds.push(Deed::Damage { skill: 56, aim: Aim::At(at), atk: None, drain: [0, 0] });
                }
                if count >= ticks::TERA_LASER {
                    self.count = 0;
                    self.proc = 5;
                }
            }
            _ => {
                self.pos = self.cc_ref().old_pos;
                self.yaw = 0.0;
                self.unlock_player();
                self.show_all();
                self.cc().pause = false;
                self.change_next_pattern(pcs);
            }
        }
    }

    /// `OnThinkLaser`: it vanishes to 1000 beyond the target (from the middle) while its eyes
    /// ring them (121 ticks), charges (60), fires its beams (16 among the players standing) and
    /// once they're done (`ticks::REFRACT_LASER`) boss skill 58 where the target stood; 15 more.
    fn cc_laser(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                if self.party_annihilated(pcs) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.target = self.select_target(pcs, 0, 999999.0);
                self.calc_target_info(pcs);
                self.lock_player();
                self.hide_all();
                self.cc().old_pos = self.pos;
                self.cc().pause = true;
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if count == 0 {
                    self.pos = offset_pos(self.target_pos, get_dirc(self.center, self.target_pos), 1000.0);
                    self.calc_target_info(pcs);
                } else if (90..=120).contains(&count) {
                    self.yaw = self.target_dirc;
                } else if count == 121 {
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                self.count = 0;
                self.proc = 3;
            }
            3 => {
                if count == 60 {
                    self.erased = true; // (OffDraw)
                    self.count = 0;
                    self.proc = 4;
                }
            }
            4 => {
                self.effect_left = ticks::REFRACT_LASER;
                self.count = 0;
                self.proc = 5;
            }
            5 => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.deeds.push(Deed::Damage { skill: 58, aim: Aim::At(self.target_pos), atk: None, drain: [0, 0] });
                    self.count = 0;
                    self.proc = 6;
                }
            }
            _ => {
                if count == 15 {
                    self.pos = self.cc_ref().old_pos;
                    self.unlock_player();
                    self.show_all();
                    self.cc().pause = false;
                    self.change_action(0, 1, false);
                }
            }
        }
    }

    /// `OnThinkSlaveAttack`: the Seeker of the table's kind (or any, -1) still a target casts.
    fn cc_slave_attack(&mut self, pcs: &[Pc], _rng: &mut impl CcRand) {
        match self.proc {
            0 => {
                self.cc().pause = true;
                if self.party_annihilated(pcs) {
                    self.exec_pattern(2, -1, pcs);
                } else {
                    self.proc = 1;
                }
            }
            1 => {
                let mut kind = self.cc_ref().attack_slave;
                if kind == -1 {
                    kind = [45, 47, 46][(self.rng_pick() % 3) as usize];
                }
                let found = (0..KILLERS).find(|&n| {
                    let k = &self.cc_ref().killers[n];
                    k.live && k.listed && !k.hidden && k.act != 14 && KILLER_TABLES[n] == kind
                });
                if let Some(n) = found {
                    self.killer_attack(n, pcs);
                    self.proc = 2;
                } else {
                    self.cc().pause = false;
                    self.change_next_pattern(pcs);
                }
            }
            _ => {
                self.cc().pause = false;
                self.change_next_pattern(pcs);
            }
        }
    }

    /// `OnThinkWander`: round the middle at 15 a tick for 300 ticks.
    fn cc_wander(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        self.move_spd = 15.0;
        if self.stop {
            self.move_spd = 0.0;
            self.move_vec = [0.0; 3];
        }
        if self.party_annihilated(pcs) {
            self.exec_pattern(2, -1, pcs);
            return;
        }
        let d = if self.center_dist > 1000.0 {
            FRAC_PI_2 + self.center_dirc - 0.174_532_94
        } else if self.center_dist < 500.0 {
            FRAC_PI_2 + self.center_dirc + FRAC_PI_2 * (1.0 - self.center_dist / 1000.0)
        } else {
            FRAC_PI_2 + self.center_dirc
        };
        self.yaw = set_dirc(self.yaw, d, 0x100);
        self.move_dirc = self.yaw;
        if count >= 300 {
            self.change_next_pattern(pcs);
        }
    }

    // ---- its Seekers ----

    /// `Generate`: Seeker `n` at the boss's eye, on its player (the party's `n`th, else the
    /// nearest), unseen; it fades in for 90 ticks and is flung out at 120.
    fn killer_generate(&mut self, n: usize, pcs: &[Pc]) {
        let mut target = pcs.get(n).filter(|p| !p.dead).map(|p| p.id);
        if target.is_none() {
            target = self.select_target(pcs, 0, 999999.0);
        }
        let eye = offset_pos(self.pos, self.yaw, EYE_AHEAD);
        let pos = [eye[0], eye[1], self.pos[2] + EYE_UP];
        let hp = self.cc_ref().killer_hp[n];
        let yaw = self.yaw;
        self.cc().killers[n] = Killer { live: true, act: 3, pos, yaw, hp, max_hp: hp, target, ..Default::default() };
        let who = target.map_or(0, |p| p as i32 + 1);
        self.deeds.push(Deed::Leaf { n: n as i32, what: killer_order::GENERATE | who << 12 });
        self.deeds.push(Deed::PartPos { n: n as i32, pos });
    }

    fn killer_act(&mut self, n: usize, act: u8) {
        let k = &mut self.cc().killers[n];
        k.act = act;
        k.proc = 0;
        k.count = 0;
        let who = k.target.map_or(0, |p| p as i32 + 1);
        self.deeds.push(Deed::Leaf { n: n as i32, what: killer_order::ACT | (act as i32) << 4 | who << 12 });
    }

    /// `ccBoss08KillerEye::Attack`: Hell a spell on its player, Repth 0x9A on the boss, Varias a
    /// condition on its player.
    fn killer_attack(&mut self, n: usize, pcs: &[Pc]) {
        let target = self.cc_ref().killers[n].target.filter(|t| self.alive_target(pcs, Some(*t)));
        match KILLER_TABLES[n] {
            45 => {
                let tbl = [196, 228, 260, 276, 200, 212, 232, 244, 264, 216, 236, 248, 268];
                let id = tbl[(self.rng_pick() % 13) as usize];
                if let Some(t) = target {
                    self.deeds.push(Deed::PartSkill { n, on: Some(t), id });
                }
            }
            47 => self.deeds.push(Deed::PartSkill { n, on: None, id: 0x9A }),
            _ => {
                let id = [157, 160, 161][(self.rng_pick() % 3) as usize];
                if let Some(t) = target {
                    self.deeds.push(Deed::PartSkill { n, on: Some(t), id });
                }
            }
        }
    }

    /// Seeker `n`, if it is a target, and its HP.
    pub fn killer(&self, n: usize) -> Option<([f32; 3], i32)> {
        let k = self.corbenik.as_ref()?.c.as_ref()?.killers.get(n)?;
        (k.live && k.listed && !k.hidden && k.act != 14).then_some((k.pos, k.hp))
    }

    /// `ccBoss08KillerEye::Affect` 1, 3: no cheat, gone at 0.
    pub fn killer_struck(&mut self, n: usize, dmg: i32, pcs: &[Pc]) -> bool {
        if self.killer(n).is_none() || dmg < 0 || self.party_annihilated(pcs) {
            return false;
        }
        let k = &mut self.cc().killers[n];
        if k.forbid {
            return false;
        }
        k.hp -= dmg;
        if k.hp <= 0 {
            k.hp = 0;
            k.forbid = true;
            k.listed = false;
            k.fade = ticks::KILLER_FADE;
            k.act = 14;
            k.proc = 0;
            k.move_spd = 0.0;
            self.deeds.push(Deed::Leaf { n: n as i32, what: killer_order::DEAD });
        }
        true
    }

    /// The Seekers' `Main`: their `Think`, `ChangeNextPattern` and `Move`.
    fn killers_tick(&mut self, pcs: &[Pc]) {
        let pause = self.cc_ref().pause;
        for n in 0..KILLERS {
            if !self.cc_ref().killers[n].live {
                continue;
            }
            // (CalcTargetInfo)
            let tpos = {
                let k = &self.cc_ref().killers[n];
                k.target.and_then(|t| pcs.iter().find(|p| p.id == t)).map(|p| p.pos)
            };
            let k = &self.cc_ref().killers[n];
            let (tdirc, tdist) = tpos.map_or((k.yaw, 0.0), |tp| (get_dirc(k.pos, tp), dist(k.pos, tp)));
            let target_ok = k.target.is_some_and(|t| self.alive_target(pcs, Some(t)));
            match k.act {
                3 => self.killer_generating(n, pcs, tdirc, tpos),
                8 => {
                    let k = &mut self.cc().killers[n];
                    let count = k.count;
                    k.count += 1;
                    k.move_spd = 0.0;
                    if pause {
                        // (holds still)
                    } else if self.party_annihilated(pcs) {
                        self.killer_exec(n, &[2, -1, -1], 0, pcs);
                    } else if !target_ok || count >= self.cc_ref().killers[n].wander_len {
                        self.killer_next(n, pcs);
                    } else {
                        let k = &mut self.cc().killers[n];
                        k.yaw = set_dirc(k.yaw, tdirc, 0x100);
                        if tdist > 300.0 {
                            k.move_spd = 15.0;
                            k.move_dirc = k.yaw;
                        } else {
                            k.move_spd = 10.0;
                            k.move_dirc = wrap(FRAC_PI_2 + tdirc);
                        }
                    }
                }
                4 => self.killer_press(n, pcs, tpos, tdirc, tdist),
                14 => {
                    let k = &mut self.cc().killers[n];
                    k.move_spd = 0.0;
                    k.fade -= 1;
                    if k.fade <= 0 {
                        k.live = false;
                    }
                }
                _ => {
                    // (OnThinkNeutral: waits, then its next)
                    let k = &mut self.cc().killers[n];
                    k.move_spd = 0.0;
                    k.yaw = set_dirc(k.yaw, tdirc, 0x80);
                    if !pause {
                        let k = &mut self.cc().killers[n];
                        let wait = if k.stop_time > 0 {
                            let c = k.stop_counter;
                            k.stop_counter += 1;
                            if c <= k.stop_time {
                                true
                            } else {
                                k.stop_time = 0;
                                false
                            }
                        } else {
                            k.stop_time == -1
                        };
                        if !wait {
                            self.killer_next(n, pcs);
                        }
                    }
                }
            }
            // (Move)
            let k = &mut self.cc().killers[n];
            if k.move_spd != 0.0 {
                k.pos[0] += k.move_spd * k.move_dirc.sin();
                k.pos[1] -= k.move_spd * k.move_dirc.cos();
            }
            if k.drift {
                // (DriftPos: 2.22 a tick, its way less 90 degrees)
                let d = k.yaw - FRAC_PI_2;
                k.pos[0] += 2.222_222_3 * d.cos();
                k.pos[1] += 2.222_222_3 * d.sin();
            }
        }
    }

    /// `ccBoss08KillerEye::ChangeNextPattern`: a wait while the boss holds them, else the next.
    fn killer_next(&mut self, n: usize, pcs: &[Pc]) {
        if self.cc_ref().pause {
            self.killer_exec(n, &[2, -1, -1], 0, pcs);
            return;
        }
        let pat = &KILLER_PATS[n];
        let mut idx = self.cc_ref().killers[n].pat_index;
        if pat.get(idx) == Some(&-1) {
            idx = 0;
        }
        // (ChangeAction(0) then its next: the copies told only of where it ends up)
        let prev = self.cc_ref().killers[n].act;
        let k = &mut self.cc().killers[n];
        k.act = 0;
        k.proc = 0;
        k.count = 0;
        let next = self.killer_exec(n, pat, idx, pcs);
        self.cc().killers[n].pat_index = next;
        if self.cc_ref().killers[n].act == 0 && prev != 0 {
            self.cc().killers[n].act = prev;
            self.killer_act(n, 0);
        }
    }

    /// `ccBoss08KillerEye::ExecPatternIndex`.
    fn killer_exec(&mut self, n: usize, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
        let mut index = start;
        let mut pattern = tbl[index];
        index += 1;
        self.cc().killers[n].move_spd = 0.0;
        if pattern == -1 {
            pattern = tbl[0];
            index = 1;
        }
        match pattern {
            7 => {
                let len = tbl[index];
                index += 1;
                self.killer_act(n, 8);
                self.cc().killers[n].wander_len = len;
            }
            17 => self.killer_act(n, 4),
            2 => {
                let mut st = tbl[index];
                index += 1;
                if st == -1 && !self.party_annihilated(pcs) {
                    st = 30;
                }
                let k = &mut self.cc().killers[n];
                k.stop_time = st;
                k.stop_counter = 0;
                if k.act != 0 {
                    self.killer_act(n, 0);
                }
            }
            _ => self.killer_act(n, 0),
        }
        index
    }

    /// `OnThinkGenerate`: fading in (90 ticks, drifting), flung out at 120 (30 a tick, its way
    /// less 90 degrees, turned 30 by its kind), bouncing to rest, 30 ticks, rising to 200, and at
    /// 90 a target with its pattern.
    fn killer_generating(&mut self, n: usize, pcs: &[Pc], tdirc: f32, tpos: Option<[f32; 3]>) {
        let k = &mut self.cc().killers[n];
        let count = k.count;
        k.count += 1;
        match k.proc {
            0 => {
                k.drift = count < 91;
                if count == 120 {
                    k.drift = false;
                    let odds = [-1.0, 0.0, 1.0][n % 3];
                    let d = wrap(k.yaw - FRAC_PI_2 + FRAC_PI_6 * odds);
                    k.vel = [30.0 * d.cos(), 30.0 * d.sin(), 0.0];
                    k.proc = 1;
                    k.count = 0;
                }
            }
            1 => {
                for i in 0..3 {
                    k.pos[i] += k.vel[i];
                }
                if k.vel[2] < -3.0 && k.pos[2] < 70.0 {
                    k.pos[2] = 70.0;
                    k.vel[0] *= 0.8;
                    k.vel[1] *= 0.8;
                    k.vel[2] *= -0.7;
                    for i in 0..2 {
                        if k.vel[i].abs() < 4.0 {
                            k.vel[i] = 0.0;
                        }
                    }
                    if k.vel[2].abs() < 16.0 {
                        k.vel = [0.0; 3];
                        k.count = 0;
                        k.proc = 2;
                        return;
                    }
                }
                k.vel[2] -= 4.0;
            }
            _ => {
                if count >= 30 {
                    k.yaw = set_dirc(k.yaw, tdirc, 256);
                    k.pos[2] += (200.0 - k.pos[2]) * 0.05;
                    if count >= 90 {
                        k.listed = true;
                        k.hp = k.max_hp;
                        k.pat_index = 0;
                        let _ = tpos;
                        let pat = &KILLER_PATS[n];
                        let next = self.killer_exec(n, pat, 0, pcs);
                        self.cc().killers[n].pat_index = next;
                    }
                }
            }
        }
    }

    /// `OnThinkBodyPress`: to 400 of its player at 200 a tick (holding them), back off (16 ticks,
    /// slowing from 50), dive at their middle at 100 a tick (boss skill 60 with its table as it
    /// reaches them), 15 ticks, then home, slowing, in 15.
    fn killer_press(&mut self, n: usize, pcs: &[Pc], tpos: Option<[f32; 3]>, tdirc: f32, tdist: f32) {
        let (proc, count) = {
            let k = &mut self.cc().killers[n];
            let c = k.count;
            k.count += 1;
            (k.proc, c)
        };
        match proc {
            0 => {
                if !self.cc_ref().killers[n].target.is_some_and(|t| self.alive_target(pcs, Some(t))) {
                    let k = self.cc_ref().killers[n].pos;
                    let t = pcs.iter().filter(|p| !p.dead).min_by(|a, b| dist(k, a.pos).total_cmp(&dist(k, b.pos))).map(|p| p.id);
                    if t.is_none() {
                        self.killer_next(n, pcs);
                        return;
                    }
                    self.cc().killers[n].target = t;
                }
                let k = &mut self.cc().killers[n];
                k.hidden = true;
                k.count = 0;
                k.proc = 1;
                if let Some(t) = k.target {
                    self.deeds.push(Deed::Hold { player: t, on: true });
                }
            }
            1 => {
                let k = &mut self.cc().killers[n];
                if tdist > 400.0 {
                    k.move_dirc = tdirc;
                    k.move_spd = 200.0;
                    return;
                }
                k.home = k.pos;
                k.move_spd = 0.0;
                k.press_spd = 50.0;
                k.count = 0;
                k.proc = 2;
            }
            2 => {
                let Some(tp) = tpos else { return self.killer_home(n, pcs) };
                let k = &mut self.cc().killers[n];
                if count < 16 {
                    let v = toward(tp, k.pos, k.press_spd);
                    k.press_spd = (k.press_spd - 4.444_444_7).max(0.0);
                    for i in 0..3 {
                        k.pos[i] += v[i];
                    }
                    k.yaw = set_dirc(k.yaw, tdirc, 0x200);
                    return;
                }
                k.count = 0;
                k.proc = 3;
            }
            3 => {
                let Some(mut tp) = tpos else { return self.killer_home(n, pcs) };
                tp[2] += 0.5 * PC_HEIGHT;
                let k = &mut self.cc().killers[n];
                k.hit_pos = tp;
                let v = toward(k.pos, tp, 100.0);
                for i in 0..3 {
                    k.pos[i] += v[i];
                }
                if k.pos[2] <= tp[2] || dist3(k.pos, tp) <= 100.0 {
                    k.pos = tp;
                    k.count = 0;
                    k.proc = 4;
                    let target = k.target;
                    if let Some(t) = target {
                        self.deeds.push(Deed::DamageAs { skill: 60, aim: Aim::Player(t), table: KILLER_TABLES[n] });
                    }
                }
            }
            4 => {
                if count >= 15 {
                    let k = &mut self.cc().killers[n];
                    let d = dist3(k.home, k.hit_pos);
                    k.press_spd = 50.0;
                    k.press_accel = 2.0 * ((d - 50.0 * 15.0) / (15.0 * 15.0));
                    k.count = 0;
                    k.proc = 5;
                }
            }
            _ => {
                let k = &mut self.cc().killers[n];
                let v = toward(k.pos, k.home, k.press_spd);
                for i in 0..3 {
                    k.pos[i] += v[i];
                }
                k.press_spd += k.press_accel;
                if k.press_spd.abs() < 10.0 || dist3(k.pos, k.home) <= k.press_spd.abs() {
                    self.killer_home(n, pcs);
                }
            }
        }
    }

    fn killer_home(&mut self, n: usize, pcs: &[Pc]) {
        let k = &mut self.cc().killers[n];
        k.pos = if k.home == [0.0; 3] { k.pos } else { k.home };
        k.hidden = false;
        let t = k.target;
        if let Some(t) = t {
            self.deeds.push(Deed::Hold { player: t, on: false });
        }
        self.killer_next(n, pcs);
    }
}
