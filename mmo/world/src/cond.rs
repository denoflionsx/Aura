//! Conditions as the game keeps them (docs/mmo-server.md, milestone 4g): `ccCondition`'s timers
//! and `temp`/`time`, the raised or lowered stats with theirs (common.h); `ConditionTimeCount`
//! (common.cpp), which runs them down each frame; and `_ccSkillModifyCondition` (skill.cpp),
//! what each condition skill sets.

use imoq_data::{Element, Skill};

/// The game's frames per condition (skill.cpp): players', then enemies' where they differ.
pub const REGENE_SP_TIME: i16 = 90 * 60;
pub const REGENE_HP_TIME: i16 = 90 * 60;
pub const SPEED_UP_TIME: i16 = 150 * 60;
pub const ABILITY_UP_TIME: i16 = 150 * 60;
pub const ATTRIBUTE_UP_TIME: i16 = 150 * 60;
pub const CURSE_TIME: i16 = 90 * 60;
pub const SLEEP_TIME: i16 = 450;
pub const CONFUSION_TIME: i16 = 5 * 60;
pub const CHARM_TIME: i16 = 5 * 60;
pub const POISON_TIME: i16 = 90 * 60;
pub const PARALYSIS_TIME: i16 = 450;
pub const SPEED_DOWN_TIME: i16 = 15 * 60;
pub const ATTRIBUTE_DOWN_TIME: i16 = 15 * 60;
pub const ABILITY_DOWN_TIME: i16 = 15 * 60;
pub const ENEMY_SLEEP_TIME: i16 = 15 * 60;
pub const ENEMY_CONFUSION_TIME: i16 = 10 * 60;
pub const ENEMY_CHARM_TIME: i16 = 10 * 60;
pub const ENEMY_PARALYSIS_TIME: i16 = 15 * 60;
pub const ENEMY_SPEED_DOWN_TIME: i16 = 30 * 60;
pub const ENEMY_ATTRIBUTE_DOWN_TIME: i16 = 30 * 60;
pub const ENEMY_ABILITY_DOWN_TIME: i16 = 30 * 60;

/// `ccCondition`'s timers (in frames; `hold` a flag) and `speedValue`, with `temp` and `time`.
/// (critical, dying, drain and invincible are the gear's or the table's: `Conditions`.)
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct State {
    pub hold: i16,
    pub regene_sp: i16,
    pub curse: i16,
    pub sleep: i16,
    pub confusion: i16,
    pub charm: i16,
    pub regene_hp: i16,
    pub poison: i16,
    pub paralysis: i16,
    pub speed: i16,
    pub speed_value: f32,
    /// What skills raised or lowered (`temp`), and for how long (`time`).
    pub temp: Element,
    pub time: Element,
}

impl Default for State {
    fn default() -> State {
        State {
            hold: 0,
            regene_sp: 0,
            curse: 0,
            sleep: 0,
            confusion: 0,
            charm: 0,
            regene_hp: 0,
            poison: 0,
            paralysis: 0,
            speed: 0,
            speed_value: 1.0,
            temp: Element::default(),
            time: Element::default(),
        }
    }
}

/// Whose `ConditionTimeCount` it is: SP comes back differently.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Who {
    Enemy,
    /// A player character: whether gear quickens SP (`CheckSpRegeneSpeed`) and whether in a fight.
    Player { quick_sp: bool, in_battle: bool, no_death: bool },
}

/// What a frame's count did, in order: a hit on itself (`EntryAffect`: 3 poison, 4 a curse's SP,
/// 9 HP back, 10 SP back), or SP coming back of itself (not a hit).
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Tick {
    Affect { t: i32, p0: i32 },
    Sp(i32),
}

/// One stat's timer (`time`) and amount (`temp`): when the timer runs out, the amount goes.
fn count(time: &mut i32, temp: &mut i32) {
    if *time > 0 {
        *time = (*time as i16 - 1) as i32;
        if *time == 0 {
            *temp = 0;
        }
    } else if *time < 0 {
        *time = 0;
        *temp = 0;
    }
}

fn down(t: &mut i16) {
    if *t > 0 {
        *t -= 1;
    } else if *t < 0 {
        *t = 0;
    }
}

impl State {
    /// `ConditionTimeCount` (common.cpp): the timers run down and the ticks come due. `frame` is
    /// the game's frame count (`ccSys->count`). (Poison waits while a menu is up in the game;
    /// on the server none ever is.)
    pub fn time_count(&mut self, who: Who, max_hp: i32, max_sp: i32, frame: u32) -> Vec<Tick> {
        let (tb, ti) = (&mut self.temp.battle_ability, &mut self.time.battle_ability);
        count(&mut ti.p_atk, &mut tb.p_atk);
        count(&mut ti.p_def, &mut tb.p_def);
        count(&mut ti.p_hit, &mut tb.p_hit);
        count(&mut ti.m_atk, &mut tb.m_atk);
        count(&mut ti.m_def, &mut tb.m_def);
        count(&mut ti.m_hit, &mut tb.m_hit);
        let (ta, ia) = (&mut self.temp.attribute, &mut self.time.attribute);
        count(&mut ia.soil, &mut ta.soil);
        count(&mut ia.water, &mut ta.water);
        count(&mut ia.fire, &mut ta.fire);
        count(&mut ia.wind, &mut ta.wind);
        count(&mut ia.thunder, &mut ta.thunder);
        count(&mut ia.dark, &mut ta.dark);
        down(&mut self.sleep);
        down(&mut self.confusion);
        down(&mut self.charm);
        down(&mut self.paralysis);
        if self.speed > 0 {
            self.speed -= 1;
            if self.speed == 0 {
                self.speed_value = 1.0;
            }
        } else if self.speed < 0 {
            self.speed = 0;
            self.speed_value = 1.0;
        }
        let mut out = Vec::new();
        if self.regene_hp != 0 {
            self.regene_hp -= 1;
            if self.regene_hp % 60 == 0 {
                out.push(Tick::Affect { t: 9, p0: (max_hp / 50).max(1) });
            }
        }
        if self.poison != 0 {
            self.poison -= 1;
            if self.poison % 90 == 0 && !matches!(who, Who::Player { no_death: true, .. }) {
                out.push(Tick::Affect { t: 3, p0: (max_hp / 100).max(1) });
            }
        }
        if self.curse == 0 && frame % 60 == 0 {
            let div = match who {
                Who::Enemy => 50,
                Who::Player { quick_sp: true, in_battle: true, .. } => 50,
                Who::Player { quick_sp: true, in_battle: false, .. } => 20,
                Who::Player { quick_sp: false, in_battle: true, .. } => 100,
                Who::Player { quick_sp: false, in_battle: false, .. } => 33,
            };
            out.push(Tick::Sp((max_sp / div).max(1)));
        }
        if self.regene_sp != 0 {
            self.regene_sp -= 1;
            if self.regene_sp % 60 == 0 {
                out.push(Tick::Affect { t: 10, p0: (max_sp / 50).max(1) });
            }
        }
        if self.curse != 0 {
            self.curse -= 1;
            if self.curse % 90 == 0 {
                out.push(Tick::Affect { t: 4, p0: (max_sp / 100).max(1) });
            }
        }
        out
    }

    /// `ClearCondition` with `temp` and `time` cleared.
    pub fn clear(&mut self) {
        *self = State::default();
    }

    /// The skill-made part as the snapshots' condition bits want it (paralysis, sleep, hold,
    /// charm, confusion).
    pub fn mad(&self) -> bool {
        self.charm != 0 || self.confusion != 0
    }

    pub fn still(&self) -> bool {
        self.paralysis != 0 || self.sleep != 0
    }
}

/// `ccCheckTargetConditionBySkill`: whether the target already holds what skill `sid` would
/// give (an enemy's AI passes it over).
pub fn holds(st: &State, sid: i32) -> bool {
    let (b, a) = (&st.temp.battle_ability, &st.temp.attribute);
    match sid {
        156 => st.poison > 0,
        157 => st.paralysis > 0,
        158 => st.speed_value > 0.0 && st.speed != 0,
        159 => st.charm > 0,
        160 => st.sleep > 0,
        161 => st.confusion > 0,
        162 => st.curse > 0,
        163 => b.p_atk < 0,
        164 => b.p_def < 0,
        165 => b.p_hit < 0,
        166 => b.m_atk < 0,
        167 => b.m_def < 0,
        168 => b.m_hit < 0,
        169 => a.soil < 0,
        170 => a.water < 0,
        171 => a.fire < 0,
        172 => a.wind < 0,
        173 => a.thunder < 0,
        174 => a.dark < 0,
        175 => st.regene_hp != 0,
        176 => st.regene_sp != 0,
        177 => st.speed_value > 1.0 && st.speed != 0,
        181 => b.p_atk > 0,
        182 => b.p_def > 0,
        183 => b.p_hit > 0,
        184 => b.m_atk > 0,
        185 => b.m_def > 0,
        186 => b.m_hit > 0,
        187 => a.soil > 0,
        188 => a.water > 0,
        189 => a.fire > 0,
        190 => a.wind > 0,
        191 => a.thunder > 0,
        192 => a.dark > 0,
        _ => false,
    }
}

/// What a condition skill did to its target (`_ccSkillModifyCondition`), as the hit it tells:
/// `EntryAffect` 0x11 (a buff), 0x12 (an ailment), or 3 with -1 (already held: it failed).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Took {
    Buff,
    Ailment,
    Held,
    /// Not a condition skill.
    Nothing,
}

impl Took {
    /// The `EntryAffect` kind and its p0.
    pub fn affect(self) -> Option<(i32, i32)> {
        match self {
            Took::Buff => Some((0x11, 0)),
            Took::Ailment => Some((0x12, 0)),
            Took::Held => Some((3, -1)),
            Took::Nothing => None,
        }
    }
}

/// `_ccSkillModifyCondition`: skill `id` (its table row `sk`) on a target, an enemy's timers when
/// `enemy`.
pub fn modify(st: &mut State, id: i32, sk: &Skill, enemy: bool) -> Took {
    let pick = |e: i16, p: i16| if enemy { e } else { p };
    let (tb, ib) = (&mut st.temp.battle_ability, &mut st.time.battle_ability);
    let (ta, ia) = (&mut st.temp.attribute, &mut st.time.attribute);
    let a = &sk.attribute;
    let down_t = pick(ENEMY_ABILITY_DOWN_TIME, ABILITY_DOWN_TIME) as i32;
    let adown_t = pick(ENEMY_ATTRIBUTE_DOWN_TIME, ATTRIBUTE_DOWN_TIME) as i32;
    let up_t = ABILITY_UP_TIME as i32;
    let aup_t = ATTRIBUTE_UP_TIME as i32;
    match id {
        0x9C => {
            st.poison = POISON_TIME;
            Took::Ailment
        }
        0x9D => {
            if st.paralysis != 0 {
                return Took::Held;
            }
            st.paralysis = pick(ENEMY_PARALYSIS_TIME, PARALYSIS_TIME);
            Took::Ailment
        }
        0x9E => {
            st.speed = pick(ENEMY_SPEED_DOWN_TIME, SPEED_DOWN_TIME);
            st.speed_value = 0.5;
            Took::Ailment
        }
        0xB1 => {
            st.speed = SPEED_UP_TIME;
            st.speed_value = 1.75;
            Took::Buff
        }
        0x9F => {
            if st.charm != 0 {
                return Took::Held;
            }
            st.charm = pick(ENEMY_CHARM_TIME, CHARM_TIME);
            Took::Ailment
        }
        0xA1 => {
            if st.confusion != 0 {
                return Took::Held;
            }
            st.confusion = pick(ENEMY_CONFUSION_TIME, CONFUSION_TIME);
            Took::Ailment
        }
        0xA0 => {
            if st.sleep != 0 {
                return Took::Held;
            }
            st.sleep = pick(ENEMY_SLEEP_TIME, SLEEP_TIME);
            Took::Ailment
        }
        0xA2 => {
            st.curse = CURSE_TIME;
            Took::Ailment
        }
        0xA3 => {
            ib.p_atk = down_t;
            tb.p_atk = sk.atk;
            Took::Ailment
        }
        0xB5 | 0x12A => {
            tb.p_atk = sk.atk;
            ib.p_atk = up_t;
            Took::Buff
        }
        0xA4 => {
            ib.p_def = down_t;
            tb.p_def = sk.atk;
            Took::Ailment
        }
        0xB6 | 0x12B => {
            tb.p_def = sk.atk;
            ib.p_def = up_t;
            Took::Buff
        }
        0xA5 => {
            ib.p_hit = down_t;
            tb.p_hit = sk.hit;
            Took::Ailment
        }
        0xB7 | 0x12C => {
            tb.p_hit = sk.hit;
            ib.p_hit = up_t;
            Took::Buff
        }
        0xA6 => {
            ib.m_atk = down_t;
            tb.m_atk = sk.atk;
            Took::Ailment
        }
        0xB8 | 0x12D => {
            tb.m_atk = sk.atk;
            ib.m_atk = up_t;
            Took::Buff
        }
        0xA7 => {
            ib.m_def = down_t;
            tb.m_def = sk.atk;
            Took::Ailment
        }
        0xB9 | 0x12E => {
            tb.m_def = sk.atk;
            ib.m_def = up_t;
            Took::Buff
        }
        0xA8 => {
            ib.m_hit = down_t;
            tb.m_hit = sk.hit;
            Took::Ailment
        }
        0xBA | 0x12F => {
            tb.m_hit = sk.hit;
            ib.m_hit = up_t;
            Took::Buff
        }
        0xA9 => {
            ia.soil = adown_t;
            ta.soil = a.soil;
            Took::Ailment
        }
        0xBB => {
            ta.soil = a.soil;
            ia.soil = aup_t;
            Took::Buff
        }
        0xAA => {
            ia.water = adown_t;
            ta.water = a.water;
            Took::Ailment
        }
        0xBC => {
            ta.water = a.water;
            ia.water = aup_t;
            Took::Buff
        }
        0xAB => {
            ia.fire = adown_t;
            ta.fire = a.fire;
            Took::Ailment
        }
        0xBD => {
            ta.fire = a.fire;
            ia.fire = aup_t;
            Took::Buff
        }
        0xAC => {
            ia.wind = adown_t;
            ta.wind = a.wind;
            Took::Ailment
        }
        0xBE => {
            ta.wind = a.wind;
            ia.wind = aup_t;
            Took::Buff
        }
        0xAD => {
            ia.thunder = adown_t;
            ta.thunder = a.thunder;
            Took::Ailment
        }
        0xBF => {
            ta.thunder = a.thunder;
            ia.thunder = aup_t;
            Took::Buff
        }
        0xAE => {
            ia.dark = adown_t;
            ta.dark = a.dark;
            Took::Ailment
        }
        0xC0 => {
            ta.dark = a.dark;
            ia.dark = aup_t;
            Took::Buff
        }
        0xAF | 0x128 => {
            st.regene_hp = REGENE_HP_TIME;
            Took::Buff
        }
        0xB0 | 0x129 => {
            st.regene_sp = REGENE_SP_TIME;
            Took::Buff
        }
        _ => Took::Nothing,
    }
}

/// `ccCheckConditionSkillSuccess`'s rule: which tolerance resists skill `s` (body, spirit, or
/// none).
pub fn resisted_by(s: i32) -> Option<bool> {
    if (156..=158).contains(&s) || (163..=165).contains(&s) || (169..=174).contains(&s) {
        Some(true)
    } else if (159..=162).contains(&s) || (166..=168).contains(&s) {
        Some(false)
    } else {
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn poison_ticks_every_90_frames_and_sp_returns() {
        let mut st = State { poison: 181, ..State::default() };
        let mut hits = 0;
        for f in 1..=181u32 {
            for t in st.time_count(Who::Enemy, 1000, 100, f) {
                if let Tick::Affect { t: 3, p0 } = t {
                    assert_eq!(p0, 10);
                    hits += 1;
                }
            }
        }
        assert_eq!(hits, 3); // at 180, 90, 0 left
        assert_eq!(st.poison, 0);
    }

    #[test]
    fn a_lowered_stat_goes_with_its_timer() {
        let mut st = State::default();
        let sk = Skill { atk: -30, ..Skill::default() };
        assert_eq!(modify(&mut st, 0xA3, &sk, true), Took::Ailment);
        assert_eq!((st.temp.battle_ability.p_atk, st.time.battle_ability.p_atk), (-30, ENEMY_ABILITY_DOWN_TIME as i32));
        for f in 0..ENEMY_ABILITY_DOWN_TIME as u32 {
            st.time_count(Who::Enemy, 1, 1, f);
        }
        assert_eq!((st.temp.battle_ability.p_atk, st.time.battle_ability.p_atk), (0, 0));
        assert_eq!(modify(&mut st, 0x9D, &sk, false), Took::Ailment);
        assert_eq!(modify(&mut st, 0x9D, &sk, false), Took::Held);
        assert_eq!(st.paralysis, PARALYSIS_TIME);
    }
}

// ---- players' conditions on the server (4g3): the wire note, its signature, the judge ----

/// `ConditionNote` (net_actions.cpp, `#pragma pack(1)`, 100 bytes): `ccCondition` dead to speed
/// as timers, `speedValue`, then `temp` and `time` (`ccCharParamElement`: the battle abilities, the
/// attributes, the tolerances). What `kCondUp` and `kCond` carry (docs/wire-protocol.md, 4.6).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Note {
    pub cond: [i16; 16],
    pub speed_value: f32,
    pub temp: [i16; 16],
    pub time: [i16; 16],
}

impl Default for Note {
    fn default() -> Note {
        Note { cond: [0; 16], speed_value: 1.0, temp: [0; 16], time: [0; 16] }
    }
}

pub const NOTE_SIZE: usize = 100;
/// `kCondUp`'s claims: what changed the player's conditions lately (presence.h).
pub const CLAIM_CURE: u8 = 1;
pub const CLAIM_SKILL: u8 = 2;

/// `ccCondition`'s order: the indices of the gear's battle effects, refilled every frame by
/// each game itself (`ConditionBattleEffect`), not judged.
const EFFECTS: [usize; 5] = [2, 3, 4, 5, 6];

/// The conditions an enemy's (or poison's) work sets: the player's game says when they end only
/// with a cure or as they run out (`server_world.cpp: ailment`).
fn ailment(k: usize) -> bool {
    matches!(k, 1 | 5 | 8 | 9 | 10 | 11 | 13 | 14)
}

fn element_values(e: &Element) -> [i32; 16] {
    let (b, a, t) = (&e.battle_ability, &e.attribute, &e.tolerance);
    [b.p_atk, b.p_def, b.p_hit, b.p_eva, b.m_atk, b.m_def, b.m_hit, b.m_eva, a.soil, a.water, a.fire, a.wind, a.thunder, a.dark, t.spirit, t.body]
}

fn element_from(v: &[i16; 16]) -> Element {
    let mut e = Element::default();
    let (b, a, t) = (&mut e.battle_ability, &mut e.attribute, &mut e.tolerance);
    let w: [&mut i32; 16] = [
        &mut b.p_atk,
        &mut b.p_def,
        &mut b.p_hit,
        &mut b.p_eva,
        &mut b.m_atk,
        &mut b.m_def,
        &mut b.m_hit,
        &mut b.m_eva,
        &mut a.soil,
        &mut a.water,
        &mut a.fire,
        &mut a.wind,
        &mut a.thunder,
        &mut a.dark,
        &mut t.spirit,
        &mut t.body,
    ];
    for (d, s) in w.into_iter().zip(v) {
        *d = *s as i32;
    }
    e
}

impl Note {
    pub fn parse(d: &[u8]) -> Option<Note> {
        if d.len() != NOTE_SIZE {
            return None;
        }
        let s = |i: usize| i16::from_le_bytes([d[i], d[i + 1]]);
        let mut n = Note { speed_value: f32::from_le_bytes([d[32], d[33], d[34], d[35]]), ..Note::default() };
        for k in 0..16 {
            n.cond[k] = s(k * 2);
            n.temp[k] = s(36 + k * 2);
            n.time[k] = s(68 + k * 2);
        }
        Some(n)
    }

    pub fn encode(&self) -> [u8; NOTE_SIZE] {
        let mut d = [0u8; NOTE_SIZE];
        for k in 0..16 {
            d[k * 2..k * 2 + 2].copy_from_slice(&self.cond[k].to_le_bytes());
            d[36 + k * 2..38 + k * 2].copy_from_slice(&self.temp[k].to_le_bytes());
            d[68 + k * 2..70 + k * 2].copy_from_slice(&self.time[k].to_le_bytes());
        }
        d[32..36].copy_from_slice(&self.speed_value.to_le_bytes());
        d
    }

    /// `signature` (net_actions.cpp): which conditions are on. Bit k for `ccCondition` field k,
    /// bit 0 for faster, bits 16 + 2k (raised) and 17 + 2k (lowered) for each of the sixteen
    /// stats.
    pub fn sig(&self) -> u64 {
        let mut sig = 0u64;
        for k in 1..16 {
            if self.cond[k] != 0 {
                sig |= 1 << k;
            }
        }
        for k in 0..16 {
            if self.time[k] != 0 && self.temp[k] != 0 {
                sig |= 1 << (16 + k * 2 + usize::from(self.temp[k] <= 0));
            }
        }
        if self.cond[15] != 0 && self.speed_value > 1.0 {
            sig |= 1;
        }
        sig
    }
}

impl State {
    /// As a note, with the gear's battle effects as the player's game last told them.
    pub fn to_note(&self, effects: [i16; 5]) -> Note {
        let mut cond = [0i16; 16];
        cond[1] = self.hold;
        for (k, v) in EFFECTS.iter().zip(effects) {
            cond[*k] = v;
        }
        cond[7] = self.regene_sp;
        cond[8] = self.curse;
        cond[9] = self.sleep;
        cond[10] = self.confusion;
        cond[11] = self.charm;
        cond[12] = self.regene_hp;
        cond[13] = self.poison;
        cond[14] = self.paralysis;
        cond[15] = self.speed;
        let short = |v: [i32; 16]| v.map(|x| x as i16);
        Note { cond, speed_value: self.speed_value, temp: short(element_values(&self.temp)), time: short(element_values(&self.time)) }
    }

    pub fn from_note(n: &Note) -> State {
        let c = &n.cond;
        State {
            hold: c[1],
            regene_sp: c[7],
            curse: c[8],
            sleep: c[9],
            confusion: c[10],
            charm: c[11],
            regene_hp: c[12],
            poison: c[13],
            paralysis: c[14],
            speed: c[15],
            speed_value: n.speed_value,
            temp: element_from(&n.temp),
            time: element_from(&n.time),
        }
    }
}

/// `judge_cond` (the C++ server's, server_world.cpp): what the server takes of a player's
/// report `n`, given its own `now` and their previous report `last`. A new ailment or lowered
/// stat is taken always; a gain (a buff, regeneration, haste) only with a condition skill claimed
/// or while it was already on (its timer); an ailment or lowered stat gone only with a cure
/// claimed or when it was about to run out (under a second left in their last report). The gear's
/// battle effects are their game's own. Returns what is taken and, if anything wasn't, why.
pub fn judge(now: &Note, last: &Note, n: &Note, claims: u8) -> (Note, Option<&'static str>) {
    let (cure, skill) = (claims & CLAIM_CURE != 0, claims & CLAIM_SKILL != 0);
    let mut j = *now;
    let mut refused = None;
    for k in 1..15 {
        if EFFECTS.contains(&k) {
            j.cond[k] = n.cond[k];
            continue;
        }
        let (was, is) = (now.cond[k] != 0, n.cond[k] != 0);
        let ran_out = last.cond[k] > 0 && last.cond[k] <= 60;
        if is && (ailment(k) || skill || was) {
            j.cond[k] = n.cond[k];
        } else if is {
            refused = Some("a gain no skill gave");
        } else if was && (!ailment(k) || cure || ran_out) {
            j.cond[k] = 0;
        } else if was {
            refused = Some("an ailment gone without a cure");
        }
    }
    // speed: slower is a loss, faster a gain (one timer, cond 15, and its value)
    let slow = |x: &Note| x.cond[15] != 0 && x.speed_value < 1.0;
    let fast = |x: &Note| x.cond[15] != 0 && x.speed_value > 1.0;
    if slow(n) || (fast(n) && (skill || fast(now))) {
        j.cond[15] = n.cond[15];
        j.speed_value = n.speed_value;
    } else if fast(n) {
        refused = Some("haste no skill gave");
    } else if (slow(now) && (cure || (last.cond[15] > 0 && last.cond[15] <= 60))) || fast(now) {
        j.cond[15] = 0;
        j.speed_value = 1.0;
    } else if slow(now) {
        refused = Some("slowness gone without a cure");
    }
    // raised and lowered stats
    for k in 0..16 {
        let (was, is) = (now.time[k] != 0 && now.temp[k] != 0, n.time[k] != 0 && n.temp[k] != 0);
        if is && (n.temp[k] < 0 || skill || (was && now.temp[k] > 0)) {
            j.temp[k] = n.temp[k];
            j.time[k] = n.time[k];
        } else if is {
            refused = Some("a raised stat no skill gave");
        } else if was && (now.temp[k] > 0 || cure || (last.time[k] > 0 && last.time[k] <= 60)) {
            j.temp[k] = 0;
            j.time[k] = 0;
        } else if was {
            refused = Some("a lowered stat gone without a cure");
        }
    }
    (j, refused)
}

#[cfg(test)]
mod note_tests {
    use super::*;

    #[test]
    fn a_note_round_trips_and_signs_as_the_client() {
        let mut st = State { poison: 100, speed: 50, speed_value: 0.5, ..State::default() };
        st.temp.battle_ability.p_def = -20;
        st.time.battle_ability.p_def = 300;
        st.temp.tolerance.body = 10;
        st.time.tolerance.body = 30;
        let n = st.to_note([0, 0, 7, 0, 0]);
        let back = Note::parse(&n.encode()).unwrap();
        assert_eq!(back, n);
        assert_eq!(State::from_note(&back), st);
        // poison bit 13, slower (no bit 0), p_def lowered (17 + 2), tolerance body raised (16 + 30),
        // critical (4) from the gear
        assert_eq!(n.sig(), 1 << 13 | 1 << 15 | 1 << 19 | 1 << 46 | 1 << 4);
    }

    #[test]
    fn holds_reads_what_a_skill_would_give() {
        let mut st = State::default();
        assert!(!holds(&st, 156));
        st.poison = 10;
        assert!(holds(&st, 156));
        st.temp.attribute.fire = -5;
        assert!(holds(&st, 171) && !holds(&st, 189));
    }
}
