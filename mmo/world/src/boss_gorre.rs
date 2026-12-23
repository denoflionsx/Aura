//! Gorre (boss 4, boss05.cpp `ccBoss05`: Vol. 3's group 218). The boss itself is unseen and
//! can't be hit (`OffBodyHit`, its `Affect` empty): its two brothers (`ccBoss05Brother`, tables 40
//! and 41: one shrugs off physical hits, the other magic) circle it and are what the players
//! hit. They share its HP and gauge (`SendMessage` 0). It runs pattern tables (normal; super at
//! half its gauge; Epitaph) through its own `ExecPatternIndex`; each change of its action orders
//! the brothers (`ccBoss05::ChangeAction`), and some actions are theirs to end: their wave
//! (boss skill 18 from each), their tornado (it moves onto the target, a spell at its height),
//! their death. Its own: the curse (`OnThinkKerse`: boss skill 19 on the target), the talk (a
//! scene, stream 71, then boss skill 20), its drain on a player (stream 72), its skill attack
//! and magic, chase, escape, wander, dash.
//!
//! The brothers are parts 0 and 1 on the wire (`boss::WIRE_ID + 1 + n`, as Magus's leaves);
//! the copies' brothers follow their own orders from the boss's actions.

use super::{dist, hint, ticks, Aim, Boss, Deed, Pc};
use crate::enemy::AnimPos;
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use std::f32::consts::{FRAC_PI_2, FRAC_PI_4, PI, TAU};

/// `boss05NormalActTbl`.
pub(super) static NORMAL: [i32; 39] = [2, 90, 4, 2, 60, 1, 2, 150, 10, -1, 2, 60, 3, 2, 150, 15, 2, 60, 4, 2, 90, 1, 3, 17, 2, 120, 10, -1, 2, 150, 4, 2, 60, 1, 3, 2, 150, 16, -1];
/// `boss05SuperActTbl`.
pub(super) static SUPER: [i32; 51] = [
    2, 90, 18, 2, 120, 3, 4, 2, 60, 1, 3, 10, -1, 4, 1, 2, 120, 17, 2, 150, 4, 2, 90, 1, 3, 15, 3, 10, -1, 2, 45, 17, 2, 60, 4, 2, 60, 1, 3, 2, 60, 10, -1, 2, 45, 16, 2, 150, 4, 1, -1,
];
/// `boss05EpitaphActTbl`.
pub(super) static EPITAPH: [i32; 26] = [2, 90, 4, 2, 60, 1, 3, 10, -1, 2, 60, 3, 11, 151, 2, 150, 3, 19, 2, 60, 4, 2, 60, 1, 19, -1];

/// The brothers' tables (`ccGetBossParam`), plus then minus.
pub const BROTHER_TABLES: [i32; 2] = [40, 41];
pub const BROTHERS: usize = 2;
/// The slots of the brothers' wave animations past `Boss05AnmTbl` (`ANM_ex51act2`, `ex52act2`);
/// their Epitaph wave's is the boss's own 13 (`ANM_ex5xact`).
pub(super) const BROTHER_WAVE: usize = 25;
const EPITAPH_WAVE: usize = 13;

const SKILLS: [i32; 4] = [0x9D, 0x9E, 0x9F, 0xA0];
const MAGIC: [i32; 4] = [0xC8, 0xD4, 0xE8, 0x108];

#[derive(Clone, Debug, Default)]
struct Brother {
    /// Where it is from the boss (`m_posB`).
    pos_b: [f32; 3],
    prev_b: [f32; 3],
    spd_b: f32,
    dirc_b: f32,
    act: i32,
    forbid: i32,
    proc: i32,
    count: i32,
    rad: f32,
    rad_spd: f32,
    rad_accel: f32,
    fade: f32,
    anim: AnimPos,
    anim_slot: Option<usize>,
    anm_status: bool,
    wave: AnimPos,
    flag: [bool; 8],
    shown: bool,
    exit: bool,
    effect: i32,
    spell_cast: bool,
}

#[derive(Clone, Debug, Default)]
pub(super) struct Gorre {
    bro: [Brother; 2],
    skill: i32,
    fade: f32,
    effect: i32,
    talk_left: i32,
    act_dirc: f32,
    told_shown: Option<bool>,
}

impl Gorre {
    pub(super) fn new() -> Gorre {
        let mut g = Gorre::default();
        for (n, b) in g.bro.iter_mut().enumerate() {
            b.pos_b = [if n == 0 { 300.0 } else { -300.0 }, 0.0, 0.0];
            b.shown = true;
            b.fade = 1.0;
            b.rad_spd = 0.087266468;
            b.rad_accel = 0.17453294;
        }
        g
    }
}

fn wrap(mut a: f32) -> f32 {
    if a < -PI {
        a += TAU;
    } else if a > PI {
        a -= TAU;
    }
    a
}

fn rot(p: [f32; 3], a: f32) -> [f32; 3] {
    let (s, c) = a.sin_cos();
    [p[0] * c - p[1] * s, p[0] * s + p[1] * c, p[2]]
}

impl Boss {
    fn gor(&mut self) -> &mut Gorre {
        self.gorre.as_mut().expect("Gorre's state")
    }

    /// Brother `n` as a target: its place, while it is one.
    pub fn brother(&self, n: usize) -> Option<[f32; 3]> {
        let g = self.gorre.as_ref()?;
        let b = g.bro.get(n)?;
        (b.shown && !b.exit && !self.exit).then(|| self.brother_pos(n))
    }

    fn brother_pos(&self, n: usize) -> [f32; 3] {
        let b = &self.gorre.as_ref().unwrap().bro[n];
        [self.pos[0] + b.pos_b[0], self.pos[1] + b.pos_b[1], self.pos[2] + b.pos_b[2]]
    }

    /// `SetPatternMode`.
    pub(super) fn gorre_table(&mut self, mode: i32, pcs: &[Pc]) {
        self.pat = match mode {
            0 => &NORMAL,
            1 => &SUPER,
            _ => &EPITAPH,
        };
        self.pat_mode = mode;
        let t = self.pat;
        self.pat_index = self.exec_pattern_index(t, 0, pcs);
    }

    /// `ccBoss05::ChangeAction`'s second half, whether the action changed or not: the brothers
    /// take its order (`ccBoss05Brother::Order`).
    pub(super) fn gorre_order(&mut self, on: i16) {
        let on = on as i32;
        for n in 0..BROTHERS {
            match on {
                0 | 15 => self.bro_change(n, 0, 1),
                4 => {
                    self.gor().bro[n].wave = AnimPos::default();
                    self.bro_change(n, 4, 3);
                }
                3 | 5 => self.bro_change(n, 15, 3),
                _ => self.bro_change(n, on, 3),
            }
        }
    }

    fn bro_change(&mut self, n: usize, act: i32, forbid: i32) {
        let b = &mut self.gor().bro[n];
        let chg = match forbid {
            0 => b.forbid == 0,
            1 => {
                b.forbid = 0;
                true
            }
            _ => {
                b.forbid = forbid;
                true
            }
        };
        if !chg {
            return;
        }
        b.act = act;
        b.proc = 0;
        b.count = 0;
        // (its animation from its table: nut 0, 12, death 14; none the server times)
        b.anim_slot = None;
        b.anm_status = false;
    }

    /// `ccBoss05::ExecPatternIndex`.
    pub(super) fn gorre_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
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
            1 => {
                let n = if self.epitaph { 13 } else { 4 };
                self.change_action(n, 3, true);
            }
            15 => self.change_action(3, 3, true),
            16 => self.change_action(5, 3, true),
            10 => {
                index += 1;
                // (its skill attack's spell: OnThinkSkill's draw, told before it shows it)
                let s = SKILLS[(self.rng_pick() & 3) as usize];
                self.gor().skill = s;
                self.deeds.push(Deed::Hint { kind: hint::SKILL, a: s });
                self.change_action(20, 3, true);
            }
            9 | 11 => {
                if pattern == 9 {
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
                let id = tbl[index];
                index += 1;
                // (11: on both brothers, as the minus casts it; the boss's own)
                let on = if pattern == 9 { self.target } else { None };
                self.deeds.push(Deed::Skill { on, id });
                self.skill_left = ticks::SKILL;
                self.exec_pattern(2, 60, pcs);
            }
            17 => self.change_action(21, 3, true),
            18 => self.change_action(6, 3, true),
            19 => {
                let s = MAGIC[(self.rng_pick() & 3) as usize];
                self.gor().skill = s;
                self.deeds.push(Deed::Hint { kind: hint::SKILL, a: s });
                self.change_action(22, 3, true);
            }
            _ => return self.base_pattern(tbl, start, pcs),
        }
        index
    }

    /// `ccBoss05::IsValidArea`: within 2500 of the stage's middle on each axis (as the base's).
    pub(super) fn gorre_valid_area(&self) -> bool {
        self.pos[0].abs() < 2500.0 + self.center[0] && self.pos[1].abs() < 2500.0 + self.center[1]
    }

    /// One tick of `ccBoss05::Think`.
    pub(super) fn gorre_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        // (the curse draws its own animation on, and nothing else does: twice a tick, the server's ended
        // and hit 1.5 s before the game's, and cut each player's copy short with the stage still dark)
        self.anim_held = self.act == 3;
        match self.act {
            0 | 15 => self.think_neutral(pcs),
            1 | 2 => {
                let n = if self.epitaph { 12 } else { 0 };
                self.change_action(n, 1, true);
                self.spd_down(0.0, 5.0);
            }
            3 => self.gor_kerse(pcs),
            4 | 13 => {
                // (the brothers' wave: the boss counts, holding its protection's count)
                if self.act == 4 && self.pp_count > 0 {
                    self.pp_count += 1;
                }
                if self.proc == 0 {
                    for n in 0..BROTHERS {
                        self.gor().bro[n].shown = false;
                    }
                    self.proc = 1;
                }
                self.count += 1;
            }
            5 => self.gor_talk(pcs),
            6 => self.gor_drain_atk(pcs),
            11 => {
                self.cheat_hp = false; // (SendMessage 13's)
                self.change_action(12, 3, true);
                self.gorre_table(2, pcs);
            }
            12 => {
                self.count += 1;
                self.think_neutral(pcs);
            }
            14 => {
                if self.proc == 0 {
                    // (the brothers either side of it, across the stage's middle)
                    let d = wrap(self.center_dirc + FRAC_PI_2);
                    let p0 = rot([300.0, 0.0, 0.0], FRAC_PI_2 + d);
                    let d = wrap(self.center_dirc - FRAC_PI_2);
                    let p1 = rot([300.0, 0.0, 0.0], FRAC_PI_2 + d);
                    let g = self.gor();
                    g.bro[0].pos_b = p0;
                    g.bro[1].pos_b = p1;
                    self.move_spd = 0.0;
                    self.move_vec = [0.0; 3];
                    self.proc = 1;
                }
            }
            18 => self.gor_chase(pcs),
            16 => self.gor_escape(pcs),
            20 => self.gor_skill(pcs),
            21 => {
                if self.proc == 0 {
                    self.target = self.select_target(pcs, 3, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, -1, pcs);
                        return;
                    }
                    self.calc_target_info(pcs);
                    self.lock_player();
                    self.gor_hide_brothers();
                    self.count = 0;
                    self.proc = 1;
                }
            }
            7 => self.gor_dash_center(pcs),
            8 => self.gor_wander(pcs, rng),
            22 => self.gor_magic(pcs),
            _ => {}
        }
    }

    /// After its move: its brothers (`Slave`), its protection's count held while it locks the
    /// players, what the copies are told.
    pub(super) fn gorre_after(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        if self.lock && self.pp_count > 0 {
            self.pp_count += 1;
        }
        for n in 0..BROTHERS {
            self.bro_tick(n, pcs, rng);
        }
        let shown = self.gorre.as_ref().unwrap().bro.iter().any(|b| b.shown && !b.exit);
        if self.gor().told_shown != Some(shown) {
            self.gor().told_shown = Some(shown);
            self.deeds.push(Deed::Hint { kind: hint::SHOWN, a: shown as i32 });
        }
    }

    fn gor_hide_brothers(&mut self) {
        for b in &mut self.gor().bro {
            b.shown = false;
        }
    }

    fn gor_show_brothers(&mut self) {
        for b in &mut self.gor().bro {
            if !b.exit {
                b.shown = true;
            }
        }
    }

    /// `ccBoss05::SendMessage`'s messages from the brothers (each when both have sent it).
    fn gor_message(&mut self, msg: usize, pcs: &[Pc]) {
        let g = self.gorre.as_ref().unwrap();
        if !(g.bro[0].flag[msg] && g.bro[1].flag[msg]) {
            return;
        }
        match msg {
            2 | 6 => {
                if msg == 2 {
                    for b in &mut self.gor().bro {
                        b.flag[2] = false;
                    }
                }
                self.unlock_player();
                self.gor_show_brothers();
                self.change_next_pattern(pcs);
            }
            5 => {
                // their tornado: it moves onto the target
                self.pos = self.target_pos;
                for b in &mut self.gor().bro {
                    b.flag[5] = false;
                }
            }
            7 => {
                if self.alive_target(pcs, self.target) {
                    let id = MAGIC[(self.rng_pick() & 3) as usize];
                    self.deeds.push(Deed::Skill { on: self.target, id });
                    self.skill_left = ticks::SKILL;
                }
                for b in &mut self.gor().bro {
                    b.flag[7] = false;
                }
            }
            4 => {
                self.exit = true;
                self.deeds.push(Deed::Exit);
                for b in &mut self.gor().bro {
                    b.flag[4] = false;
                }
            }
            _ => {}
        }
    }

    fn bro_send(&mut self, n: usize, msg: usize, pcs: &[Pc]) {
        self.gor().bro[n].flag[msg] = true;
        self.gor_message(msg, pcs);
    }

    fn bro_tick(&mut self, n: usize, pcs: &[Pc], rng: &mut impl CcRand) {
        let _ = rng;
        if self.gor().bro[n].exit {
            return;
        }
        let master = self.pos;
        let me = self.brother_pos(n);
        let dirc_to_master = get_dirc(me, master);
        let dirc_from_master = get_dirc(master, me);
        let dist_b = dist(me, master);
        let act = self.gor().bro[n].act;
        match act {
            0 | 12 => {
                if !self.stop {
                    let b = &mut self.gor().bro[n];
                    b.pos_b = rot(b.pos_b, 0.017453292);
                }
            }
            4 | 13 => self.bro_wave(n, pcs, act == 13, dist_b, dirc_to_master, dirc_from_master),
            21 => self.bro_tornado(n, pcs),
            14 => {
                let b = &mut self.gor().bro[n];
                match b.proc {
                    0 => {
                        b.shown = false;
                        b.effect = ticks::DEAD;
                        b.proc = 1;
                    }
                    1 => {
                        b.effect -= 1;
                        if b.effect <= 0 {
                            b.proc = 2;
                            self.bro_send(n, 4, pcs);
                            self.gor().bro[n].exit = true;
                        }
                    }
                    _ => {}
                }
            }
            _ => {}
        }
        // Move: in the boss's frame
        let b = &mut self.gor().bro[n];
        if b.spd_b != 0.0 {
            b.pos_b[0] += b.spd_b * b.dirc_b.sin();
            b.pos_b[1] -= b.spd_b * b.dirc_b.cos();
        }
        // PreDrawAnm
        let anims = self.anims.clone();
        let b = &mut self.gor().bro[n];
        if let Some(a) = b.anim_slot.and_then(|s| anims.get(s)) {
            b.anm_status = b.anim.forward(a, 256).0;
        }
    }

    /// `ccBoss05Brother::OnThinkWave` / `OnThinkEpitaphWave`: out to 500, half a turn about the
    /// boss, the wave (boss skill 18 at frame 55), back to 300.
    fn bro_wave(&mut self, n: usize, pcs: &[Pc], epitaph: bool, dist_b: f32, to_master: f32, from_master: f32) {
        let frame = {
            let b = &self.gorre.as_ref().unwrap().bro[n];
            match b.anim_slot.and_then(|s| self.anims.get(s)) {
                Some(_) => b.anim.now,
                None => 0,
            }
        };
        let wave_anim = self.wave_anim.clone();
        let anims = self.anims.clone();
        let pos = self.brother_pos(n);
        let b = &mut self.gor().bro[n];
        match b.proc {
            0 => {
                b.rad = 0.0;
                b.prev_b = b.pos_b;
                b.wave = AnimPos::default();
                b.shown = false;
                b.proc = 1;
            }
            1 => {
                if dist_b > 500.0 {
                    b.spd_b = 0.0;
                    let c = b.count;
                    b.count += 1;
                    if c == 30 {
                        b.proc = 2;
                        b.count = 0;
                        b.prev_b = b.pos_b;
                    }
                } else {
                    b.dirc_b = from_master;
                    b.spd_b = 50.0;
                }
            }
            2 => {
                b.count += 1;
                b.rad += 0.087266468;
                let r = wrap(b.rad);
                if b.rad > PI {
                    b.proc = 3;
                    b.count = 0;
                    b.anim = AnimPos::default();
                    b.anim_slot = Some(if epitaph { EPITAPH_WAVE } else { BROTHER_WAVE + n });
                    b.anm_status = false;
                }
                b.pos_b = rot(b.prev_b, r);
            }
            3 => {
                let mut aws = false;
                if frame >= 40 {
                    if let Some(w) = wave_anim.as_ref() {
                        aws = b.wave.forward(w, 512).0;
                    } else {
                        aws = true;
                    }
                    if frame == 55 {
                        self.deeds.push(Deed::Damage { skill: 18, aim: Aim::At(pos), atk: None, drain: [0, 0] });
                    }
                }
                let b = &mut self.gor().bro[n];
                if b.anm_status && aws {
                    // (back to its stand: nut, or 12's in the Epitaph; none timed)
                    b.anim_slot = None;
                    b.proc = 4;
                    b.count = 0;
                }
                let _ = &anims;
            }
            4 => {
                let c = b.count;
                b.count += 1;
                if c >= 15 {
                    b.spd_b = 50.0;
                    b.dirc_b = to_master;
                    if dist_b <= 300.0 {
                        b.proc = 5;
                        b.count = 0;
                        b.spd_b = 0.0;
                        b.shown = true;
                        self.bro_send(n, 2, pcs);
                    }
                }
            }
            _ => {}
        }
    }

    /// `ccBoss05Brother::OnThinkTornade`: fades out (the boss moves onto the target), back in,
    /// then 211 ticks spinning about it ever faster, a spell at 120.
    fn bro_tornado(&mut self, n: usize, pcs: &[Pc]) {
        let b = &mut self.gor().bro[n];
        match b.proc {
            0 => {
                let c = b.count;
                b.count += 1;
                if c >= 15 {
                    let mut t = b.fade - 0.033333335;
                    b.rad = 0.0;
                    b.rad_spd = 0.008726646;
                    b.rad_accel = 0.0034906587;
                    b.spell_cast = false;
                    if t <= 0.0 {
                        t = 0.0;
                        b.count = 0;
                        b.proc = 1;
                        b.fade = t;
                        self.bro_send(n, 5, pcs);
                        return;
                    }
                    b.fade = t;
                }
            }
            1 => {
                let c = b.count;
                b.count += 1;
                if c >= 15 {
                    let mut t = b.fade + 0.033333335;
                    if t > 1.0 {
                        t = 1.0;
                        b.count = 0;
                        b.proc = 2;
                    }
                    b.fade = t;
                }
            }
            2 => {
                let c = b.count;
                b.count += 1;
                if c < 211 {
                    b.pos_b = rot(b.pos_b, b.rad);
                    b.rad = wrap(b.rad_spd);
                    let r = (b.rad_spd + b.rad_accel).min(FRAC_PI_4);
                    let cast = b.count == 120 && !b.spell_cast;
                    b.rad_spd = r;
                    if cast {
                        b.spell_cast = true;
                        self.bro_send(n, 7, pcs);
                    }
                } else {
                    b.proc = 3;
                    self.bro_send(n, 6, pcs);
                }
            }
            _ => {}
        }
    }

    /// Gorre's hit through brother `n` (`SendMessage` 0, `Affect` 1 or 3): the shared HP (a
    /// tenth until its Epitaph, not below half), flinching, its super table at half its gauge.
    /// Its lock and forbid don't stop it, as the game's message doesn't check them.
    pub(super) fn gorre_struck(&mut self, t: i32, dmg: i32, pcs: &[Pc], parity: bool) {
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
            self.lock_player();
            self.gor_hide_brothers();
            self.change_action(14, 2, true);
        } else if t == 1 {
            self.change_action(if parity { 1 } else { 2 }, 0, true);
        }
        self.hp = hp;
        if self.pat_mode == 0 && self.pp >= self.max_pp >> 1 {
            self.gorre_table(1, pcs);
        }
    }

    fn gor_kerse(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 11, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.lock_player();
                self.gor().fade = 1.0;
                self.gor_hide_brothers();
                self.set_anim(3);
                self.proc = 1;
            }
            1 => {
                let t = self.gor().fade - 0.06666667;
                if t < 0.0 {
                    self.gor().fade = 1.0;
                    self.proc = 2;
                } else {
                    self.gor().fade = t;
                }
            }
            2 => {
                if self.frame_now() >= 80 {
                    let mut t = self.gor().fade - 0.033333335;
                    if t < 0.0 {
                        t = 0.0;
                        self.gor().effect = ticks::PHOTON_FLASH;
                        self.count = 0;
                        self.proc = 3;
                    }
                    self.gor().fade = t;
                }
                // (its own step draws the animation on: gorre_tick)
                if let Some(a) = self.anims.get(self.anim) {
                    self.anm_status = self.anim_pos.forward(a, self.anim_spd).0;
                }
            }
            3 => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.deeds.push(Deed::Damage { skill: 19, aim: Aim::At(self.target_pos), atk: None, drain: [0, 0] });
                }
                self.gor().effect -= 1;
                if self.gor().effect <= 0 {
                    self.count = 0;
                    self.proc = 4;
                }
            }
            4 => {
                let mut t = self.gor().fade + 0.06666667;
                if t > 1.0 {
                    t = 1.0;
                    self.proc = 5;
                }
                self.gor().fade = t;
            }
            5 => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.count = 0;
                    self.proc = 6;
                }
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.gor_show_brothers();
                    self.unlock_player();
                    self.change_action(0, 3, true);
                }
            }
        }
    }

    /// `OnThinkTalk`: its scene for the target's player (stream 71), then boss skill 20 on them.
    fn gor_talk(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 2, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.lock_player();
                self.gor_hide_brothers();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if cnt == 45 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Scene(t, 71));
                    }
                    self.gor().talk_left = ticks::TALK_SCENE;
                    self.proc = 2;
                    self.count = 0;
                }
            }
            _ => {
                self.gor().talk_left -= 1;
                if self.gor().talk_left <= 0 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Damage { skill: 20, aim: Aim::Player(t), atk: None, drain: [0, 0] });
                    }
                    self.unlock_player();
                    self.gor_show_brothers();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    fn gor_drain_atk(&mut self, pcs: &[Pc]) {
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
                self.gor_hide_brothers();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                if cnt == 45 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Drain(t));
                    }
                    self.effect_left = ticks::DRAIN_SCENE_GORRE;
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
                    self.gor_show_brothers();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    fn gor_chase(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 7, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.move_spd = 100.0;
                self.gor_hide_brothers();
                self.proc = 1;
            }
            _ => {
                self.move_dirc = self.target_dirc;
                self.yaw = self.move_dirc;
                let c = self.count;
                self.count += 1;
                if c == 60 || self.target_dist < 300.0 {
                    self.gor_show_brothers();
                    self.change_next_pattern(pcs);
                } else if !self.gorre_valid_area() {
                    self.gor_show_brothers();
                    self.exec_pattern(6, 500, pcs);
                }
            }
        }
    }

    /// `OnThinkEscape`: sideways from the target (every 32 ticks), toward the middle at the
    /// edge; 300 ticks.
    fn gor_escape(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        if cnt & 0x1F == 0 {
            let d = (self.target_dirc - self.center_dirc).abs();
            let mut md = if d < FRAC_PI_2 { self.target_dirc - FRAC_PI_2 } else { FRAC_PI_2 + self.target_dirc };
            // (the game corrects d, not md, above pi)
            if md < -PI {
                md += TAU;
            }
            self.gor().act_dirc = md;
        }
        if !self.gorre_valid_area() {
            self.gor().act_dirc = self.center_dirc;
        }
        let ad = self.gor().act_dirc;
        self.move_dirc = set_dirc(self.move_dirc, ad, 0x100);
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                if !self.gorre_valid_area() {
                    self.move_dirc = self.center_dirc;
                }
                self.move_spd = 100.0;
                self.proc = 1;
            }
            _ => {
                if cnt >= 60 {
                    self.move_spd = 30.0;
                }
                if cnt == 300 {
                    self.change_next_pattern(pcs);
                    return;
                }
                if self.stop {
                    self.move_spd = 0.0;
                }
            }
        }
    }

    fn gor_wander(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.proc {
            0 => {
                self.gor().act_dirc = (PI as f64 * (rng.cc_rand() as f64 / 2147483648.0)) as f32;
                self.proc = 1;
            }
            _ => {
                self.move_spd = 30.0;
                if !self.gorre_valid_area() {
                    self.exec_pattern(6, 500, pcs);
                    return;
                }
                if self.stop {
                    self.move_spd = 0.0;
                } else {
                    let ad = self.gor().act_dirc;
                    self.move_dirc = set_dirc(self.move_dirc, ad, 0x100);
                    self.yaw = self.move_dirc;
                }
                let c = self.count;
                self.count += 1;
                if c == 120 {
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    fn gor_dash_center(&mut self, pcs: &[Pc]) {
        self.spd_up(50.0, 50.0);
        match self.proc {
            0 => {
                self.gor_hide_brothers();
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
                self.gor_show_brothers();
                self.change_next_pattern(pcs);
            }
        }
    }

    fn gor_skill(&mut self, pcs: &[Pc]) {
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.gor_hide_brothers();
                self.lock_player();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c >= ticks::GORRE_SKILL_START - 1 {
                    let id = self.gor().skill;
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
                    self.gor_show_brothers();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }

    fn gor_magic(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.exec_pattern(2, -1, pcs);
                    return;
                }
                self.calc_target_info(pcs);
                self.lock_player();
                self.gor_hide_brothers();
                self.count = 0;
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    let id = self.gor().skill;
                    self.deeds.push(Deed::Skill { on: self.target, id });
                    self.skill_left = ticks::SKILL;
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                let c = self.count;
                self.count += 1;
                if c == 60 {
                    self.gor_show_brothers();
                    self.count = 0;
                    self.proc = 3;
                }
            }
            _ => {
                let c = self.count;
                self.count += 1;
                if c == 15 {
                    self.unlock_player();
                    self.gor_show_brothers();
                    self.change_next_pattern(pcs);
                }
            }
        }
    }
}
