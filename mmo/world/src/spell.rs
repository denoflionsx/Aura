//! A spell after its cast, as the game runs one (docs/mmo-server.md, milestone 4g2): `ccSkill`
//! (skill.cpp) made by `_ccSkillRequest` and stepped once a frame by `ccSkill::Main`, which picks
//! its system by kind: the condition system (`ConditionModifySystem`), heals (`HealingSystem`),
//! cures and revival (`RecoverySystem`) and the attack spells' systems (Tornado, Fall,
//! Convergence, Upheaval, Summons: spell/*.rs). A system doesn't touch anyone itself: it asks for
//! the game's calls (`Call`), which the zone works out in order against everyone near.
//!
//! Only enemies cast through here so far (players' spells are their games', told as hits).

use crate::enemy::Mark;
use crate::rng::CcRand;
use imoq_data::Skill;

/// Which side a spell's area takes (`tType`: its target's kind when cast).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Side {
    Players,
    Enemies,
}

/// A call a spell makes on a frame, as the game's function of that name.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Call {
    /// `ccSkillDamage(creator, target, acFlag, ID)`: the target (and, with a `targetRange`,
    /// everyone of its side near it or, `0x2000`, near the caster).
    Damage { target: Mark },
    /// `ccSkillDamage(creator, tPos, tType, ID)`: everyone of the side near a spot (none without a
    /// `targetRange`).
    DamageAt { pos: [f32; 3] },
    /// `ccSkillDamage2(creator, target, tPos, tType, acFlag, ID)`: everyone of the side near the
    /// spot, the target among them at full damage; without a range, the target alone.
    Damage2 { target: Option<Mark>, pos: [f32; 3] },
    /// `ccSkillRecovery(creator, target or tPos, ID, param)`: a heal (150, 400, the most HP, or
    /// `param`), on the caster's side near the target (or the spot).
    Recovery { target: Option<Mark>, pos: [f32; 3], param: i32 },
    /// `ccSkillModifyCondition(creator, target, ID, type, successFlag)`: the condition skill on
    /// the target, or everyone of its side near it, each rolling to resist.
    ModifyCondition { target: Mark },
    /// `RecoverySystem` on its target: 178 Antidote, 179 Restorative, 180 a revival.
    Recover { target: Mark },
    /// `ccSkillHold(creator, target or tPos, ...)`: held this frame (`EntryAffect` 5).
    Hold { target: Option<Mark>, pos: [f32; 3] },
    /// The caster pays the spell's SP now (`HealingSystem`).
    PaySp,
}

/// What the spell sees of someone this frame.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Seen {
    pub pos: [f32; 3],
    pub width: f32,
    pub height: f32,
    /// `condition.dead` (0 alive, 1 held, 2 down, 3 gone).
    pub dead: i32,
}

/// The zone as a spell's `Main` reads it.
pub trait SpellView {
    fn seen(&self, m: Mark) -> Option<Seen>;
}

/// The attack systems' own state (spell/*.rs).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Attack {
    pub step: i32,
    pub temp_cnt: i32,
    /// The frame each of its pieces (a meteor...) lands on, -1 once landed.
    pub pieces: Vec<i32>,
    pub elm: i32,
}

/// Frames from a meteor's making (`effMeteoFireBall2`) to the skill seeing it land: it falls
/// from about 650 above the ground (landing on its 16th tick, gone 4 later); the height is a
/// libc `rand()` draw, so a few land a frame sooner or later in the game.
pub const METEOR_FLIGHT: i32 = 20;
/// A thunder "meteor": ends on its 22nd tick, whatever the height.
pub const BOLT_FLIGHT: i32 = 22;

/// `ccSkill`.
#[derive(Clone, Debug, PartialEq)]
pub struct Spell {
    pub id: i32,
    pub param: Skill,
    pub creator: Option<Mark>,
    pub target: Option<Mark>,
    /// Where its target stands (`tPos`, following it while it lives) and stood (`tStartPos`).
    pub t_pos: [f32; 3],
    pub t_start_pos: [f32; 3],
    pub side: Side,
    /// `cPos`: where the caster stands.
    pub c_pos: [f32; 3],
    /// Frames since it began (`count`).
    pub count: i32,
    pub level: i32,
    pub end: bool,
    /// Holding its targets each frame (`holdFlag`).
    pub hold: bool,
    pub attack: Attack,
}

/// `ccSkill::Main`'s system for a skill.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum System {
    Condition,
    Healing,
    Recovery,
    Tornado,
    Fall,
    Convergence,
    Upheaval,
    Summons,
    /// Anything else ends at once.
    None,
}

pub fn system(id: i32, ty: i32) -> System {
    if ty & 0x30000 != 0 && !(178..=180).contains(&id) {
        return System::Condition;
    }
    if ty & 2 == 0 {
        return System::None;
    }
    match id {
        0x96..=0x9B | 0x127 => System::Healing,
        0xB2..=0xB4 => System::Recovery,
        0xC5..=0xC8 | 0xD1..=0xD4 | 0xE5..=0xE8 | 0xF1..=0xF4 | 0x105..=0x108 => System::Tornado,
        0xC1..=0xC4 | 0xE1..=0xE4 | 0x101..=0x104 | 0x111..=0x114 => System::Fall,
        0xD5..=0xD8 | 0xE9..=0xEC | 0xF5..=0xF8 | 0x109..=0x10C | 0x115..=0x118 => System::Convergence,
        0xC9..=0xCC | 0xD9..=0xDC | 0xF9..=0xFC | 0x119..=0x11C => System::Upheaval,
        0xCD..=0xD0 | 0xDD..=0xE0 | 0xED..=0xF0 | 0xFD..=0x100 | 0x10D..=0x110 | 0x11D..=0x126 => System::Summons,
        _ => System::None,
    }
}

impl Spell {
    /// `_ccSkillRequest(creator, target, id, 0)` by an enemy: where both stand, the side its area
    /// takes, and whether it holds from the start (`holdFlag`: a spell of id 6 and up that isn't
    /// a condition, heal or revival kind).
    pub fn new(id: i32, param: Skill, creator: Mark, c_pos: [f32; 3], target: Option<(Mark, [f32; 3])>) -> Spell {
        let (tm, tp) = match target {
            Some((m, p)) => (Some(m), p),
            None => (None, [0.0; 3]),
        };
        let side = match tm {
            Some(Mark::Player(_)) => Side::Players,
            _ => Side::Enemies,
        };
        let hold = !(id < 6 || param.ty & 0x70000 != 0);
        Spell { id, param, creator: Some(creator), target: tm, t_pos: tp, t_start_pos: tp, side, c_pos, count: 0, level: 0, end: false, hold, attack: Attack::default() }
    }

    pub fn system(&self) -> System {
        system(self.id, self.param.ty)
    }

    /// `ccSkill::Main`: one frame. The calls it makes, in order.
    pub fn main(&mut self, view: &impl SpellView, rng: &mut impl CcRand) -> Vec<Call> {
        let mut calls = Vec::new();
        if self.end {
            return calls;
        }
        // a caster down or gone is forgotten (one held still counts)
        if let Some(c) = self.creator {
            match view.seen(c) {
                Some(s) if s.dead == 0 || s.dead == 1 => self.c_pos = s.pos,
                _ => self.creator = None,
            }
        }
        let creator_up = self.creator.and_then(|c| view.seen(c)).is_some_and(|s| s.dead == 0);
        if !creator_up && self.param.ty & 1 != 0 {
            self.end = true;
            return calls;
        }
        if let Some(t) = self.target {
            match view.seen(t) {
                Some(s) => {
                    if s.dead == 0 || self.param.ty & 0x4000 != 0 || self.id == 180 {
                        self.t_pos = s.pos;
                    } else {
                        self.end = true;
                        return calls;
                    }
                }
                None => {
                    if self.param.ty & 0x4000 == 0 {
                        self.end = true;
                        return calls;
                    }
                    self.target = None;
                }
            }
        }
        match self.system() {
            System::Condition => self.condition_system(view, &mut calls),
            System::Healing => self.healing_system(&mut calls),
            System::Recovery => self.recovery_system(view, &mut calls),
            System::Tornado => self.tornado_system(view, rng, &mut calls),
            System::Fall => self.fall_system(view, rng, &mut calls),
            System::Convergence => self.convergence_system(view, rng, &mut calls),
            System::Upheaval => self.upheaval_system(view, rng, &mut calls),
            System::Summons => self.summons_system(view, rng, &mut calls),
            System::None => self.end = true,
        }
        if self.hold {
            calls.push(Call::Hold { target: self.target, pos: self.t_pos });
        }
        self.count += 1;
        calls
    }

    fn target_alive(&self, view: &impl SpellView) -> bool {
        self.target.and_then(|t| view.seen(t)).is_some_and(|s| s.dead == 0)
    }

    /// `ConditionModifySystem`: on its first frame, with the caster still up, the condition
    /// skill on the target (a revival's even if down). An enemy's ends there.
    fn condition_system(&mut self, view: &impl SpellView, calls: &mut Vec<Call>) {
        if let Some(t) = self.target {
            if let Some(s) = view.seen(t) {
                if (s.dead == 0 || self.id == 180) && self.count == 0 && self.creator.is_some() {
                    calls.push(Call::ModifyCondition { target: t });
                }
            }
        }
        self.end = true;
    }

    /// `HealingSystem`: 75 frames on, the heal (on the target and those near it); the caster pays
    /// then.
    fn healing_system(&mut self, calls: &mut Vec<Call>) {
        if self.count == 75 {
            if let Some(t) = self.target {
                calls.push(Call::Recovery { target: Some(t), pos: self.t_pos, param: 0 });
            }
            if self.creator.is_some() {
                calls.push(Call::PaySp);
            }
            self.end = true;
        }
    }

    /// `RecoverySystem`: on its first frame the cure or revival on its target (down for a
    /// revival); an enemy's ends at once.
    fn recovery_system(&mut self, view: &impl SpellView, calls: &mut Vec<Call>) {
        if let Some(t) = self.target {
            if let Some(s) = view.seen(t) {
                if s.dead == 0 || self.id == 180 {
                    if self.count == 0 {
                        calls.push(Call::Recover { target: t });
                    }
                    self.end = true;
                }
            }
        }
    }

    /// The attack spells' level within their element (`level`).
    pub fn level_from(&self, bases: &[(i32, i32)]) -> i32 {
        let el = self.param.ty & 0xFC;
        bases.iter().find(|(e, _)| *e == el).map_or(1, |(_, b)| self.id - b)
    }

    // ---- the attack systems: spell/*.rs ----

    fn target_valid(&self, view: &impl SpellView) -> bool {
        self.target.and_then(|t| view.seen(t)).is_some()
    }

    /// `TornadoSystem`: from frame 35, every 5th frame to 75, a hit on its target (on the spot
    /// it stood, once it is down); its hold lets go after. Levels 3 and 4 run on their element.
    fn tornado_system(&mut self, view: &impl SpellView, _rng: &mut impl CcRand, calls: &mut Vec<Call>) {
        const TC1: i32 = 35;
        const TC9: i32 = 75;
        if self.count == 0 {
            self.level = self.level_from(&[(4, 196), (8, 208), (16, 228), (32, 240), (64, 260)]);
            if !self.target_valid(view) {
                self.end = true;
            } else if self.level >= 3 {
                self.start_element(view);
            }
        }
        if self.level >= 3 && self.attack.elm != 0 {
            self.element(view, calls);
            return;
        }
        if (TC1..=TC9).contains(&self.count) && (self.count - TC1) % 5 == 0 {
            match self.target.filter(|_| self.target_alive(view)) {
                Some(t) => calls.push(Call::Damage { target: t }),
                None => calls.push(Call::DamageAt { pos: self.t_start_pos }),
            }
        }
        if self.count > TC9 {
            self.hold = false;
            self.end = true;
        }
    }

    /// `FallSystem`: levels 1 and 2 drop a meteor from frame 20 (then every 20th frame), each
    /// landing `METEOR_FLIGHT` frames on as a `ccSkillDamage2` round its target's first spot;
    /// once all have landed its hold lets go. Levels 3 and 4 run on their element.
    fn fall_system(&mut self, view: &impl SpellView, _rng: &mut impl CcRand, calls: &mut Vec<Call>) {
        const TC1: i32 = 20;
        const DELAY: [i32; 4] = [0, 20, 17, 15];
        if self.count == 0 {
            if !self.target_valid(view) {
                self.end = true;
            }
            self.level = self.level_from(&[(4, 192), (16, 224), (64, 256), (128, 272)]).clamp(1, 4);
            self.attack.temp_cnt = self.level;
        }
        if self.level >= 3 {
            if self.count == TC1 && !self.end {
                self.start_element(view);
            }
            if self.attack.elm != 0 {
                self.element(view, calls);
            }
            return;
        }
        let meteors = self.level;
        if self.count >= TC1 && self.attack.step < meteors {
            let due = if self.level == 1 { self.count == TC1 } else { (self.count - TC1) % DELAY[self.level as usize - 1] == 0 };
            if due {
                if self.target_valid(view) {
                    self.attack.pieces.push(self.count + if self.param.ty & 0xFC == 64 { BOLT_FLIGHT } else { METEOR_FLIGHT });
                    self.attack.step += 1;
                } else {
                    self.end = true;
                }
            }
        }
        if self.count > TC1 {
            for p in self.attack.pieces.iter_mut() {
                if *p == self.count {
                    *p = -1;
                    self.attack.temp_cnt -= 1;
                    calls.push(Call::Damage2 { target: self.target, pos: self.t_start_pos });
                }
            }
            if self.attack.temp_cnt == 0 && self.attack.step >= meteors {
                self.hold = false;
                self.end = true;
            }
        }
    }

    /// `ConvergenceSystem`: levels 1 and 2 gather charge pieces at the target from frame 20, let
    /// them fly on 40, and hit it (`ccSkillDamage`) when the first two land (`CHARGE_HIT`); the
    /// hold lets go once all have, on 54 (level 2: 59). Levels 3 and 4 run on their element.
    fn convergence_system(&mut self, view: &impl SpellView, _rng: &mut impl CcRand, calls: &mut Vec<Call>) {
        const START: i32 = 20;
        if self.count == 0 {
            if !self.target_valid(view) {
                self.end = true;
            }
            self.level = self.level_from(&[(8, 212), (16, 232), (32, 244), (64, 264), (128, 276)]);
            return;
        }
        if self.count == START {
            if self.target_valid(view) {
                if let Some(s) = self.target.and_then(|t| view.seen(t)) {
                    self.t_start_pos = s.pos;
                }
                if self.level >= 3 {
                    self.start_element(view);
                }
            } else {
                self.end = true;
            }
            return;
        }
        if self.level >= 3 {
            if self.attack.elm != 0 {
                self.element(view, calls);
            }
            return;
        }
        if self.count == CHARGE_HIT {
            if let Some(t) = self.target.filter(|_| self.target_valid(view)) {
                calls.push(Call::Damage { target: t });
            }
        }
        if self.count == if self.level == 1 { 54 } else { 59 } {
            self.hold = false;
            self.end = true;
        }
    }

    fn upheaval_system(&mut self, view: &impl SpellView, _rng: &mut impl CcRand, calls: &mut Vec<Call>) {
        const TC1: i32 = 35;
        const TC2: i32 = TC1 + 20;
        const TE: i32 = 2 * 3 + 30;
        const DAMAGE_DELAY: i32 = 14;
        if self.count == 0 {
            if !self.target_valid(view) {
                self.end = true;
            }
            self.level = self.level_from(&[(4, 200), (8, 216), (32, 248), (128, 280)]);
        }
        if self.level >= 3 {
            if self.count == 20 {
                self.start_element(view);
            }
            if self.attack.elm != 0 {
                self.element(view, calls);
            }
            return;
        }
        if (self.level < 3 && self.count == TC1 + DAMAGE_DELAY) || (self.level == 2 && self.count == TC2 + DAMAGE_DELAY) {
            calls.push(Call::Damage2 { target: self.target, pos: self.t_start_pos });
        }
        if (self.level == 1 && self.count == TC1 + TE) || (self.level == 2 && self.count == TC2 + TE) {
            self.hold = false;
            self.end = true;
        }
    }

    /// `SummonsSystem`: levels 1 and 2 strike (`ccSkillDamage2` round the target's first spot)
    /// on frame 52 and end on 62; 289 on 150 (end 190), 290 on 115 (end 125). Levels 3 and 4
    /// summon their element from frame 30.
    fn summons_system(&mut self, view: &impl SpellView, _rng: &mut impl CcRand, calls: &mut Vec<Call>) {
        let (damage, end) = match self.id {
            289 => (150, 190),
            290 => (115, 125),
            _ => (52, 62),
        };
        if self.count == 0 {
            if !self.target_valid(view) {
                self.end = true;
            }
            self.level = self.magic_level();
        }
        if self.level >= 3 && self.id != 289 && self.id != 290 {
            if self.count == 30 {
                self.start_element(view);
            }
            if self.attack.elm != 0 {
                self.element(view, calls);
            }
            return;
        }
        if self.count == damage {
            calls.push(Call::Damage2 { target: self.target, pos: self.t_start_pos });
        }
        if self.count == end {
            self.hold = false;
            self.end = true;
        }
    }

    /// `MagicLevel` (the summons' levels).
    fn magic_level(&self) -> i32 {
        const SERIES: [(i32, i32); 6] = [(4, 204), (8, 220), (16, 236), (32, 252), (64, 268), (128, 284)];
        let el = self.param.ty & 0xFC;
        match SERIES.iter().find(|(e, _)| *e == el) {
            Some((_, b)) => self.id - b,
            None if self.id > 290 => self.id - 290,
            None => 1,
        }
    }

    // ---- levels 3 and 4: the effect elements (effect2.cpp) ----
    //
    // An element runs in the effect thread before the skills each frame, from the frame after
    // the skill makes it; what it does is told here as when, by the skill's count: its hits and
    // the frame the skill sees it gone (`m_delFlag`), which ends the spell and its hold. (Its
    // `ccRand` draws, for where its pieces fall, aren't the server's to match.)

    /// Makes the element (`ccXxxElementGenerate`), unless its caster is gone (then it goes at
    /// once).
    fn start_element(&mut self, view: &impl SpellView) {
        let up = self.creator.and_then(|c| view.seen(c)).is_some();
        let (hits, gone) = if up { element_schedule(self.system(), self.param.ty & 0xFC, self.level, self.count) } else { (Vec::new(), self.count + 1) };
        self.attack.pieces = hits;
        self.attack.temp_cnt = gone;
        self.attack.elm = 1;
    }

    fn element(&mut self, view: &impl SpellView, calls: &mut Vec<Call>) {
        if self.attack.pieces.contains(&self.count) {
            match self.system() {
                // (an element's `ccSkillDamage` on a target still there, down or not; else round
                // where it is)
                System::Tornado => match self.target.filter(|_| self.target_valid(view)) {
                    Some(t) => calls.push(Call::Damage { target: t }),
                    None => calls.push(Call::DamageAt { pos: self.t_pos }),
                },
                System::Convergence => {
                    if let Some(t) = self.target.filter(|_| self.target_valid(view)) {
                        calls.push(Call::Damage { target: t });
                    }
                }
                _ => calls.push(Call::Damage2 { target: self.target, pos: self.t_pos }),
            }
        }
        if self.count >= self.attack.temp_cnt {
            self.attack.elm = 0;
            self.hold = false;
            self.end = true;
        }
    }

}

/// When a convergence's charge pieces first land (levels 1 and 2): 49 or 50 in the game (each
/// piece's distance is a libc `rand()` draw), 49 more often.
pub const CHARGE_HIT: i32 = 49;

/// A level 3 or 4 element's hits and the frame the skill sees it gone, by the skill's count,
/// for an element made on frame `made` (effect2.cpp's timings, worked out tick by tick).
fn element_schedule(system: System, el: i32, level: i32, made: i32) -> (Vec<i32>, i32) {
    let l4 = level >= 4;
    let every = |from: i32, n: i32, step: i32| (0..n).map(|k| from + k * step).collect::<Vec<_>>();
    let (hits, gone) = match system {
        // made on 0: hits every 5th frame, gone after the 9th
        System::Tornado => {
            if l4 {
                (every(51, 9, 5), 92)
            } else {
                (every(41, 9, 5), 82)
            }
        }
        System::Fall if el == 64 => (every(46, if l4 { 4 } else { 3 }, 10), if l4 { 91 } else { 66 }),
        // rocks: 8 (15) falling; hits while they fall, gone once the last has shattered (where
        // they fall is drawn, so level 4's end is 74-77 in the game)
        System::Fall => (every(26, if l4 { 4 } else { 3 }, 10), if l4 { 75 } else { 56 }),
        // one hit as it goes
        System::Convergence => {
            let g = if l4 { 118 } else { 62 };
            (vec![g], g)
        }
        System::Upheaval => match (el, l4) {
            (128, false) => (vec![101, 121, 141], 147),
            (128, true) => (vec![101, 121, 141, 161], 167),
            (8, false) => (vec![49, 61, 100], 100),
            (8, true) => (vec![64, 72, 80, 96], 96),
            (32, true) => (vec![91, 111, 131, 151], 184),
            (_, false) => (vec![70, 90, 110], 132),
            (_, true) => (vec![70, 90, 110, 130], 152),
        },
        // the summoned one strikes once; the circle fades by 135 (later for some: the wind and
        // thunder ones were timed from records; the soil one's strike is drawn, 91-94)
        System::Summons => match (el, l4) {
            (4, false) => (vec![93], 135),
            (8, false) => (vec![128], 135),
            (64, false) => (vec![92], 135),
            (32, false) => (vec![210], 226),
            (64, true) => (vec![152], 169),
            _ => (vec![74], 135),
        },
        _ => (Vec::new(), made + 1),
    };
    (hits, gone)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::rng::Rng;

    struct Still;
    impl SpellView for Still {
        fn seen(&self, m: Mark) -> Option<Seen> {
            let pos = if matches!(m, Mark::Player(_)) { [0.0; 3] } else { [500.0, 0.0, 0.0] };
            Some(Seen { pos, width: 40.0, height: 100.0, dead: 0 })
        }
    }

    /// The frames a spell (an attack element `el`) hits on, and the frame it ends.
    fn run(id: i32, el: i32) -> (Vec<i32>, i32) {
        let param = Skill { ty: 0xC102 | el, target_range: 300.0, ..Default::default() };
        let mut sp = Spell::new(id, param, Mark::Enemy(1), [500.0, 0.0, 0.0], Some((Mark::Player(1), [0.0; 3])));
        let mut rng = Rng::new(1);
        let mut hits = Vec::new();
        for f in 0..400 {
            let calls = sp.main(&Still, &mut rng);
            if calls.iter().any(|c| matches!(c, Call::Damage { .. } | Call::DamageAt { .. } | Call::Damage2 { .. })) {
                hits.push(f);
            }
            // (held each frame until the last)
            assert_eq!(calls.iter().any(|c| matches!(c, Call::Hold { .. })), !sp.end, "spell {id} frame {f}");
            if sp.end {
                return (hits, f);
            }
        }
        panic!("spell {id} never ended");
    }

    #[test]
    fn attack_spells_hit_on_the_games_frames() {
        assert_eq!(run(198, 4), ((0..9).map(|k| 35 + 5 * k).collect(), 76)); // Tornado 2
        assert_eq!(run(199, 4), ((0..9).map(|k| 41 + 5 * k).collect(), 82)); // Tornado 3 (element)
        assert_eq!(run(273, 128), (vec![40], 40)); // Fall 1
        assert_eq!(run(274, 128), (vec![40, 60], 60)); // Fall 2
        assert_eq!(run(227, 16), (vec![26, 36, 46], 56)); // Fall 3 (rocks)
        assert_eq!(run(201, 4), (vec![49], 71)); // Upheaval 1
        assert_eq!(run(202, 4), (vec![49, 69], 91)); // Upheaval 2
        assert_eq!(run(213, 8), (vec![49], 54)); // Convergence 1
        assert_eq!(run(235, 16), (vec![62], 62)); // Convergence 3 (element)
        assert_eq!(run(253, 32), (vec![52], 62)); // Summons 1
        assert_eq!(run(255, 32), (vec![210], 226)); // Summons 3 (element)
    }
}
