//! Tarvos (boss 6, boss07.cpp `ccBoss07`: Vol. 4's group 310). It runs pattern tables (normal;
//! super once its gauge is half full; Epitaph after its Data Drain) through its own
//! `ExecPatternIndex`. It fights in one of two defences (`SetDefMode`: boss tables 42 and 43,
//! one keeping physical hits off its gauge, the other magic) and changes over with its transfer
//! (act 21: it sinks, a scene for everyone, it comes up elsewhere within 2000 of the stage's
//! middle). Its own moves: the spike rain (act 3: 32 spikes fall on the target, boss skill 24
//! each), the sacrifice (act 5: a scene for the player with the most HP, stream 103, then a
//! 9999 hit on them), the phantom (act 6: boss skill 25 when its effect ends), its wave (23), its
//! skill attack, its magic (0x11C), its drain on a player (stream 104), chase (the lowest HP) and
//! escape.
//!
//! A Data Drain on it takes nothing at once (its `Affect` 13 does nothing): its Epitaph comes
//! when the drain ends (21: 7000 HP, its own table again).

use super::innis::rand_f;
use super::{dist, hint, ticks, Aim, Boss, Deed, Pc};
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use std::f32::consts::{FRAC_PI_2, PI, TAU};

/// `boss07NormalActTbl`.
pub(super) static NORMAL: [i32; 32] = [2, 90, 4, 1, 2, 150, 10, -1, 3, 17, 2, 90, 14, 2, 60, 4, 1, 3, 19, 2, 120, 10, -1, 2, 150, 4, 2, 60, 1, 3, 21, -1];
/// `boss07SuperActTbl`.
pub(super) static SUPER: [i32; 35] = [2, 90, 20, 4, 1, 2, 90, 10, -1, 2, 150, 2, 60, 3, 19, 17, 2, 90, 14, 2, 60, 4, 1, 3, 15, 10, -1, 4, 2, 60, 1, 2, 150, 21, -1];
/// `boss07EpitaphActTbl`.
pub(super) static EPITAPH: [i32; 22] = [2, 120, 4, 2, 60, 1, 3, 2, 90, 19, 3, 2, 120, 10, -1, 3, 11, 151, 2, 120, 21, -1];

/// The slot of its rising animation (`ANM_ex71out0`) past `boss0xAnmTbl`; its sinking one is
/// the table's own 21.
pub(super) const OUT_ANIM: usize = 27;
/// Its defences' boss tables (`SetDefMode` 0, 1), and its own after the Epitaph (2).
const DEF_TABLES: [i32; 3] = [42, 43, 6];

const SKILLS: [i32; 3] = [0x9D, 0x9E, 0xA0];
const MAGIC: i32 = 0x11C;
pub(super) const DRAIN_STREAM: i32 = 104;
const SACRIFICE_STREAM: i32 = 103;
/// The spikes of its rain (`ccBossEffSpikeRain`), their speed and how near they hit.
const SPIKES: usize = 32;
const SPIKE_SPEED: f32 = 50.0;
/// A player's height for the spikes' aim (half of it: their middle). Their games' characters
/// differ a little; the spikes' times by a tick or so.
const PLAYER_HEIGHT: f32 = 170.0;

#[derive(Clone, Debug, Default)]
pub(super) struct Tarvos {
    def_mode: usize,
    skill: i32,
    act_dirc: f32,
    /// Each spike's ticks to its hit (from the rain's start), and whether it has hit.
    spikes: Vec<(i32, bool)>,
    rain_tick: i32,
    told_shown: Option<bool>,
    told_target: Option<Option<crate::PlayerId>>,
}

fn wrap(mut a: f32) -> f32 {
    if a < -PI {
        a += TAU;
    } else if a > PI {
        a -= TAU;
    }
    a
}

impl Boss {
    fn tar(&mut self) -> &mut Tarvos {
        self.tarvos.as_mut().expect("Tarvos's state")
    }

    /// The boss table its hits are judged by (and its own attacks made with): its defence's.
    pub(super) fn tarvos_table_code(&self) -> i32 {
        DEF_TABLES[self.tarvos.as_ref().map_or(2, |t| t.def_mode)]
    }

    /// `ccBoss07::SetPatternMode`.
    pub(super) fn tarvos_table(&mut self, mode: i32, pcs: &[Pc]) {
        self.pat = match mode {
            0 => &NORMAL,
            1 => &SUPER,
            _ => &EPITAPH,
        };
        self.pat_mode = mode;
        let t = self.pat;
        self.pat_index = self.exec_pattern_index(t, 0, pcs);
    }

    /// `ccBoss07::ExecPatternIndex`.
    pub(super) fn tarvos_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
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
        match pattern {
            21 => self.change_action(6, 3, true),
            17 => self.change_action(21, 3, true),
            20 => self.change_action(25, 3, true),
            14 => self.change_action(3, 3, true),
            15 => self.change_action(5, 3, true),
            19 => self.change_action(23, 3, true),
            2 => {
                let mut st = tbl[index];
                index += 1;
                if st == -1 && !self.party_annihilated(pcs) {
                    st = 30;
                }
                self.set_stop_time(st);
                if self.epitaph {
                    self.change_action(12, 3, true);
                } else {
                    self.change_action(0, 1, true);
                }
            }
            1 => {
                let n = if self.epitaph { 13 } else { 4 };
                self.change_action(n, 3, true);
            }
            9 | 10 | 11 => {
                if pattern != 11 {
                    let ty = tbl[index];
                    index += 1;
                    if ty < 0 {
                        let alive: Vec<_> = pcs.iter().filter(|p| !p.dead).map(|p| p.id).collect();
                        if alive.is_empty() {
                            self.exec_pattern(2, -1, pcs);
                            return index;
                        }
                        self.target = Some(alive[self.rng_pick() as usize % alive.len()]);
                    } else {
                        self.target = self.select_target(pcs, ty, 999999.0);
                    }
                }
                if !self.alive_target(pcs, self.target) {
                    self.target = self.select_target(pcs, 3, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, 30, pcs);
                        return start;
                    }
                }
                self.calc_target_info(pcs);
                if pattern == 10 {
                    // (its skill attack's spell, told before it shows it: OnThinkSkill's draw)
                    let s = SKILLS[(self.rng_pick() % 3) as usize];
                    self.tar().skill = s;
                    self.deeds.push(Deed::Hint { kind: hint::SKILL, a: s });
                    self.change_action(22, 3, true);
                } else {
                    let id = tbl[index];
                    index += 1;
                    let on = if pattern == 9 { self.target } else { None };
                    self.deeds.push(Deed::Skill { on, id });
                    self.skill_left = ticks::SKILL;
                    self.exec_pattern(2, -2, pcs);
                }
            }
            _ => return self.base_pattern(tbl, start, pcs),
        }
        index
    }

    /// One tick of `ccBoss07::Think`.
    pub(super) fn tarvos_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.act {
            0 => self.think_neutral(pcs),
            1 | 2 => self.change_action(0, 1, false),
            3 => self.tar_spike_shot(pcs, rng),
            4 => self.tar_wave(pcs),
            5 => self.tar_sacrifice(pcs),
            12 => self.think_neutral(pcs),
            13 => self.tar_epitaph_wave(pcs),
            14 => self.tar_dead(),
            7 => self.tar_dash_center(pcs),
            18 => self.tar_chase(pcs),
            21 => self.tar_transfer(pcs, rng),
            22 => self.tar_skill(pcs),
            6 => self.tar_phantom(pcs),
            16 => self.tar_escape(pcs),
            23 => self.tar_magic(pcs),
            25 => self.tar_drain_atk(pcs),
            // (its poison is empty; its wander and return: no table reaches them)
            26 => {}
            _ => self.change_action(0, 0, true),
        }
    }

    /// After its move: its protection's count held while it locks the players (its `Main`); its
    /// target (the copies' spike rain falls on them) and whether it is a target, told to the
    /// copies.
    pub(super) fn tarvos_after(&mut self) {
        if self.lock && !self.epitaph && self.pp_count > 0 {
            self.pp_count += 1;
        }
        let target = self.target;
        if self.tar().told_target != Some(target) {
            self.tar().told_target = Some(target);
            self.deeds.push(Deed::Hint { kind: hint::TARGET, a: target.map_or(-1, |p| p as i32) });
        }
        let shown = !self.erased;
        if self.tar().told_shown != Some(shown) {
            self.tar().told_shown = Some(shown);
            self.deeds.push(Deed::Hint { kind: hint::SHOWN, a: shown as i32 });
        }
    }

    /// `ccBoss07::Affect` 1, 3 after the base's: its super table at half its gauge (not in its
    /// Epitaph).
    pub(super) fn tarvos_struck(&mut self, pcs: &[Pc]) {
        if self.epitaph {
            return;
        }
        if self.pat_mode == 0 && self.pp >= self.max_pp >> 1 {
            self.tarvos_table(1, pcs);
        }
    }

    /// `ccBoss07::Affect` 21 (`OnThinkDrain`): its Epitaph, in its own table again, 7000 HP.
    pub(super) fn tarvos_drain_ended(&mut self, pcs: &[Pc]) {
        self.cheat_hp = false;
        self.change_action(12, 3, true);
        self.set_def_mode(2);
        self.hp = 7000;
        self.max_hp = 7000;
        self.tarvos_table(2, pcs);
        self.move_spd = 0.0;
    }

    fn set_def_mode(&mut self, d: usize) {
        self.tar().def_mode = d;
        self.deeds.push(Deed::Hint { kind: hint::DEFENCE, a: d as i32 });
    }

    /// `OnThinkSpikeShot`: 30 ticks on, the rain on the target (holding them): 32 spikes, one
    /// every 60/32 ticks, each from 200 about a point 500 over them, falling at 50 a tick, boss
    /// skill 24 as each comes within 50 of their middle; done when the last has faded (15 ticks).
    fn tar_spike_shot(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        let cnt = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                if cnt == 0 {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, -1, pcs);
                        return;
                    }
                    self.calc_target_info(pcs);
                } else if cnt == 30 {
                    let mut spikes = Vec::with_capacity(SPIKES);
                    for i in 0..SPIKES {
                        // (a point on the half sphere of 200 about the spot over them)
                        let ry = rand_f(rng, PI).abs();
                        let rz = rand_f(rng, PI);
                        let off = [200.0 * ry.cos() * rz.cos(), 200.0 * ry.cos() * rz.sin(), -200.0 * ry.sin()];
                        let from = [off[0], off[1], 500.0 + PLAYER_HEIGHT / 2.0 + off[2]];
                        let d = (from[0] * from[0] + from[1] * from[1] + from[2] * from[2]).sqrt();
                        let flight = ((d - SPIKE_SPEED) / SPIKE_SPEED).ceil().max(0.0) as i32;
                        let wait = (i * 60 / SPIKES) as i32 + 1;
                        spikes.push((wait + flight + 1, false));
                    }
                    let g = self.tar();
                    g.spikes = spikes;
                    g.rain_tick = 0;
                    if let Some(t) = self.target {
                        self.hold(t, true);
                    }
                    self.count = 0;
                    self.proc = 1;
                }
            }
            _ => {
                let alive = self.alive_target(pcs, self.target);
                let target = self.target;
                let g = self.tar();
                g.rain_tick += 1;
                let now = g.rain_tick;
                let mut hits = 0;
                for s in g.spikes.iter_mut().filter(|s| !s.1) {
                    if !alive {
                        // (the rest fade: the target is gone)
                        s.0 = now;
                        s.1 = true;
                    } else if now >= s.0 {
                        s.1 = true;
                        hits += 1;
                    }
                }
                let last = g.spikes.iter().map(|s| s.0).max().unwrap_or(0);
                if let Some(t) = target.filter(|_| alive) {
                    for _ in 0..hits {
                        self.deeds.push(Deed::Damage { skill: 24, aim: Aim::Player(t), atk: None, drain: [0, 0] });
                    }
                }
                if self.tar().spikes.iter().all(|s| s.1) && now >= last + 16 {
                    if let Some(t) = target {
                        self.hold(t, false);
                    }
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkWave`: from frame 40 the wave's animation; boss skill 23 15 ticks on; done with its
    /// own animation.
    fn tar_wave(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => self.proc = 1,
            _ => {
                if self.frame_now() < 40 {
                    return;
                }
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.deeds.push(Deed::Damage { skill: 23, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                }
                if self.anm_status {
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkEpitaphWave`: at 30 ticks the wave, boss skill 23 at 45; done with its own
    /// animation and the wave's.
    fn tar_epitaph_wave(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.wave = Some(crate::enemy::AnimPos::default());
                self.proc = 1;
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c >= 29 {
                    if self.count == 45 {
                        self.deeds.push(Deed::Damage { skill: 23, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                    }
                    let done = self.forward_wave();
                    if self.anm_status && done {
                        self.wave = None;
                        self.change_next_pattern(pcs);
                    }
                }
            }
        }
    }

    /// `OnThinkSacrifice`: its scene for the player with the most HP (stream 103), then a 9999
    /// hit on them.
    fn tar_sacrifice(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 2, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.lock_player();
                self.erase_target();
                self.yaw = self.target_dirc;
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 30 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Scene(t, SACRIFICE_STREAM));
                    }
                    self.effect_left = ticks::SACRIFICE_SCENE;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    if let Some(t) = self.valid(pcs, self.target).filter(|p| !p.dead).map(|p| p.id) {
                        self.deeds.push(Deed::Strike(t, 9999));
                    }
                    self.proc = 3;
                }
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c == 60 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkPhantom`: its effect over a player (the host's Kite in the game: the first
    /// standing), then boss skill 25 about it.
    fn tar_phantom(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                if !pcs.iter().any(|p| !p.dead) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.lock_player();
                self.erase_target();
                self.effect_left = ticks::PHANTOM;
                self.proc = 1;
            }
            _ => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.deeds.push(Deed::Damage { skill: 25, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkTransfer`: it sinks (its animation to frame 90), a scene everyone's game plays
    /// itself (stream 102), the rest of its sinking, then up elsewhere within 2000 of the
    /// stage's middle; its other defence.
    fn tar_transfer(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.proc {
            0 => {
                if self.party_annihilated(pcs) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.erase_target();
                self.proc = 1;
            }
            1 => {
                if self.frame_now() >= 90 {
                    self.effect_left = ticks::TRANSFER_SCENE;
                    self.anim_held = true; // (its PreDrawAnm draws no frame on while the scene plays)
                    self.proc = 2;
                }
            }
            2 => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.anim_held = false;
                    self.unlock_player();
                    self.proc = 3;
                }
            }
            3 => {
                if self.anm_status {
                    let r = rand_f(rng, 2000.0);
                    let a = rand_f(rng, PI);
                    self.pos = [self.center[0] + r * a.cos(), self.center[1] + r * a.sin(), self.pos[2]];
                    // (the copies rise by themselves: their own transfer runs on)
                    self.set_anim(OUT_ANIM);
                    self.count = 0;
                    self.proc = 4;
                }
            }
            _ => {
                self.count += 1;
                if self.anm_status {
                    let d = if self.tar().def_mode == 0 { 1 } else { 0 };
                    self.set_def_mode(d);
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkSkill`: its spell on the target after its start effect (from 60 ticks).
    fn tar_skill(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if self.target.is_none() {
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
                if cnt >= 60 + ticks::SKILL_START {
                    let id = self.tar().skill;
                    self.deeds.push(Deed::Skill { on: self.target, id });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                if cnt == 50 {
                    self.count = 0;
                    self.proc = 3;
                }
            }
            _ => {
                if cnt == 15 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkMagic`: 0x11C on the target at 75 ticks; 240 more.
    fn tar_magic(&mut self, pcs: &[Pc]) {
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
                self.lock_player();
                self.erase_target();
                self.proc = 1;
            }
            1 => {
                if cnt == 75 {
                    self.deeds.push(Deed::Skill { on: self.target, id: MAGIC });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                if cnt == 240 {
                    self.count = 0;
                    self.proc = 3;
                }
            }
            _ => {
                if cnt == 15 {
                    self.entry_target();
                    self.unlock_player();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkDataDrainAtk`: on the player with the least HP (stream 104).
    fn tar_drain_atk(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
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
                if cnt == 45 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Drain(t));
                    }
                    self.effect_left = ticks::DRAIN_SCENE_TARVOS;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            _ => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.unlock_player();
                    self.entry_target();
                    if let Some(t) = self.valid(pcs, self.target) {
                        self.deeds.push(Deed::Drained(t.id));
                    }
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    fn tar_dash_center(&mut self, pcs: &[Pc]) {
        self.spd_up(50.0, 50.0);
        match self.proc {
            0 => {
                self.erase_target();
                self.proc = 1;
            }
            1 => {
                if self.count > 120 {
                    self.proc = 2;
                    return;
                }
                self.move_dirc = get_dirc(self.pos, self.dash_pos);
                if dist(self.pos, self.dash_pos) < 200.0 {
                    self.proc = 2;
                }
                self.yaw = self.move_dirc;
                self.count += 1;
            }
            _ => {
                self.entry_target();
                self.change_next_pattern(pcs);
            }
        }
    }

    /// `OnThinkChase`: at the player with the least HP, until within 150, 150 ticks, the stage's
    /// edge or their fall.
    fn tar_chase(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 3, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.move_dirc = self.target_dirc;
                self.move_spd = 100.0;
                self.erase_target();
                self.proc = 1;
            }
            1 => {
                let cnt = self.count;
                self.count += 1;
                let gone = !self.alive_target(pcs, self.target);
                if self.target_dist <= 150.0 || cnt >= 150 || !self.tarvos_valid_area() || gone {
                    self.proc = 2;
                    self.entry_target();
                    self.change_next_pattern(pcs);
                    return;
                }
                self.move_dirc = self.target_dirc;
                self.yaw = self.move_dirc;
            }
            _ => {}
        }
    }

    /// `OnThinkEscape`: at 30, sideways from the target (every 32 ticks), toward the middle at the
    /// edge; 300 ticks.
    fn tar_escape(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        self.move_spd = 30.0;
        if cnt & 31 == 0 {
            let d = (self.target_dirc - self.center_dirc).abs();
            let mut md = if d < FRAC_PI_2 { self.target_dirc - FRAC_PI_2 } else { FRAC_PI_2 + self.target_dirc };
            // (the game corrects d, not md, above pi)
            if md < -PI {
                md += TAU;
            }
            self.tar().act_dirc = md;
        }
        let ad = self.tar().act_dirc;
        self.move_dirc = set_dirc(self.move_dirc, ad, 0x100);
        if !self.tarvos_valid_area() {
            self.tar().act_dirc = self.center_dirc;
        }
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                if !self.tarvos_valid_area() {
                    self.move_dirc = self.center_dirc;
                }
                self.proc = 1;
            }
            _ => {
                if cnt == 300 {
                    self.change_next_pattern(pcs);
                    return;
                }
                if self.stop {
                    self.move_spd = 0.0;
                }
            }
        }
        self.yaw = wrap(self.move_dirc);
    }

    fn tar_dead(&mut self) {
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        match self.proc {
            0 => {
                self.erased = true; // (ccDeleteCmnd)
                self.effect_left = ticks::DEAD;
                self.proc = 1;
            }
            1 => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    self.proc = 2;
                    self.exit = true;
                    self.deeds.push(Deed::Exit);
                }
            }
            _ => {}
        }
    }

    /// `ccBoss::IsValidArea` (it has no own): within 2500 of the stage's middle on each axis.
    pub(super) fn tarvos_valid_area(&self) -> bool {
        self.pos[0].abs() < 2500.0 + self.center[0] && self.pos[1].abs() < 2500.0 + self.center[1]
    }
}
