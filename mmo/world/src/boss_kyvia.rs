//! The Kyvia family (kyvia01.cpp `ccBossKyvia01` and its core and minions: kyviaCore.cpp
//! `kyviaCore`, kyviaGomora.cpp `kyviaGomora`). Boss codes 12-15 (Kyvia 1-4: Vol. 1's group 108,
//! Vol. 2's 211, Vol. 3's 308, Vol. 4's 312), each on the floating disc stage (event fields 9-12:
//! areabk0.cpp `EVENTAREAB8`). All four are ported; Kyvia 4 (no disc: its core's points, its last
//! form, its rebirth) is `boss_kyvia4.rs`.
//!
//! Kyvia's body stays where it stands (the stage's `DMY_marker01`) and is never a target. What
//! players hit is its core (the boss's part 0), which floats round the disc on random splines,
//! shielded against physical attacks (table 0x20: attribute 0) or magic (0x21: attribute 1), and
//! its minions (Gomoras, parts 1-5: tables 0x10-0x13 by their attribute, from the level's lists),
//! which the core sends out one by one. Each minion has its own way: 0 heals the core (Para
//! Repth, skill 0x127, by its ripple), 1 casts a curse on a player (156-162), 2 lowers one
//! (163-174), 3 charges at a player (boss skill 0x23, made with its table).
//!
//! After 3000 ticks (less 1800 each time the players break every minion) or 800 damage on the
//! core (Kyvia 1), the core breaks its minions, fades and comes back with its other shield, and
//! the body attacks: its hand (boss skill 0x21 on everyone at its frame 48), its light (0x20 on
//! everyone) or its Megid Flame (everyone's scene, stream 48; then meteors: 0x22 on everyone
//! twice), in turn; all made with the core's table. Damage takes it there sooner, after its
//! flinch. The core's HP gone: it dies, and (Kyvia 1) so does Kyvia.
//!
//! No protection gauge on any of them (maxPP -1): no Data Drain.
//!
//! To the copies: the core's and its minions' places every other tick (`Deed::PartPos`, part 0
//! the core), their orders as `Deed::Leaf` (`part_order`). The copies run the rest themselves
//! (the core's fades, its minions' paths), as the body's own copy does its attacks' cameras.

use super::innis::rand_f;
use super::{ticks, Aim, Boss, Deed, Pc};

#[path = "boss_kyvia4.rs"]
mod four;
use crate::enemy::AnimPos;
use crate::rng::CcRand;
use crate::PlayerId;
use imoq_data::anims::KindAnims;
use imoq_data::world::Track;
use std::f32::consts::PI;
use std::sync::Arc;

/// The core and its five minions: parts 0 and 1-5.
pub const GOMORAS: usize = 5;
pub const PARTS: usize = GOMORAS + 1;

/// A part's order, told to the copies (`Leaf { n, what }`, n the part): the order in the low 4
/// bits, its value above.
pub mod part_order {
    /// It comes out: the core (`EntrySlave`), or a minion with its list (bits 4-7 `NowListNum`,
    /// 8-11 the level's list, `ListStepUp`).
    pub const ENTER: i32 = 1;
    /// `ChangeAction` (bits 4-11 the action).
    pub const ACT: i32 = 2;
    /// The core starts its escape (`CoreState` 4: it fades, then comes back with its other
    /// shield), bits 4-7 the body's call (`kAtkFlg` 1 damage, 2 time).
    pub const ESCAPE: i32 = 3;
    /// ... and has come back (`ChangeAttribute`): bits 4-7 its shield now.
    pub const SWAP: i32 = 4;
}

/// The body's animations (`Kyvia01AnmTbl`), and its hand's (`anmw`, `ANM_ex0batc0`) past them.
pub const HAND_ANIM: usize = 22;
/// Kyvia 4's: its last form's (`Kyvia04AnmTbl_EX`) from here, its hand's after them (its own
/// actions reach 24).
pub const EX_ANIMS: usize = 25;
pub const HAND_ANIM_4: usize = EX_ANIMS * 2;
fn hand_anim(level: i32) -> usize {
    if level == 4 {
        HAND_ANIM_4
    } else {
        HAND_ANIM
    }
}
pub fn body_anims(level: i32) -> Option<(&'static str, Vec<&'static str>)> {
    match level {
        1 => {
            let mut v = vec![""; 23];
            v[0] = "ANM_ex01nut0";
            v[1] = "ANM_ex01dmg0";
            v[2] = "ANM_ex01dmg0";
            v[3] = "ANM_ex01atc0";
            v[4] = "ANM_ex01atc0";
            v[5] = "ANM_ex01atc0";
            v[12] = "ANM_ex01nut0";
            v[14] = "ANM_ex01dea0";
            v[HAND_ANIM] = "ANM_ex0batc0";
            Some(("X01", v))
        }
        2 => {
            let mut v = vec![""; 23];
            for (slot, name) in [(0, "ANM_ex02nut0"), (1, "ANM_ex02dmg0"), (2, "ANM_ex02dmg0"), (3, "ANM_ex02atc0"), (4, "ANM_ex02atc0"), (5, "ANM_ex02atc0"), (12, "ANM_ex02nut0"), (14, "ANM_ex02dea0")] {
                v[slot] = name;
            }
            v[HAND_ANIM] = "ANM_ex0batc0";
            Some(("X02", v))
        }
        3 => {
            let mut v = vec![""; 23];
            for (slot, name) in [(0, "nut0"), (1, "dmg0"), (2, "dmg0"), (3, "atc0"), (4, "atc0"), (5, "atc0"), (12, "nut0"), (14, "dea0"), (20, "atc0"), (21, "atc0")] {
                v[slot] = match name {
                    "nut0" => "ANM_ex03nut0",
                    "dmg0" => "ANM_ex03dmg0",
                    "atc0" => "ANM_ex03atc0",
                    _ => "ANM_ex03dea0",
                };
            }
            v[HAND_ANIM] = "ANM_ex0batc0";
            Some(("X03", v))
        }
        4 => {
            let mut v = vec![""; HAND_ANIM_4 + 1];
            let (nut, dmg, atc) = ("ANM_ex04nut0", "ANM_ex04dmg0", "ANM_ex04atc0");
            for (slot, name) in [(0, nut), (1, dmg), (2, dmg), (3, nut), (4, nut), (5, nut), (12, nut), (14, atc), (20, nut), (21, nut), (22, nut), (23, nut)] {
                v[slot] = name;
            }
            for (slot, name) in [(0, "ANM_ex04nut1"), (1, dmg), (2, dmg), (3, atc), (4, atc), (5, atc), (7, "ANM_ex04act0"), (12, nut), (14, atc), (20, atc), (21, atc), (22, atc), (23, atc), (24, dmg)] {
                v[EX_ANIMS + slot] = name;
            }
            v[HAND_ANIM_4] = "ANM_ex0batc0";
            Some(("X04", v))
        }
        _ => None,
    }
}

/// The core's animations (`kyviaCoreAnmTbl`) and the minions' (`kyviaGomoraAnmTbl`).
pub const CORE_ANIMS: [(usize, &str); 8] = [(0, "ANM_ex0cnut0"), (1, "ANM_ex0cdmg0"), (2, "ANM_ex0cdmg0"), (3, "ANM_ex0cmag0"), (4, "ANM_ex0cmag0"), (12, "ANM_ex0cnut0"), (14, "ANM_ex0cdwn0"), (16, "ANM_ex0cnut0")];
pub const GOMORA_ANIMS: [(usize, &str); 7] = [(0, "ANM_ex0gnut0"), (1, "ANM_ex0gdmg0"), (2, "ANM_ex0gdmg0"), (3, "ANM_ex0gatc0"), (4, "ANM_ex0gmag0"), (11, "ANM_ex0gnut0"), (14, "ANM_ex0gmag0")];

/// The archive a level's core and minions are in (`x01`-`x04`).
pub fn archive(level: i32) -> &'static str {
    match level {
        2 => "X02",
        3 => "X03",
        4 => "X04",
        _ => "X01",
    }
}

/// Boss code 12-15's level (1-4).
pub fn level_of(code: i32) -> Option<i32> {
    (12..=15).contains(&code).then_some(code - 11)
}

/// The core's table (`SetCoreBaseParam`): its level's pair, by its shield.
pub fn core_table(level: i32, attr: i32) -> i32 {
    match level {
        5 => 0xF,
        _ => 0x20 + (level - 1) * 2 + attr.clamp(0, 1),
    }
}

/// A minion's table by its attribute (0-3).
pub fn gomora_table(level: i32, attr: i32) -> i32 {
    0x10 + (level - 1).clamp(0, 3) * 4 + attr.clamp(0, 3)
}

/// The disc stage's animation and its dummy (areabk0.cpp `EVENTAREAB8`), by field.
pub fn disc_anim(field: i32) -> Option<(&'static str, &'static str)> {
    match field {
        9 => Some(("ANM_se2_4_1_c", "OBJ_dummy2_4")),
        10 => Some(("ANM_se3_3_1_c", "OBJ_dummy3_3")),
        11 => Some(("ANM_se4_4_1_c", "OBJ_dummy4_4")),
        _ => None,
    }
}

// ---- the minions' lists (kyviaGomora.cpp GomoListN_M; `AllGomoraList_N`) ----

type List = [i16; 5];
const L1_1: List = [3, 3, 3, 2, 0];
const L1_2: List = [0, 1, 1, 1, 2];
const L1_3: List = [3, 3, 0, 1, 2];
const L2_11: List = [3, 3, 3, 4, 4];
const L2_12: List = [0, 3, 3, 3, 4];
const L2_21: List = [1, 3, 3, 3, 4];
const L2_22: List = [0, 3, 3, 3, 4];
const L2_23: List = [0, 0, 3, 3, 1];
const L3_11: List = [3, 3, 3, 4, 4];
const L3_12: List = [1, 1, 3, 4, 4];
const L3_21: List = [1, 3, 3, 3, 4];
const L3_22: List = [0, 3, 3, 4, 4];
const L3_31: List = [3, 3, 3, 3, 3];
const L3_32: List = [0, 3, 3, 3, 4];
const L3_33: List = [0, 3, 3, 1, 1];
const L4_11: List = [3, 3, 3, 4, 4];
const L4_12: List = [0, 3, 3, 4, 4];
const L4_21: List = [1, 3, 3, 3, 4];
const L4_22: List = [0, 3, 3, 3, 4];
const L4_23: List = [0, 3, 3, 3, 1];
const L4_EX1: List = [3, 3, 3, 4, 4];
const L4_EX2: List = [1, 3, 3, 4, 4];
static ALL_1: &[&[List]] = &[&[L1_1, L1_2, L1_3]];
static ALL_2: &[&[List]] = &[&[L2_11, L2_11, L2_12], &[L2_21, L2_22, L2_23]];
static ALL_3: &[&[List]] = &[&[L3_11, L3_12], &[L3_21, L3_22], &[L3_31, L3_32, L3_33]];
static ALL_4: &[&[List]] = &[&[L4_11, L4_12, L2_21], &[L4_21, L4_22, L4_23], &[L2_21, L2_22, L2_23], &[L4_EX1, L4_EX2, L4_EX2]];

fn all_lists(level: i32) -> &'static [&'static [List]] {
    match level {
        2 => ALL_2,
        3 => ALL_3,
        4 | 5 => ALL_4,
        _ => ALL_1,
    }
}

/// `Skill_VARIOUS`, `Skill_DOWNER`.
const SKILL_VARIOUS: [i32; 7] = [156, 157, 158, 159, 160, 161, 162];
const SKILL_DOWNER: [i32; 12] = [163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174];
/// Para Repth, the healers' heal on the core (`ccSkillRequestParam(.., 0x127, ripusNUM)`).
const RIPPLE: i32 = 0x127;

/// A level's body: its attacks' boss skills (hand, light, Megid Flame's meteors), Megid Flame's
/// scene, its disc's stops, its smoke's share of the core's HP (from its first core, and from
/// each core it brings), its camera's ranges (hand, thunderbolt: by disc stop), its thunderbolt's
/// two skills.
struct Body {
    hand: usize,
    light: usize,
    megid: usize,
    megid_scene: i32,
    discs: i32,
    smoke: i32,
    smoke_entry: i32,
    hand_cam: [f32; 3],
    thunder_cam: [f32; 3],
    bolts: [usize; 2],
}

fn body(level: i32) -> Body {
    match level {
        2 => Body { hand: 0x24, light: 0x25, megid: 0x26, megid_scene: 0x49, discs: 2, smoke: 5, smoke_entry: 7, hand_cam: [4500.0, 3500.0, 3500.0], thunder_cam: [4000.0, 3000.0, 3000.0], bolts: [0x2D, 0x2E] },
        // (Kyvia 4: its cameras' ranges past its leader's distance from it)
        4 => Body { hand: 0x2C, light: 0x34, megid: 0x26, megid_scene: 0x6E, discs: 4, smoke: 5, smoke_entry: 5, hand_cam: [1800.0; 3], thunder_cam: [1800.0, 2000.0, 2000.0], bolts: [0x4D, 0x4E] },
        3 => Body { hand: 0x4C, light: 0x25, megid: 0x26, megid_scene: 0x6C, discs: 3, smoke: 5, smoke_entry: 5, hand_cam: [6000.0, 3000.0, 4500.0], thunder_cam: [6000.0, 2500.0, 4500.0], bolts: [0x2F, 0x30] },
        _ => Body { hand: 0x21, light: 0x20, megid: 0x22, megid_scene: 0x30, discs: 1, smoke: 4, smoke_entry: 0, hand_cam: [3100.0; 3], thunder_cam: [3100.0; 3], bolts: [0x2F, 0x30] },
    }
}

/// Kyvia 2's and 3's thunderbolt: its strikes by strength (`ThunderDmg`: its count, and which of
/// the level's two bolts; everyone each time) and its length (`ThunderTime`).
fn thunder(kind: i32) -> (&'static [(i32, usize)], i32) {
    match kind {
        2 => (&[(25, 0), (50, 0), (75, 1), (80, 1), (90, 1), (120, 1)], 120),
        1 => (&[(5, 0), (20, 0), (40, 0), (55, 0), (80, 1), (90, 1)], 90),
        _ => (&[(10, 0), (25, 0), (30, 0), (50, 0), (78, 0), (90, 0)], 90),
    }
}

/// Ticks the server waits on what it doesn't run (estimates, not measured).
mod wait {
    /// The boss camera easing out to its range or back (`ccBossCam` modes 3, 4: a quarter of the
    /// way a tick from its 1050 to within 8; 21 for Kyvia 1's 3100).
    pub fn cam_ease(range: f32) -> i32 {
        let d = (range - 1050.0).abs().max(16.0) / 8.0;
        (d.ln() / (4.0f32 / 3.0).ln()).ceil() as i32 + 1
    }
    pub const CAM_EASE: i32 = 21;
    /// Kyvia 3's magic ball (`ccBossEffMagicalBall`, from the tick it is made): it grows (27
    /// ticks), sparks (119 ticks: two of its seven sparks hit at the end of each lap), and 30
    /// ticks into its last part hits everyone (boss skill 0x49), ending at 81.
    pub const BALL_GROW: i32 = 27;
    pub const BALL_SPARKS: i32 = 119;
    pub const BALL_HIT: i32 = BALL_GROW + 150 + 30;
    pub const BALL_END: i32 = BALL_GROW + 150 + 81;
    /// Its thunderbolt's run-up (`ThunderSound`, 80).
    pub const THUNDER_SOUND: i32 = 80;
    /// Megid Flame: its first meteor lands (`Time` 0.03-0.06 a tick to 0.984), then its callback
    /// 20 and 60 ticks on (`ccBossEffMeteoriteMissile`).
    pub const METEOR_HITS: [i32; 2] = [42, 82];
}

/// One part's actions (its `ccBoss` base: `ChangeAction`, its animation).
#[derive(Clone, Debug, Default)]
struct Actor {
    act: i16,
    proc: i16,
    count: i32,
    forbid: i16,
    anim: usize,
    anim_pos: AnimPos,
    anm_status: bool,
}

impl Actor {
    /// `ChangeAction(n, forbid, af)`: whether it changed.
    fn change(&mut self, n: i16, forbid: i16, af: bool, anims: &KindAnims) -> bool {
        let chg = match forbid {
            0 => self.forbid == 0,
            1 => {
                self.forbid = 0;
                true
            }
            2 | 3 => {
                self.forbid = forbid;
                true
            }
            _ => false,
        };
        if !chg {
            return false;
        }
        self.act = n;
        self.proc = 0;
        self.count = 0;
        if af && anims.get(n as usize).is_some() {
            self.anim = n as usize;
            self.anim_pos = AnimPos::default();
        }
        true
    }

    fn forward(&mut self, anims: &KindAnims) {
        if let Some(a) = anims.get(self.anim) {
            self.anm_status = self.anim_pos.forward(a, 256).0;
        }
    }
}

fn add(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
}

/// `sceVu0RotMatrixZ` applied to (x, y, z).
fn rot_z(v: [f32; 3], a: f32) -> [f32; 3] {
    let (s, c) = a.sin_cos();
    [v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2]]
}

/// Catmull-Rom through four points at `t` (`MoveSpline`).
fn spline(p: [[f32; 3]; 4], t: f32) -> [f32; 3] {
    let t2 = t * t;
    let t3 = t2 * t;
    let b = [-0.5 * t3 + t2 - 0.5 * t, 1.0 + (1.5 * t3 + -2.5 * t2), 0.5 * t + (-1.5 * t3 + 2.0 * t2), 0.5 * t3 - 0.5 * t2];
    let mut out = [0.0; 3];
    for (k, o) in out.iter_mut().enumerate() {
        *o = p[0][k] * b[0] + p[1][k] * b[1] + p[2][k] * b[2] + p[3][k] * b[3];
    }
    out
}

fn dist(a: [f32; 3], b: [f32; 3]) -> f32 {
    super::dist(a, b)
}

/// `SelectTarget(type, 999999)` from `from`: 0 the nearest, 1 the farthest, 2/3 the most/least
/// HP, 4-11 the most/least of an ability; the rest (conditions) as the nearest.
fn select(pcs: &[Pc], from: [f32; 3], ty: i32) -> Option<PlayerId> {
    let alive: Vec<&Pc> = pcs.iter().filter(|p| !p.dead).collect();
    let pick = match ty {
        1 => alive.iter().max_by(|a, b| dist(from, a.pos).total_cmp(&dist(from, b.pos))).copied(),
        2..=11 => {
            let key = |p: &Pc| if ty < 4 { p.hp } else { p.abilities[((ty - 4) / 2) as usize] };
            let most = ty % 2 == 0;
            alive.iter().filter(|p| p.hp > 0).fold(None::<&Pc>, |best, p| match best {
                Some(b) if (most && key(p) <= key(b)) || (!most && key(p) >= key(b)) => Some(b),
                _ => Some(p),
            })
        }
        _ => alive.iter().min_by(|a, b| dist(from, a.pos).total_cmp(&dist(from, b.pos))).copied(),
    };
    pick.map(|p| p.id)
}

/// The disc the stage floats on (`EVENTAREAB8`: `discAnm`, `UpdateDisc`, `Move`): its dummy's
/// track plus `DMY_marker01`, stopping at its marks (`discCnt`).
#[derive(Clone, Debug, Default)]
pub struct Disc {
    pub track: Track,
    pub marker: [f32; 3],
    frame: u32,
    cnt: usize,
    stops: Vec<u32>,
    pub moving: bool,
    /// `discPrevPos`.
    pub pos: [f32; 3],
}

impl Disc {
    /// Field 9's: one move to the end; 10's: stops at 420 and 800; 11's: 400, 1270, 2340. (Its
    /// animation starts with the field, before the boss: the server starts it with the boss,
    /// so its core comes no sooner than the players' games show.)
    pub fn new(field: i32, track: Track, marker: [f32; 3]) -> Disc {
        let end = track.frames.saturating_sub(1);
        let stops = match field {
            10 => vec![420, 800, end],
            11 => vec![400, 1270, 2340, end],
            _ => vec![end],
        };
        let pos = add(track.at(0), marker);
        Disc { track, marker, frame: 0, cnt: 0, stops, moving: true, pos }
    }

    fn tick(&mut self) {
        let stop = self.stops.get(self.cnt).copied().unwrap_or(0);
        self.moving = self.frame < stop;
        if self.moving {
            self.frame += 1;
            if self.frame >= stop && self.cnt + 1 == self.stops.len() {
                self.moving = false; // (AnimateForward's end)
            }
        }
        self.pos = add(self.track.at(self.frame), self.marker);
    }

    /// `Move`: on to its next stop.
    fn next(&mut self) {
        if self.cnt + 1 < self.stops.len() {
            self.cnt += 1;
        }
    }
}

/// The core (`kyviaCore`).
#[derive(Clone, Debug, Default)]
pub(super) struct Core {
    pub(super) live: bool,
    /// In the command list (`ccEntryCmnd`) and not erased (`condition.dead`).
    listed: bool,
    erased: bool,
    a: Actor,
    pub(super) pos: [f32; 3],
    disc: [f32; 3],
    pub(super) hp: i32,
    max_hp: i32,
    pub(super) attr: i32,
    st_flg: bool,
    alpha: f32,
    time: f32,
    time_count: f32,
    time_flg: bool,
    time_mode: i32,
    now_gomora: i32,
    gomora_hold: i32,
    pub(super) state: i32,
    temp_state: i32,
    gomora_meter: i32,
    think_proc: i32,
    now_dmg_time: i32,
    dmg_count: i32,
    dmg_wait: i32,
    dmg_time: i32,
    fade_flg: bool,
    pub(super) dead_flg: bool,
    gs_count: i32,
    gs_limit: i32,
    gomora_count: i32,
    gc_limit: i32,
    dead_count: i32,
    pub(super) k_atk: i32,
    pub(super) k_dmg: i32,
    escape_cou: i32,
    temp_time: f32,
    sp: [[f32; 3]; 4],
    /// Kyvia 4's last form (`KyviaExFlg`, `KyviaExModeOn`): still at its body, its table 0xF.
    pub(super) ex: bool,
}

/// A minion (`kyviaGomora`).
#[derive(Clone, Debug, Default)]
pub(super) struct Gomora {
    pub(super) live: bool,
    listed: bool,
    erased: bool,
    a: Actor,
    pub(super) pos: [f32; 3],
    disc: [f32; 3],
    pub(super) hp: i32,
    max_hp: i32,
    pub(super) attr: i32,
    st_flg: bool,
    alpha: f32,
    time: f32,
    time_count: f32,
    time_flg: bool,
    time_mode: i32,
    state: i32,
    tmp_state: i32,
    life: bool,
    end_flg: i32,
    atk_wait: i32,
    atk_time: i32,
    tmp_atk: bool,
    atk_flg: bool,
    dp_cou: i32,
    list_num: usize,
    master: usize,
    step: i32,
    fade_flg: bool,
    ripple: i32,
    stop_move: i32,
    target: Option<PlayerId>,
    sp: [[f32; 3]; 4],
    dp: [[f32; 3]; 4],
    atk: [[f32; 3]; 8],
    atk_tmp: bool,
    atk_target: [f32; 3],
    eny_int: i32,
    eny_float: f32,
    /// `skillStatus`: its spell, until it is over (ticks left).
    skill_left: i32,
    held: Option<PlayerId>,
    /// Kyvia 4's last form (`KyviaExModeOn_G`): out of `GOMORA_KPOS`, no way out to make.
    ex: bool,
}

/// Kyvia's own state.
#[derive(Clone, Debug)]
pub(super) struct Kyvia {
    pub(super) level: i32,
    /// Its body's: its disc's steps (`StFlg`, `WaitDiscCount`, `DiscLV`, `DiscMaxLV`), alive
    /// (`LiveFlg`), its attacks' turn (`AtkPatMode`), its smoke's count (`HpProccess`).
    st_flg: bool,
    wait_disc: i32,
    disc_lv: i32,
    disc_max_lv: i32,
    live: bool,
    atk_pat: i32,
    hp_process: i32,
    switch_hp: i32,
    max_hp: i32,
    /// Kyvia 3: its thunderbolt's strength, its last stage's wait before Megid Flame
    /// (`MegidWaitCount`), its magic ball's sparks (their lap times, their laps).
    thunder: i32,
    megid_wait: i32,
    sparks: [(f32, i32); 2],
    /// LightAtk's beam times (`Btime`, `AddTime`, `timeMode`).
    btime: f32,
    add_time: f32,
    time_mode: i32,
    pub(super) disc: Disc,
    pub(super) core: Core,
    pub(super) gomoras: [Gomora; GOMORAS],
    core_anims: Arc<KindAnims>,
    gomora_anims: Arc<KindAnims>,
    /// The boss tables' most HP, and what the core's death has added to its level's pair
    /// (`SetCoreBaseParam`'s `maxHP += ..`, kept for the fight).
    table_hp: Vec<i32>,
    hp_add: [i32; 2],
    pos_tick: u32,
    /// Its healers' Para Repths on the core on their way (ticks left, HP).
    heals: Vec<(i32, i32)>,
    /// Kyvia 4 (kyvia04.cpp): its core's points (`CoreLvCount`, `CorePointFlg`), its last form
    /// (`FightFlg`), risen again (`RebirthFlg`), the last form's HP then (9999: its rebirth
    /// changes table 0xF), its leader's place (`DiscPos`: its cameras' estimates), its death's
    /// count of its core's HP (refilled to its 9999).
    pub(super) core_lv_count: usize,
    pub(super) core_point: bool,
    pub(super) fight: bool,
    pub(super) rebirth: bool,
    pub(super) ex_hp: Option<i32>,
    pub(super) leader: [f32; 3],
    pub(super) fill_hp: i32,
    pub(super) hell_target: Option<PlayerId>,
}

impl Kyvia {
    pub(super) fn new(level: i32, disc: Disc, core_anims: Arc<KindAnims>, gomora_anims: Arc<KindAnims>, table_hp: Vec<i32>) -> Kyvia {
        let mut k = Kyvia {
            level,
            st_flg: true,
            wait_disc: 0,
            disc_lv: 1,
            disc_max_lv: 1,
            live: true,
            atk_pat: 1,
            hp_process: 0,
            switch_hp: 0,
            max_hp: 0,
            thunder: 1,
            megid_wait: 0,
            sparks: [(0.0, 0); 2],
            btime: 0.0,
            add_time: 0.0,
            time_mode: 1,
            disc,
            core: Core::default(),
            gomoras: Default::default(),
            core_anims,
            gomora_anims,
            table_hp,
            hp_add: [0; 2],
            pos_tick: 0,
            heals: Vec::new(),
            core_lv_count: 0,
            core_point: false,
            fight: false,
            rebirth: false,
            ex_hp: None,
            leader: [0.0; 3],
            fill_hp: 0,
            hell_target: None,
        };
        // CoreInit(kLv)
        k.core_init_data();
        k.set_core_param(level, 0);
        k.core.dmg_count = k.core.max_hp;
        let anims = k.core_anims.clone();
        k.core.a.change(0, 0, true, &anims);
        let ga = k.gomora_anims.clone();
        for g in k.gomoras.iter_mut() {
            g.state = 2;
            g.life = true;
            g.step = 1;
            g.end_flg = 1;
            g.time_count = 0.005;
            g.st_flg = true;
            g.a.change(0, 0, true, &ga);
            g.max_hp = k.table_hp.get(0x10).copied().unwrap_or(1000);
            g.hp = g.max_hp;
        }
        k.disc_max_lv = body(level).discs;
        k.max_hp = k.core.max_hp;
        k.switch_hp = k.max_hp / body(level).smoke;
        k
    }

    fn core_init_data(&mut self) {
        let c = &mut self.core;
        c.st_flg = true;
        c.alpha = 0.0;
        c.time = 0.0;
        c.time_count = 0.005;
        c.time_flg = true;
        c.time_mode = 1;
        c.now_gomora = -1;
        c.dmg_wait = 1000;
        c.dmg_time = 3000;
        c.fade_flg = true;
        c.gs_limit = 30;
        c.gc_limit = 60;
    }

    /// `SetCoreBaseParam(kLv, attribute)`: its table, full HP; a dead core's level adds to both
    /// of its pair (3000, 1500, 1000 at levels 2-4: the game changes its tables, for good).
    fn set_core_param(&mut self, level: i32, attr: i32) {
        if level == 5 {
            // (attribute -1: Kyvia 4's last form, table 0xF; 9999 once it has risen again)
            self.core.max_hp = self.ex_hp.unwrap_or_else(|| self.table_hp.get(0xF).copied().unwrap_or(4000));
            self.core.hp = self.core.max_hp;
            self.core.erased = false;
            return;
        }
        if self.core.dead_flg {
            let more = match level {
                2 => 3000,
                3 => 1500,
                4 => 1000,
                _ => 0,
            };
            self.hp_add[0] += more;
            self.hp_add[1] += more;
        }
        let code = core_table(level, attr);
        let extra = if level == 5 { 0 } else { self.hp_add[attr.clamp(0, 1) as usize] };
        self.core.max_hp = self.table_hp.get(code as usize).copied().unwrap_or(5000) + extra;
        self.core.hp = self.core.max_hp;
        self.core.erased = false;
    }

    /// The core's table now.
    pub(super) fn core_table(&self) -> i32 {
        if self.core.ex {
            return core_table(5, 0);
        }
        core_table(self.level, self.core.attr)
    }

    pub(super) fn gomora_table(&self, n: usize) -> i32 {
        gomora_table(self.level, self.gomoras[n].attr)
    }

    /// Part `n` (0 the core, 1-5 a minion) as a target: where it is, its table, its HP.
    pub(super) fn part(&self, n: usize) -> Option<([f32; 3], i32, i32)> {
        if n == 0 {
            let c = &self.core;
            return (c.live && c.listed && !c.erased).then(|| (c.pos, self.core_table(), c.hp));
        }
        let g = self.gomoras.get(n - 1)?;
        (g.live && g.listed && !g.erased).then(|| (g.pos, self.gomora_table(n - 1), g.hp))
    }

    /// Part `n` as a spell's caster (alive and out, a target or not).
    pub(super) fn caster(&self, n: usize) -> Option<([f32; 3], i32)> {
        if n == 0 {
            return self.core.live.then(|| (self.core.pos, self.core_table()));
        }
        let g = self.gomoras.get(n - 1)?;
        g.live.then(|| (g.pos, self.gomora_table(n - 1)))
    }
}

impl Boss {
    fn ky(&mut self) -> &mut Kyvia {
        self.kyvia.as_mut().expect("Kyvia's state")
    }

    /// Kyvia's start (`ccBossKyvia01`'s constructor): at the stage's `DMY_marker01`, facing
    /// nowhere; never a target itself.
    pub fn kyvia_init(&mut self, disc: Disc, core_anims: Arc<KindAnims>, gomora_anims: Arc<KindAnims>, table_hp: Vec<i32>) {
        let Some(level) = level_of(self.code) else { return };
        // (Kyvia 4's body stands at the stage's origin, its disc unused)
        self.pos = if level == 4 { [0.0; 3] } else { disc.marker };
        self.yaw = 0.0;
        self.erased = true;
        self.cheat_hp = true;
        self.kyvia = Some(Box::new(Kyvia::new(level, disc, core_anims, gomora_anims, table_hp)));
        self.deeds.clear();
    }

    /// Order `what` for part `n`, to the copies.
    fn part_order(&mut self, n: usize, what: i32) {
        self.deeds.push(Deed::Leaf { n: n as i32, what });
    }

    fn core_change(&mut self, n: i16, forbid: i16) {
        let anims = self.ky().core_anims.clone();
        if self.ky().core.a.change(n, forbid, true, &anims) {
            self.part_order(0, part_order::ACT | ((n as i32) << 4));
        }
    }

    fn gomora_change(&mut self, i: usize, n: i16, forbid: i16) {
        let anims = self.ky().gomora_anims.clone();
        if self.ky().gomoras[i].a.change(n, forbid, true, &anims) {
            self.part_order(i + 1, part_order::ACT | ((n as i32) << 4));
        }
    }

    // ---- the body (kyvia01.cpp) ----

    /// One tick of Kyvia's thread (its `Main`: `Think`, `Action`), its disc's first.
    pub(super) fn kyvia_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        if self.ky().level == 4 {
            return self.kyvia4_tick(pcs, rng);
        }
        self.ky().disc.tick();
        self.kyvia_disc_move(pcs);
        if self.act == 0 {
            self.kyvia_switch(pcs);
        }
        self.kyvia_action(pcs, rng);
    }

    /// After its animation: its core's thread (`Slave`), which runs its minions'.
    pub(super) fn kyvia_after(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        self.kyvia_heals();
        self.core_main(pcs, rng);
        // where the core and its minions are, to the copies, each other tick
        let k = self.ky();
        k.pos_tick = k.pos_tick.wrapping_add(1);
        if k.pos_tick % 2 == 0 {
            let mut v = Vec::new();
            if k.core.live {
                v.push((0, k.core.pos));
            }
            for (i, g) in k.gomoras.iter().enumerate() {
                if g.live {
                    v.push((i as i32 + 1, g.pos));
                }
            }
            for (n, pos) in v {
                self.deeds.push(Deed::PartPos { n, pos });
            }
        }
    }

    /// `CheckDiscMove`: the disc at rest, its core comes 50 ticks on; its core dead, the disc
    /// moves on to its next stop, or (none left) Kyvia dies.
    fn kyvia_disc_move(&mut self, _pcs: &[Pc]) {
        let k = self.ky();
        k.core.disc = k.disc.pos; // (DiscPos)
        let disc_pos = k.disc.pos;
        if k.st_flg {
            if !k.disc.moving {
                k.wait_disc += 1;
                if k.wait_disc == 50 {
                    k.st_flg = false;
                    k.wait_disc = 0;
                    self.core_enter(disc_pos);
                    let per = body(self.ky().level).smoke_entry;
                    if per > 0 {
                        let k = self.ky();
                        k.max_hp = k.core.max_hp;
                        k.switch_hp = k.max_hp / per;
                    }
                }
            }
        } else if k.core.dead_flg {
            if k.disc_lv < k.disc_max_lv {
                k.wait_disc += 1;
                let w = k.wait_disc;
                if w == 60 {
                    k.st_flg = true;
                    k.disc_lv += 1;
                    k.wait_disc = 0;
                    k.disc.next();
                    k.atk_pat = 1;
                }
                // (Kyvia 2 and 3 hold the players while its disc starts on)
                if self.ky().level >= 2 {
                    if w == 1 {
                        self.lock_player();
                    } else if w == 60 {
                        self.unlock_player();
                    }
                }
            } else if k.live {
                k.live = false;
            }
        }
    }

    /// `EntrySlave(0, 1)`: the core comes out over the disc.
    fn core_enter(&mut self, disc_pos: [f32; 3]) {
        let c = &mut self.ky().core;
        if c.live {
            return;
        }
        c.live = true;
        c.disc = disc_pos;
        self.part_order(0, part_order::ENTER);
    }

    /// `CheckDmgSmokeEff`: whether a quarter more of the core's HP has gone (a new smoke).
    fn kyvia_smoke(&mut self) -> bool {
        let k = self.ky();
        if k.level >= 2 && k.disc_lv != k.disc_max_lv || k.level == 4 && !k.rebirth {
            return false;
        }
        if k.hp_process >= 4 || k.max_hp - k.switch_hp * (k.hp_process + 1) < k.core.hp {
            return false;
        }
        k.hp_process += 1;
        true
    }

    /// `SwitchActionPattern` (with `SwitchDeadCheck`): the core's call (1 damage: its flinch
    /// first; 2 time) and once the core is back, its next attack.
    fn kyvia_switch(&mut self, pcs: &[Pc]) {
        // SwitchDeadCheck
        let (atk, dmg) = (self.ky().core.k_atk, self.ky().core.k_dmg);
        if atk == 2 {
            self.kyvia_smoke();
        } else if atk == 1 {
            self.change_action(1, 0, true);
            self.ky().core.k_atk = 3;
        } else if atk == 3 {
            self.ky().core.k_atk = 2;
        } else if dmg == 4 {
            self.change_action(2, 0, true);
            self.ky().core.k_dmg = 0;
        }
        if !self.ky().live && !self.party_annihilated(pcs) {
            self.change_action(14, 2, true);
        }
        if self.ky().core.k_atk != 2 {
            return;
        }
        let level = self.ky().level;
        if level == 3 {
            // (its last stage holds the players a while before Megid Flame)
            let k = self.ky();
            if k.disc_lv == k.disc_max_lv && k.atk_pat == 3 {
                let w = k.megid_wait;
                k.megid_wait += 1;
                if w == 30 {
                    self.lock_player();
                }
            }
        }
        if self.ky().core.state != 0 {
            return;
        }
        let (pat, lv) = (self.ky().atk_pat, self.ky().disc_lv);
        let last = self.ky().disc_lv == self.ky().disc_max_lv;
        // (thunder: its strength plus one)
        let (act, thunder, next) = if level == 2 {
            match pat {
                1 => (3, 0, 2),
                2 if !last => (6, 1, 3),
                2 => (4, 0, 3),
                3 if !last => (6, 2, 1),
                3 => (5, 0, 4),
                _ => (6, 3, 2),
            }
        } else if level == 3 {
            match (pat, lv) {
                (1, 3) => (6, 2, 2),
                (1, _) => (3, 0, 2),
                (2, 1) => (3, 0, 3),
                (2, 2) => (6, 2, 3),
                (2, _) => (4, 0, 3),
                (3, 1) => (6, 2, 1),
                (3, 2) => (6, 3, 1),
                (3, _) => {
                    let k = self.ky();
                    k.megid_wait = 0;
                    let low = (k.core.hp as f64) < 0.7 * k.max_hp as f64;
                    (5, 0, if low { 4 } else { 1 })
                }
                _ => (20, 0, 2),
            }
        } else {
            match pat {
                1 => (3, 0, 2),
                2 => (4, 0, 3),
                _ => (5, 0, 1),
            }
        };
        if thunder > 0 {
            self.ky().thunder = thunder - 1;
            self.deeds.push(Deed::Hint { kind: super::hint::THUNDER, a: thunder - 1 });
        }
        self.change_action(act, 0, true);
        let k = self.ky();
        k.atk_pat = next;
        k.core.k_atk = 0;
    }

    pub(super) fn kyvia_action(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        if self.ky().level == 4 && matches!(self.act, 14 | 20..=24) {
            return self.kyvia4_action(pcs, rng);
        }
        match self.act {
            1 => {
                // its flinch: the players held while it lasts
                match self.proc {
                    0 => {
                        self.lock_player();
                        self.proc = if self.kyvia_smoke() { 1 } else { 50 };
                    }
                    1 => {
                        self.proc = 2;
                        self.count = 0;
                    }
                    2 => {
                        if self.anm_status {
                            self.proc = 50;
                        }
                    }
                    50 => {
                        if self.anm_status {
                            self.change_action(0, 0, true);
                            self.unlock_player();
                        }
                    }
                    _ => {}
                }
                self.spd_down(0.0, 5.0);
            }
            2 => {
                if self.proc == 0 {
                    self.proc = 1;
                }
                if self.anm_status {
                    self.change_action(0, 0, true);
                    if self.ky().core.k_dmg == 4 && !self.ky().fight {
                        self.ky().core.k_dmg = 0;
                    }
                }
                self.spd_down(0.0, 5.0);
            }
            3 => self.kyvia_hand(pcs),
            4 => {
                self.kyvia_light(pcs);
                self.spd_down(0.0, 5.0);
            }
            5 => {
                self.kyvia_megid(pcs);
                self.spd_down(0.0, 5.0);
            }
            6 => self.kyvia_thunder(pcs),
            20 => self.kyvia_ball(pcs, rng),
            11..=13 | 21 => {}
            14 => match self.proc {
                0 => {
                    self.lock_player();
                    self.proc = 1;
                    self.count = 0;
                }
                1 => {
                    self.count += 1;
                    if self.anm_status {
                        self.proc = 2;
                        self.count = 0;
                    }
                }
                2 => self.proc = 3,
                3 => {
                    if !self.exit {
                        self.exit = true;
                        self.deeds.push(Deed::Exit);
                    }
                    self.unlock_player();
                }
                _ => {}
            },
            0 => {}
            _ => self.change_action(0, 0, true),
        }
    }

    /// The body's attacks' common start: the core idle and its minions too (`GetActNum`), it
    /// fades (`SetCoreState(8)`) and the players are held.
    fn kyvia_attack_start(&mut self) -> bool {
        if self.ky().core.state == 0 && self.core_act_num() {
            self.set_core_state(8);
            self.lock_player();
            return true;
        }
        false
    }

    /// Boss skill `skill` on every player standing, made with the core's table.
    fn kyvia_hit_all(&mut self, pcs: &[Pc], skill: usize) {
        let table = self.ky().core_table();
        for p in pcs.iter().filter(|p| !p.dead && p.hp > 0) {
            self.deeds.push(Deed::DamageAs { skill, aim: Aim::Player(p.id), table });
        }
    }

    /// `HandAtk`: its hand comes down on everyone (boss skill 0x21 at its frame 48).
    fn kyvia_hand(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                if self.kyvia_attack_start() {
                    self.proc = 1;
                }
            }
            1 => {
                if self.ky().core.state == 6 {
                    self.proc = 2;
                }
            }
            2 => {
                self.proc = 3;
                self.count = 0;
            }
            3 => {
                self.count += 1;
                let cam = body(self.ky().level).hand_cam;
                if self.count >= self.kyvia_cam(cam) {
                    self.proc = 4;
                }
            }
            4 => {
                self.proc = 5;
                self.wave = Some(AnimPos::default());
            }
            5 => {
                let slot = hand_anim(self.ky().level);
                let Some(a) = self.anims.get(slot).cloned() else {
                    self.proc = 6;
                    self.count = 0;
                    self.set_core_state(7);
                    return;
                };
                let mut w = self.wave.unwrap_or_default();
                let (end, _) = w.forward(&a, 256);
                self.wave = Some(w);
                if w.now == 48 && self.count != 48 {
                    self.count = 48;
                    let skill = body(self.ky().level).hand;
                    self.kyvia_hit_all(pcs, skill);
                }
                if end {
                    self.wave = None;
                    self.set_core_state(7);
                    self.proc = 6;
                    self.count = 0;
                }
            }
            6 => {
                self.count += 1;
                let cam = body(self.ky().level).hand_cam;
                if self.count >= self.kyvia_cam(cam) {
                    self.proc = 7;
                }
            }
            7 => {
                // (Kyvia 4's waits on its fades alone: its body's animation loops)
                if (self.anm_status || self.ky().level == 4) && self.core_fade_check() {
                    self.change_action(0, 1, true);
                    self.unlock_player();
                }
            }
            _ => {}
        }
    }

    /// `LightAtk`: its light gathers, splits into three beams that wind about the disc and fall
    /// on the players (boss skill 0x20 on everyone).
    fn kyvia_light(&mut self, pcs: &[Pc]) {
        let fight = self.ky().fight;
        match self.proc {
            0 => {
                if fight {
                    // (Kyvia 4's last form: the party gathers before it, each game its own)
                    self.lock_player();
                    self.proc = 1;
                } else if self.ky().core.state == 0 && self.core_act_num() {
                    self.set_core_state(8);
                    self.lock_player();
                    self.proc = 1;
                }
            }
            1 => {
                if fight || self.ky().core.state == 6 {
                    self.proc = 2;
                }
            }
            2 => {
                self.proc = 3;
                let k = self.ky();
                k.add_time = 0.04;
                k.btime = 0.0;
            }
            3 => {
                let c = self.count;
                self.count += 1;
                if c == 40 {
                    self.count = 0;
                    self.proc = 4;
                }
            }
            4 => {
                let c = self.count;
                self.count += 1;
                if c == 30 {
                    self.proc = 5;
                    self.count = 0;
                }
            }
            5 => {
                if self.count < 10 {
                    self.count += 1;
                }
                let k = self.ky();
                if k.btime > 1.0 {
                    k.time_mode += 1;
                    if k.time_mode == 3 {
                        k.add_time *= 2.0;
                    }
                    k.btime = 0.0;
                }
                if k.time_mode == 4 {
                    k.time_mode = 1;
                    self.proc = 6;
                }
                let k = self.ky();
                k.btime += k.add_time;
            }
            6 => {
                let skill = body(self.ky().level).light;
                self.kyvia_hit_all(pcs, skill);
                self.proc = 7;
                self.count = 0;
            }
            7 => {
                let c = self.count;
                self.count += 1;
                if c == 30 {
                    self.proc = 8;
                }
            }
            8 => {
                if !fight {
                    self.set_core_state(7);
                }
                self.proc = 9;
            }
            9 => self.kyvia_attack_end(),
            _ => {}
        }
    }

    /// `MegidFlame`: everyone's scene (stream 48), then meteors on the disc (boss skill 0x22 on
    /// everyone, twice).
    fn kyvia_megid(&mut self, pcs: &[Pc]) {
        let b = body(self.ky().level);
        match self.proc {
            0 => {
                if self.ky().level == 3 && !self.lock {
                    self.lock_player();
                }
                if self.kyvia_attack_start() {
                    self.proc = 1;
                }
            }
            1 => {
                if self.ky().core.state == 6 {
                    self.proc = 2;
                    self.count = 0;
                }
            }
            2 => {
                self.count += 1;
                if self.count >= wait::CAM_EASE {
                    self.proc = 3;
                }
            }
            3 => {
                if !self.party_annihilated(pcs) {
                    for p in pcs {
                        self.deeds.push(Deed::Scene(p.id, b.megid_scene));
                    }
                    self.scene_hold = super::ticks::KYVIA_MEGID_SCENE;
                    self.proc = 4;
                }
            }
            4 => self.proc = 5,
            5 => {
                self.proc = 6;
                self.count = 0;
            }
            6 => {
                if wait::METEOR_HITS.contains(&self.count) {
                    self.kyvia_hit_all(pcs, b.megid);
                }
                let c = self.count;
                self.count += 1;
                if c == 100 {
                    self.proc = 7;
                }
            }
            7 => {
                self.set_core_state(7);
                self.proc = 8;
                self.count = 0;
            }
            8 => {
                self.count += 1;
                if self.count >= wait::CAM_EASE {
                    self.proc = 9;
                }
            }
            9 => {
                if self.core_fade_check() {
                    self.change_action(0, 1, true);
                    self.unlock_player();
                }
            }
            _ => {}
        }
    }

    /// The camera's wait for a range by disc stop.
    fn kyvia_cam(&mut self, ranges: [f32; 3]) -> i32 {
        let lv = (self.ky().disc_lv - 1).clamp(0, 2) as usize;
        // (Kyvia 4's ranges are past its leader's distance from it)
        let past = if self.ky().level == 4 { dist(self.pos, self.ky().leader) } else { 0.0 };
        wait::cam_ease(ranges[lv] + past)
    }

    /// `EndFadeEX`: Kyvia 4's last form's attacks end with its core back at once, a target again.
    fn core_end_fade_ex(&mut self) {
        let c = &mut self.ky().core;
        c.time_flg = true;
        c.state = c.temp_state;
        c.alpha = 1.0;
        c.fade_flg = true;
        c.erased = false;
    }

    /// The end of an attack: in Kyvia 4's last form its core back at once, else once it and its
    /// minions have faded back in.
    fn kyvia_attack_end(&mut self) {
        if self.ky().fight {
            self.core_end_fade_ex();
            self.change_action(0, 1, true);
            self.unlock_player();
        } else if self.core_fade_check() {
            self.change_action(0, 1, true);
            self.unlock_player();
        }
    }

    /// Kyvia 3's `ThunderboltAtk` (act 6): its core and minions fade, then (after its run-up)
    /// bolts on everyone by its strength (`thunder`).
    fn kyvia_thunder(&mut self, pcs: &[Pc]) {
        let kind = self.ky().thunder;
        let fight = self.ky().fight;
        match self.proc {
            0 => {
                if fight {
                    self.lock_player();
                    self.proc = 1;
                } else if self.core_act_num() {
                    self.lock_player();
                    self.set_core_state(8);
                    self.proc = 1;
                }
            }
            1 => {
                if fight || self.ky().core.state == 6 {
                    self.proc = 2;
                    self.count = 0;
                }
            }
            2 => {
                // (its run-up, once the camera is out: strength 2's camera needs no easing)
                self.count += 1;
                let ranges = body(self.ky().level).thunder_cam;
                let cam = if kind == 2 { 0 } else { self.kyvia_cam(ranges) };
                if self.count % wait::THUNDER_SOUND == 0 && self.count >= cam {
                    self.proc = 3;
                    self.count = 0;
                }
            }
            3 => {
                let (strikes, len) = thunder(kind);
                if let Some(&(_, bolt)) = strikes.iter().find(|s| s.0 == self.count) {
                    let skill = body(self.ky().level).bolts[bolt];
                    self.kyvia_hit_all(pcs, skill);
                }
                let c = self.count;
                self.count += 1;
                if c == len {
                    self.proc = 4;
                    self.count = 0;
                }
            }
            4 => {
                let c = self.count;
                self.count += 1;
                if c == 30 {
                    self.proc = 7;
                    self.count = 0;
                }
            }
            7 => {
                if !fight {
                    self.set_core_state(7);
                }
                self.proc = 8;
                self.count = 0;
            }
            8 => {
                self.count += 1;
                if self.count >= wait::CAM_EASE {
                    self.proc = 9;
                }
            }
            9 => self.kyvia_attack_end(),
            _ => {}
        }
    }

    /// Kyvia 3's `MagicBallAtk` (act 20): a ball over the disc whose sparks hit everyone (boss
    /// skill 0x48) and then its burst (0x49).
    fn kyvia_ball(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.proc {
            0 => {
                if self.kyvia_attack_start() {
                    self.proc = 1;
                }
            }
            1 => {
                if self.ky().core.state == 6 {
                    self.proc = 2;
                    self.count = 0;
                }
            }
            2 => {
                self.count += 1;
                if self.count >= wait::cam_ease(5500.0) {
                    self.proc = 3;
                    self.count = 0;
                    // (its sparks 3 and 6: each starts 0-2 laps' fifths late)
                    let a = -rand_f(rng, 2.0).abs();
                    let b = -rand_f(rng, 2.0).abs();
                    self.ky().sparks = [(a, 0), (b, 0)];
                }
            }
            3 => {
                self.count += 1;
                let c = self.count;
                if c > wait::BALL_GROW && c <= wait::BALL_GROW + wait::BALL_SPARKS {
                    let mut hits = 0;
                    for s in self.ky().sparks.iter_mut() {
                        if s.0 >= 0.0 {
                            if s.0 > 1.0 {
                                s.0 = 0.0;
                                s.1 += 1;
                            }
                            if s.1 == 4 {
                                hits += 1;
                                s.1 = 0;
                            }
                        }
                        s.0 += 0.2;
                    }
                    for _ in 0..hits {
                        self.kyvia_hit_all(pcs, 0x48);
                    }
                }
                if c == wait::BALL_HIT {
                    self.kyvia_hit_all(pcs, 0x49);
                }
                if c == wait::BALL_END {
                    self.set_core_state(7);
                    self.proc = 4;
                    self.count = 0;
                }
            }
            4 => {
                self.count += 1;
                if self.count >= wait::cam_ease(5500.0) {
                    self.proc = 5;
                }
            }
            5 => {
                if self.core_fade_check() {
                    self.change_action(0, 1, true);
                    self.unlock_player();
                }
            }
            _ => {}
        }
    }

    // ---- the core (kyviaCore.cpp) ----

    /// `SetCoreState(ste)`: 7 it fades back in with its minions, 8 it (and they) fade out.
    fn set_core_state(&mut self, ste: i32) {
        match ste {
            7 => {
                if self.ky().core.state != 7 {
                    // FadeInGomora
                    for g in self.ky().gomoras.iter_mut().filter(|g| g.state != 2 && g.state != 3) {
                        g.fade_flg = false;
                        g.state = 5;
                    }
                }
                self.ky().core.fade_flg = false;
            }
            8 => {
                let c = &mut self.ky().core;
                c.temp_state = c.state;
                c.time_flg = false;
                c.erased = true;
                // FadeOutGomora
                for g in self.ky().gomoras.iter_mut().filter(|g| g.state != 2 && g.state != 3) {
                    g.time_flg = false;
                    g.tmp_state = g.state;
                    g.fade_flg = false;
                    g.erased = true;
                    g.state = 6;
                }
                self.ky().core.fade_flg = false;
            }
            _ => {}
        }
        self.ky().core.state = ste;
    }

    /// `FadeCheck`: no minion still fading, and the core done.
    fn core_fade_check(&mut self) -> bool {
        let k = self.ky();
        if k.gomoras.iter().any(|g| g.state != 2 && g.state != 3 && !g.fade_flg) {
            return false;
        }
        k.core.fade_flg
    }

    /// `GetGomoraState(0)`: every minion idle or dying.
    fn gomoras_idle(&mut self) -> bool {
        self.ky().gomoras.iter().all(|g| g.a.act == 0 || g.a.act == 14)
    }

    /// `GetGomoraState(1)` / `(3)`: every minion gone.
    fn gomoras_gone(&mut self) -> bool {
        self.ky().gomoras.iter().all(|g| !g.live)
    }

    /// `GetActNum`: the core idle (or dying) and its minions too.
    fn core_act_num(&mut self) -> bool {
        let a = self.ky().core.a.act;
        (a == 0 || a == 14) && self.gomoras_idle()
    }

    /// The core's thread (`kyviaCore::Main`), then its minions'.
    fn core_main(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        if !self.ky().core.live {
            return;
        }
        self.core_fade();
        self.core_think(pcs, rng);
        self.core_action(pcs);
        let anims = self.ky().core_anims.clone();
        self.ky().core.a.forward(&anims);
        for i in 0..GOMORAS {
            self.gomora_main(i, pcs, rng);
        }
    }

    /// `FadeCore`.
    fn core_fade(&mut self) {
        let c = &mut self.ky().core;
        if c.time_flg {
            return;
        }
        match c.state {
            7 => {
                c.alpha += 0.05;
                if c.alpha > 1.0 {
                    c.time_flg = true;
                    c.state = c.temp_state;
                    c.alpha = 1.0;
                    c.fade_flg = true;
                    c.erased = false; // (EntryCmndTarget)
                }
            }
            8 => {
                c.alpha -= 0.05;
                if c.alpha < 0.0 {
                    c.alpha = 0.0;
                    c.fade_flg = true;
                    c.state = 6;
                }
            }
            _ => {}
        }
    }

    fn core_think(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        if self.ky().core.ex {
            // (Kyvia 4's last form: out at once, where its body is)
            let c = &mut self.ky().core;
            if c.st_flg {
                c.dead_flg = false;
                c.time_mode = 0;
                c.dmg_time = 600;
                c.st_flg = false;
                c.alpha = 1.0;
                self.core_action_start_k();
            }
        } else if self.ky().core.st_flg {
            if self.ky().core.alpha == 0.0 {
                self.core_start_init(rng);
            }
            let c = &mut self.ky().core;
            c.alpha += 0.02;
            if c.alpha >= 1.0 {
                c.st_flg = false;
                c.alpha = 1.0;
                self.core_action_start();
            }
        }
        // JudgmentDmgAnm
        if self.ky().core.a.act == 2 && (rng.cc_rand() % 10).abs() < 2 {
            self.ky().core.k_dmg = 4;
        }
        self.core_count_gomora(pcs, rng);
        self.core_count_atk_time();
        if self.ky().core.a.act == 0 {
            self.core_switch(rng);
        }
    }

    /// `StartInit`: next to the disc, its spline begun.
    fn core_start_init(&mut self, rng: &mut impl CcRand) {
        let r = rand_f(rng, PI);
        let k = self.ky();
        let up = if k.level > 4 { 500.0 } else { 5.0 };
        k.core.pos = add(rot_z([0.0, up, 0.0], r), k.core.disc);
        k.core.dead_flg = false;
        k.core.time_mode = 1;
        self.core_sp_point(rng);
    }

    /// `ActionStart_K`: Kyvia 4's last form's core a target; its damage to call the body, a
    /// third of its HP the first time, 900 once it has risen again.
    fn core_action_start_k(&mut self) {
        let c = &mut self.ky().core;
        c.listed = true;
        c.dmg_count = c.max_hp;
        c.dmg_wait = match c.dead_count {
            3 => (0.3 * c.max_hp as f32) as i32,
            4 => 900,
            _ => c.dmg_wait,
        };
    }

    /// `ActionStart`: a target now; how much damage it takes before it calls the body.
    fn core_action_start(&mut self) {
        let k = self.ky();
        let c = &mut k.core;
        c.listed = true;
        let max = c.max_hp as f32;
        c.dmg_wait = match k.level {
            1 => 800,
            2 => (if c.dead_count > 0 { 0.2 } else { 0.25 } * max) as i32,
            3 => (match c.dead_count {
                0 => 0.3,
                1 => 0.2,
                _ => 0.18,
            } * max) as i32,
            4 => (match c.dead_count {
                0 => 0.3,
                1 => 0.25,
                _ => 0.22,
            } * max) as i32,
            _ => c.dmg_wait,
        };
    }

    /// `CheckCountGomora`: a minion each 31 ticks once 60 have passed, up to five; every one
    /// broken, the time to its call shortens by 1800 and the lists move on.
    fn core_count_gomora(&mut self, _pcs: &[Pc], rng: &mut impl CcRand) {
        let c = &self.ky().core;
        if c.state == 4 || c.alpha < 1.0 {
            return;
        }
        let c = &mut self.ky().core;
        if c.gomora_hold < 2 && c.gc_limit <= c.gomora_count {
            if c.gomora_meter < 5 {
                let g = c.gs_count;
                c.gs_count += 1;
                if g == c.gs_limit {
                    self.gomora_entry(rng);
                    let c = &mut self.ky().core;
                    c.gs_count = 0;
                    c.gomora_meter += 1;
                    c.gomora_hold = 1;
                }
            } else {
                c.gomora_hold = 2;
            }
        } else {
            c.gomora_count += 1;
        }
        let c = &self.ky().core;
        if c.gomora_hold == 2 && c.gomora_meter != 0 && self.gomoras_gone() {
            let k = self.ky();
            k.core.gomora_meter = 0;
            k.core.gomora_count = 0;
            k.core.now_dmg_time += if k.core.ex { 1200 } else { 1800 };
            for g in k.gomoras.iter_mut() {
                Self::next_list(k.level, g);
            }
        }
    }

    /// `NextGList`.
    fn next_list(level: i32, g: &mut Gomora) {
        let lists = all_lists(level)[g.master.min(all_lists(level).len() - 1)];
        g.list_num = if g.list_num + 1 < lists.len() { g.list_num + 1 } else { 0 };
    }

    /// `CheckCountAtkTime`: its time up, or enough damage: its minions broken, it escapes and
    /// calls the body (`kAtkFlg` 2 time, 1 damage).
    fn core_count_atk_time(&mut self) {
        let c = &mut self.ky().core;
        if c.gomora_hold == 1 || c.state == 4 || c.alpha < 1.0 {
            return;
        }
        let t = c.now_dmg_time;
        c.now_dmg_time += 1;
        let call = if t >= c.dmg_time {
            Some(2)
        } else if c.dmg_count - c.hp >= c.dmg_wait {
            Some(1)
        } else {
            None
        };
        if let Some(flg) = call {
            self.ky().core.time_flg = false;
            let kill = self.kill_gomoras();
            self.ky().core.erased = true;
            if kill == 0 && self.gomoras_gone() {
                let k = self.ky();
                let c = &mut k.core;
                c.time_flg = true;
                c.dmg_count = c.hp;
                c.now_dmg_time = 0;
                c.k_dmg = 0;
                c.temp_state = c.state;
                c.state = 4;
                c.k_atk = flg;
                for g in k.gomoras.iter_mut() {
                    Self::next_list(k.level, g);
                }
                self.part_order(0, part_order::ESCAPE | (flg << 4));
            }
        }
        let c = &mut self.ky().core;
        if c.dmg_count < c.hp {
            c.dmg_count = c.hp;
        }
    }

    /// `KillGomora`: every minion out breaks; how many weren't gone yet.
    fn kill_gomoras(&mut self) -> i32 {
        let k = self.ky();
        k.core.gomora_count = 0;
        k.core.gomora_hold = 0;
        k.core.gomora_meter = 0;
        let mut n = 0;
        for i in 0..GOMORAS {
            let g = &self.ky().gomoras[i];
            if g.live {
                if g.state != 2 && g.state != 3 {
                    self.ky().gomoras[i].hp = 0;
                    self.gomora_change(i, 14, 2);
                }
                n += 1;
            }
        }
        n
    }

    /// `EntryGomora` + `StartGomora`: the first broken or unused minion (not an empty slot of its
    /// list) comes out of the core.
    fn gomora_entry(&mut self, _rng: &mut impl CcRand) {
        let k = self.ky();
        let level = k.level;
        let disc = k.core.disc;
        let mut found = None;
        for (i, g) in k.gomoras.iter().enumerate() {
            if Self::attr_of(level, g, i) == 4 {
                continue;
            }
            if g.state == 2 || g.state == 3 {
                found = Some(i);
                break;
            }
        }
        if found.is_none() {
            return;
        }
        // EntrySlave(0, 1): the first gone one
        let Some(i) = k.gomoras.iter().position(|g| !g.live) else { return };
        let g = &mut k.gomoras[i];
        g.disc = disc;
        g.live = true;
        k.core.now_gomora = i as i32;
        let attr = Self::attr_of(level, &k.gomoras[i], i);
        let (list, master) = (k.gomoras[i].list_num, k.gomoras[i].master);
        if attr != 4 {
            // Start
            let g = &mut k.gomoras[i];
            g.time_flg = true;
            g.state = 1;
        }
        self.part_order(i + 1, part_order::ENTER | ((list as i32) << 4) | ((master as i32) << 8));
    }

    /// `GetAttribute`.
    fn attr_of(level: i32, g: &Gomora, i: usize) -> i32 {
        let all = all_lists(level);
        let lists = all[g.master.min(all.len() - 1)];
        lists.get(g.list_num).unwrap_or(&lists[0])[i] as i32
    }

    /// `SwitchActionPattern`: its escape, and its spline round the disc.
    fn core_switch(&mut self, rng: &mut impl CcRand) {
        match self.ky().core.state {
            4 => self.core_escape(),
            6..=8 => return,
            _ => {}
        }
        let c = &mut self.ky().core;
        if c.ex {
            c.escape_cou = 2; // (its last form doesn't move)
            return;
        }
        if c.time > 1.0 {
            c.time = 0.0;
            c.time_mode += 1;
            if c.state == 4 {
                c.escape_cou += 1;
            }
        }
        match c.time_mode {
            1 => c.pos = spline([c.sp[0], c.sp[0], c.sp[1], c.sp[2]], c.time),
            2 => c.pos = spline([c.sp[0], c.sp[1], c.sp[2], c.sp[3]], c.time),
            3 => c.pos = spline([c.sp[1], c.sp[2], c.sp[3], c.sp[3]], c.time),
            4 => {
                self.core_sp_point(rng);
                self.ky().core.time_mode = 1;
            }
            _ => {}
        }
        let c = &mut self.ky().core;
        if c.time_flg {
            c.time += c.time_count;
        }
    }

    /// `ThinkESCAPE`: it fades, faster on its way; gone and two legs on, it comes back with its
    /// other shield.
    fn core_escape(&mut self) {
        let c = &mut self.ky().core;
        match c.think_proc {
            0 => {
                c.think_proc = 1;
                c.temp_time = c.time_count;
                c.time_count *= 5.0;
                c.erased = true;
                c.escape_cou = 0;
            }
            _ => {
                c.alpha = (c.alpha - 0.015).max(0.0);
                if c.alpha == 0.0 && c.escape_cou == 2 {
                    c.state = 0;
                    c.time_count = c.temp_time;
                    c.think_proc = 0;
                    if c.ex {
                        // (ChangeAttribute does nothing in Kyvia 4's last form)
                        let attr = c.attr;
                        self.core_change(0, 0);
                        self.part_order(0, part_order::SWAP | (attr << 4));
                        return;
                    }
                    // ChangeAttribute: its other table, its HP as it was
                    let erased = c.erased;
                    let hp = c.dmg_count;
                    let attr = if c.attr == 0 { 1 } else { 0 };
                    c.attr = attr;
                    let level = self.ky().level;
                    self.ky().set_core_param(level, attr);
                    let c = &mut self.ky().core;
                    c.hp = hp;
                    c.erased = erased;
                    self.core_change(0, 0);
                    self.part_order(0, part_order::SWAP | (attr << 4));
                }
            }
        }
    }

    /// `SetSpPoint`: its next legs, to somewhere past the disc.
    fn core_sp_point(&mut self, rng: &mut impl CcRand) {
        let r = rand_f(rng, 350.0).abs() + rand_f(rng, 150.0).abs();
        let c = &mut self.ky().core;
        let np = add([0.0, r, 0.0], c.disc);
        c.sp = [c.pos, np, np, np];
        let pat = (rng.cc_rand() % 3).abs();
        let mut f = |sc: f32| rand_f(rng, sc);
        let (s2, s3, s4) = match pat {
            0 => (
                [f(650.0).abs(), f(100.0).abs(), f(100.0).abs()],
                [-100.0 + f(650.0).abs(), -50.0 - f(300.0).abs(), f(100.0).abs()],
                [f(450.0), f(100.0).abs(), f(100.0).abs()],
            ),
            1 => (
                [f(650.0), -f(700.0).abs(), f(100.0).abs()],
                [100.0 + f(450.0).abs(), f(100.0).abs(), f(100.0).abs()],
                [-100.0 + f(450.0).abs(), -50.0 - f(500.0).abs(), f(100.0).abs()],
            ),
            _ => (
                [f(600.0).abs(), -f(800.0).abs(), f(100.0).abs()],
                [f(650.0), f(100.0).abs(), f(100.0).abs()],
                [-100.0 + f(650.0).abs(), -50.0 - f(700.0).abs(), f(100.0).abs()],
            ),
        };
        let c = &mut self.ky().core;
        c.sp[1] = add(c.sp[1], s2);
        c.sp[2] = add(c.sp[2], s3);
        c.sp[3] = add(c.sp[3], s4);
    }

    fn core_action(&mut self, _pcs: &[Pc]) {
        let act = self.ky().core.a.act;
        match act {
            1 | 2 => {
                if self.ky().core.a.anm_status {
                    self.core_change(0, 0);
                }
            }
            14 => {
                let proc = self.ky().core.a.proc;
                match proc {
                    0 => {
                        self.ky().core.listed = false; // (ccDeleteCmnd)
                        self.ky().core.a.proc = 1;
                    }
                    1 => {
                        self.kill_gomoras();
                        if self.gomoras_gone() {
                            // (Kyvia 4's last form's first death: gone at once, to rise again)
                            let c = &self.ky().core;
                            self.ky().core.a.proc = if c.ex && c.dead_count == 3 { 10 } else { 2 };
                        }
                    }
                    _ => {
                        let c = &mut self.ky().core;
                        c.alpha -= 0.02;
                        if c.a.proc == 10 || c.alpha <= 0.0 {
                            c.alpha = 0.0;
                            c.dead_count += 1;
                            c.dead_flg = true;
                            c.live = false;
                            self.core_reset();
                            // StepAllGomoraList
                            let k = self.ky();
                            let dc = k.core.dead_count as usize;
                            let level = k.level;
                            for g in k.gomoras.iter_mut() {
                                if dc < all_lists(level).len() {
                                    g.master = dc;
                                }
                                g.step += 1;
                            }
                            self.core_change(0, 1);
                        }
                    }
                }
            }
            0 | 3..=5 | 11..=13 | 20 | 21 => {}
            _ => self.core_change(0, 0),
        }
    }

    /// `ResetData`.
    fn core_reset(&mut self) {
        let c = &mut self.ky().core;
        c.st_flg = true;
        c.alpha = 0.0;
        c.time = 0.0;
        c.time_count = 0.005;
        c.time_flg = true;
        c.time_mode = 1;
        c.k_atk = 0;
        c.k_dmg = 0;
        c.state = 0;
        c.gomora_meter = 0;
        c.attr = 0;
        // (Kyvia 4's last form: SetCoreBaseParam(5, 0) changes nothing)
        if !c.ex {
            let level = self.ky().level;
            self.ky().set_core_param(level, 0);
        }
        let c = &mut self.ky().core;
        c.dmg_count = c.max_hp;
        c.fade_flg = true;
        c.sp = [[0.0; 3]; 4];
    }

    /// A hit on the core (`kyviaCore::Affect` 1, 3): no floor to its HP; at 0 it dies.
    fn core_struck(&mut self, t: i32, dmg: i32, parity: bool) {
        let c = &self.ky().core;
        if c.a.forbid == 2 || dmg < 0 {
            return;
        }
        let mut hp = c.hp - dmg;
        if hp <= 0 {
            hp = 0;
            self.core_change(14, 2);
        } else if t == 1 {
            self.core_change(if parity { 1 } else { 2 }, 0);
        }
        self.ky().core.hp = hp;
    }

    // ---- the minions (kyviaGomora.cpp) ----

    fn gomora_main(&mut self, i: usize, pcs: &[Pc], rng: &mut impl CcRand) {
        if !self.ky().gomoras[i].live {
            return;
        }
        self.gomora_fade(i);
        self.gomora_think(i, pcs, rng);
        self.gomora_action(i, pcs, rng);
        let anims = self.ky().gomora_anims.clone();
        let g = &mut self.ky().gomoras[i];
        g.a.forward(&anims);
        if g.skill_left > 0 {
            g.skill_left -= 1;
        }
    }

    /// `FadeGomora`.
    fn gomora_fade(&mut self, i: usize) {
        let g = &mut self.ky().gomoras[i];
        if !g.time_flg {
            match g.state {
                1 => g.alpha = (g.alpha + 0.05).min(1.0),
                5 => {
                    g.alpha += 0.05;
                    if g.alpha > 1.0 {
                        if g.tmp_state == 0 {
                            g.time_flg = true;
                            g.state = 0;
                            g.fade_flg = true;
                            g.erased = false;
                        } else {
                            g.state = g.tmp_state;
                            g.fade_flg = true;
                        }
                        g.alpha = 1.0;
                    }
                }
                6 => {
                    g.alpha -= 0.05;
                    if g.alpha < 0.0 {
                        g.alpha = 0.0;
                        g.state = 4;
                        g.fade_flg = true;
                    }
                }
                _ => {}
            }
        } else if g.a.act == 14 {
            g.alpha = (g.alpha - 0.05).max(0.0);
        }
    }

    /// `RndTarget`: a random kind of pick (`SelectTarget(rand % 15)`), else the first standing.
    fn gomora_rnd_target(&mut self, i: usize, pcs: &[Pc], rng: &mut impl CcRand) -> Option<PlayerId> {
        let ty = (rng.cc_rand() % 15).abs();
        let from = self.ky().gomoras[i].pos;
        select(pcs, from, ty).or_else(|| pcs.iter().find(|p| p.hp > 0).map(|p| p.id))
    }

    fn gomora_think(&mut self, i: usize, pcs: &[Pc], rng: &mut impl CcRand) {
        if self.ky().gomoras[i].st_flg {
            match self.ky().gomoras[i].dp_cou {
                0 => {
                    if self.gomora_start_init(i, pcs, rng) {
                        self.ky().gomoras[i].dp_cou = 1;
                    }
                }
                1 => {
                    let g = &mut self.ky().gomoras[i];
                    g.alpha = (g.alpha + 0.02).min(1.0);
                    if if g.ex { g.alpha >= 1.0 } else { Self::departure(g) } {
                        g.dp_cou = 2;
                    }
                }
                _ => {
                    let g = &mut self.ky().gomoras[i];
                    g.st_flg = false;
                    g.state = 0;
                    g.alpha = 1.0;
                    g.life = true;
                    g.listed = true;
                    g.erased = false;
                    g.dp_cou = 3;
                    let r = rand_f(rng, 0.005).abs();
                    self.gomora_sp_point(i, rng);
                    let g = &mut self.ky().gomoras[i];
                    g.time_count = 0.005 + r;
                    g.tmp_atk = false;
                }
            }
            return;
        }
        self.gomora_count_atk(i, pcs, rng);
        if self.ky().gomoras[i].a.act == 0 {
            let g = &self.ky().gomoras[i];
            let ok = g.target.is_some_and(|t| pcs.iter().any(|p| p.id == t && !p.dead)) && g.skill_left <= 0;
            if ok {
                if self.ky().gomoras[i].end_flg == 1 {
                    let t = self.gomora_rnd_target(i, pcs, rng);
                    let g = &mut self.ky().gomoras[i];
                    g.target = t;
                    g.end_flg = 2;
                }
                self.gomora_move(i, rng);
                // SwitchActionPattern
                let g = &mut self.ky().gomoras[i];
                if g.state == 0 {
                    if g.tmp_atk {
                        g.atk_flg = true;
                    }
                    if g.atk_flg {
                        self.gomora_change(i, 3, 0);
                    }
                }
            } else {
                let g = &mut self.ky().gomoras[i];
                g.stop_move += 1;
                if g.stop_move == 150 {
                    let t = self.gomora_rnd_target(i, pcs, rng);
                    self.ky().gomoras[i].target = t;
                }
                let g = &mut self.ky().gomoras[i];
                g.time_flg = true;
            }
        }
    }

    /// `StartInit`: its attribute from its list (4: none, it goes back), its table and wait; it
    /// starts at the core and makes its way out.
    fn gomora_start_init(&mut self, i: usize, pcs: &[Pc], rng: &mut impl CcRand) -> bool {
        let level = self.ky().level;
        let attr = Self::attr_of(level, &self.ky().gomoras[i], i);
        let code = gomora_table(level, attr.min(3));
        let hp = self.ky().table_hp.get(code as usize).copied().unwrap_or(1000);
        let core_pos = if self.ky().gomoras[i].ex { four::GOMORA_KPOS } else { self.ky().core.pos };
        let g = &mut self.ky().gomoras[i];
        g.attr = attr;
        let (wait, ripple) = match attr {
            0 => match level {
                1 => (270, 200),
                2 => (390, 400),
                _ => (360, 600),
            },
            1 => (270, 0),
            2 => (600, 0),
            3 => (150, 0),
            _ => {
                Self::gomora_reset(g);
                g.live = false;
                return false;
            }
        };
        g.max_hp = hp;
        g.hp = hp;
        g.erased = false;
        g.atk_wait = wait;
        g.atk_time = wait;
        if ripple > 0 {
            g.ripple = ripple;
        }
        g.state = 1;
        let t = self.gomora_rnd_target(i, pcs, rng);
        self.ky().gomoras[i].target = t;
        self.gomora_change(i, 0, 1);
        if self.ky().gomoras[i].ex {
            // (its last form's: next to its body, roaming round where it came out)
            let z = rand_f(rng, 1.5);
            let d = 50.0 + rand_f(rng, 100.0).abs();
            let up = rand_f(rng, 50.0);
            let g = &mut self.ky().gomoras[i];
            g.pos = add(rot_z([0.0, d, 0.0], z), core_pos);
            g.pos[2] += up;
            g.disc = g.pos;
            g.time_mode = 1;
            g.time = 0.0;
            return true;
        }
        let flip = (rng.cc_rand() % 2).abs() != 0;
        let n = if flip { -1.0 } else { 1.0 };
        let zrot = rand_f(rng, 1.5);
        let d2 = 50.0 + rand_f(rng, 100.0).abs();
        let d3 = 100.0 + rand_f(rng, 100.0).abs();
        let d4 = rand_f(rng, 50.0).abs();
        let g = &mut self.ky().gomoras[i];
        g.pos = core_pos;
        g.dp = [core_pos, add(rot_z([0.0, 0.0, d2], zrot), core_pos), add(rot_z([0.0, 0.0, d3], zrot), core_pos), add(rot_z([n * 200.0, 0.0, d4], zrot), core_pos)];
        g.time_mode = 1;
        g.time = 0.0;
        true
    }

    /// `DepartureMove`: whether its way out from the core is done.
    fn departure(g: &mut Gomora) -> bool {
        if g.time > 1.0 {
            g.time = 0.0;
            g.time_mode += 1;
        }
        let d = g.dp;
        match g.time_mode {
            1 => g.pos = spline([d[0], d[0], d[1], d[2]], g.time),
            2 => g.pos = spline([d[0], d[1], d[2], d[3]], g.time),
            3 => g.pos = spline([d[1], d[2], d[3], d[3]], g.time),
            _ => {
                g.time_flg = true;
                return true;
            }
        }
        g.time += 30.0 * g.time_count;
        false
    }

    /// `ResetData`.
    fn gomora_reset(g: &mut Gomora) {
        g.st_flg = true;
        g.alpha = 0.0;
        g.time = 0.0;
        g.time_count = 0.005;
        g.time_flg = false;
        g.time_mode = 1;
        g.state = 2;
        g.end_flg = 1;
        g.atk_wait = 0;
        g.tmp_atk = false;
        g.atk_flg = false;
        g.dp_cou = 0;
        g.stop_move = 0;
        g.sp = [[0.0; 3]; 4];
    }

    /// `MoveGomora`: its spline round the disc.
    fn gomora_move(&mut self, i: usize, rng: &mut impl CcRand) {
        let g = &mut self.ky().gomoras[i];
        if g.state == 0 && !g.time_flg {
            g.time_flg = true;
        }
        if !g.time_flg {
            return;
        }
        if g.time > 1.0 {
            g.time = 0.0;
            g.time_mode += 1;
        }
        let s = g.sp;
        match g.time_mode {
            1 => g.pos = spline([s[0], s[0], s[1], s[2]], g.time),
            2 => g.pos = spline([s[0], s[1], s[2], s[3]], g.time),
            3 => g.pos = spline([s[1], s[2], s[3], s[3]], g.time),
            _ => {
                self.gomora_sp_point(i, rng);
                self.ky().gomoras[i].time_mode = 1;
            }
        }
        let g = &mut self.ky().gomoras[i];
        g.time += g.time_count;
    }

    /// `SetSpPoint`: its next legs past the disc, one of four ways.
    fn gomora_sp_point(&mut self, i: usize, rng: &mut impl CcRand) {
        let r = rand_f(rng, 350.0).abs() + rand_f(rng, 150.0).abs();
        let (level, step) = (self.ky().level, self.ky().gomoras[i].step);
        let g = &mut self.ky().gomoras[i];
        let np = add([0.0, r, 0.0], g.disc);
        g.sp = [g.pos, np, np, np];
        let pat = (rng.cc_rand() % 4).abs();
        let four = level == 4;
        let first = step == 1;
        let mut f = |sc: f32| rand_f(rng, sc);
        let (s2, s3, s4) = match pat {
            0 => {
                let (x, y, x2, y2, x3, y3) = if four && first {
                    (650.0, 100.0, 650.0, 200.0, 350.0, 100.0)
                } else if four {
                    (450.0, 500.0, 450.0, 650.0, 300.0, 350.0)
                } else {
                    (650.0, 100.0, 650.0, 500.0, 250.0, 300.0)
                };
                (
                    [100.0 + f(x).abs(), f(y).abs(), f(10.0).abs()],
                    [-100.0 - f(x2).abs(), -100.0 - f(y2).abs(), f(20.0).abs()],
                    [f(x3).abs(), f(y3).abs(), f(10.0).abs()],
                )
            }
            1 => {
                let (x, y, x2, y2, x3) = if four && first {
                    (250.0, 400.0, 450.0, 200.0, 650.0)
                } else if four {
                    (350.0, 600.0, 450.0, 450.0, 300.0)
                } else {
                    (650.0, 500.0, 650.0, 100.0, 650.0)
                };
                (
                    [-100.0 - f(x).abs(), -f(y).abs() - 100.0, f(30.0).abs()],
                    [100.0 + f(x2).abs(), 50.0 + f(y2).abs(), f(20.0).abs()],
                    [-100.0 - f(x3).abs(), -150.0 - f(y2).abs(), f(10.0).abs()],
                )
            }
            2 => {
                let (x, y, x2, y2, x3, y3) = if four && first {
                    (550.0, 400.0, 350.0, 200.0, 750.0, 500.0)
                } else if four {
                    (350.0, 600.0, 250.0, 450.0, 300.0, 550.0)
                } else {
                    (300.0, 700.0, 350.0, 230.0, 350.0, 300.0)
                };
                (
                    [-f(x).abs(), -f(y).abs(), f(20.0).abs()],
                    [f(x2).abs(), f(y2).abs(), f(10.0).abs()],
                    [-100.0 - f(x3).abs(), -250.0 - f(y3).abs(), f(30.0).abs()],
                )
            }
            _ => {
                let (x, y, x2, y2, x3, y3) = if four && first {
                    (550.0, 400.0, 350.0, 400.0, 450.0, 400.0)
                } else if four {
                    (450.0, 600.0, 250.0, 450.0, 100.0, 550.0)
                } else {
                    (300.0, 200.0, 250.0, 400.0, 250.0, 200.0)
                };
                (
                    [100.0 + f(x).abs(), f(y).abs(), f(30.0).abs()],
                    [-100.0 - f(x2).abs(), -250.0 - f(y2).abs(), f(40.0).abs()],
                    [f(x3).abs(), f(y3).abs(), f(30.0).abs()],
                )
            }
        };
        let g = &mut self.ky().gomoras[i];
        g.sp[1] = add(g.sp[1], s2);
        g.sp[2] = add(g.sp[2], s3);
        g.sp[3] = add(g.sp[3], s4);
    }

    /// `CheckCountAtkTime`: its wait run down, it acts by its attribute (none while another
    /// casts, nor with no player about).
    fn gomora_count_atk(&mut self, i: usize, pcs: &[Pc], rng: &mut impl CcRand) {
        let g = &self.ky().gomoras[i];
        if !g.life || !(g.a.act == 0 || g.a.act == 1) {
            return;
        }
        let w = g.atk_wait;
        self.ky().gomoras[i].atk_wait -= 1;
        if w != 0 {
            return;
        }
        // CheckGomoraSkillAct: another minion casting
        if self.ky().gomoras.iter().enumerate().any(|(j, o)| j != i && o.a.act == 4) {
            self.ky().gomoras[i].atk_wait = 60;
            return;
        }
        if pcs.is_empty() {
            self.ky().gomoras[i].atk_wait = 2;
            return;
        }
        let g = &mut self.ky().gomoras[i];
        g.atk_wait = g.atk_time;
        match g.attr {
            0 => {
                // Para Repth on the core: its heal lands once the spell is over
                g.skill_left = ticks::SKILL;
                let ripple = g.ripple;
                self.deeds.push(Deed::PartSkill { n: i + 1, on: None, id: RIPPLE });
                self.ky().heals.push((ticks::SKILL, ripple));
                self.gomora_change(i, 4, 0);
            }
            1 | 2 => {
                let t = self.gomora_rnd_target(i, pcs, rng);
                self.ky().gomoras[i].target = t;
                let attr = self.ky().gomoras[i].attr;
                let id = if attr == 1 {
                    SKILL_VARIOUS[(rng.cc_rand() % SKILL_VARIOUS.len() as i32).unsigned_abs() as usize]
                } else {
                    SKILL_DOWNER[(rng.cc_rand() % SKILL_DOWNER.len() as i32).unsigned_abs() as usize]
                };
                self.ky().gomoras[i].skill_left = ticks::SKILL;
                if let Some(t) = t {
                    self.deeds.push(Deed::PartSkill { n: i + 1, on: Some(t), id });
                }
                self.gomora_change(i, 4, 0);
            }
            _ => self.gomora_change(i, 3, 0),
        }
    }

    fn gomora_action(&mut self, i: usize, pcs: &[Pc], rng: &mut impl CcRand) {
        let act = self.ky().gomoras[i].a.act;
        match act {
            1 | 2 | 4 => {
                if self.ky().gomoras[i].a.proc == 0 {
                    self.ky().gomoras[i].a.proc = 1;
                }
                if self.ky().gomoras[i].a.anm_status {
                    self.gomora_change(i, 0, 0);
                }
            }
            3 => self.gomora_charge(i, pcs, rng),
            5 | 11 => self.gomora_change(i, 0, 1),
            14 => {
                let proc = self.ky().gomoras[i].a.proc;
                match proc {
                    0 => {
                        let g = &mut self.ky().gomoras[i];
                        g.listed = false;
                        g.life = false;
                        g.st_flg = false;
                        g.state = 3;
                        g.a.proc = 1;
                        if let Some(p) = g.held.take() {
                            self.hold(p, false);
                        }
                    }
                    1 => {
                        let g = &mut self.ky().gomoras[i];
                        if g.alpha <= 0.0 {
                            g.alpha = 1.0;
                            g.a.proc = 2;
                        }
                    }
                    _ => {
                        let g = &mut self.ky().gomoras[i];
                        Self::gomora_reset(g);
                        g.live = false;
                        g.pos = [0.0; 3];
                        g.state = 3;
                    }
                }
            }
            0 | 12 | 13 => {}
            _ => self.gomora_change(i, 0, 0),
        }
    }

    /// Its charge (action 3): after a moment by its number, it flies at a player, holding them,
    /// and hits them (boss skill 0x23 at Kyvia 1; 0x27, 0x36, 0x23 at 2-4, made with its table),
    /// then flies back.
    fn gomora_charge(&mut self, i: usize, pcs: &[Pc], rng: &mut impl CcRand) {
        let proc = self.ky().gomoras[i].a.proc;
        if proc >= 2 {
            let t = self.ky().gomoras[i].target;
            if let Some(t) = t.filter(|t| pcs.iter().any(|p| p.id == *t)) {
                if self.ky().gomoras[i].held != Some(t) {
                    if let Some(old) = self.ky().gomoras[i].held.replace(t) {
                        self.hold(old, false);
                    }
                    self.hold(t, true);
                }
            }
        }
        match proc {
            0 => {
                let g = &mut self.ky().gomoras[i];
                g.a.proc = 1;
                g.eny_float = g.time;
                g.eny_int = 0;
            }
            1 => {
                let c = self.ky().gomoras[i].a.count;
                self.ky().gomoras[i].a.count += 1;
                if c == i as i32 * 5 {
                    let t = self.gomora_rnd_target(i, pcs, rng);
                    let tp = t.and_then(|t| pcs.iter().find(|p| p.id == t));
                    let g = &mut self.ky().gomoras[i];
                    g.target = t;
                    if let Some(p) = tp {
                        g.a.proc = 2;
                        g.atk_tmp = true;
                        g.a.count = 0;
                        g.atk_target = p.pos;
                    } else {
                        g.eny_int = 7;
                    }
                }
            }
            _ => {
                let level = self.ky().level;
                let table = self.ky().gomora_table(i);
                let target_ok = self.ky().gomoras[i].target.is_some_and(|t| pcs.iter().any(|p| p.id == t));
                let g = &mut self.ky().gomoras[i];
                if g.time > 1.0 {
                    g.time = 0.0;
                    g.eny_int += 1;
                }
                let a = g.atk;
                match g.eny_int {
                    0 => {
                        g.time = 0.0;
                        g.eny_int = 1;
                        g.erased = true;
                        if target_ok {
                            // SetAtkPoint
                            let r0 = (rng.cc_rand() % 4) as f32 * 15.0;
                            let r1 = (rng.cc_rand() % 4) as f32 * 15.0;
                            let r2 = ((rng.cc_rand() % 6) * 8).abs() as f32;
                            let g = &mut self.ky().gomoras[i];
                            let p = g.pos;
                            let mut tgt = g.atk_target;
                            tgt[2] -= PC_HEIGHT / 2.0;
                            g.atk = [p, p, add(p, [r0, r1, r2]), tgt, tgt, tgt, p, p];
                        } else {
                            g.eny_int = 7;
                        }
                    }
                    1 => g.pos = spline([a[0], a[0], a[1], a[2]], g.time),
                    2 => g.pos = spline([a[0], a[1], a[2], a[3]], g.time),
                    3 => {
                        g.pos = spline([a[1], a[2], a[3], a[3]], g.time);
                        if g.atk_tmp && g.time > 0.72 {
                            g.atk[4] = g.pos;
                            g.atk[5] = g.pos;
                            g.atk_tmp = false;
                            if let Some(t) = g.target.filter(|_| target_ok) {
                                let skill = match level {
                                    2 => 0x27,
                                    3 => 0x36,
                                    _ => 0x23,
                                };
                                self.deeds.push(Deed::DamageAs { skill, aim: Aim::Player(t), table });
                            }
                        }
                    }
                    4 => g.pos = spline([a[4], a[4], a[5], a[6]], g.time),
                    5 => g.pos = spline([a[4], a[5], a[6], a[7]], g.time),
                    6 => g.pos = spline([a[5], a[6], a[7], a[7]], g.time),
                    _ => {
                        g.eny_int = 0;
                        g.time = g.eny_float;
                        g.atk_flg = false;
                        g.tmp_atk = false;
                        g.erased = false;
                        if let Some(p) = g.held.take() {
                            self.hold(p, false);
                        }
                        self.gomora_change(i, 0, 0);
                        return;
                    }
                }
                let g = &mut self.ky().gomoras[i];
                if g.eny_int != 0 {
                    g.time += 0.12;
                }
            }
        }
    }

    /// A hit on a minion (`kyviaGomora::Affect` 1, 3).
    fn gomora_struck(&mut self, i: usize, t: i32, dmg: i32, parity: bool) {
        let g = &self.ky().gomoras[i];
        if g.a.forbid == 2 || dmg < 0 {
            return;
        }
        let mut hp = g.hp - dmg;
        if hp <= 0 {
            hp = 0;
            self.gomora_change(i, 14, 2);
        } else if t == 1 {
            self.gomora_change(i, if parity { 1 } else { 2 }, 0);
        }
        self.ky().gomoras[i].hp = hp;
    }

    /// A player's hit on Kyvia's part `n` (0 the core, 1-5 a minion) of `dmg` (after the damage
    /// rule with its table).
    pub fn kyvia_part_struck(&mut self, n: usize, dmg: i32, parity: bool) {
        if self.kyvia.is_none() {
            return;
        }
        if n == 0 {
            self.core_struck(1, dmg, parity);
        } else if n <= GOMORAS {
            self.gomora_struck(n - 1, 1, dmg, parity);
        }
    }

    /// A heal on the core (its healers' Para Repth landing).
    fn kyvia_heals(&mut self) {
        let k = self.ky();
        let mut due = 0;
        k.heals.retain_mut(|(left, amount)| {
            *left -= 1;
            if *left <= 0 {
                due += *amount;
                false
            } else {
                true
            }
        });
        if due > 0 && k.core.live && k.core.a.forbid != 2 {
            k.core.hp = (k.core.hp + due).min(k.core.max_hp);
        }
    }

    pub fn kyvia_part(&self, n: usize) -> Option<([f32; 3], i32, i32)> {
        self.kyvia.as_ref()?.part(n)
    }

    pub fn kyvia_caster(&self, n: usize) -> Option<([f32; 3], i32)> {
        self.kyvia.as_ref()?.caster(n)
    }
}

/// A player's height, for a minion's charge at their middle (`AtkTarBase->height / 2`).
const PC_HEIGHT: f32 = 170.0;
