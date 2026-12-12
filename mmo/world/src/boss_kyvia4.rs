//! Kyvia 4 (boss 15, Vol. 4's group 312: kyvia04.cpp `ccBossKyvia04`), on event field 12: no disc.
//!
//! Its core comes at four points on the stage (`CoreAppearPos`), one after another: a player
//! standing within 250 of the next (`CheckCorePoint`; the game asks its leader, the server any
//! player) calls it there 30 ticks on, the party gathered round the point and held meanwhile; its
//! death opens the way to the next (the gates, `SwitchGateON`: the players' games). Its attacks
//! by point (`SwitchActionPattern`): first point its hand (boss skill 0x2C), thunderbolt 0,
//! thunderbolt 0; second hand, thunderbolt 1, magic ball; third magic ball, thunderbolt 2, Hell's
//! Gate; the magic ball (0x4A its sparks, 0x4B its burst) and the thunderbolt (0x4D, 0x4E) as Kyvia
//! 3's.
//!
//! The fourth point brings its last form (`KyviaScene`, 280 ticks, then `KyviaExStart`): its core
//! (table 0xF, 4000 HP) stays at its body, unseen, its minions out of `GOMORA_KPOS`, its attacks
//! in turn (`KyviaSwitchActionPattern`): thunderbolt 0, its spells (`Skill_Atk`: five of
//! `SKILL_KYVIA` on random players), and from its rebirth on its magic ball first, then light
//! (0x34), Hell's Gate and its BIG Megid Flame (everyone's scene, stream 0x6F, then 0x37 on
//! everyone). The core's death (its fourth) brings its rebirth (action 24: scene 0x55; table 0xF
//! now 9999 HP, its core back); its fifth, Kyvia's death (action 14: its core's HP refilled 20 a
//! tick to 9999, then it goes).
//!
//! Hell's Gate (action 21, `HellSpecialExpress`): on a random player its blow takes 80% of their HP
//! and 40% of everyone else's (at least 400 each: `EntryAffect` 1), when its souls arrive.
//!
//! To the copies, besides Kyvia 1-3's: `hint::KYVIA_POINT` when a player reaches the next point
//! (their games' `CorePointFlg`); its core's entries as theirs (`EntrySlave`: the copy's own point,
//! its last form from the fourth on).

use super::*;
use super::super::hint;

/// `CoreAppearPos`.
const CORE_POINTS: [[f32; 3]; 4] = [[-576.0, -9903.0, 910.0], [-2975.0, -7733.0, 910.0], [-733.0, -4163.0, 900.0], [145.0, -2176.0, 900.0]];
/// How near a point a player calls the core (`CheckCorePoint`).
const POINT_REACH: f32 = 250.0;
/// Its last form's core (`KyviaExModeOn`), and where its minions come out (`GomoraKpos`).
const EX_CORE: [f32; 3] = [0.0, -700.0, 900.0];
pub(super) const GOMORA_KPOS: [f32; 3] = [190.0, -2154.0, 950.0];
/// `Skill_KYVIA_VARIOUS`: its last form's spells.
const SKILL_KYVIA: [i32; 7] = [0x9C, 0x9D, 0x9E, 0x9F, 0xA0, 0xA1, 0xA2];
/// Its last form's HP once it has risen again (`KyviaRebirth`: table 0xF's maxHP).
const REBIRTH_HP: i32 = 9999;

/// Ticks the server waits on what it doesn't run (estimates, except the scene's: the data's).
mod wait4 {
    /// `KyviaScene`: its last form's coming (exact: it returns at 280).
    pub const SCENE: i32 = 280;
    /// Hell's Gate (`HellSpecialExpress`), from its start to its blow: its opening (1 + 70), its
    /// last soul's way (from -0.6, 0.02 a tick, three legs: 30 + 3 x 51) and its wait (70 more).
    pub const HELL_HIT: i32 = 325;
    /// BIG Megid Flame's scene (stream 0x6F: 241 frames) until its menu closes.
    pub const BIG_MEGID_SCENE: i32 = super::super::ticks::scene(241);
    /// ... its blur back to normal (0x70 to 0x30, a step a tick).
    pub const BIG_MEGID_BLUR: i32 = 64;
}

fn dist2d(a: [f32; 3], b: [f32; 3]) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

impl Boss {
    /// One tick of Kyvia 4's thread (`Main`: `Think`'s `CheckDiscMove`, `DeadCheck` and its
    /// attacks' turn; `Action`).
    pub(super) fn kyvia4_tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        // DiscPos: its leader's place (the first player standing)
        if let Some(p) = pcs.iter().find(|p| !p.dead) {
            self.ky().leader = p.pos;
        }
        self.kyvia4_points(pcs);
        self.kyvia4_dead_check(pcs);
        if self.act == 0 && !self.party_annihilated(pcs) {
            if self.ky().fight {
                self.kyvia4_switch_ex();
            } else {
                self.kyvia4_switch();
            }
        }
        self.kyvia_action(pcs, rng);
    }

    /// `CheckDiscMove` (`CheckCorePoint`): a player at the next point calls the core there (the
    /// fourth its last form); its death, the way on.
    fn kyvia4_points(&mut self, pcs: &[Pc]) {
        let k = self.ky();
        if k.st_flg {
            if !k.core_point && k.disc_lv as usize >= k.core_lv_count {
                if let Some(&at) = CORE_POINTS.get(k.core_lv_count) {
                    if pcs.iter().any(|p| !p.dead && dist2d(p.pos, at) < POINT_REACH) {
                        k.core_point = true;
                        let a = k.core_lv_count as i32;
                        self.deeds.push(Deed::Hint { kind: hint::KYVIA_POINT, a });
                    }
                }
            }
            if !self.ky().core_point {
                return;
            }
            let k = self.ky();
            k.wait_disc += 1;
            let w = k.wait_disc;
            if w == 1 {
                // (a flash; 20 ticks on, the party gathers at the point: each game its own)
                self.change_action(0, 0, true);
                self.lock_player();
            }
            let k = self.ky();
            if k.disc_max_lv as usize > k.core_lv_count + 1 {
                if w == 30 {
                    k.st_flg = false;
                    k.core_point = false;
                    k.wait_disc = 0;
                    self.kyvia4_core_enter();
                    let k = self.ky();
                    k.max_hp = k.core.max_hp;
                    k.switch_hp = k.max_hp / 5;
                    self.unlock_player();
                }
            } else if w == wait4::SCENE {
                let k = self.ky();
                k.st_flg = false;
                k.core_point = false;
                k.wait_disc = 0;
                self.kyvia4_ex_start();
                self.unlock_player();
            }
        } else if k.core.dead_flg && k.disc_lv < k.disc_max_lv {
            // (its gate opens: the players' games)
            k.st_flg = true;
            k.disc_lv += 1;
            k.wait_disc = 0;
            k.atk_pat = 1;
        }
    }

    /// `EntrySlave(0, 1)`: its core at its next point, or (its last form) at its body.
    fn kyvia4_core_enter(&mut self) {
        let k = self.ky();
        if k.core.live {
            return;
        }
        // (from the fifth on the game reads past CoreAppearPos: its last form uses none of it)
        let at = CORE_POINTS.get(k.core_lv_count).copied().unwrap_or([0.0; 3]);
        k.core.live = true;
        k.core.disc = at;
        k.core_lv_count += 1;
        let fight = k.fight;
        self.part_order(0, part_order::ENTER);
        if fight {
            // KyviaExModeOn
            let k = self.ky();
            k.core.ex = true;
            k.core.state = 10;
            k.core.alpha = 1.0;
            k.core.pos = EX_CORE;
            for g in k.gomoras.iter_mut() {
                g.ex = true;
            }
            self.core_change(0, 1);
        }
    }

    /// `KyviaExStart`: its last form (from its scene, and again at its rebirth).
    fn kyvia4_ex_start(&mut self) {
        self.ky().fight = true;
        self.ky().set_core_param(5, -1);
        self.kyvia4_core_enter();
        let k = self.ky();
        k.core.k_atk = 0;
        k.core.k_dmg = 0;
        k.max_hp = k.core.max_hp;
        k.switch_hp = k.max_hp / 5;
    }

    /// `DeadCheck`: its last form's core dead the first time, its rebirth; the second, its death.
    fn kyvia4_dead_check(&mut self, pcs: &[Pc]) {
        let k = self.ky();
        if !k.fight || !k.live {
            return;
        }
        if !k.rebirth {
            if k.core.dead_count == 4 && k.core.dead_flg && self.act != 24 {
                self.change_action(24, 0, true);
            }
        } else if k.core.hp == 0 && !self.party_annihilated(pcs) {
            self.change_action(14, 2, true);
            self.ky().live = false;
        }
    }

    /// The core's calls (`SwitchDeadCheck`: 1 damage, its flinch first; 2 time).
    fn kyvia4_calls(&mut self) -> i32 {
        let (atk, dmg) = (self.ky().core.k_atk, self.ky().core.k_dmg);
        if atk == 2 {
            self.kyvia_smoke();
        } else if atk == 1 {
            self.change_action(1, 0, true);
            self.ky().core.k_atk = 3;
        } else if atk == 3 {
            self.ky().core.k_atk = 2;
        } else if dmg == 4 {
            if !self.ky().fight || self.act != 2 && self.act != 1 {
                self.change_action(2, 0, true);
            }
            self.ky().core.k_dmg = 0;
            if self.ky().fight {
                self.core_change(0, 0);
            }
        }
        atk
    }

    /// `SwitchActionPattern`: its attacks by point, once its core is back.
    fn kyvia4_switch(&mut self) {
        self.kyvia4_calls();
        if self.ky().core.k_atk != 2 || self.ky().core.state != 0 {
            return;
        }
        let (pat, lv) = (self.ky().atk_pat, self.ky().disc_lv);
        // (act, thunderbolt's strength): none at its fourth point (its last form's own turn)
        let (act, thunder) = match (pat, lv) {
            (1, 1 | 2) => (Some(3), None),
            (1, _) => (Some(20), None),
            (2, 1) => (Some(6), Some(0)),
            (2, 2) => (Some(6), Some(1)),
            (2, 3) => (Some(6), Some(2)),
            (3, 1) => (Some(6), Some(0)),
            (3, 2) => (Some(20), None),
            (3, 3) => (Some(21), None),
            (4, _) => (Some(20), None),
            _ => (None, None),
        };
        let next = match pat {
            1 => 2,
            2 => 3,
            3 => 1,
            _ => 2,
        };
        self.kyvia4_attack(act, thunder);
        let k = self.ky();
        k.atk_pat = next;
        k.core.k_atk = 0;
    }

    /// `KyviaSwitchActionPattern`: its last form's attacks in turn, at once at its core's call.
    fn kyvia4_switch_ex(&mut self) {
        let atk = self.kyvia4_calls();
        if atk != 2 {
            return;
        }
        let k = self.ky();
        if k.disc_lv == k.disc_max_lv && k.atk_pat == 5 {
            self.lock_player();
        }
        let k = self.ky();
        let rebirth = k.rebirth;
        let (act, next, thunder) = match k.atk_pat {
            1 if !rebirth => (6, 2, Some(0)),
            1 => (20, 2, None),
            2 => (23, if rebirth { 3 } else { 1 }, None),
            3 => (4, 4, None),
            4 => (21, 5, None),
            _ => (22, 1, None),
        };
        self.kyvia4_attack(Some(act), thunder);
        let k = self.ky();
        k.atk_pat = next;
        k.core.k_atk = 0;
    }

    fn kyvia4_attack(&mut self, act: Option<i16>, thunder: Option<i32>) {
        if let Some(t) = thunder {
            self.ky().thunder = t;
            self.deeds.push(Deed::Hint { kind: hint::THUNDER, a: t });
        }
        if let Some(a) = act {
            self.change_action(a, 0, true);
        }
    }

    /// Kyvia 4's own actions: 14 its death, 20 its magic ball, 21 Hell's Gate, 22 BIG Megid
    /// Flame, 23 its spells, 24 its rebirth.
    pub(super) fn kyvia4_action(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.act {
            14 => self.kyvia4_death(),
            20 => self.kyvia4_ball(pcs, rng),
            21 => self.kyvia4_hell(pcs, rng),
            22 => self.kyvia4_big_megid(pcs),
            23 => self.kyvia4_spells(pcs, rng),
            24 => self.kyvia4_rebirth(pcs),
            _ => {}
        }
    }

    /// `MagicBallAtk`: a flash (the party gathers at the point), then Kyvia 3's ball (boss skills
    /// 0x4A, 0x4B).
    fn kyvia4_ball(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        let fight = self.ky().fight;
        let range = dist(self.pos, self.ky().leader) + 2000.0;
        match self.proc {
            0 => {
                if self.count == 20 {
                    self.proc = 1;
                    self.count = 0;
                    self.lock_player();
                }
                self.count += 1;
            }
            1 => {
                if self.count == 35 {
                    self.proc = 2;
                    self.count = 0;
                }
                self.count += 1;
            }
            // (its flash, begun 35 ticks before, is over: 25)
            2 => self.proc = 5,
            5 => {
                if fight {
                    self.proc = 6;
                } else if self.ky().core.state == 0 && self.core_act_num() {
                    self.set_core_state(8);
                    self.proc = 6;
                }
            }
            6 => {
                if fight || self.ky().core.state == 6 {
                    self.proc = 7;
                    self.count = 0;
                }
            }
            7 => {
                self.count += 1;
                let cam = if fight { 0 } else { wait::cam_ease(range) };
                if self.count >= cam {
                    self.proc = 8;
                    self.count = 0;
                    let a = -rand_f(rng, 2.0).abs();
                    let b = -rand_f(rng, 2.0).abs();
                    self.ky().sparks = [(a, 0), (b, 0)];
                }
            }
            8 => {
                if self.kyvia_ball_run(pcs, 0x4A, 0x4B) {
                    self.set_core_state(7);
                    self.proc = 9;
                    self.count = 0;
                }
            }
            9 => {
                self.count += 1;
                if fight || self.count >= wait::cam_ease(range) {
                    self.proc = 10;
                }
            }
            10 => self.kyvia_attack_end(),
            _ => {}
        }
    }

    /// The magic ball once made (`ccBossEffMagicalBall`): its sparks 3 and 6 hit everyone at the
    /// end of each fourth lap (`spark`), 30 ticks into its last part its burst (`burst`); whether
    /// it has ended.
    pub(super) fn kyvia_ball_run(&mut self, pcs: &[Pc], spark: usize, burst: usize) -> bool {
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
                self.kyvia_hit_all(pcs, spark);
            }
        }
        if c == wait::BALL_HIT {
            self.kyvia_hit_all(pcs, burst);
        }
        c == wait::BALL_END
    }

    /// `KyviaRndTarget`: a random kind of pick (`SelectTarget(rand % 15)`), else the first
    /// standing.
    fn kyvia4_rnd_target(&mut self, pcs: &[Pc], rng: &mut impl CcRand) -> Option<PlayerId> {
        let ty = (rng.cc_rand() % 15).abs();
        select(pcs, self.pos, ty).filter(|t| pcs.iter().any(|p| p.id == *t && p.hp > 0)).or_else(|| pcs.iter().find(|p| p.hp > 0).map(|p| p.id))
    }

    /// `HellE_Atk`: Hell's Gate at the point (`Kyvia_HellE_Damage` when its souls arrive).
    fn kyvia4_hell(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        let fight = self.ky().fight;
        match self.proc {
            0 => {
                if fight {
                    self.proc = 1;
                    self.lock_player();
                } else if self.core_act_num() {
                    self.set_core_state(8);
                    self.proc = 1;
                    self.lock_player();
                }
            }
            1 => {
                if fight || self.ky().core.state == 6 {
                    let t = self.kyvia4_rnd_target(pcs, rng);
                    self.ky().hell_target = t;
                    self.proc = 2;
                    self.count = 0;
                }
            }
            2 => {
                self.count += 1;
                if self.count >= wait4::HELL_HIT {
                    let target = self.ky().hell_target;
                    for p in pcs.iter().filter(|p| !p.dead && p.hp > 0) {
                        let share = if Some(p.id) == target { 0.8 } else { 0.4 };
                        let dmg = ((p.hp as f64 * share) as i32).max(400);
                        self.deeds.push(Deed::Strike(p.id, dmg));
                    }
                    self.proc = 5;
                    self.count = 0;
                }
            }
            5 => {
                let c = self.count;
                self.count += 1;
                if c == 60 {
                    if !fight {
                        self.set_core_state(7);
                    }
                    self.proc = 6;
                }
            }
            6 => self.kyvia_attack_end(),
            _ => {}
        }
    }

    /// `BIGMegidFlame`: everyone's scene (stream 0x6F), then 0x37 on everyone.
    fn kyvia4_big_megid(&mut self, pcs: &[Pc]) {
        match self.proc {
            10 => {
                self.lock_player();
                self.proc = 11;
            }
            30 => {
                if !self.party_annihilated(pcs) {
                    for p in pcs {
                        self.deeds.push(Deed::Scene(p.id, 0x6F));
                    }
                    self.proc = 31;
                    self.count = 0;
                }
            }
            31 => {
                // (its menu closed: the party gathers before it, each game its own)
                self.count += 1;
                if self.count >= wait4::BIG_MEGID_SCENE {
                    self.proc = 32;
                    self.count = 0;
                    self.lock_player();
                }
            }
            32 => {
                self.count += 1;
                if self.count == 10 {
                    self.kyvia_hit_all(pcs, 0x37);
                }
                if self.count == 90 {
                    self.proc = 33;
                    self.count = 0;
                }
            }
            33 => {
                if self.count >= wait4::BIG_MEGID_BLUR && self.anm_status {
                    self.change_action(0, 1, true);
                    self.unlock_player();
                    if self.ky().fight {
                        self.core_end_fade_ex();
                    }
                } else if self.count < wait4::BIG_MEGID_BLUR {
                    self.count += 1;
                }
            }
            _ => self.proc += 1,
        }
    }

    /// `Skill_Atk`: five of its spells on random players while its animation lasts.
    fn kyvia4_spells(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.proc {
            0 => {
                self.proc = 1;
                self.lock_player();
            }
            1 => {
                self.count += 1;
                if [3, 10, 20, 40, 50].contains(&self.count) {
                    let t = self.kyvia4_rnd_target(pcs, rng);
                    let id = SKILL_KYVIA[(rng.cc_rand() % 7).unsigned_abs() as usize];
                    if t.is_some() {
                        self.deeds.push(Deed::PartSkill { n: 0, on: t, id });
                    }
                }
                if self.anm_status {
                    self.proc = 2;
                }
            }
            2 => {
                self.unlock_player();
                self.change_action(0, 0, true);
                self.core_end_fade_ex();
            }
            _ => {}
        }
    }

    /// `KyviaRebirth` (action 24): its last form's core dead once, it rises again (its animation
    /// at half speed, then everyone's scene 0x55) with a new core of 9999 HP.
    fn kyvia4_rebirth(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.lock_player();
                self.proc = 1;
            }
            2 => {
                self.proc = 3;
                self.anim_spd = 128;
            }
            30 => {
                if self.anm_status {
                    self.anim_spd = 256;
                    self.proc = 31;
                    for p in pcs {
                        self.deeds.push(Deed::Scene(p.id, 0x55));
                    }
                    self.scene_hold = super::ticks::KYVIA_REBIRTH_SCENE;
                }
            }
            35 => {
                self.ky().ex_hp = Some(REBIRTH_HP);
                self.kyvia4_ex_start();
                self.proc = 36;
            }
            36 => {
                self.unlock_player();
                self.change_action(0, 0, true);
                self.ky().rebirth = true;
            }
            _ => self.proc += 1,
        }
    }

    /// `DeadKyviaAction` (action 14, only once it has risen again): its core's HP refilled, 20 a
    /// tick to 9999, then it goes.
    fn kyvia4_death(&mut self) {
        if !self.ky().rebirth {
            return;
        }
        match self.proc {
            0 => {
                self.lock_player();
                let hp = self.ky().core.hp;
                self.ky().fill_hp = hp;
                self.proc = 1;
                self.count = 0;
            }
            1 => {
                self.count += 1;
                let k = self.ky();
                if k.fill_hp >= REBIRTH_HP {
                    k.fill_hp = REBIRTH_HP;
                    self.proc = 2;
                    self.count = 0;
                } else {
                    k.fill_hp += 20;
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
        }
    }
}
