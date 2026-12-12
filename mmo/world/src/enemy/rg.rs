//! Race 10 (enemyG.cpp: kinds 129-166), with the gold carriers (131-138, 140-143, 147-150,
//! 154-157): they think their own way (`thinkGold`) and run.

use super::*;
use std::f32::consts::PI;

/// A gold carrier's state (`ccEnemyG`'s gold fields).
#[derive(Clone, Debug, Default)]
pub(crate) struct Gold {
    pub flag: bool,
    pub pre_hold: bool,
    /// `goldDisHold` (2 bits): the steps of letting go of a hold (in the game its camera and
    /// target list; only the count matters here).
    pub dis_hold: i32,
    /// How much it carries (1-4) and of which kind (1-5).
    pub volume: i32,
    pub ty: i32,
    pub cnt: i32,
    /// How it runs: [0] the way (`actEscapeGold`), [1] the turn, [2] [3] speed shares (/100).
    pub param: [i32; 4],
    pub dirc: f32,
    pub rotate: f32,
    pub speed: f32,
    pub accel: f32,
    pub esc_pos: [f32; 3],
    pub esc_cnt: i32,
}

impl Enemy {
    /// `ccEnemyG::ccEnemyG`: its model type, whether it carries gold, its skill weights.
    pub(super) fn init_g(&mut self, rng: &mut impl CcRand) {
        self.gold = Gold::default();
        let (ty, gold) = match self.kind {
            129 => (0, false),
            131..=138 => (1, true),
            130 => (1, false),
            140..=143 => (2, true),
            139 => (2, false),
            147..=150 => (3, true),
            144..=146 => (3, false),
            154..=157 => (4, true),
            151..=153 => (4, false),
            158..=160 => (5, false),
            161..=166 => (6, false),
            _ => (0, false),
        };
        self.ene_type = ty;
        self.gold.flag = gold;
        if gold {
            self.check_gold(rng);
        }
        if self.ene_type == 4 {
            for (i, l) in self.skills.iter_mut().enumerate() {
                match i {
                    0 | 1 => l.percentage = 0.1,
                    2 | 3 => l.percentage = 0.4,
                    _ => {}
                }
            }
        }
    }

    /// The race's own state as `pcOracleState` lists it.
    pub(super) fn race_state_g(&self) -> Vec<f32> {
        let g = &self.gold;
        let mut v = vec![g.flag as i32 as f32, g.pre_hold as i32 as f32, g.dis_hold as f32, g.volume as f32, g.ty as f32, g.cnt as f32];
        v.extend(g.param.iter().map(|&p| p as f32));
        v.extend([g.dirc, g.rotate, g.speed, g.accel, g.esc_pos[0], g.esc_pos[1], g.esc_pos[2], g.esc_cnt as f32]);
        v
    }

    pub(super) fn set_race_state_g(&mut self, v: &[f32]) {
        let n = |k: usize| v.get(k).copied().unwrap_or(0.0);
        let g = &mut self.gold;
        g.flag = n(0) != 0.0;
        g.pre_hold = n(1) != 0.0;
        g.dis_hold = n(2) as i32;
        g.volume = n(3) as i32;
        g.ty = n(4) as i32;
        g.cnt = n(5) as i32;
        for k in 0..4 {
            g.param[k] = n(6 + k) as i32;
        }
        g.dirc = n(10);
        g.rotate = n(11);
        g.speed = n(12);
        g.accel = n(13);
        g.esc_pos = [n(14), n(15), n(16)];
        g.esc_cnt = n(17) as i32;
        // (checkGold widened a big carrier's ranges: its table's, the game's tParam)
        if matches!(g.volume, 3 | 4) {
            self.table.think.area = 50000.0;
            self.table.think.territory = 50000.0;
            self.table.think.view_range = 50000.0;
        }
    }

    /// `checkGold`: how much it carries, of which kind, and how it will run (`ccRandS` draws).
    fn check_gold(&mut self, rng: &mut impl CcRand) {
        let id = self.kind;
        self.gold.volume = match id {
            0x83 | 0x84 | 0x8C | 0x93 | 0x9A => 1,
            0x85 | 0x86 | 0x8D | 0x94 | 0x9B => 2,
            0x87 | 0x88 | 0x8E | 0x95 | 0x9C => 3,
            0x89 | 0x8A | 0x8F | 0x96 | 0x9D => 4,
            _ => self.gold.volume,
        };
        self.gold.ty = match self.ene_type {
            1 => match id {
                0x83 | 0x85 | 0x87 | 0x89 => 1,
                0x84 | 0x86 | 0x88 | 0x8A => 2,
                _ => self.gold.ty,
            },
            2 => 3,
            3 => 4,
            4 => 5,
            _ => self.gold.ty,
        };
        if matches!(self.gold.volume, 3 | 4) {
            self.table.think.area = 50000.0;
            self.table.think.territory = 50000.0;
            self.table.think.view_range = 50000.0;
        }
        let part = self.part;
        // (`ccRandS() % n`: a signed short, so the remainder can be negative, as the game's;
        // `ccRandS() & 1` is rs(0))
        let mut rs = |m: i32| {
            let r = rng.cc_rand_s() as i32;
            if m == 0 {
                r & 1
            } else {
                r % m
            }
        };
        // (each element in order: the game's statements' order)
        let p = match (self.gold.volume, self.gold.ty) {
            (1, _) => [0, 0, 80, 80],
            (2, 1) => [1, 1, 120, 120],
            (2, 2) | (2, 3) => [2, 1, 150, 150],
            (2, 4) => [2, 1, 160, 160],
            (2, 5) => [2, 1, 140, 140],
            (3, 1) => [part & 1, part & 1, rs(30) + 180, rs(20) + 180],
            (3, 2) => [part % 3, part & 1, rs(30) + 200, rs(20) + 200],
            (3, 3) => [rs(0) + 1, (part & 1) + 1, rs(30) + 160, rs(20) + 160],
            (3, 4) => [rs(3), (part & 1) + 1, rs(30) + 170, rs(20) + 170],
            (3, 5) => [rs(0) + 1, (part & 1) + 1, rs(30) + 170, rs(20) + 170],
            (4, 1) => [part & 1, part & 1, rs(30) + 200, rs(20) + 210],
            (4, 2) => [part % 3, part & 1, rs(30) + 220, rs(20) + 230],
            (4, 3) => [rs(0) + 1, (part & 1) + 1, rs(30) + 180, rs(20) + 190],
            (4, 4) => [rs(3), (part & 1) + 1, rs(30) + 190, rs(20) + 200],
            (4, 5) => [rs(0) + 1, (part & 1) + 1, rs(30) + 190, rs(20) + 200],
            _ => self.gold.param,
        };
        self.gold.param = p;
    }

    /// `setActGold` (no events on the server: `puppetShow` is never on).
    fn set_act_gold(&mut self, act: i32, view: &View, rng: &mut impl CcRand) {
        let old = self.act;
        self.act = match act {
            6 => {
                if self.select_attack(view, rng) {
                    6
                } else {
                    0
                }
            }
            a => a,
        };
        if self.act != old {
            self.act_cnt = 0;
        }
    }

    /// `ccEnemyG::think`.
    pub(super) fn think_g(&mut self, view: &View, rng: &mut impl CcRand) {
        if self.gold.flag {
            self.think_gold(view, rng);
        } else {
            self.default_think(view, rng);
        }
    }

    /// `thinkGold`.
    fn think_gold(&mut self, view: &View, rng: &mut impl CcRand) {
        let t = self.table.think;
        self.select_target_by(view, 0);
        if self.target_dist > t.atk_range_a {
            self.select_target(view);
        }
        // (a carrier shakes off sleep, confusion, charm and paralysis faster)
        let c = &mut self.ct;
        if c.sleep != 0 || c.confusion != 0 || c.charm != 0 || c.paralysis != 0 {
            let dtime: i16 = match self.gold.volume {
                2 => 2,
                3 => 3,
                4 => 4,
                _ => 0,
            };
            for t in [&mut c.sleep, &mut c.confusion, &mut c.charm, &mut c.paralysis] {
                if *t > 0 {
                    *t = (*t - dtime).max(0);
                }
            }
        }
        // (goldDisHold's steps take it off the game's target list and back: only the count here)
        match self.gold.dis_hold {
            1 => self.gold.dis_hold = 2,
            2 => self.gold.dis_hold = 3,
            3 => self.gold.dis_hold = 0,
            _ => {}
        }
        let hold = self.ct.hold != 0;
        if self.gold.volume > 1 {
            if self.affect.is_some() && hold && !self.ct.still() {
                if matches!(self.affect, Some((1 | 3, _))) {
                    self.gold.dis_hold = 1;
                }
            } else if self.gold.volume > 2 {
                if hold {
                    if !self.gold.pre_hold {
                        if self.gold.esc_cnt == 0 {
                            self.gold.esc_cnt = 1;
                        }
                        self.gold.esc_pos = self.pos;
                    } else {
                        if self.gold.esc_cnt != 0 {
                            self.gold.esc_cnt += 1;
                        }
                        if dist(self.pos, self.gold.esc_pos) > 500.0 && self.gold.dis_hold == 0 {
                            self.gold.dis_hold = 1;
                        }
                    }
                } else if self.gold.esc_cnt != 0 {
                    self.gold.esc_cnt -= 1;
                }
            } else if !hold && self.gold.pre_hold && self.gold.dis_hold == 0 {
                self.gold.dis_hold = 1;
            }
        }
        self.gold.pre_hold = hold;

        match self.act {
            0 => {
                self.act_cnt = short(self.act_cnt + 1);
                if hold {
                    self.set_act_gold(1, view, rng);
                } else if self.target_flag {
                    if self.target_dist > t.atk_range_c {
                        self.set_act_gold(3, view, rng);
                    } else if self.target_dist < t.atk_range_a {
                        self.set_act_gold(1, view, rng);
                    } else if self.atk_delay == 0 {
                        self.set_act_gold(6, view, rng);
                    } else {
                        self.set_act_gold(1, view, rng);
                    }
                } else if self.select_target(view) {
                    self.set_act_gold(3, view, rng);
                } else if self.act_cnt & 0x3F == 0 && e_rand(rng) & 1 != 0 {
                    self.set_act_gold(2, view, rng);
                }
            }
            1 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.target_flag {
                    if self.target_dist > t.atk_range_b && self.act_cnt > 16 {
                        self.set_act_gold(5, view, rng);
                    }
                } else {
                    self.set_act_gold(5, view, rng);
                }
            }
            2 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.act_cnt & 0xFF == 0 && e_rand(rng) & 3 != 0 {
                    self.set_act_gold(5, view, rng);
                }
                if self.select_target(view) {
                    self.set_act_gold(3, view, rng);
                }
            }
            3 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.target_flag {
                    if self.target_dist < t.atk_range_b {
                        self.set_act_gold(0, view, rng);
                    }
                } else {
                    self.set_act_gold(5, view, rng);
                }
            }
            4 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.base_dist < t.territory {
                    self.set_act_gold(5, view, rng);
                }
            }
            5 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.speed < 1.0 {
                    self.speed = 0.0;
                    self.set_act_gold(0, view, rng);
                }
                if self.act_cnt > 32 && e_rand(rng) & 3 == 0 {
                    match e_rand(rng) & 3 {
                        0 => self.set_act_gold(3, view, rng),
                        1 => self.set_act_gold(1, view, rng),
                        _ => {
                            self.speed = 0.0;
                            self.set_act_gold(0, view, rng);
                        }
                    }
                }
            }
            6 => {
                if self.act_cnt == 0 {
                    self.action_flag = false;
                }
                self.act_cnt = short(self.act_cnt + 1);
                if self.action_flag || self.act_cnt > 300 {
                    self.set_act_gold(0, view, rng);
                    self.action_flag = false;
                    self.set_interval(view);
                }
                if !self.target_flag {
                    self.set_act_gold(0, view, rng);
                }
            }
            7 => {
                if self.act_cnt == 0 {
                    self.action_flag = false;
                }
                self.act_cnt = short(self.act_cnt + 1);
                if self.action_flag {
                    self.set_act_gold(0, view, rng);
                    self.action_flag = false;
                }
            }
            8 | 9 => self.act_cnt = short(self.act_cnt + 1),
            _ => {}
        }
    }

    /// `ccEnemyG::action`.
    pub(super) fn action_g(&mut self, view: &View, rng: &mut impl CcRand) {
        match self.act {
            0 => {
                if self.act_cnt == 0 {
                    self.anm_num = 6;
                }
            }
            1..=4 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
            }
            6 => {
                if self.act_cnt == 0 {
                    self.atk_cnt = 0;
                } else {
                    self.atk_cnt = short(self.atk_cnt + 1);
                    if self.anm_flag {
                        self.action_flag = true;
                    }
                }
            }
            7 => {
                if self.act_cnt == 0 {
                    self.anm_num = (e_rand(rng) & 1) + 8;
                }
                if self.anm_flag {
                    self.action_flag = true;
                }
            }
            8 => {
                if self.act_cnt == 0 {
                    self.anm_num = 10;
                }
            }
            _ => {}
        }
        if self.gold.flag {
            self.move_gold(rng);
            self.move_flag = if self.anm_num == 7 {
                1
            } else if self.act == 6 {
                2
            } else {
                0
            };
        } else {
            match self.ene_type {
                5 | 6 => self.move_egg(view, rng),
                _ => self.move_eg(view, rng),
            }
            self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
        }
    }

    /// `moveEG`.
    fn move_eg(&mut self, view: &View, rng: &mut impl CcRand) {
        // (it chases in steps of 1/2048 of a turn and more: the float's low bits cleared)
        self.target_dirc = f32::from_bits(self.target_dirc.to_bits() & 0xFFE0_0000);
        let max = self.max_spd;
        match self.act {
            0 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.125, 0.0, 0.0, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                self.act_follow(self.target_dirc, 0.05, 0.5 * max, 0.02, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.0625, max, 0.03, 1.0);
                }
            }
            1 => self.act_escape_any(view, rng),
            4 => self.act_follow(self.base_dirc, 0.04, 0.5 * max, 0.03, 1.0),
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.125, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            6 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.125, 0.0, 0.08, 0.0);
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }

    /// `moveEGG` (types 5 and 6).
    fn move_egg(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                if self.ene_type == 6 {
                    self.act_follow(self.target_dirc, 0.01, 0.5 * max, 0.03, 0.6);
                } else {
                    self.act_follow(self.target_dirc, 0.02, 0.5 * max, 0.03, 0.8);
                }
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.0625, max, 0.3, 1.0);
                }
            }
            1 => {
                if self.act_cnt == 0 {
                    self.opt_flag0 = e_rand(rng) & 1;
                }
                let (le, ls) = match self.ene_type {
                    5 => (if self.opt_flag0 == 0 { 0 } else { 2 }, 0.8),
                    6 => (if self.opt_flag0 == 0 { 0 } else { 1 }, 0.7),
                    _ => (0, 0.0),
                };
                self.act_escape(le, ls, view, rng);
            }
            4 => self.act_follow(self.base_dirc, 0.04, 0.6 * max, 0.3, 1.0),
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.05, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            6 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.05, 0.0, 0.3, 0.0);
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
        // (the previous tick's moveFlag: action sets this tick's after; the body turns, the
        // speed is left)
        if self.move_flag == 1 {
            let mut dd = pi_limit(self.mdirc - self.dirc).abs();
            if dd > 0.785_398_2 {
                dd = 0.1 * (dd / 1.413_716_7);
                set_rad(&mut self.dirc, self.mdirc, dd);
            }
        }
    }

    /// `moveGold`: a carrier runs.
    fn move_gold(&mut self, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.125, 0.0, 0.2, 1.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                self.act_follow(self.target_dirc, 0.05, 0.5 * max, 0.02, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.0625, max, 0.03, 1.0);
                }
            }
            1 => {
                if self.ct.hold != 0 {
                    let mut lep = self.gold.param[3] as f32 / 100.0;
                    let mut ldg = 2.5f32;
                    match self.gold.volume {
                        3 | 4 => {
                            let mut lcr = self.target_dist / 500.0;
                            if lcr < 1.0 {
                                ldg += lcr * lcr / 30.0 / self.gold.esc_cnt as f32;
                            } else {
                                ldg -= lcr / 30.0 * self.gold.esc_cnt as f32;
                            }
                            lcr = 1.0 - lcr;
                            if lcr < 0.7 {
                                lcr = 0.7;
                            }
                            self.crisis_rate = lcr + rand_f(rng, 0.1);
                        }
                        _ => {
                            if lep > 2.5 {
                                lep = 2.5;
                            }
                        }
                    }
                    lep -= ldg;
                    self.act_escape_gold(lep, rng);
                } else {
                    let lep = self.gold.param[2] as f32 / 100.0;
                    self.act_escape_gold(lep, rng);
                }
            }
            4 => {
                let (md, sp, ac) = (self.mdirc, self.gold.speed, self.gold.accel);
                self.act_move(self.base_dirc, 0.05, md, 0.2, sp, ac, 1.0);
            }
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.125, 0.0, 0.05, 1.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            6 => {
                let mut lep = self.gold.param[2] as f32 / 100.0;
                if lep > 1.6 {
                    lep = 1.6;
                }
                lep -= 1.6;
                self.act_escape_gold(lep, rng);
            }
            7 => {
                // (puppetShow: never on the server)
                if self.ct.still() {
                    set_dist(&mut self.speed, 0.0, 0.5);
                } else {
                    match self.gold.volume {
                        1 => set_dist(&mut self.speed, 0.0, 0.5),
                        3 | 4 => {
                            let mut lep = self.gold.param[3] as f32 / 100.0;
                            if lep > 3.0 {
                                lep = 3.0;
                            }
                            lep -= 1.5;
                            self.crisis_rate = 0.8;
                            self.act_escape_gold(lep, rng);
                            if self.act_cnt == 0 && self.gold.dis_hold == 0 {
                                self.gold.dis_hold = 1;
                            }
                        }
                        _ => self.act_escape_gold(-0.8, rng),
                    }
                }
            }
            8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }

    /// `actEscapeGold`: away from its target, its way and turn by its `goldParam`, faster the
    /// more pressed (`zoom` scales it, negative slower).
    fn act_escape_gold(&mut self, zoom: f32, rng: &mut impl CcRand) {
        let cr = self.crisis_rate;
        let mut crisis_dirc = pi_limit(PI + self.target_dirc);
        match self.gold.param[0] {
            0 => crisis_dirc += rand_f(rng, 0.942_477_9 * (1.0 - cr)),
            1 => crisis_dirc += rand_f_abs(rng, PI * (1.0 - cr), 0.314_159_27 * (1.0 - cr)),
            _ => {
                // (it works out a sway it never uses; the draw still happens)
                if cr < 0.3 {
                    rand_f(rng, 0.314_159_27);
                }
            }
        }
        if self.act_cnt & 3 == 2 {
            self.gold.dirc = crisis_dirc;
        }
        let mut crisis_rotate = match self.gold.param[1] {
            0 => {
                let lp = rand_f(rng, 0.2 * (1.0 - cr));
                lp + 0.5 * lp
            }
            _ => {
                let crazy = 0.1 + rand_f(rng, 0.1);
                let mut r = cr / 5.0;
                if self.target_dist < 1200.0 {
                    r -= crazy + rand_f(rng, crazy * cr);
                } else {
                    r -= 0.1 * crazy + rand_f(rng, crazy * cr);
                }
                r
            }
        };
        if self.ct.hold != 0 {
            crisis_rotate *= 0.25;
        }
        if self.act_cnt & 3 == 1 {
            self.gold.rotate = crisis_rotate;
        }
        let max = self.max_spd;
        let lp = {
            let l = (10.0 * cr) * 2.0;
            l * l / 400.0
        };
        self.gold.speed = match self.gold.volume {
            1 => {
                if zoom >= 0.0 {
                    max + zoom * (max * cr)
                } else {
                    max + zoom * (max * (1.1 - cr))
                }
            }
            _ => max + zoom * (max * lp),
        };
        self.gold.accel = match self.gold.volume {
            1 => cr / 10.0,
            _ => lp,
        };
        let (gd, gr, md, gs, ga) = (self.gold.dirc, self.gold.rotate, self.mdirc, self.gold.speed, self.gold.accel);
        self.act_move(gd, gr, md, 0.2, gs, ga, 1.0);
    }
}

/// `ccRandF(sc, abs)`: -sc up to sc, clamped to -abs..abs.
fn rand_f_abs(rng: &mut impl CcRand, sc: f32, abs: f32) -> f32 {
    let r = rand_f(rng, sc);
    if r < 0.0 {
        r.max(-abs)
    } else {
        r.min(abs)
    }
}
