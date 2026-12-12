//! Innis (boss 1, boss02.cpp `ccBoss02`: Vol. 2's group 107). Unlike Skeith it runs no pattern
//! tables of the base: its own list (`Pattern`, `EPITAPH_Pattern`) of moves, each a `MoveFlg`
//! that `SwitchActionPattern` runs until it calls `ResetData`, then the next.
//!
//! The camera the game's moves are relative to (`cameraGetRot`: back steps, strafes) is the
//! player's, which the server hasn't: it takes the target's view of the boss (the boss camera
//! sits behind the player, looking at it).
//!
//! Its three summoned monsters (`ccBoss02Slave`) fly at the target's place and burst there (boss
//! skill 8); its magic square's missile lands on the target (boss skills 5, 6, 7 by its element).
//! The players' copies are told what to show (`Deed::Hint`): the target, whether it is a target
//! now, the element, the monster, the skill attack's start and its escape.

use super::{dist, ticks, Aim, Boss, Deed, Pc};
use crate::enemy::AnimPos;
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use crate::PlayerId;
use std::f32::consts::{FRAC_PI_3, PI, TAU};

/// `Pattern`: the moves until its gauge passes a fifth, to 7/10, and beyond (each part ends at a
/// 29, `PatEndMode`).
static PATTERN: [i32; 150] = [
    6, 3, 25, 2, 11, 200, 7, 16, 26, 5, 1, 16, 3, 25, 27, 20, 0, 26, 13, 25, 27, 20, 0, 26, 1, 16, 8, 5, 25, 27, //
    20, 0, 26, 4, 25, 2, 11, 200, 7, 16, 26, 29, 1, 25, 27, 10, 28, 19, 26, 6, 3, 1, 16, 5, 25, 10, 17, 26, 6, 1, //
    16, 6, 25, 2, 11, 200, 7, 16, 26, 4, 25, 27, 20, 0, 26, 1, 25, 27, 10, 28, 19, 26, 6, 1, 5, 21, 13, 25, 2, 11, //
    200, 7, 16, 26, 3, 25, 27, 20, 0, 26, 1, 6, 29, 1, 16, 4, 1, 25, 27, 10, 28, 19, 26, 6, 1, 5, 25, 27, 20, 0, //
    26, 16, 3, 1, 16, 21, 3, 1, 25, 27, 10, 28, 19, 26, 6, 25, 2, 11, 400, 7, 26, 6, 5, 25, 10, 17, 26, 6, 29, 30,
];

static EPITAPH_PATTERN: [i32; 53] = [
    5, 1, 25, 27, 20, 0, 26, 5, 3, 2, 3, 16, 5, 4, 25, 27, 20, 0, 26, 3, 1, 16, 3, 1, 25, 2, 11, //
    200, 7, 16, 26, 3, 25, 27, 20, 0, 26, 2, 4, 5, 9, 25, 2, 11, 200, 7, 16, 26, 1, 4, 13, 16, 29,
];

static SKILL_VARIOUS: [i32; 7] = [156, 157, 158, 159, 160, 161, 162];
static SKILL_DOWNER: [i32; 12] = [163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174];

/// The fight's bounds about the stage's centre (`MAXRangeX`, `MAXRangeY`).
const MAX_RANGE: f32 = 2200.0;
// boss02.cpp rounds this turn to 3.14 radians.
const TURN_LIMIT: f64 = 314.0 / 100.0;
/// `Pattern10`'s waits and steps.
const ESCAPE_WAIT: i32 = 40;
const ESCAPE_ALPHA: f32 = 0.02;

/// What the players' copies are told (`Deed::Hint`'s kind).
pub mod hint {
    /// Its target (`a` the player, -1 none).
    pub const TARGET: i32 = 1;
    /// The magic square's element (`a`: 0 ice, 1 thunder, 2 blaze).
    pub const ELEMENT: i32 = 2;
    /// The monster it summons (`a`: 0-2, its stream 39 + a).
    pub const MONSTER: i32 = 3;
    /// Its skill attack starts (`a` the skill).
    pub const SKILL: i32 = 4;
    /// Its escape starts (`a` 1 when a hit sent it: `ExSpinBackFlg`).
    pub const ESCAPE: i32 = 5;
    /// Whether it is a target (`a` 1) or hidden (0): `EntryCmndTarget` / `EraseCmndTarget`.
    pub const SHOWN: i32 = 6;
    /// Its defence (`a`: Tarvos's `SetDefMode`, 0 physical, 1 magic, 2 its own after its Epitaph).
    pub const DEFENCE: i32 = 8;
    /// Its stage (`a`: Corbenik's second, 1: `ccThBoss08b_Main`).
    pub const STAGE: i32 = 9;
    /// Its barrier is up (`a` 1: Corbenik's second stage, `m_bBarriar`).
    pub const BARRIER: i32 = 10;
    /// Fidchell's prediction (`a`: 0 meteors, 1 ice, 2 thunder, 3 quake).
    pub const PREDICT: i32 = 7;
    /// Kyvia 2's, 3's and 4's thunderbolt: its strength (`ThunderType` 0-2), before the action.
    pub const THUNDER: i32 = 11;
    /// Kyvia 4: a player has reached its core's next point (`a` which: `CorePointFlg`).
    pub const KYVIA_POINT: i32 = 12;
}

#[derive(Clone, Debug, Default)]
struct Slave {
    on: bool,
    /// Its step (`actNum`): 0 just ordered, 7 flying.
    step: i32,
    pos: [f32; 3],
    target: [f32; 3],
    start_count: i32,
    burst: bool,
    mirror_left: i32,
    vec: [f32; 3],
    end: bool,
}

#[derive(Clone, Debug)]
struct Magic {
    left: i32,
    calls: i32,
    skill: usize,
}

#[derive(Clone, Debug)]
pub(super) struct Innis {
    no: i32,
    sub_no: i32,
    move_flg: i32,
    start: bool,
    end_flg: bool,
    cou: i32,
    p_flg: bool,
    action_flg: i32,
    eny_flg: bool,
    eny_int: i32,
    entry_flg: i32,
    back_step: i32,
    dmg_count: i32,
    now_mode: i32,
    lock_target: i32,
    pat_end: [i32; 3],
    escape: bool,
    ex_spin_back: bool,
    escape_act: i32,
    pos_a: f32,
    pos_b: f32,
    p_dist: f32,
    rot: f32,
    sub_rot: f32,
    rot_vec: [f32; 3],
    sub_vec: [f32; 3],
    pub alpha: f32,
    hipos: f32,
    monster: i32,
    skill_id: i32,
    rotate: f32,
    dircsub: f32,
    temphi: i32,
    flg: i32,
    element: i32,
    magic: Option<Magic>,
    slaves: [Slave; 3],
    scene_left: i32,
    told_target: Option<Option<PlayerId>>,
    told_shown: Option<bool>,
}

impl Innis {
    pub(super) fn new(hipos: f32, hp: i32) -> Innis {
        let mut pat_end = [-1; 3];
        let mut n = 0;
        for (i, &p) in PATTERN.iter().enumerate() {
            if p == 29 && n < 3 {
                pat_end[n] = i as i32;
                n += 1;
            }
        }
        Innis {
            no: 0,
            sub_no: 0,
            move_flg: 0,
            start: false,
            end_flg: true,
            cou: 0,
            p_flg: true,
            action_flg: 0,
            eny_flg: false,
            eny_int: 0,
            entry_flg: 0,
            back_step: 0,
            dmg_count: hp,
            now_mode: 0,
            lock_target: 2,
            pat_end,
            escape: false,
            ex_spin_back: false,
            escape_act: 0,
            pos_a: 0.0,
            pos_b: 0.0,
            p_dist: 0.0,
            rot: 0.0,
            sub_rot: 0.0,
            rot_vec: [0.0; 3],
            sub_vec: [0.0; 3],
            alpha: 1.0,
            hipos,
            monster: 0,
            skill_id: 0,
            rotate: 0.0,
            dircsub: 0.0,
            temphi: 0,
            flg: 0,
            element: 0,
            magic: None,
            slaves: Default::default(),
            scene_left: 0,
            told_target: None,
            told_shown: None,
        }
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

/// `ccRandF(sc)`.
pub(super) fn rand_f(rng: &mut impl CcRand, sc: f32) -> f32 {
    (sc as f64 * (rng.cc_rand() as f64 / 2147483648.0)) as f32
}

/// The ticks from a magic square's missile coming (`ccBossEff*MissileCreate`, drawn the same
/// frame) to its first call of `MagicDamage`: ice when its fade is over, thunder and blaze 21
/// draws after they land (bosseff.cpp, its steps followed in f32).
pub fn missile_ticks(element: i32) -> i32 {
    let mut t = 0.0f32;
    let mut landed = false;
    let mut trans = 1.0f32;
    let mut after = 0;
    for n in 0..1000 {
        match element {
            0 => {
                if landed {
                    trans -= 0.02;
                    trans -= 0.02; // (the one that hurts fades twice as fast)
                }
                if t as f64 > 0.984 && !landed {
                    landed = true;
                }
                if trans < 0.0 {
                    return n;
                }
                t += 0.02;
                if t as f64 > 0.35 {
                    t += 0.005;
                }
            }
            _ => {
                if t as f64 > 0.984 && !landed {
                    landed = true;
                }
                if landed {
                    after += 1;
                }
                if after > 20 {
                    return n;
                }
                t += if element == 1 { 0.015 } else { 0.013 };
            }
        }
    }
    1000
}

impl Boss {
    fn pat_at(&self, n: i32) -> i32 {
        let tbl: &[i32] = if self.epitaph { &EPITAPH_PATTERN } else { &PATTERN };
        if n < 0 {
            return 0; // (the game reads before its table: none of its moves)
        }
        tbl.get(n as usize).copied().unwrap_or(0)
    }

    /// The camera's facing (`cameraGetRot(..)[2]`): the target's view of the boss.
    pub(super) fn cam_yaw(&self, pcs: &[Pc]) -> f32 {
        let p = self.valid(pcs, self.target).or_else(|| pcs.iter().find(|p| !p.dead).copied());
        match p {
            Some(p) => get_dirc(p.pos, self.pos),
            None => wrap(self.yaw + PI),
        }
    }

    /// `SetCameraEyes`: it turns to face the camera.
    fn camera_eyes(&mut self, pcs: &[Pc]) {
        let y = wrap(self.cam_yaw(pcs) + PI);
        self.yaw = set_dirc(self.yaw, y, 0x100);
    }

    /// `CheckRange`: out of the fight's bounds (each axis apart, from 0, as the game measures).
    fn out_of_range(&self, p: [f32; 3]) -> bool {
        p[0].abs() > MAX_RANGE + self.center[0].abs() || p[1].abs() > MAX_RANGE + self.center[1].abs()
    }

    fn target_live_pos(&self, pcs: &[Pc]) -> [f32; 3] {
        self.valid(pcs, self.target).map_or([0.0; 3], |p| p.pos)
    }

    /// `RndTarget`: a random kind of `SelectTarget`, else the first player standing.
    fn rnd_target(&mut self, pcs: &[Pc], rng: &mut impl CcRand) -> Option<PlayerId> {
        let ty = (rng.cc_rand() % 15).abs();
        let t = self.select_target(pcs, ty, 999999.0);
        t.or_else(|| pcs.iter().find(|p| p.hp > 0).map(|p| p.id))
    }

    fn pick_target(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        self.target = self.rnd_target(pcs, rng);
        if self.target.is_some() {
            self.move_dirc = self.target_dirc;
            s.pos_a = self.target_dist;
        }
    }

    fn reset_data(&mut self, s: &mut Innis) {
        if !self.lock && self.erased {
            self.entry_target();
            s.entry_flg = 0;
        }
        s.action_flg = 0;
        s.start = true;
        s.cou = 0;
        self.move_spd = 0.0;
        s.end_flg = false;
        s.p_flg = true;
        s.eny_flg = true;
        s.eny_int = 0;
        s.back_step = 0;
        s.dmg_count = self.hp;
        s.ex_spin_back = false;
        s.escape_act = 0;
    }

    fn hint(&mut self, kind: i32, a: i32) {
        self.deeds.push(Deed::Hint { kind, a });
    }

    /// One tick of `ccBoss02::Main` from `Think` (the base's start is `tick`'s).
    pub(super) fn innis_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        let mut s = self.innis.take().expect("Innis's state");
        self.innis_think(&mut s, pcs, rng);
        self.innis_action(&mut s, pcs);
        self.innis = Some(s);
    }

    /// After its move and animation: its summoned monsters (`Slave`), its magic's missile (the
    /// effect's draw calling `MagicDamage`), and what the copies are told.
    pub(super) fn innis_after(&mut self, pcs: &[Pc]) {
        let mut s = self.innis.take().expect("Innis's state");
        let cam = self.cam_yaw(pcs);
        self.innis_slaves(&mut s, cam);
        if let Some(mut m) = s.magic.take() {
            if m.left > 0 {
                m.left -= 1;
                s.magic = Some(m);
            } else {
                if s.eny_int == 0 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Damage { skill: m.skill, aim: Aim::Player(t), atk: None, drain: [0, 0] });
                    }
                }
                s.eny_int += 1;
                m.calls += 1;
                if s.eny_int == 60 {
                    self.change_action(0, 1, true);
                    self.unlock_player();
                } else {
                    s.magic = Some(m);
                }
            }
        }
        if s.told_target != Some(self.target) {
            s.told_target = Some(self.target);
            let a = self.target.map_or(-1, |p| p as i32);
            self.hint(hint::TARGET, a);
        }
        let shown = !self.erased;
        if s.told_shown != Some(shown) {
            s.told_shown = Some(shown);
            self.hint(hint::SHOWN, shown as i32);
        }
        self.innis = Some(s);
    }

    fn innis_think(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        self.dmg_check_count(s);
        match self.act {
            0 | 12 => {
                if !s.ex_spin_back {
                    if !s.end_flg && s.start {
                        self.action_end(s);
                    }
                    if s.end_flg && !s.start {
                        self.action_decision(s, pcs, rng);
                    }
                }
                if self.alive_target(pcs, self.target) {
                    if s.start {
                        // (condition.hold: a player's hold on it, not kept: never)
                        let p = s.move_flg;
                        self.switch_pattern(s, p, pcs, rng);
                    }
                } else {
                    self.camera_eyes(pcs);
                    self.pick_target(s, pcs, rng);
                }
            }
            1 | 2 => match s.move_flg {
                4 => s.cou += 2,
                5 | 14 | 15 => s.cou += 1,
                _ => {}
            },
            11 => {
                self.epitaph = true;
                s.now_mode = 3;
            }
            3..=8 | 13 | 14 => {}
            _ => self.change_action(0, 0, true),
        }
    }

    fn dmg_check_count(&mut self, s: &mut Innis) {
        if self.act == 11 && !self.epitaph {
            s.dmg_count = self.hp;
            return;
        }
        let wait = 500;
        if !self.epitaph {
            if (s.dmg_count - self.hp) * 10 >= wait * 2 {
                if matches!(s.move_flg, 4..=6) {
                    s.dmg_count = self.hp;
                    self.change_action(0, 0, true);
                    s.move_flg = 15;
                    s.eny_int = 0;
                    s.ex_spin_back = true;
                    self.erase_target();
                    return;
                }
                s.dmg_count = self.hp;
                s.ex_spin_back = true;
                if self.act < 3 {
                    self.change_action(0, 0, true);
                }
            } else if s.dmg_count - self.hp < 0 {
                s.dmg_count = self.hp;
            }
        } else if s.dmg_count - self.hp >= wait {
            if matches!(s.move_flg, 4 | 6) {
                s.dmg_count = self.hp;
                self.change_action(12, 0, true);
                s.start = true;
                s.move_flg = 15;
                s.eny_int = 0;
                s.ex_spin_back = true;
                self.erase_target();
                return;
            }
            s.dmg_count = self.hp;
            s.ex_spin_back = true;
            self.change_action(12, 0, true);
        }
    }

    fn action_end(&mut self, s: &mut Innis) {
        if self.target.is_some() {
            s.no += 1;
        }
        s.end_flg = true;
        s.start = false;
        if s.sub_no == 0 {
            s.move_flg = 0;
        }
    }

    fn action_decision(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        s.ex_spin_back = false;
        if !self.epitaph {
            let (pp, max) = (self.pp as f64, self.max_pp as f64);
            if self.pp_count == 0 && 0.2 * max >= pp {
                if s.now_mode != 0 {
                    s.no = -1;
                    s.now_mode = 0;
                }
            } else if self.pp_count == 0 && 0.7 * max >= pp {
                if s.now_mode != 1 {
                    s.no = s.pat_end[0] + 1;
                    s.now_mode = 1;
                }
            } else if s.now_mode != 2 {
                s.no = s.pat_end[1] + 1;
                s.now_mode = 2;
            }
        }
        if s.move_flg == 0 {
            s.move_flg = self.pat_at(s.no);
        }
        match s.lock_target {
            2 => self.pick_target(s, pcs, rng),
            0 => {
                self.pick_target(s, pcs, rng);
                s.lock_target = 1;
            }
            1 | 3 => {
                if !self.alive_target(pcs, self.target) {
                    self.pick_target(s, pcs, rng);
                    s.lock_target = 3;
                } else if s.lock_target == 3 {
                    s.lock_target = 1;
                }
            }
            _ => {}
        }
        s.cou = 0;
        s.sub_no = 0;
        s.start = true;
        if self.target.is_none() {
            s.end_flg = false;
        }
        s.escape = false;
    }

    fn switch_pattern(&mut self, s: &mut Innis, pattern: i32, pcs: &[Pc], rng: &mut impl CcRand) {
        self.camera_eyes(pcs);
        let entry = |s: &mut Innis| {
            if s.entry_flg != -1 {
                s.entry_flg = 1;
            }
        };
        match pattern {
            1 => {
                entry(s);
                self.move_dirc = self.target_dirc;
                s.pos_b = (s.pos_a - s.pos_b) / 8.0;
                self.spd_up(s.pos_b, 5.0);
                if self.target_dist <= 500.0 {
                    self.reset_data(s);
                }
            }
            2 => {
                entry(s);
                self.move_dirc = self.target_dirc;
                if self.target_dist <= 500.0 {
                    self.reset_data(s);
                } else if s.eny_int < 20 {
                    self.spd_up(150.0, 50.0);
                    s.eny_int += 1;
                } else if self.target_dist < 900.0 {
                    self.spd_up(100.0, 50.0);
                    s.eny_int = 30;
                }
            }
            3 => {
                entry(s);
                self.strafe(s, pcs, rng);
            }
            7 => {
                entry(s);
                self.circle(s, pcs, rng);
            }
            13 => {
                entry(s);
                self.zigzag(s, pcs, rng);
            }
            8 => {
                entry(s);
                self.back_step(s, 2200, pcs);
            }
            9 => {
                entry(s);
                self.back_step(s, 500, pcs);
            }
            10 => {
                entry(s);
                self.retreat(s, 2200, pcs);
            }
            11 => {
                entry(s);
                if s.back_step == 0 {
                    s.no += 1;
                    s.back_step = self.pat_at(s.no).max(1);
                }
                let d = s.back_step;
                self.back_step(s, d, pcs);
            }
            4 | 5 | 6 => {
                let time = [200, 100, 20][(pattern - 4) as usize];
                s.cou += 1;
                if self.erased {
                    self.entry_target();
                    s.entry_flg = 0;
                }
                if s.cou > time {
                    self.reset_data(s);
                }
            }
            22 => {
                if self.target_dist > 500.0 {
                    s.no -= 2;
                }
                self.reset_data(s);
            }
            16 => {
                if !self.epitaph {
                    self.change_action(3, 1, true);
                } else {
                    self.change_action(13, 3, true);
                }
                s.ex_spin_back = false;
                s.end_flg = false;
                s.start = true;
            }
            17 => {
                entry(s);
                self.change_action(5, 3, true);
                let m = s.monster;
                self.hint(hint::MONSTER, m);
            }
            19 => {
                entry(s);
                self.magic_square(s, rng);
            }
            20 => self.skill_attack(s, pcs, rng),
            21 => {
                self.lock_player();
                self.change_action(6, 0, true);
                self.reset_data(s);
            }
            25 => {
                entry(s);
                s.escape = true;
                s.lock_target = 0;
                self.reset_data(s);
            }
            26 => {
                s.lock_target = 2;
                self.reset_data(s);
                entry(s);
            }
            27 => {
                s.escape = true;
                entry(s);
                self.lock_player();
                self.reset_data(s);
            }
            28 => {
                entry(s);
                self.reset_data(s);
                self.unlock_player();
            }
            29 => {
                s.no = match s.now_mode {
                    1 => s.pat_end[0] + 1,
                    2 => s.pat_end[1] + 1,
                    _ => -1,
                };
                s.end_flg = false;
                s.start = true;
                s.ex_spin_back = false;
            }
            14 => self.escape(s, pcs, rng),
            15 => {
                s.ex_spin_back = true;
                self.escape(s, pcs, rng);
            }
            _ => {
                entry(s);
                s.end_flg = false;
                s.start = true;
                s.ex_spin_back = false;
            }
        }
        if s.entry_flg == 1 {
            self.erase_target();
            s.entry_flg = -1;
        }
    }

    /// Out of bounds in a move: its escape (`MoveFlg` 14) next, back to this move after.
    fn bounds_escape(&mut self, s: &mut Innis) {
        self.reset_data(s);
        s.sub_no = s.no;
        s.move_flg = 14;
        s.eny_int = 0;
    }

    /// `Pattern02`: off at 60 degrees from the camera until 900 further.
    fn strafe(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        if s.p_flg {
            s.p_dist = self.target_dist;
            s.p_flg = false;
            let r = rng.cc_rand() % 2 != 0;
            let dd = self.cam_yaw(pcs);
            self.move_dirc = if r { dd - FRAC_PI_3 } else { dd + FRAC_PI_3 };
        }
        self.spd_up(150.0, 5.0);
        if self.out_of_range(self.pos) {
            self.bounds_escape(s);
            return;
        }
        if 900.0 + s.p_dist < self.target_dist {
            self.reset_data(s);
        }
    }

    /// `Pattern05`: back from the camera until `d` further.
    fn back_step(&mut self, s: &mut Innis, d: i32, pcs: &[Pc]) {
        if s.p_flg {
            s.p_dist = self.target_dist;
            s.p_flg = false;
            let dd = self.cam_yaw(pcs);
            self.move_dirc = wrap(if s.action_flg == 0 { dd } else { PI + dd });
        }
        self.spd_up(200.0, 30.0);
        if self.out_of_range(self.pos) {
            self.bounds_escape(s);
            return;
        }
        if s.p_dist + (d as f32) < self.target_dist {
            self.reset_data(s);
        }
    }

    /// `Pattern07`: once round the target's place where it stood (in 36 ticks).
    fn circle(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        let step = PI / 18.0;
        if s.eny_flg {
            self.move_spd = 0.0;
            self.move_dirc = 0.0;
            s.rot = 0.0;
            s.sub_rot = 0.0;
            s.eny_int = (rng.cc_rand() % 2).abs();
            s.eny_flg = false;
            s.rot_vec = self.pos;
            s.sub_vec = if self.target.is_some() { self.target_live_pos(pcs) } else { [0.0; 3] };
        }
        s.rot += if s.eny_int == 1 { step } else { -step };
        s.sub_rot += step;
        s.rot = wrap(s.rot);
        if TAU - step < s.sub_rot {
            self.reset_data(s);
        }
        let (sn, cs) = s.rot.sin_cos();
        let d = [s.rot_vec[0] - s.sub_vec[0], s.rot_vec[1] - s.sub_vec[1]];
        self.pos[0] = cs * d[0] - sn * d[1] + s.sub_vec[0];
        self.pos[1] = sn * d[0] + cs * d[1] + s.sub_vec[1];
        self.pos[2] = s.rot_vec[2];
    }

    /// `Pattern08`: four short dashes at 60 degrees either side of the camera.
    fn zigzag(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        if s.cou == 0 && self.out_of_range(self.pos) {
            s.action_flg = 1;
        }
        self.spd_up(150.0, 150.0);
        if s.cou > 30 {
            self.reset_data(s);
            return;
        }
        if s.cou % 10 == 0 {
            let tp = self.cam_yaw(pcs);
            if s.eny_flg {
                self.move_dirc = FRAC_PI_3 + tp;
                s.eny_flg = false;
            } else {
                self.move_dirc = tp - FRAC_PI_3;
                s.eny_flg = true;
            }
            if s.action_flg == 1 {
                self.move_dirc += PI;
            }
            self.move_dirc = wrap(self.move_dirc);
        }
        s.cou += 1;
        if s.action_flg == 0 && self.out_of_range(self.pos) {
            self.reset_data(s);
            if (rand_f(rng, 1.5) as i32) < 0 {
                s.sub_no = s.no;
                s.move_flg = 14;
                s.eny_int = 0;
            }
        }
    }

    /// `Pattern11`: back from the camera while the target is within `d`.
    fn retreat(&mut self, s: &mut Innis, d: i32, pcs: &[Pc]) {
        if s.cou == 0 {
            if self.out_of_range(self.pos) {
                s.action_flg = 1;
                s.eny_int = 35;
            }
            s.cou += 1;
            if (d as f32) < self.target_dist {
                self.reset_data(s);
                return;
            }
        }
        if s.p_flg {
            s.p_dist = self.target_dist;
            s.p_flg = false;
            let dd = self.cam_yaw(pcs);
            self.move_dirc = wrap(if s.action_flg == 0 { dd } else { PI + dd });
        }
        // (CharALLHold: the players are locked through it already, its list's 27 before it)
        if (d as f32) < self.target_dist {
            // (bossCam->CheckMoveCamera: the camera settled)
            self.reset_data(s);
            return;
        }
        self.spd_up(250.0, 5.0);
    }

    /// `Pattern10`: its escape. It spins and fades out, comes back 1100 from the stage's middle
    /// at a random angle, and fades in.
    fn escape(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        let spin = PI / 8.0;
        match s.escape_act {
            0 => {
                self.move_spd = 0.0;
                self.move_dirc = 0.0;
                s.rot = self.yaw;
                s.sub_rot = 0.0;
                s.eny_flg = false;
                s.alpha = 1.0;
                s.escape_act = 1;
                s.sub_vec = [0.0; 3];
                s.rot_vec = self.pos;
                if !s.ex_spin_back {
                    self.entry_target();
                    s.cou = 0;
                } else {
                    s.cou = ESCAPE_WAIT;
                    self.erase_target();
                }
                let a = s.ex_spin_back as i32;
                self.hint(hint::ESCAPE, a);
            }
            1 => {
                s.cou += 1;
                if s.cou >= ESCAPE_WAIT {
                    s.escape_act = 2;
                    self.erase_target();
                }
                self.camera_eyes(pcs);
            }
            2 => {
                s.rot += spin;
                s.rot = wrap(s.rot);
                self.yaw = s.rot;
                s.alpha -= ESCAPE_ALPHA;
                if s.alpha < 0.0 {
                    s.alpha = 0.0;
                    s.escape_act = 3;
                    let a = rand_f(rng, PI);
                    self.pos = [1100.0 * a.cos() + s.sub_vec[0], 1100.0 * a.sin() + s.sub_vec[1], s.hipos];
                }
            }
            3 => {
                s.alpha += ESCAPE_ALPHA;
                s.rot += spin;
                s.rot = wrap(s.rot);
                self.yaw = s.rot;
                if s.alpha as f64 > 1.0 {
                    s.alpha = 1.0;
                    s.escape_act = 4;
                    s.cou = ESCAPE_WAIT - 10;
                    self.entry_target();
                }
            }
            4 => {
                s.cou += 1;
                self.camera_eyes(pcs);
                if s.cou >= ESCAPE_WAIT {
                    s.escape_act = 5;
                }
            }
            5 => {
                if !s.ex_spin_back {
                    s.no -= 1;
                }
                self.reset_data(s);
                s.move_flg = 0;
            }
            _ => s.escape_act = 0,
        }
        s.alpha = s.alpha.clamp(0.0, 1.0);
    }

    /// `MagicSquare`: the players locked, its circle, an element, and after 59 ticks the
    /// element's missile at the target (`IceAttack`, `ThunderAttack`, `BlazeAttack`).
    fn magic_square(&mut self, s: &mut Innis, rng: &mut impl CcRand) {
        match s.cou {
            0 => {
                self.lock_player();
                s.cou = 1;
                s.eny_flg = false;
            }
            1 => {
                if !s.eny_flg {
                    s.cou += 1;
                }
            }
            2 => {
                if !s.eny_flg {
                    self.erase_target();
                    s.element = (rng.cc_rand() % 3).abs();
                    let e = s.element;
                    self.hint(hint::ELEMENT, e);
                    s.cou += 1;
                }
            }
            50 => {
                if !s.eny_flg {
                    s.eny_flg = true;
                    s.cou = 1;
                }
            }
            _ => {
                if !s.eny_flg {
                    s.cou += 1;
                }
            }
        }
        if s.eny_flg {
            s.cou += 1;
            if s.cou == 10 {
                // (the missiles' own draws: 9 of ccRand each, which the server's stream needn't match)
                s.magic = Some(Magic { left: missile_ticks(s.element), calls: 0, skill: 5 + s.element as usize });
                self.reset_data(s);
                self.change_action(4, 3, true);
            }
        }
    }

    /// `SkillAttack`: a spell from its list's next entry's kind, 60 ticks in.
    fn skill_attack(&mut self, s: &mut Innis, pcs: &[Pc], rng: &mut impl CcRand) {
        if !self.alive_target(pcs, self.target) {
            self.unlock_player();
            self.reset_data(s);
            self.entry_target();
            return;
        }
        let c = s.cou;
        s.cou += 1;
        if c == 90 {
            self.unlock_player();
            self.reset_data(s);
            self.entry_target();
        } else if s.cou == 60 {
            self.deeds.push(Deed::Skill { on: self.target, id: s.skill_id });
            self.skill_left = ticks::SKILL;
        } else if s.cou == 1 {
            self.lock_player();
            self.erase_target();
            s.no += 1;
            let ty = self.pat_at(s.no);
            s.skill_id = match ty {
                0 => SKILL_VARIOUS[(rng.cc_rand() % 7).unsigned_abs() as usize],
                1 => SKILL_DOWNER[(rng.cc_rand() % 12).unsigned_abs() as usize],
                _ => 1,
            };
            let id = s.skill_id;
            self.hint(hint::SKILL, id);
        }
    }

    fn innis_action(&mut self, s: &mut Innis, pcs: &[Pc]) {
        match self.act {
            1 | 2 => {
                if self.proc == 0 {
                    self.proc += 1;
                }
                if self.anm_status {
                    self.change_action(if self.epitaph { 12 } else { 0 }, 0, true);
                }
                self.spd_down(0.0, 5.0);
            }
            3 | 13 => {
                self.spd_down(0.0, 5.0);
                match self.proc {
                    0 => {
                        s.rotate = 0.1;
                        s.dircsub = self.yaw;
                        s.flg = -1;
                        s.temphi = 0;
                        self.move_dirc = 0.0;
                        self.yaw = set_dirc(self.yaw, self.target_dirc, 256);
                        self.erase_target();
                        self.proc += 1;
                    }
                    1 => {
                        if s.temphi < 25 {
                            self.move_vec[2] = 50.0;
                            s.temphi += 1;
                            s.rotate += 0.6;
                            self.yaw = s.dircsub + s.rotate;
                            if s.rotate as f64 > TURN_LIMIT {
                                s.flg = 1;
                                s.temphi += 1;
                                s.rotate = -TURN_LIMIT as f32;
                            }
                        } else if self.act == 3 {
                            self.proc = 2;
                        } else {
                            self.all_attack(s);
                        }
                    }
                    2 => self.all_attack(s),
                    _ => {}
                }
            }
            4 => {
                self.camera_eyes(pcs);
                if self.proc == 0 {
                    self.spd_down(0.0, 5.0);
                    if !self.lock {
                        self.lock_player();
                    }
                }
            }
            5 => {
                self.camera_eyes(pcs);
                self.spd_down(0.0, 5.0);
                match self.proc {
                    0 => {
                        self.lock_player();
                        s.scene_left = ticks::SUMMON_SCENE;
                        self.proc = 1;
                    }
                    1 => {
                        s.scene_left -= 1;
                        if s.scene_left <= 0 {
                            self.proc = 5;
                        }
                    }
                    5 => {
                        let target = self.target_live_pos(pcs);
                        for sl in &mut s.slaves {
                            *sl = Slave { on: true, target, ..Default::default() };
                        }
                        self.proc = 6;
                    }
                    6 => {
                        if s.slaves.iter().all(|sl| sl.end) {
                            self.unlock_player();
                            self.proc = 0;
                            s.cou = 0;
                            s.end_flg = false;
                            s.start = true;
                            s.ex_spin_back = false;
                            s.monster = (s.monster + 1) % 3;
                            for sl in &mut s.slaves {
                                sl.end = false;
                            }
                            self.change_action(0, 1, true);
                        }
                    }
                    _ => {}
                }
            }
            6 => {
                self.camera_eyes(pcs);
                match self.proc {
                    0 => {
                        if let Some(t) = self.target.filter(|_| self.alive_target(pcs, self.target)) {
                            self.deeds.push(Deed::Drain(t));
                            s.scene_left = ticks::DRAIN_SCENE_INNIS;
                            self.proc = 1;
                        } else {
                            self.proc = 5;
                        }
                    }
                    1 => {
                        s.scene_left -= 1;
                        if s.scene_left <= 0 {
                            s.ex_spin_back = false;
                            if let Some(t) = self.target {
                                self.deeds.push(Deed::Drained(t));
                            }
                            self.change_action(0, 1, true);
                            self.unlock_player();
                        }
                    }
                    5 => {
                        s.ex_spin_back = false;
                        self.unlock_player();
                        self.change_action(0, 1, true);
                    }
                    _ => {}
                }
            }
            11 => {
                self.cheat_hp = false;
                self.set_anim(12);
                self.change_action(12, 3, true);
                self.reset_data(s);
                s.no = -1;
            }
            14 => match self.proc {
                0 => {
                    self.move_spd = 0.0;
                    self.move_vec = [0.0; 3];
                    s.alpha = 1.0;
                    self.erased = true; // (ccDeleteCmnd)
                    self.effect_left = ticks::DEAD;
                    self.proc += 1;
                }
                1 => {
                    self.effect_left -= 1;
                    if self.effect_left <= 0 {
                        self.proc += 1;
                    }
                }
                2 => {
                    let c = self.count;
                    self.count += 1;
                    if c == 30 {
                        self.exit = true;
                        self.deeds.push(Deed::Exit);
                    }
                }
                _ => {}
            },
            0 | 8 | 12 => {}
            7 => self.change_action(0, 0, true), // (its fast spin: no move of its list's)
            _ => self.change_action(0, 0, true),
        }
    }

    /// `AllAttack`: down from its spin to the ground, the shock wave, the hit at 40 ticks.
    fn all_attack(&mut self, s: &mut Innis) {
        match s.flg {
            1 => {
                if self.pos[2] <= -4.0 {
                    self.move_vec[2] = 0.0;
                    self.pos[2] = -4.0;
                    s.flg = 2;
                    self.wave = Some(AnimPos::default());
                    return;
                }
                if s.temphi != 0 {
                    self.move_vec[2] = -100.0;
                }
            }
            2 => {
                self.count += 1;
                if self.count == 40 {
                    self.deeds.push(Deed::Damage { skill: 4, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                }
                if s.hipos >= self.pos[2] {
                    self.pos[2] += 2.0;
                }
                let done = {
                    let (Some(w), Some(a)) = (self.wave.as_mut(), self.wave_anim.as_ref()) else { return };
                    w.forward(a, 256).0
                };
                if done {
                    self.pos[2] = s.hipos;
                    self.proc = 3;
                    self.wave = None;
                    s.flg = 0;
                    self.entry_target();
                    if !self.epitaph {
                        self.change_action(0, 0, true);
                    } else {
                        self.change_action(12, 3, true);
                    }
                }
            }
            _ => {}
        }
    }

    /// Its summoned monsters' frame (`ccBoss02Slave::Think` and its move): each comes 500 above
    /// it (the second and third to the camera's sides), waits 0, 30 or 60 ticks, flies at the
    /// target's place and bursts within 70 of it (boss skill 8 there), its shards falling.
    fn innis_slaves(&mut self, s: &mut Innis, cam: f32) {
        let mut hits = Vec::new();
        for (i, sl) in s.slaves.iter_mut().enumerate() {
            if !sl.on {
                continue;
            }
            match sl.step {
                0 => {
                    sl.pos = self.pos;
                    // (SetStartPosition: turned by the camera's facing, `Yrot` - pi)
                    let c = cam;
                    let side = [0.0, 500.0, -500.0][i];
                    sl.pos[0] += side * c.cos();
                    sl.pos[1] += side * c.sin();
                    sl.pos[2] += 500.0;
                    sl.start_count = [0, 30, 60][i];
                    sl.vec = [0.0; 3];
                    sl.step = 7;
                }
                _ => {
                    if sl.start_count > 0 {
                        sl.start_count -= 1;
                    }
                    let d = dist(sl.pos, sl.target);
                    let dc = get_dirc(sl.pos, sl.target);
                    if sl.start_count <= 0 && !sl.burst {
                        let tan = sl.pos[2].atan2(d);
                        let spd = if d > 100.0 { 150.0 } else { 100.0 };
                        let h = spd * tan.cos();
                        sl.vec = [h * dc.sin(), -h * dc.cos(), -spd * tan.sin()];
                    }
                    if !sl.burst && d < 70.0 {
                        sl.burst = true;
                        sl.mirror_left = ticks::MIRROR;
                        hits.push(sl.pos);
                    }
                    if sl.burst {
                        sl.mirror_left -= 1;
                        if sl.mirror_left <= 0 {
                            sl.on = false;
                            sl.end = true;
                        }
                    }
                }
            }
            for k in 0..3 {
                sl.pos[k] += sl.vec[k];
            }
        }
        for at in hits {
            self.deeds.push(Deed::Damage { skill: 8, aim: Aim::At(at), atk: None, drain: [0, 0] });
        }
    }

    /// Its alpha (the escape's fade), for tests.
    pub fn innis_alpha(&self) -> Option<f32> {
        self.innis.as_ref().map(|s| s.alpha)
    }
}
