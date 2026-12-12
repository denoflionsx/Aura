//! Fidchell (boss 3, boss04.cpp `ccBoss04`: Vol. 3's group 207). Like Skeith it runs pattern
//! tables (normal, super once its gauge is half full, Epitaph after its Data Drain) through its
//! own `ExecPatternIndex`. Its own move is the prediction: it says which of four it foresees
//! (act 3: its text, then a spell on each player), and a later entry (act 5) brings it down: a
//! meteor storm (boss skill 14), an ice break (2, on the target), a thunderstorm (17) or a ground
//! quake (16). A prediction it has said comes before any other table it changes to.
//!
//! What it chose is told to the copies before the action that shows it (`hint::PREDICT`,
//! `hint::SKILL`), and whether it is a target (`hint::SHOWN`).
//!
//! The predictions end when their effects do (bosseff.cpp: random intervals, each meteor's and
//! bolt's own flight), which the server doesn't run: `ticks::PREDICT` holds their lengths, not
//! measured yet.

use super::{dist, hint, ticks, Aim, Boss, Deed, Pc};
use crate::enemy::AnimPos;
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use std::f32::consts::{FRAC_PI_3, PI, TAU};

/// `boss04NormalActTbl`.
pub(super) static NORMAL: [i32; 42] = [2, 60, 4, 1, 2, 90, 17, 3, 10, 0, 2, 60, 1, 6, 1000, 3, 14, 3, 10, 0, 2, 60, 4, 2, 60, 1, 3, 15, 2, 30, 6, 1000, 2, 90, 4, 2, 90, 1, 2, 120, 17, -1];
/// `boss04SuperActTbl`.
pub(super) static SUPER: [i32; 45] = [2, 60, 16, 3, 17, 2, 30, 10, 0, 2, 90, 6, 1500, 4, 2, 60, 1, 2, 60, 14, 3, 10, 0, 2, 60, 4, 2, 60, 1, 3, 15, 2, 30, 6, 1000, 2, 90, 4, 2, 90, 1, 2, 120, 17, -1];
/// `boss04EpitaphActTbl`.
pub(super) static EPITAPH: [i32; 31] = [2, 60, 6, 1000, 3, 18, 2, 90, 4, 1, 3, 3, 10, 0, 2, 90, 17, 3, 18, 2, 90, 1, 3, 17, 3, 11, 151, 2, 60, 3, -1];

/// The slots of its prediction text's and its prediction's animations past `boss0xAnmTbl`.
pub(super) const TEXT_ANIM: usize = 26;
pub(super) const PREDICT_ANIM: usize = 27;

/// The spells its prediction casts on each player, by the prediction (`OnThinkPrediction`).
const PREDICT_SPELL: [i32; 4] = [0xAB, 0xAA, 0xAD, 0xA9];
/// The boss skill each prediction lands with: meteors, ice, thunder, quake.
const PREDICT_SKILL: [usize; 4] = [14, 2, 17, 16];
/// Its skill attack's spells (`OnThinkSkill`) and its magic's (`OnThinkMagic`).
const SKILLS: [i32; 3] = [0x9D, 0x9E, 0xA0];
const MAGIC: [i32; 4] = [0xE3, 0xDB, 0xCB, 0x103];

#[derive(Clone, Debug, Default)]
pub(super) struct Fidchell {
    pred: i32,
    reserve_pred: bool,
    skill: i32,
    sub_count: i32,
    effect: i32,
    text: AnimPos,
    told_shown: Option<bool>,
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
    fn fid(&mut self) -> &mut Fidchell {
        self.fidchell.as_mut().expect("Fidchell's state")
    }

    /// `ChangePatternTbl`: a prediction said comes first.
    pub(super) fn fidchell_table(&mut self, mode: i32, pcs: &[Pc]) {
        self.pat = match mode {
            0 => &NORMAL,
            1 => &SUPER,
            _ => &EPITAPH,
        };
        self.pat_mode = mode;
        if !self.epitaph && self.fid().reserve_pred {
            self.exec_pattern(15, 0, pcs);
        } else {
            self.fid().reserve_pred = false;
            let t = self.pat;
            self.pat_index = self.exec_pattern_index(t, 0, pcs);
        }
    }

    /// `ccBoss04::ExecPatternIndex`.
    pub(super) fn fidchell_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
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
            14 => {
                self.fid().reserve_pred = true;
                // (the game takes its frame count's: told before the action that shows it)
                let p = (self.rng_pick() % 4) as i32;
                self.fid().pred = p;
                self.deeds.push(Deed::Hint { kind: hint::PREDICT, a: p });
                self.change_action(3, 3, true);
            }
            15 => {
                self.change_action(5, 3, true);
                self.fid().reserve_pred = false;
            }
            9 | 10 | 11 => {
                if pattern != 11 {
                    let ty = tbl[index];
                    index += 1;
                    if ty < 0 {
                        // (a dead member, as the game picks: none in its tables)
                        self.exec_pattern(2, -1, pcs);
                        return index;
                    }
                    self.target = self.select_target(pcs, ty, 999999.0);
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
                    let s = SKILLS[(self.rng_pick() % 3) as usize];
                    self.fid().skill = s;
                    self.deeds.push(Deed::Hint { kind: hint::SKILL, a: s });
                    self.change_action(24, 3, true);
                } else {
                    let id = tbl[index];
                    index += 1;
                    let on = if pattern == 9 { self.target } else { None };
                    self.deeds.push(Deed::Skill { on, id });
                    self.skill_left = ticks::SKILL;
                    self.exec_pattern(2, -2, pcs);
                }
            }
            1 => {
                let n = if self.epitaph { 13 } else { 4 };
                self.change_action(n, 3, true);
            }
            16 => self.change_action(6, 3, true),
            17 => self.change_action(22, 3, true),
            18 => {
                let s = MAGIC[(self.rng_pick() % 4) as usize];
                self.fid().skill = s;
                self.deeds.push(Deed::Hint { kind: hint::SKILL, a: s });
                self.change_action(25, 3, true);
            }
            _ => return self.base_pattern(tbl, start, pcs),
        }
        index
    }

    /// One tick of `ccBoss04::Think`.
    pub(super) fn fidchell_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        let _ = rng;
        match self.act {
            0 => self.think_neutral(pcs),
            7 => self.fid_dash_center(pcs),
            1 | 2 => {
                let n = if self.epitaph { 12 } else { 0 };
                self.change_action(n, 1, true);
                self.spd_down(0.0, 5.0);
            }
            5 => self.fid_exec_prediction(pcs),
            4 => self.fid_wave(pcs, 44, 59),
            3 => self.fid_prediction(pcs),
            6 => self.fid_drain_atk(pcs),
            11 => {
                self.cheat_hp = false;
                self.fidchell_table(2, pcs);
                self.change_action(12, 3, true);
                self.move_spd = 0.0;
            }
            12 => {
                self.count += 1;
                self.think_neutral(pcs);
            }
            13 => self.fid_wave(pcs, 40, 55),
            14 => self.fid_dead(),
            20 => self.change_next_pattern(pcs),
            22 => self.fid_back_dash(pcs),
            23 | 21 => {} // (its jump is empty; its transfer no table reaches)
            16 => self.fid_escape(pcs),
            18 => self.fid_chase(pcs),
            24 => self.fid_skill(pcs),
            25 => self.fid_magic(pcs),
            _ => self.change_action(0, 0, true),
        }
    }

    pub(super) fn fidchell_after(&mut self) {
        let shown = !self.erased;
        if self.fid().told_shown != Some(shown) {
            self.fid().told_shown = Some(shown);
            self.deeds.push(Deed::Hint { kind: hint::SHOWN, a: shown as i32 });
        }
    }

    /// Fidchell's own part of a hit (`ccBoss04::Affect` 1, 3): half its gauge, its super table.
    pub(super) fn fidchell_struck(&mut self, pcs: &[Pc]) {
        if self.pat_mode == 0 && self.pp >= self.max_pp >> 1 {
            self.fidchell_table(1, pcs);
        }
    }

    /// `OnThinkWave`, `OnThinkEpitaphWave`: from frame `from` of its own animation the wave's
    /// (boss skill 13 at frame `hit`).
    fn fid_wave(&mut self, pcs: &[Pc], from: u32, hit: u32) {
        match self.proc {
            0 => {
                self.wave = Some(AnimPos::default());
                self.proc = 1;
            }
            _ => {
                let f = self.frame_now();
                if f < from {
                    return;
                }
                if f == hit {
                    self.deeds.push(Deed::Damage { skill: 13, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                }
                let done = self.forward_wave();
                if self.anm_status && done {
                    self.wave = None;
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkPrediction`: what it foresees said (its text), then a spell on each player.
    fn fid_prediction(&mut self, pcs: &[Pc]) {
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
                    self.lock_player();
                    self.erase_target();
                } else if cnt >= 45 {
                    self.count = 0;
                    self.proc = 1;
                }
            }
            1 => {
                if cnt >= 15 {
                    self.proc = 2;
                }
            }
            2 => {
                self.fid().text = AnimPos::default();
                self.proc = 3;
            }
            3 => {
                let a = self.anims.get(TEXT_ANIM).cloned();
                let done = match a {
                    Some(a) => self.fid().text.forward(&a, 256).0,
                    None => true,
                };
                if done {
                    let t = self.select_target(pcs, 0, 999999.0);
                    if self.alive_target(pcs, t) {
                        self.target = t;
                        self.calc_target_info(pcs);
                    }
                    self.count = 0;
                    self.proc = 4;
                }
            }
            4 => {
                if cnt == 0 {
                    let id = PREDICT_SPELL[self.fid().pred as usize & 3];
                    for p in pcs.iter().filter(|p| !p.dead) {
                        self.deeds.push(Deed::Skill { on: Some(p.id), id });
                    }
                    self.skill_left = ticks::SKILL;
                } else if cnt == 60 {
                    self.count = 0;
                    self.proc = 5;
                }
            }
            5 => {
                self.proc = 6;
                self.count = 0;
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkExecPrediction`: its prediction comes down.
    fn fid_exec_prediction(&mut self, pcs: &[Pc]) {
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
                    self.erase_target();
                    self.lock_player();
                    self.yaw = self.center_dirc;
                } else if count == 30 {
                    self.set_anim(PREDICT_ANIM);
                    self.fid().sub_count = 0;
                    self.count = 0;
                    self.proc = 1;
                }
            }
            1 => {
                if self.anm_status {
                    self.yaw = self.target_dirc;
                    self.proc = 2;
                    let p = self.fid().pred as usize & 3;
                    self.fid().effect = ticks::PREDICT[p];
                    if p == 1 && !self.alive_target(pcs, self.target) {
                        // (OnIceBreak: on another target, or none)
                        self.target = self.select_target(pcs, 0, 999999.0);
                        if self.target.is_none() {
                            self.change_next_pattern(pcs);
                            return;
                        }
                        self.calc_target_info(pcs);
                    }
                }
            }
            2 => {
                self.fid().effect -= 1;
                if self.fid().effect <= 0 {
                    let p = self.fid().pred as usize & 3;
                    let aim = if p == 1 { Aim::At(self.target_pos) } else { Aim::At(self.pos) };
                    self.deeds.push(Deed::Damage { skill: PREDICT_SKILL[p], aim, atk: None, drain: [0, 0] });
                    if p == 1 {
                        self.entry_target();
                        self.unlock_player();
                    }
                    self.proc = 3;
                }
            }
            _ => {
                // (its transparency is whole again at once: PREDICTION_T::Init's 1)
                self.unlock_player();
                self.entry_target();
                self.change_next_pattern(pcs);
            }
        }
    }

    fn fid_drain_atk(&mut self, pcs: &[Pc]) {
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
                self.count = 0;
            }
            1 => {
                if cnt == 45 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Drain(t));
                    }
                    self.effect_left = ticks::DRAIN_SCENE_FIDCHELL;
                    self.proc = 2;
                }
            }
            _ => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    if let Some(t) = self.valid(pcs, self.target) {
                        self.deeds.push(Deed::Drained(t.id));
                    }
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    fn fid_dash_center(&mut self, pcs: &[Pc]) {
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

    /// `OnThinkBackDash`: away and from side to side of the camera's view (the target's, here).
    fn fid_back_dash(&mut self, pcs: &[Pc]) {
        let c = self.count;
        self.count += 1;
        let cam = self.cam_yaw(pcs);
        if c == 0 {
            self.erase_target();
            self.spd_up(150.0, 150.0);
            if !self.fidchell_valid_area() {
                self.move_dirc = wrap(PI + cam);
            }
            return;
        }
        if !self.fidchell_valid_area() {
            self.move_dirc = self.center_dirc;
        }
        if self.count % 10 == 0 {
            self.move_dirc = wrap(if self.proc != 0 { FRAC_PI_3 + cam } else { cam - FRAC_PI_3 });
            self.proc ^= 1;
        }
        if self.count > 30 {
            self.entry_target();
            self.move_spd = 0.0;
            self.move_vec = [0.0; 3];
            self.change_next_pattern(pcs);
        }
    }

    fn fid_chase(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                if !self.alive_target(pcs, self.target) {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.change_next_pattern(pcs);
                        return;
                    }
                }
                self.calc_target_info(pcs);
                self.erase_target();
                self.move_dirc = self.target_dirc;
                self.move_spd = 100.0;
                self.proc = 1;
            }
            _ => {
                let cnt = self.count;
                self.count += 1;
                if self.target_dist < 200.0 || cnt > 150 {
                    self.entry_target();
                    self.change_next_pattern(pcs);
                    return;
                }
                if !self.fidchell_valid_area() {
                    self.entry_target();
                    self.exec_pattern(6, 500, pcs);
                    return;
                }
            }
        }
        self.yaw = self.move_dirc;
    }

    /// `OnThinkEscape`: at 100, then 50, as it was going (the way it works out away from the
    /// target is never used, as the game has it).
    fn fid_escape(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.move_spd = 100.0;
                self.proc = 1;
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c >= 150 || self.target_dist > 1500.0 {
                    self.change_next_pattern(pcs);
                    return;
                }
                if self.count > 60 {
                    self.move_spd = 50.0;
                }
                if self.count >= 30 && !self.fidchell_valid_area() {
                    self.exec_pattern(6, 1500, pcs);
                    return;
                }
                if self.stop {
                    self.move_spd = 0.0;
                }
            }
        }
        self.yaw = set_dirc(self.yaw, self.move_dirc, 0x100);
    }

    fn fid_skill(&mut self, pcs: &[Pc]) {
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
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c >= ticks::SKILL_START {
                    let id = self.fid().skill;
                    self.deeds.push(Deed::Skill { on: self.target, id });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                let c = self.count;
                self.count += 1;
                if c == 50 {
                    self.count = 0;
                    self.proc = 3;
                }
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.unlock_player();
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    fn fid_magic(&mut self, pcs: &[Pc]) {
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
                if cnt == 60 {
                    let id = self.fid().skill;
                    self.deeds.push(Deed::Skill { on: self.target, id });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                let wt = match self.fid().skill {
                    0xE3 => 60,
                    0xDB | 0xCB => 150,
                    _ => 90,
                };
                if cnt == wt {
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

    fn fid_dead(&mut self) {
        match self.proc {
            0 => {
                self.move_spd = 0.0;
                self.move_vec = [0.0; 3];
                self.erased = true; // (ccDeleteCmnd)
                self.effect_left = ticks::DEAD;
                self.proc = 1;
            }
            1 => {
                if self.effect_left > 0 {
                    self.effect_left -= 1;
                }
                if self.anm_status && self.effect_left == 0 {
                    self.proc = 2;
                    self.exit = true;
                    self.deeds.push(Deed::Exit);
                }
            }
            _ => {}
        }
    }

    /// `ccBoss::IsValidArea` (it has no own): within 2500 of the stage's middle on each axis.
    pub(super) fn fidchell_valid_area(&self) -> bool {
        self.pos[0].abs() < 2500.0 + self.center[0] && self.pos[1].abs() < 2500.0 + self.center[1]
    }
}
