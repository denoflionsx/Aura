//! A character's real stats and condition chances, as the game works them out each frame
//! (`ccChar::CalcReal`, `ccChar::ConditionBattleEffect`, game/src/source/common.cpp).
//!
//! - A player character: its record's `elm`, plus its gear (head, then body, arm, leg and the
//!   class's weapon, each added with a clamp to +-999), then its buffs (`temp`, the same clamp).
//! - An enemy or a boss: its table's `elm` plus its buffs, clamped to 0..32767.
//! - Condition chances: the highest any piece of gear (or the monster's table) gives.

use crate::{BattleAbility, BattleEffect, Element, Equipment, EquipmentTables, Tables};
use imoq_rules::damage::Conditions;

pub const MAX_STAT: i32 = 999;

fn add(d: &mut i32, s: i32, lo: i32, hi: i32) {
    // (the game adds into a short)
    *d = (*d + s).clamp(lo, hi);
}

/// `ccAddParamElement`: s added into d, each field clamped to lo..hi.
pub fn add_element(d: &mut Element, s: &Element, lo: i32, hi: i32) {
    let (db, sb): (&mut BattleAbility, &BattleAbility) = (&mut d.battle_ability, &s.battle_ability);
    for (x, y) in [
        (&mut db.p_atk, sb.p_atk),
        (&mut db.p_def, sb.p_def),
        (&mut db.p_hit, sb.p_hit),
        (&mut db.p_eva, sb.p_eva),
        (&mut db.m_atk, sb.m_atk),
        (&mut db.m_def, sb.m_def),
        (&mut db.m_hit, sb.m_hit),
        (&mut db.m_eva, sb.m_eva),
    ] {
        add(x, y, lo, hi);
    }
    let (da, sa) = (&mut d.attribute, &s.attribute);
    for (x, y) in [(&mut da.soil, sa.soil), (&mut da.water, sa.water), (&mut da.fire, sa.fire), (&mut da.wind, sa.wind), (&mut da.thunder, sa.thunder), (&mut da.dark, sa.dark)] {
        add(x, y, lo, hi);
    }
    add(&mut d.tolerance.spirit, s.tolerance.spirit, lo, hi);
    add(&mut d.tolerance.body, s.tolerance.body, lo, hi);
}

/// A player character's gear, as table indices (`ccEquipment`), and its class (job 0-5).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Gear {
    pub head: i32,
    pub body: i32,
    pub arm: i32,
    pub leg: i32,
    pub weapon: i32,
    pub job: i32,
}

fn piece(table: &[Equipment], i: i32) -> Option<&Equipment> {
    usize::try_from(i).ok().and_then(|i| table.get(i))
}

impl Gear {
    /// The pieces in the game's order (head, body, arm, leg, weapon); a missing one is skipped.
    pub fn pieces<'a>(&self, eq: &'a EquipmentTables) -> Vec<&'a Equipment> {
        [piece(&eq.head, self.head), piece(&eq.body, self.body), piece(&eq.arm, self.arm), piece(&eq.leg, self.leg), eq.weapon(self.job, self.weapon)]
            .into_iter()
            .flatten()
            .collect()
    }
}

/// `CalcReal` for a player character: its real stats from its record's elm, gear and buffs.
pub fn player_real(tables: &Tables, elm: &Element, gear: &Gear, temp: &Element) -> Element {
    let pieces = gear.pieces(&tables.equipment);
    let mut tune = pieces.first().map(|p| p.elm).unwrap_or_default();
    for p in pieces.iter().skip(1) {
        add_element(&mut tune, &p.elm, -MAX_STAT, MAX_STAT);
    }
    let mut real = *elm;
    add_element(&mut real, &tune, -MAX_STAT, MAX_STAT);
    add_element(&mut real, temp, -MAX_STAT, MAX_STAT);
    real
}

/// `CalcReal` for an enemy or a boss: its table's elm and its buffs.
pub fn monster_real(elm: &Element, temp: &Element) -> Element {
    let mut real = *elm;
    add_element(&mut real, temp, 0, 32767);
    real
}

fn merge(c: &mut Conditions, b: &BattleEffect) {
    c.drain_hp = c.drain_hp.max(b.drain_hp);
    c.drain_sp = c.drain_sp.max(b.drain_sp);
    c.critical = c.critical.max(b.critical);
    c.dying = c.dying.max(b.dying);
    c.invincible = c.invincible.max(b.invincible);
}

/// `ConditionBattleEffect` for a player character: the highest chance its gear gives.
pub fn player_conditions(tables: &Tables, gear: &Gear) -> Conditions {
    let mut c = Conditions::default();
    for p in gear.pieces(&tables.equipment) {
        merge(&mut c, &p.beff);
    }
    c
}

/// `ConditionBattleEffect` for a monster: its table's.
pub fn monster_conditions(beff: &BattleEffect) -> Conditions {
    let mut c = Conditions::default();
    merge(&mut c, beff);
    c
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::Attribute;

    fn eq(p_atk: i32, critical: i32) -> Equipment {
        Equipment {
            elm: Element { battle_ability: BattleAbility { p_atk, ..Default::default() }, attribute: Attribute { fire: 5, ..Default::default() }, ..Default::default() },
            beff: BattleEffect { critical, ..Default::default() },
            ..Default::default()
        }
    }

    fn tables() -> Tables {
        let mut t = Tables::default();
        t.equipment.head = vec![eq(0, 0), eq(10, 5)];
        t.equipment.body = vec![eq(600, 0)];
        t.equipment.arm = vec![eq(600, 20)];
        t.equipment.leg = vec![eq(1, 0)];
        t.equipment.weapons[2] = vec![eq(0, 0), eq(50, 10)];
        t
    }

    /// A weapon a mod adds (weapons.json) counts as the game's do, for its own class only.
    #[test]
    fn a_mods_weapon_counts() {
        let mut t = tables();
        t.equipment.added.weapons.insert((2, 20610), eq(400, 0));
        let gear = |weapon, job| Gear { head: -1, body: -1, arm: -1, leg: -1, weapon, job };
        let atk = |g: Gear| player_real(&t, &Element::default(), &g, &Element::default()).battle_ability.p_atk;
        assert!(atk(gear(20610, 2)) > atk(gear(1, 2)));
        assert_eq!(gear(20610, 2).pieces(&t.equipment).len(), 1);
        assert_eq!(gear(20610, 1).pieces(&t.equipment).len() + gear(20611, 2).pieces(&t.equipment).len(), 0);
    }

    #[test]
    fn gear_adds_with_the_clamp() {
        let t = tables();
        let gear = Gear { head: 1, body: 0, arm: 0, leg: 0, weapon: 1, job: 2 };
        let elm = Element { battle_ability: BattleAbility { p_atk: 100, ..Default::default() }, ..Default::default() };
        let real = player_real(&t, &elm, &gear, &Element::default());
        // tune: 10 + 600 + 600 -> 999 (clamped), + 1 -> 999, + 50 -> 999; real 100 + 999 -> 999
        assert_eq!(real.battle_ability.p_atk, 999);
        assert_eq!(real.attribute.fire, 25);
    }

    #[test]
    fn gear_conditions_take_the_highest() {
        let t = tables();
        let gear = Gear { head: 1, body: 0, arm: 0, leg: 0, weapon: 1, job: 2 };
        assert_eq!(player_conditions(&t, &gear).critical, 20);
    }

    #[test]
    fn monster_buffs_floor_at_zero() {
        let elm = Element { battle_ability: BattleAbility { p_def: 10, ..Default::default() }, ..Default::default() };
        let temp = Element { battle_ability: BattleAbility { p_def: -50, ..Default::default() }, ..Default::default() };
        assert_eq!(monster_real(&elm, &temp).battle_ability.p_def, 0);
    }
}
