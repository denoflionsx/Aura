//! Macha (boss 5, boss06.cpp `ccBoss06`: Vol. 4's group 307). It runs pattern tables (normal;
//! expert once its gauge is half full: boss06.cpp's `SetPatternMode(2)`, its super table being
//! empty; Epitaph after its Data Drain) through its own `ExecPatternIndex`. Its own moves: the
//! light ball (act 3: a ball charged over its head falls on the target, boss skill 21), its
//! charm (act 5: 0x9F on every player), its wave (boss skill 22, which drains SP), its skill
//! attack (0xA1 on the player with the highest attack), its magic (0xE4, 0xDC, 0xCC, 0x104), its
//! drain on a player (stream 98), its chase (the highest attack), escape and dash.
//!
//! A hit doesn't care whether it locks the players (`ccBoss06::Affect` has no such check), and
//! it flinches only standing (`CheckActNum` 0), keeping its stop time.
//!
//! What it chose is told to the copies before the action that shows it (`hint::SKILL`), and
//! whether it is a target (`hint::SHOWN`).

use super::{dist, hint, ticks, Aim, Boss, Deed, Pc};
use crate::enemy::AnimPos;
use crate::motion::{dirc as get_dirc, set_dirc};
use std::f32::consts::{FRAC_PI_2, PI, TAU};

/// `boss06NormalActTbl`.
pub(super) static NORMAL: [i32; 18] = [2, 90, 4, 1, 3, 2, 60, 10, -1, 4, 1, 2, 120, 18, 2, 120, 14, -1];
/// `boss06ExpertActTbl`.
pub(super) static EXPERT: [i32; 21] = [2, 150, 17, 3, 10, -1, 2, 60, 4, 15, 3, 2, 120, 18, 3, 14, 2, 150, 4, 1, -1];
/// `boss6EpitaphActTbl`.
pub(super) static EPITAPH: [i32; 18] = [2, 90, 4, 1, 3, 2, 60, 18, 1, 2, 60, 10, -1, 2, 60, 11, 151, -1];

/// The slot of its light ball's charge (`ANM_ex61efc0`) past `BOSS06AnmTbl`.
pub(super) const CHARGE_ANIM: usize = 25;

/// Its skill attack's spell, and its magic's.
const SKILL: i32 = 0xA1;
const MAGIC: [i32; 4] = [0xE4, 0xDC, 0xCC, 0x104];
/// The stream its drain on a player plays (its `OpenDrainMenu`).
pub(super) const DRAIN_STREAM: i32 = 98;

#[derive(Clone, Debug, Default)]
pub(super) struct Macha {
    skill: i32,
    charge: AnimPos,
    ball_z: f32,
    ball_spd: f32,
    act_dirc: f32,
    told_shown: Option<bool>,
}

impl Boss {
    fn mac(&mut self) -> &mut Macha {
        self.macha.as_mut().expect("Macha's state")
    }

    /// `ccBoss06::SetPatternMode`: 0 normal, 2 expert, 3 Epitaph (1, its empty super, unused).
    pub(super) fn macha_table(&mut self, mode: i32, pcs: &[Pc]) {
        self.pat = match mode {
            0 => &NORMAL,
            2 => &EXPERT,
            _ => &EPITAPH,
        };
        self.pat_mode = mode;
        let t = self.pat;
        self.pat_index = self.exec_pattern_index(t, 0, pcs);
    }

    /// `ccBoss06::ExecPatternIndex`.
    pub(super) fn macha_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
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
            14 => self.change_action(3, 3, true),
            15 => self.change_action(5, 3, true),
            16 => self.change_action(6, 3, true),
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
            17 => self.change_action(23, 3, true),
            18 => {
                // (its magic's spell: OnThinkMagic's draw from the frame count, told first)
                let s = MAGIC[(self.rng_pick() % 4) as usize];
                self.mac().skill = s;
                self.deeds.push(Deed::Hint { kind: hint::SKILL, a: s });
                self.change_action(24, 3, true);
            }
            _ => return self.base_pattern(tbl, start, pcs),
        }
        index
    }

    /// One tick of `ccBoss06::Think`.
    pub(super) fn macha_tick(&mut self, pcs: &[Pc]) {
        match self.act {
            0 => self.think_neutral(pcs),
            1 | 2 => self.mac_damage(),
            3 => self.mac_light_ball(pcs),
            4 => self.mac_wave(pcs),
            7 => self.mac_dash_center(pcs),
            5 => self.mac_charm(pcs),
            // (its eye laser: no table reaches it)
            6 => self.change_action(0, 1, true),
            18 => self.mac_chase(pcs),
            14 => self.mac_dead(),
            11 => {
                self.cheat_hp = false;
                self.hp = 6000;
                self.max_hp = 6000;
                self.macha_table(3, pcs);
                self.change_action(12, 3, true);
                self.move_spd = 0.0;
            }
            12 => {
                self.count += 1;
                self.think_neutral(pcs);
            }
            13 => self.mac_epitaph_wave(),
            16 => self.mac_escape(pcs),
            22 => self.mac_skill(pcs),
            23 => self.mac_drain_atk(pcs),
            24 => self.mac_magic(pcs),
            // (its back dash and transfer: no table reaches them)
            _ => self.change_action(0, 0, true),
        }
    }

    /// After its move: its protection's count held while it locks the players or hides (its
    /// `Main`), and whether it is a target told to the copies.
    pub(super) fn macha_after(&mut self) {
        if (self.lock || self.erased) && !self.epitaph && self.pp_count > 0 {
            self.pp_count += 1;
        }
        let shown = !self.erased;
        if self.mac().told_shown != Some(shown) {
            self.mac().told_shown = Some(shown);
            self.deeds.push(Deed::Hint { kind: hint::SHOWN, a: shown as i32 });
        }
    }

    /// `ccBoss06::Affect` 1, 3: no check of its lock or forbid; it flinches only standing (act
    /// 0), its stop time kept; its expert table once its gauge is half full.
    pub(super) fn macha_struck(&mut self, t: i32, dmg: i32, pcs: &[Pc], parity: bool) {
        if self.party_annihilated(pcs) || dmg < 0 {
            return;
        }
        let mut hp = self.hp;
        if self.cheat_hp {
            hp -= dmg / 10;
            if hp < self.max_hp / 2 {
                hp = self.max_hp / 2;
            }
        } else {
            hp -= dmg;
        }
        if hp <= 0 {
            hp = 0;
            self.move_spd = 0.0;
            self.move_vec = [0.0; 3];
            self.change_action(14, 2, true);
        } else if t == 1 && self.act == 0 {
            let (st, sc) = (self.stop_time, self.stop_counter);
            self.change_action(if parity { 1 } else { 2 }, 0, true);
            self.stop_time = st;
            self.stop_counter = sc;
        }
        self.hp = hp;
        if self.pp >= self.max_pp >> 1 && self.pat_mode == 0 {
            self.macha_table(2, pcs);
        }
    }

    /// `OnThinkDamage`: its hurt animation, the stop time counting on.
    fn mac_damage(&mut self) {
        if self.proc == 0 {
            self.proc = 1;
        }
        if self.stop_time > 0 && self.stop_time != self.stop_counter {
            self.stop_counter += 1;
        }
        if self.anm_status {
            let (st, sc) = (self.stop_time, self.stop_counter);
            self.change_action(0, 0, true);
            self.stop_time = st;
            self.stop_counter = sc;
        }
    }

    /// `OnThinkLightBall`: the ball charges 550 over it (from frame 20 of its animation, until
    /// the charge's animation ends), then falls toward the target ever faster (100, 2.5 more a
    /// tick, at most 500, at the angle down to them) and lands: boss skill 21 at their place.
    fn mac_light_ball(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                let g = self.mac();
                g.ball_spd = 100.0;
                g.ball_z = 550.0;
                g.charge = AnimPos::default();
                self.lock_player();
                self.erase_target();
                self.yaw = self.target_dirc;
                self.proc = 1;
            }
            1 => {
                if self.frame_now() >= 20 {
                    let done = match self.anims.get(CHARGE_ANIM).cloned() {
                        Some(a) => self.mac().charge.forward(&a, 256).0,
                        None => true,
                    };
                    if done {
                        self.proc = 2;
                    }
                }
            }
            2 => {
                let tan = 550f32.atan2(self.target_dist);
                let g = self.mac();
                g.ball_z -= g.ball_spd * tan.sin();
                g.ball_spd = (g.ball_spd + 2.5).min(500.0);
                if g.ball_z <= 0.0 {
                    g.ball_z = 0.0;
                    self.deeds.push(Deed::Damage { skill: 21, aim: Aim::At(self.target_pos), atk: None, drain: [0, 0] });
                    self.count = 0;
                    self.proc = 3;
                }
            }
            3 => {
                let c = self.count;
                self.count += 1;
                if c >= 60 && self.anm_status {
                    self.count = 0;
                    self.proc = 4;
                }
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.entry_target();
                    self.unlock_player();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkWave`: from frame 40 the wave's animation; boss skill 22 (draining SP) 16 ticks on.
    fn mac_wave(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.wave = Some(AnimPos::default());
                self.proc = 1;
            }
            _ => {
                let f = self.frame_now();
                if f < 40 {
                    return;
                }
                if f != 40 {
                    let c = self.count;
                    self.count += 1;
                    if c == 15 {
                        self.deeds.push(Deed::Damage { skill: 22, aim: Aim::At(self.pos), atk: None, drain: [0, 100] });
                    }
                }
                let done = self.forward_wave();
                if done && self.anm_status {
                    self.wave = None;
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    /// `OnThinkEpitaphWave`: from frame 35, boss skill 22 15 ticks on; back to its Epitaph stand.
    fn mac_epitaph_wave(&mut self) {
        match self.proc {
            0 => {
                self.wave = Some(AnimPos::default());
                self.proc = 1;
            }
            _ => {
                if self.frame_now() < 35 {
                    return;
                }
                let c = self.count;
                self.count += 1;
                if c != 0 && self.count == 15 {
                    self.deeds.push(Deed::Damage { skill: 22, aim: Aim::At(self.pos), atk: None, drain: [0, 100] });
                }
                let done = self.forward_wave();
                if self.anm_status && done {
                    self.wave = None;
                    self.change_action(12, 3, true);
                }
            }
        }
    }

    /// `OnThinkCharm`: at frame 95 of its animation 0x9F on every player standing.
    fn mac_charm(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                if !pcs.iter().any(|p| !p.dead) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.lock_player();
                self.erase_target();
                self.yaw = self.target_dirc;
                self.proc = 1;
            }
            1 => {
                if self.frame_now() == 95 {
                    for p in pcs.iter().filter(|p| !p.dead) {
                        self.deeds.push(Deed::Skill { on: Some(p.id), id: 0x9F });
                    }
                    self.skill_left = ticks::SKILL;
                } else if self.anm_status {
                    self.count = 0;
                    self.proc = 2;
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

    fn mac_chase(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 4, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.erase_target();
                self.move_dirc = self.target_dirc;
                self.move_spd = 100.0;
                self.proc = 1;
            }
            _ => {
                if self.target_dist < 300.0 || cnt > 300 {
                    self.entry_target();
                    self.change_next_pattern(pcs);
                    return;
                }
                if !self.macha_valid_area() {
                    self.entry_target();
                    self.exec_pattern(6, 500, pcs);
                    return;
                }
            }
        }
        self.move_dirc = self.target_dirc;
        self.yaw = self.move_dirc;
    }

    fn mac_dash_center(&mut self, pcs: &[Pc]) {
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

    /// `OnThinkEscape`: at 30, sideways from the target (every 32 ticks), toward the middle at the
    /// edge; 300 ticks.
    fn mac_escape(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        self.move_spd = 30.0;
        if cnt & 0x1F == 0 {
            let d = (self.target_dirc - self.center_dirc).abs();
            let mut md = if d < FRAC_PI_2 { self.target_dirc - FRAC_PI_2 } else { FRAC_PI_2 + self.target_dirc };
            // (the game corrects d, not md, above pi)
            if md < -PI {
                md += TAU;
            }
            self.mac().act_dirc = md;
        }
        let ad = self.mac().act_dirc;
        self.move_dirc = set_dirc(self.move_dirc, ad, 0x100);
        if !self.macha_valid_area() {
            self.mac().act_dirc = self.center_dirc;
        }
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                if !self.macha_valid_area() {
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
        self.yaw = self.move_dirc;
    }

    /// `OnThinkSkill`: 0xA1 on the player with the highest attack, after its start effect.
    fn mac_skill(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 4, 999999.0);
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
                if cnt >= 45 {
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                // (its start effect's end: at least 15, taken as Fidchell's)
                if cnt >= 15.max(ticks::SKILL_START) {
                    self.deeds.push(Deed::Skill { on: self.target, id: SKILL });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 3;
                }
            }
            3 => {
                if cnt == 50 {
                    self.count = 0;
                    self.proc = 4;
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

    fn mac_magic(&mut self, pcs: &[Pc]) {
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
                if cnt == 45 {
                    let id = self.mac().skill;
                    self.deeds.push(Deed::Skill { on: self.target, id });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                let wt = match self.mac().skill {
                    0xE4 => 90,
                    0xCC => 150,
                    _ => 120,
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

    fn mac_drain_atk(&mut self, pcs: &[Pc]) {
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
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if cnt == 45 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Drain(t));
                    }
                    self.effect_left = ticks::DRAIN_SCENE_MACHA;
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

    /// `OnThinkDead`: out of the target list, gone when its death effect ends.
    fn mac_dead(&mut self) {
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
    pub(super) fn macha_valid_area(&self) -> bool {
        self.pos[0].abs() < 2500.0 + self.center[0] && self.pos[1].abs() < 2500.0 + self.center[1]
    }
}
