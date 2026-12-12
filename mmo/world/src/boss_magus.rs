//! Magus (boss 2, boss03.cpp `ccBoss03`: Vol. 2's last boss, group 115). Until its Epitaph it runs no
//! pattern table: its neutral think chooses between dropping its twelve leaves (`ccBoss03Leaf`,
//! each a target of its own), regrowing them, its wave and its laser. A dropped leaf counts down
//! 450 ticks and, if no player has broken it, sets off the blast: Magus rises, the blast lands
//! on the target (boss skill 10, its power by the leaves left), the leaves burst one by one, and
//! it comes down. After its Data Drain it runs `boss03EpitaphActTbl` through its own
//! `ExecPatternIndex`.
//!
//! The leaves' places come from bones of its animation (`EXT_ex31leaf*`), which the server
//! doesn't pose: it puts each where Magus stands, moved as the game moves it when it lands; a
//! player's hit on one is checked with room for that.
//!
//! The players' copies are told the leaves' orders (`Deed::Leaf`: drop 24, count again 25,
//! burst 26, gone 27, wither 28, broken 14) and whether Magus is a target (`hint::SHOWN`).

use super::{dist, hint, ticks, Aim, Boss, Deed, Pc};
use crate::enemy::AnimPos;
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use std::f32::consts::{FRAC_PI_2, PI, TAU};

/// `boss03EpitaphActTbl`.
pub(super) static EPITAPH: [i32; 28] = [3, 2, 30, 10, 3, 2, 30, 4, 2, 30, 1, 2, 30, 3, 2, 30, 14, 6, 1500, 2, 30, 4, 2, 30, 1, 2, 30, -1];

/// Its leaves (`slaveNum[0]`).
pub const LEAVES: usize = 12;
/// A leaf's countdown (`StartCountDown`).
const COUNTDOWN: i32 = 450;
/// The slots of the leaves' drop animations in its `KindAnims` (`ANM_ex31atc0`, `atc1`).
pub(super) const LEAF_ANIM: usize = 32;

/// A leaf's order or state as the copies are told it.
pub mod order {
    pub const DROP: i32 = 24;
    pub const COUNT: i32 = 25;
    pub const BURST: i32 = 26;
    pub const GONE: i32 = 27;
    pub const WITHER: i32 = 28;
    pub const BROKEN: i32 = 14;
}

#[derive(Clone, Debug, Default)]
pub(super) struct Leaf {
    pub drop: bool,
    pub exit: bool,
    pub act: i32,
    proc: i32,
    count: i32,
    anim: AnimPos,
    anim_slot: usize,
    anm_status: bool,
    exp_cntr: i32,
    prepare: bool,
    pub explode: bool,
    pub hp: i32,
    pub max_hp: i32,
    pub pos: [f32; 3],
    /// A target (`ccEntryCmnd` .. `ccDeleteCmnd`).
    pub shown: bool,
    fire: i32,
    fade: f32,
}

#[derive(Clone, Debug)]
pub(super) struct Magus {
    pub leaves: Vec<Leaf>,
    act_cnt: i32,
    dropping: bool,
    reserve_laser: bool,
    high_drive: bool,
    laser_count: i32,
    reserve_drop: bool,
    regrow: bool,
    explode_all: bool,
    explosion: bool,
    dash_center: bool,
    no_leaf: bool,
    prev_rise: f32,
    prev_laser: ([f32; 3], f32),
    act_pos: [f32; 3],
    act_dirc: f32,
    told_shown: Option<bool>,
}

impl Magus {
    pub(super) fn new(leaf_hp: i32) -> Magus {
        let leaf = Leaf { exit: true, hp: leaf_hp, max_hp: leaf_hp, ..Default::default() };
        Magus {
            leaves: vec![leaf; LEAVES],
            act_cnt: 0,
            dropping: false,
            reserve_laser: false,
            high_drive: false,
            laser_count: 0,
            reserve_drop: true,
            regrow: false,
            explode_all: false,
            explosion: false,
            dash_center: false,
            no_leaf: false,
            prev_rise: 0.0,
            prev_laser: ([0.0; 3], 0.0),
            act_pos: [0.0; 3],
            act_dirc: 0.0,
            told_shown: None,
        }
    }

    fn dropped(&self) -> usize {
        self.leaves.iter().filter(|l| l.drop).count()
    }
}

fn wrap(mut a: f32) -> f32 {
    if a > PI {
        a -= TAU;
    }
    if a < -PI {
        a += TAU;
    }
    a
}

/// The ticks a leaf's burst draws (`ccBoss03LeafExplode::Draw`: its scale to 60 at 5 a draw,
/// then its alpha from 1 at 0.05 a draw) until it says it's done.
pub fn burst_ticks() -> i32 {
    let (mut scale, mut alpha) = (0.0f32, 1.0f32);
    for n in 1..1000 {
        scale += 5.0;
        if scale >= 60.0 {
            alpha -= 0.05;
        }
        alpha = alpha.clamp(0.0, 1.0);
        if alpha == 0.0 {
            return n;
        }
    }
    1000
}

impl Boss {
    fn magus(&mut self) -> &mut Magus {
        self.magus.as_mut().expect("Magus's state")
    }

    /// `ccBoss::IsValidArea`: within 2500 of the stage's middle on each axis (from 0, as the
    /// game measures).
    pub(super) fn magus_valid_area(&self) -> bool {
        self.pos[0].abs() < 2500.0 + self.center[0] && self.pos[1].abs() < 2500.0 + self.center[1]
    }

    /// One tick of `ccBoss03::Think` (the base's start is `tick`'s).
    pub(super) fn magus_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.act {
            0 => self.magus_neutral(pcs, rng),
            7 => self.magus_dash(pcs),
            20 => self.magus_leaf_drop(pcs, rng),
            23 => {
                // (OnThinkLeafCountDown: the dropped leaves count again)
                let c = self.magus().act_cnt;
                self.magus().act_cnt += 1;
                if c >= 0 {
                    self.order_dropped(order::COUNT);
                    self.change_action(0, 3, true);
                    self.magus().act_cnt = 0;
                }
            }
            4 => self.magus_wave(),
            25 => self.magus_laser(pcs),
            12 => self.magus_epitaph_neutral(pcs),
            14 => self.magus_die(),
            26 => self.magus_grow(),
            21 => self.magus_wander(pcs, rng),
            27 => self.magus_rise(),
            28 => self.magus_fall(),
            22 => {
                self.move_spd = 0.0;
                self.move_vec = [0.0; 3];
                if self.stop_time != 0 {
                    self.stop_time -= 1;
                }
                if self.stop_time == 0 && self.frame_now() == 0 {
                    let n = if self.epitaph { 12 } else { 0 };
                    self.change_action(n, 3, true);
                    self.set_stop_time(0);
                }
            }
            16 => self.magus_escape(pcs, rng),
            29 => {
                self.spd_up(10.0, 10.0);
                if self.stop {
                    self.move_spd = 0.0;
                    return;
                }
                if !self.magus_valid_area() {
                    self.move_dirc = self.center_dirc;
                } else if self.center_dist <= 100.0 {
                    self.set_stop_time(0);
                    self.change_action(22, 3, true);
                }
                self.yaw = set_dirc(self.yaw, self.move_dirc, 0x100);
            }
            30 => {
                // (OnThinkDestroyLeaf: every leaf on it withers)
                self.move_spd = 0.0;
                self.move_vec = [0.0; 3];
                if self.frame_now() == 0 {
                    let c = self.count;
                    self.count += 1;
                    if c == 0 {
                        for _ in 0..LEAVES {
                            self.entry_leaf(order::WITHER);
                        }
                    }
                }
            }
            5 => self.magus_drain_atk(pcs),
            18 => self.magus_chase(pcs),
            11 => {
                // (OnThinkDataDrain: its Epitaph; the leaves go)
                self.cheat_hp = false;
                self.epitaph = true;
                self.change_action(12, 3, true);
                self.move_spd = 0.0;
                for n in 0..LEAVES {
                    self.leaf_order(n, order::GONE);
                }
            }
            13 => self.magus_epitaph_wave(),
            8 => self.magus_dash_center(),
            9 => self.magus_item_skill(pcs),
            _ => {}
        }
    }

    /// After its move and animation: its leaves (`Slave`), the gauge's hold while it locks the
    /// players, and what the copies are told.
    pub(super) fn magus_after(&mut self, pcs: &[Pc]) {
        for n in 0..LEAVES {
            self.leaf_tick(n, pcs);
        }
        if self.lock && self.pp_count > 0 {
            self.pp_count += 1;
        }
        let shown = !self.erased;
        if self.magus().told_shown != Some(shown) {
            self.magus().told_shown = Some(shown);
            self.deeds.push(Deed::Hint { kind: hint::SHOWN, a: shown as i32 });
        }
    }

    fn magus_neutral(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        let c = self.count;
        self.count += 1;
        if c == 0 {
            let _ = rng.cc_rand(); // (m_atkWait: drawn, never read)
        }
        self.target = self.select_target(pcs, 0, 999999.0);
        if self.target.is_none() {
            if self.magus().explode_all {
                for n in 0..LEAVES {
                    self.leaf_order(n, order::GONE);
                }
            }
            return;
        }
        self.calc_target_info(pcs);
        // (m_dmgCount, its needle's trigger, is never counted down: no needle)
        let (regrow, explode_all, dropping, reserve_laser, reserve_drop, high_drive, laser_count, dropped) = {
            let m = self.magus();
            (m.regrow, m.explode_all, m.dropping, m.reserve_laser, m.reserve_drop, m.high_drive, m.laser_count, m.dropped())
        };
        if regrow {
            self.magus().regrow = false;
            self.change_action(26, 3, true);
            return;
        }
        if explode_all {
            self.magus().explode_all = false;
            self.change_action(27, 3, true);
            return;
        }
        if dropping {
            self.change_action(20, 3, true);
            return;
        }
        if reserve_laser {
            if dropped == 0 {
                let m = self.magus();
                m.reserve_laser = false;
                m.reserve_drop = true;
                if high_drive && laser_count > 0 {
                    m.laser_count = 0;
                    self.change_action(5, 3, true);
                    return;
                }
                m.laser_count += 1;
                self.change_action(25, 3, true);
                return;
            }
            self.change_action(30, 3, true);
            return;
        }
        if reserve_drop {
            if dropped == LEAVES {
                if self.pp > self.max_pp >> 2 {
                    self.magus().reserve_laser = true;
                } else {
                    self.magus().reserve_drop = true;
                }
                self.change_action(26, 3, true);
                return;
            }
            self.magus().reserve_drop = false;
            self.change_action(20, 3, true);
            return;
        }
        self.magus().reserve_drop = true;
        self.change_action(20, 3, true);
    }

    fn magus_epitaph_neutral(&mut self, pcs: &[Pc]) {
        self.count += 1;
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        if self.waiting() {
            return;
        }
        self.target = self.select_target(pcs, 0, 999999.0);
        if self.alive_target(pcs, self.target) {
            self.calc_target_info(pcs);
            self.change_next_pattern(pcs);
        }
    }

    /// `ccBoss03::ExecPatternIndex`.
    pub(super) fn magus_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
        let mut index = start;
        let mut action = tbl[index];
        index += 1;
        if action == -1 {
            index = 1;
            action = tbl[0];
        }
        self.pat_num = action;
        match action {
            14 => self.change_action(9, 3, true),
            2 => {
                let st = tbl[index];
                index += 1;
                self.set_stop_time(st);
                self.change_action(12, 3, true);
            }
            1 => self.change_action(if self.epitaph { 13 } else { 4 }, 3, true),
            9 | 10 | 11 => {
                if action != 11 {
                    let ty = tbl[index];
                    index += 1;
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
                let id = if action == 10 {
                    [0x9D, 0x9E, 0xA0][(self.rng_pick() % 3) as usize]
                } else {
                    let id = tbl[index];
                    index += 1;
                    id
                };
                self.deeds.push(Deed::Skill { on: self.target, id });
                self.skill_left = ticks::SKILL;
                self.exec_pattern(2, -2, pcs);
            }
            _ => return self.base_pattern(tbl, start, pcs),
        }
        index
    }

    /// `EntryLeaf`: the first leaf not dropped takes the order; its number, or none left.
    fn entry_leaf(&mut self, on: i32) -> Option<usize> {
        let n = self.magus().leaves.iter().position(|l| !l.drop)?;
        self.magus().leaves[n].exit = false;
        self.leaf_order(n, on);
        Some(n)
    }

    fn order_dropped(&mut self, on: i32) {
        for n in 0..LEAVES {
            let l = &self.magus().leaves[n];
            if l.drop && !l.exit {
                self.leaf_order(n, on);
            }
        }
    }

    fn leaf_set(&mut self, n: usize, act: i32) {
        let l = &mut self.magus().leaves[n];
        l.act = act;
        l.proc = 0;
        l.count = 0;
        l.anm_status = false;
    }

    /// A leaf's `Init`: on Magus (its bone's place, which the server doesn't pose), its drop
    /// animation by its number's parity.
    fn leaf_init(&mut self, n: usize) {
        let (pos, slot) = (self.pos, LEAF_ANIM + (n & 1));
        let l = &mut self.magus.as_mut().unwrap().leaves[n];
        l.pos = [pos[0], pos[1], 0.0];
        l.anim = AnimPos::default();
        l.anim_slot = slot;
        l.hp = l.max_hp;
        l.drop = true;
        l.explode = false;
    }

    /// `ccBoss03Leaf::Order`.
    fn leaf_order(&mut self, n: usize, on: i32) {
        match on {
            order::DROP => {
                self.leaf_set(n, 19);
                self.leaf_init(n);
            }
            order::COUNT => self.leaf_countdown(n),
            order::BURST => {
                let l = &mut self.magus().leaves[n];
                l.explode = true;
                l.prepare = true;
                l.shown = false;
                l.fire = burst_ticks();
                self.leaf_set(n, 21);
            }
            order::GONE => self.leaf_exit(n),
            order::WITHER => {
                self.leaf_init(n);
                self.leaf_set(n, 23);
            }
            _ => return,
        }
        self.deeds.push(Deed::Leaf { n: n as i32, what: on });
    }

    fn leaf_countdown(&mut self, n: usize) {
        let l = &mut self.magus().leaves[n];
        l.exp_cntr = COUNTDOWN;
        l.prepare = false;
        self.leaf_set(n, 22);
    }

    /// `ccBoss03Leaf::OnExit`, and Magus told (`OnExitLeaf`) until its Epitaph.
    fn leaf_exit(&mut self, n: usize) {
        let l = &mut self.magus().leaves[n];
        l.exit = true;
        l.shown = false;
        l.prepare = false;
        if !self.epitaph {
            self.on_exit_leaf();
        }
    }

    /// `OnExitLeaf`: every leaf dropped and gone, the neutral think regrows them.
    fn on_exit_leaf(&mut self) {
        if self.act == 27 || self.act == 28 {
            return;
        }
        if !self.magus().leaves.iter().all(|l| l.drop && l.exit) {
            return;
        }
        self.magus().regrow = true;
        if self.act == 30 {
            self.change_action(0, 3, true);
        }
        self.magus().no_leaf = false;
    }

    /// `OnFireEnd`: the last burst over, it comes down.
    fn on_fire_end(&mut self) {
        if self.magus().leaves.iter().any(|l| l.drop && !l.exit) {
            return;
        }
        self.magus().explosion = false;
        self.change_action(28, 3, true);
    }

    /// `StartBossExplosion`: a leaf's count ran out.
    fn start_boss_explosion(&mut self) {
        if self.act == 27 {
            return;
        }
        self.magus().prev_rise = self.pos[2];
        if self.act == 4 || self.stop {
            self.magus().explode_all = true;
        } else {
            self.magus().explosion = true;
            self.move_spd = 0.0;
            self.change_action(27, 3, true);
            self.magus().explode_all = false;
        }
    }

    fn leaf_tick(&mut self, n: usize, pcs: &[Pc]) {
        if self.magus().leaves[n].exit {
            return;
        }
        let act = self.magus().leaves[n].act;
        match act {
            19 => {
                if self.magus().leaves[n].anm_status {
                    // StartCountDown, SetDropPos: on, 137.6 along its facing (odd) or back
                    self.leaf_countdown(n);
                    let d = if n & 1 == 1 { 137.6 } else { -137.6 };
                    let yaw = self.yaw;
                    let l = &mut self.magus().leaves[n];
                    l.pos[0] += d * yaw.cos();
                    l.pos[1] += d * yaw.sin();
                    l.shown = true;
                }
            }
            22 => {
                let annihilated = self.party_annihilated(pcs);
                if self.magus().dash_center || annihilated {
                } else if !self.magus().leaves[n].prepare {
                    let l = &mut self.magus().leaves[n];
                    let c = l.exp_cntr;
                    l.exp_cntr -= 1;
                    if c == 0 {
                        l.exp_cntr = 0;
                        l.prepare = true;
                        l.shown = false;
                        self.start_boss_explosion();
                    }
                }
            }
            21 => {
                if self.magus().leaves[n].anm_status {
                    self.leaf_exit(n);
                    self.on_fire_end();
                }
            }
            23 => {
                if self.magus().leaves[n].anm_status {
                    self.leaf_exit(n);
                }
            }
            14 => {
                let l = &mut self.magus().leaves[n];
                match l.proc {
                    0 => {
                        l.fade = 1.0;
                        l.proc = 1;
                        l.shown = false;
                    }
                    _ => {
                        l.fade -= 1.0 / 30.0;
                        if l.fade < 0.0 {
                            l.fade = 0.0;
                            self.leaf_exit(n);
                        }
                    }
                }
            }
            7 => {
                let l = &mut self.magus().leaves[n];
                let c = l.count;
                l.count += 1;
                if c > 120 {
                    self.leaf_exit(n);
                    self.leaf_set(n, 0);
                }
            }
            _ => {}
        }
        // PreDrawAnm: its drop animation, or its burst's draw
        let anims = self.anims.clone();
        let l = &mut self.magus().leaves[n];
        if l.exit {
            return;
        }
        match l.act {
            21 => {
                l.fire -= 1;
                l.anm_status = l.fire <= 0;
            }
            19 | 23 | 14 => {
                if let Some(a) = anims.get(l.anim_slot) {
                    l.anm_status = l.anim.forward(a, 256).0;
                }
            }
            _ => {}
        }
    }

    /// A player's hit on leaf `n` (`ccBoss03Leaf::Affect` 1): its HP; broken at 0. False when
    /// it isn't a target.
    pub fn leaf_struck(&mut self, n: usize, dmg: i32) -> bool {
        if self.who == super::Who::Corbenik {
            return self.seed_struck(n, dmg);
        }
        let Some(m) = self.magus.as_mut() else { return false };
        let Some(l) = m.leaves.get_mut(n) else { return false };
        if l.exit || !l.shown || l.act == 14 {
            return false;
        }
        if dmg >= 0 {
            l.hp -= dmg;
            if l.hp <= 0 {
                l.hp = 0;
                self.leaf_set(n, 14);
                self.deeds.push(Deed::Leaf { n: n as i32, what: order::BROKEN });
            }
        }
        true
    }

    /// Leaf `n` as a target: its place and HP, while it is one.
    pub fn leaf(&self, n: usize) -> Option<([f32; 3], i32)> {
        if self.who == super::Who::Corbenik {
            return if self.corbenik_stage() == 2 { self.killer(n) } else { self.seed(n) };
        }
        let l = self.magus.as_ref()?.leaves.get(n)?;
        (l.shown && !l.exit).then_some((l.pos, l.hp))
    }

    fn magus_leaf_drop(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        self.spd_up(10.0, 10.0);
        self.magus().dropping = true;
        self.yaw = set_dirc(self.yaw, self.move_dirc, 0x100);
        // (m_stuckCount: its walls' pushes, which the server's flat stage hasn't)
        if self.stop {
            self.move_spd = 0.0;
            self.move_vec = [0.0; 3];
            let p = self.proc;
            self.proc += 1;
            if p > 60 {
                self.change_action(4, 3, true);
                return;
            }
        }
        if self.center_dist > 1500.0 {
            self.move_dirc = FRAC_PI_2 + self.center_dirc - 0.17453294;
            self.yaw = set_dirc(self.yaw, self.move_dirc, 0x100);
            if !self.magus_valid_area() {
                self.magus().dash_center = true;
                self.move_spd = 0.0;
                self.move_vec = [0.0; 3];
                self.change_action(8, 3, true);
            }
            return;
        }
        self.move_dirc = if self.center_dist < 1000.0 { FRAC_PI_2 + self.center_dirc + FRAC_PI_2 * (1.0 - self.center_dist / 1500.0) } else { FRAC_PI_2 + self.center_dirc };
        let c = self.magus().act_cnt;
        self.magus().act_cnt += 1;
        if c >= 60 {
            self.magus().act_cnt = 0;
            let Some(num) = self.entry_leaf(order::DROP) else {
                self.magus().no_leaf = true;
                if self.pp > self.max_pp >> 2 {
                    self.magus().reserve_laser = true;
                } else {
                    self.magus().reserve_drop = true;
                }
                self.change_action(0, 3, true);
                return;
            };
            if num % 6 == 0 {
                self.change_action(4, 3, true);
            } else if num == 5 {
                let t = self.select_target(pcs, 3, 999999.0);
                if self.alive_target(pcs, t) {
                    let id = [0x9D, 0x9E, 0xA0][(rng.cc_rand() % 3).unsigned_abs() as usize];
                    self.deeds.push(Deed::Skill { on: t, id });
                    self.skill_left = ticks::SKILL;
                }
                self.target = t;
                self.change_action(22, 3, true);
            }
        }
    }

    fn magus_wave(&mut self) {
        match self.proc {
            0 => {
                self.count += 1;
                if self.count == 35 {
                    self.wave = Some(AnimPos::default());
                    self.count = 0;
                    self.proc = 1;
                }
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 25 {
                    self.deeds.push(Deed::Damage { skill: 12, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                }
                let done = self.forward_wave();
                if self.anm_status && done {
                    self.wave = None;
                    self.change_action(0, 3, true);
                }
            }
            _ => {}
        }
        self.spd_down(0.0, 5.0);
    }

    fn magus_epitaph_wave(&mut self) {
        match self.proc {
            0 => {
                self.wave = Some(AnimPos::default());
                self.proc = 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 60 {
                    self.deeds.push(Deed::Damage { skill: 12, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                }
                if self.count >= 35 {
                    let done = self.forward_wave();
                    if done && self.anm_status {
                        self.wave = None;
                        self.change_action(12, 3, true);
                    }
                }
            }
            _ => {}
        }
        self.spd_down(0.0, 5.0);
    }

    /// `OnThinkLaser`: up to 1500, the laser's animation (held 40 ticks, then played), back where
    /// it was, the hit on the target (boss skill 9).
    fn magus_laser(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                let c = self.count;
                self.count += 1;
                if c == 0 {
                    self.lock_player();
                    self.erase_target();
                    self.move_vec = [0.0; 3];
                    self.move_spd = 0.0;
                    let (p, y) = (self.pos, self.yaw);
                    self.magus().prev_laser = (p, y);
                }
                if self.pos[2] >= 1500.0 {
                    if self.frame_now() == 0 {
                        self.proc = 1;
                        self.count = 0;
                    }
                    self.move_vec[2] = 0.0;
                } else {
                    self.move_vec[2] = 50.0;
                }
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 0 {
                    self.set_anim(25);
                    self.anim_spd = 0; // (its PreDrawAnm holds it in this step)
                    if let Some(a) = self.anims.get(25) {
                        self.anim_pos.forward(a, 256);
                    }
                } else if self.count == 40 {
                    self.proc = 2;
                    self.count = 0;
                    self.anim_spd = 256;
                }
            }
            2 => {
                if self.anm_status {
                    let (p, y) = self.magus().prev_laser;
                    self.pos = [p[0], p[1], 0.0];
                    self.yaw = y;
                    self.move_vec[2] = 0.0;
                    self.proc = 3;
                    self.count = 0;
                }
            }
            3 => {
                if self.pos[2] <= 0.0 {
                    let at = self.valid(pcs, self.target).map_or(self.target_pos, |p| p.pos);
                    self.deeds.push(Deed::Damage { skill: 9, aim: Aim::At(at), atk: None, drain: [0, 0] });
                    self.move_vec[2] = 0.0;
                    self.pos[2] = 0.0;
                    self.unlock_player();
                    self.entry_target();
                    self.change_action(0, 3, true);
                    self.proc = 4;
                }
            }
            _ => {}
        }
    }

    /// `OnThinkRise`: up to 5000, the blast on the target (boss skill 10 at 300/7 a leaf, as the
    /// game counts them: its first leaf twelve times), the leaves bursting one each 5 ticks.
    fn magus_rise(&mut self) {
        match self.proc {
            0 => {
                let c = self.count;
                self.count += 1;
                if c == 0 {
                    self.move_vec = [0.0; 3];
                    self.move_spd = 0.0;
                    self.lock_player();
                    self.erase_target();
                }
                self.move_vec[2] = 250.0;
                if self.pos[2] >= 5000.0 {
                    self.move_vec[2] = 0.0;
                    self.proc = 1;
                    self.count = 0;
                } else if self.pos[2] >= 2000.0 {
                    self.move_vec[2] = 10.0 + (5000.0 - self.pos[2]) / 6.0;
                }
            }
            1 => {
                self.move_vec[2] = 0.0;
                let c = self.count;
                self.count += 1;
                if c >= 15 {
                    self.count = 0;
                    self.proc = 2;
                }
            }
            _ => {
                self.count += 1;
                if self.proc == 2 && self.count >= 5 {
                    let l0 = &self.magus().leaves[0];
                    let n = if !l0.exit && l0.drop && !l0.explode { LEAVES as i32 } else { 0 };
                    let at = self.target_pos;
                    self.deeds.push(Deed::Damage { skill: 10, aim: Aim::At(at), atk: Some(n * 300 / 7), drain: [0, 0] });
                    self.proc = 3;
                }
                if self.count == 5 {
                    self.count = 0;
                    for k in 0..LEAVES {
                        let l = &self.magus().leaves[k];
                        if !l.exit && l.drop && !l.explode {
                            self.leaf_order(k, order::BURST);
                            return;
                        }
                    }
                }
            }
        }
    }

    fn magus_fall(&mut self) {
        match self.proc {
            0 => {
                self.move_vec[2] = -50.0;
                if self.pos[2] <= 0.0 {
                    self.move_vec[2] = 0.0;
                    self.proc = 1;
                    self.pos[2] = self.magus().prev_rise;
                }
            }
            1 => {
                self.move_vec[2] = 0.0;
                let c = self.count;
                self.count += 1;
                if c >= 30 {
                    self.proc = 2;
                    self.count = 0;
                }
            }
            2 => {
                self.unlock_player();
                self.entry_target();
                self.pos[2] = 0.0;
                if self.magus().dropped() == LEAVES {
                    for l in &mut self.magus().leaves {
                        l.drop = false;
                    }
                    self.magus().regrow = true;
                }
                self.change_action(0, 3, true);
            }
            _ => {}
        }
    }

    /// `OnThinkLeafGrow`: its growth at a fifth of the speed; then no leaf is dropped.
    fn magus_grow(&mut self) {
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        let c = self.count;
        self.count += 1;
        if c == 0 {
            self.anim_spd = 51;
        }
        if self.anm_status {
            for l in &mut self.magus().leaves {
                l.drop = false;
            }
            self.magus().dropping = false;
            self.anim_spd = 256;
            self.change_action(0, 3, true);
        }
    }

    fn magus_drain_atk(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.target = self.select_target(pcs, 0, 999999.0);
                let Some(t) = self.target.filter(|_| self.alive_target(pcs, self.target)) else {
                    self.change_action(0, 3, true);
                    return;
                };
                self.calc_target_info(pcs);
                self.lock_player();
                self.deeds.push(Deed::Drain(t));
                self.effect_left = ticks::DRAIN_SCENE_MAGUS;
                self.proc = 1;
            }
            1 => {
                self.effect_left -= 1;
                if self.effect_left <= 0 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Drained(t));
                    }
                    self.unlock_player();
                    self.change_action(0, 3, true);
                }
            }
            _ => {}
        }
    }

    fn magus_chase(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.spd_up(150.0, 150.0);
                self.erase_target();
                self.proc = 1;
            }
            1 => {
                if self.alive_target(pcs, self.target) {
                    self.move_dirc = self.target_dirc;
                    if self.target_dist < 150.0 {
                        self.change_next_pattern(pcs);
                        self.entry_target();
                        return;
                    }
                } else {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, -1, pcs);
                        self.entry_target();
                        return;
                    }
                    self.calc_target_info(pcs);
                }
                if cnt >= 120 {
                    self.proc = 2;
                }
                self.yaw = self.move_dirc;
            }
            _ => self.entry_target(),
        }
    }

    fn magus_dash(&mut self, pcs: &[Pc]) {
        self.spd_up(50.0, 50.0);
        match self.proc {
            0 | 1 => {
                if self.proc == 0 {
                    self.erase_target();
                    self.proc = 1;
                }
                if self.count > 120 {
                    self.proc = 2;
                    return;
                }
                self.move_dirc = get_dirc(self.pos, self.dash_pos);
                if dist(self.pos, self.dash_pos) < 100.0 {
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

    fn magus_dash_center(&mut self) {
        self.yaw = self.move_dirc;
        match self.proc {
            0 => {
                self.erase_target();
                self.move_dirc = self.center_dirc;
                self.move_spd = 100.0;
                let p = self.pos;
                self.magus().act_pos = p;
                self.proc = 1;
            }
            1 => {
                self.count += 1;
                if dist(self.magus().act_pos, self.pos) > 1500.0 {
                    self.proc = 2;
                }
            }
            2 => {
                self.entry_target();
                self.magus().dash_center = false;
                let n = if self.epitaph { 12 } else { 0 };
                self.change_action(n, 3, true);
            }
            _ => {}
        }
    }

    /// `OnThinkItemSkill`: spell 250 on the target, the players locked.
    fn magus_item_skill(&mut self, pcs: &[Pc]) {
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
                if cnt == 15 {
                    self.deeds.push(Deed::Skill { on: self.target, id: 250 });
                    self.count = 0;
                    self.proc = 2;
                }
            }
            2 => {
                if cnt == 90 {
                    self.count = 0;
                    self.proc = 3;
                }
            }
            3 => {
                if cnt == 15 {
                    self.entry_target();
                    self.unlock_player();
                    self.change_next_pattern(pcs);
                }
            }
            _ => {}
        }
    }

    fn magus_wander(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        self.spd_up(10.0, 10.0);
        if self.stop {
            self.move_spd = 0.0;
            return;
        }
        if !self.magus_valid_area() {
            if !self.epitaph {
                self.change_action(29, 3, true);
                return;
            }
            self.change_next_pattern(pcs);
            return;
        }
        let c = self.count;
        self.count += 1;
        if c == 0 {
            let f = (rng.cc_rand() as u32 as f64 / 4294967296.0) as f32;
            self.move_dirc = wrap(self.center_dirc + f);
            self.proc = (rng.cc_rand() & 0x1F) as i16 + 90;
        }
        if self.count >= self.proc as i32 {
            self.move_spd = 0.0;
            if !self.epitaph {
                self.set_stop_time(0);
                self.change_action(22, 3, true);
                return;
            }
            self.change_next_pattern(pcs);
            return;
        }
        self.yaw = set_dirc(self.yaw, self.move_dirc, 0x100);
    }

    /// `OnThinkEscape`: 120 ticks at 30, steering by its pitch (`dirc[0]`, 0), as the game does.
    fn magus_escape(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        let cnt = self.count;
        self.count += 1;
        if cnt > 120 {
            self.entry_target();
            self.change_next_pattern(pcs);
            return;
        }
        self.move_spd = 30.0;
        if self.stop {
            self.move_spd = 0.0;
            return;
        }
        if cnt == 0 {
            let r = (PI as f64 * (rng.cc_rand() as f64 / 2147483648.0)) as f32;
            self.move_dirc = self.center_dirc + r;
            self.magus().act_dirc = self.move_dirc;
            if self.move_dirc > PI {
                self.move_dirc -= TAU;
            } else if self.move_dirc < -PI {
                self.move_dirc += TAU;
            }
            let p = self.pos;
            self.magus().act_pos = p;
        }
        if cnt & 0x1F == 0x1F {
            self.proc ^= 1;
        }
        self.move_dirc = set_dirc(self.move_dirc, 0.0, 0x200);
        if !self.magus_valid_area() {
            self.change_next_pattern(pcs);
            return;
        }
        self.yaw = self.move_dirc;
    }

    fn magus_die(&mut self) {
        match self.proc {
            0 => {
                self.erased = true; // (ccDeleteCmnd)
                self.move_spd = 0.0;
                self.move_vec = [0.0; 3];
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

    /// Magus's own part of a hit (`ccBoss03::Affect`): half its gauge filled, its laser next.
    pub(super) fn magus_struck(&mut self) {
        if !self.epitaph && !self.magus().high_drive && self.pp >= self.max_pp >> 1 {
            self.magus().reserve_laser = true;
            self.magus().high_drive = true;
        }
    }
}
