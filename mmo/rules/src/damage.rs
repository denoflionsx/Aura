//! A hit's damage: `ccChar::CalcBattleDamage` (game/src/source/common.cpp), rewritten.
//!
//! Kept to the game's arithmetic exactly: C `int` maths (truncating division, the `short` fields
//! the game stores PP in), the float multiply by `mag`, and the order the game does things in,
//! quirks included:
//! - a draw is taken for the hit roll even when the attacker's kind then fixes the roll at 100;
//! - `h > 0` (a given roll) counts as `h < 0` afterwards: the game sets `h = -1`;
//! - a boss's physical PP damage is capped before `mag`, its magic PP damage after;
//! - an element's damage when the target is at the attribute cap adds at least 1 recovery, even
//!   when the skill carries none of that element;
//! - the dying check reads the target as an enemy whatever its type (`ent`): on a player that
//!   lands on their loaded weapon, so it holds for them too (an attacker's dying takes 3/4 HP).

use crate::Draws;

pub const MAX_STAT: i32 = 999;
pub const MAX_DAMAGE: i32 = 9999;

/// `ccBattleAbility`: physical and magic attack, defence, hit and evasion.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Abilities {
    pub p_atk: i32,
    pub p_def: i32,
    pub p_hit: i32,
    pub p_eva: i32,
    pub m_atk: i32,
    pub m_def: i32,
    pub m_hit: i32,
    pub m_eva: i32,
}

/// `ccAttribute`: soil, water, fire, wind, thunder, dark.
pub type Attributes = [i32; 6];

/// Which parameter block the game reads for a character type (its order: player characters,
/// then enemies, then bosses).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    /// Anything else (a gimmick): the defaults, and a hit roll of 100.
    None,
    Player,
    Enemy,
    Boss,
}

impl Kind {
    pub fn of(ty: i32) -> Kind {
        if ty & 7 != 0 {
            Kind::Player
        } else if ty & 0x60 != 0 {
            Kind::Enemy
        } else if ty & 0x80 != 0 {
            Kind::Boss
        } else {
            Kind::None
        }
    }
}

/// The attacker's conditions the rule reads (`ccCondition`), as chances in percent.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Conditions {
    pub critical: i32,
    pub dying: i32,
    pub drain_hp: i32,
    pub drain_sp: i32,
    pub invincible: i32,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Attacker {
    pub ty: i32,
    /// Its battle abilities and attributes (`real`): None for kind None, which uses the defaults.
    pub abilities: Option<(Abilities, Attributes)>,
    pub conditions: Conditions,
    /// A player character's `noDeathFlag`: its hits fill no PP gauge.
    pub no_death: bool,
}

/// An enemy's or a boss's table values (`ccEnemyParamData`, `ccBossParamData`).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Table {
    /// `elm`: the values at or above which an `Exdefense` bit blocks.
    pub abilities: Abilities,
    pub attributes: Attributes,
    pub exdefense: i32,
    pub max_pp: i32,
    pub p_def_pp: i32,
    pub m_def_pp: i32,
    /// Enemies: `ccCheckDrainEnemy`; when set, hits fill no PP gauge.
    pub drain_check: bool,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Target {
    pub ty: i32,
    pub hp: i32,
    pub sp: i32,
    pub abilities: Abilities,
    pub attributes: Attributes,
    /// Its own `condition.invincible`.
    pub invincible: i32,
    /// `((ccEnemy*)t)->entParam.entRoot` set, read whatever the target's type.
    pub ent: bool,
    /// Enemies and bosses.
    pub table: Option<Table>,
    /// Enemies and bosses: the PP gauge and its protection count.
    pub pp: i32,
    pub pp_count: i32,
}

/// The parts of `ccSkillParam` the rule reads.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Skill {
    pub atk: i32,
    pub hit: i32,
    pub attributes: Attributes,
    /// Bit 0 physical, bit 1 magic, bits 2-7 the elements (soil to dark).
    pub ty: i32,
    pub cost: i32,
    /// `dmgRate`, percent.
    pub rate: i32,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Hit {
    pub by: Attacker,
    pub to: Target,
    pub skill: Skill,
    pub mag: f32,
    /// The hit roll: negative draws one, 0 is a sure hit, positive is the roll itself.
    pub h: i32,
    /// `ccMenu->forbid`: hits fill no PP gauge.
    pub forbid: bool,
    /// `saveData->plcol`: PP gauges are in play.
    pub plcol: bool,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Outcome {
    /// The damage: -1 a miss (or no hit possible), 0 blocked.
    pub dmg: i32,
    /// HP the target recovers (it absorbs an element it's at the cap of).
    pub rec: i32,
    /// Enemies and bosses: the PP gauge and protection count after the hit.
    pub pp: Option<(i32, i32)>,
    /// The PP gauge filled: the target's protection broke.
    pub protect: bool,
    pub critical: bool,
    /// HP and SP the attacker drains (Drain HP, Drain SP).
    pub drain_hp: Option<i32>,
    pub drain_sp: Option<i32>,
    /// How the hit roll went, for logs: `None` when no roll was made.
    pub roll: Option<HitRoll>,
}

/// The hit roll's parts: the draw (0-100; under 5 misses, 95 up hits) and the bonus added to it
/// otherwise, `(hit + skill_hit - evasion * 2 / 3) / 10`; it hits at 50 or more.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct HitRoll {
    pub drawn: i32,
    pub bonus: i32,
    pub hit: i32,
    pub skill_hit: i32,
    pub evasion: i32,
}

/// `d0 * d0 / (d1 * 2)` with both sides at least 1: the game's damage curve.
fn curve(d0: i32, d1: i32) -> i32 {
    let d0 = d0.max(1);
    let d1 = d1.max(1);
    d0.wrapping_mul(d0) / d1.wrapping_mul(2)
}

/// The game stores PP in a `short`.
fn short(v: i32) -> i32 {
    v as i16 as i32
}

pub fn calc(hit_in: &Hit, draws: &mut dyn Draws) -> Outcome {
    let Hit { by, to, skill: sk, mag, forbid, plcol, .. } = hit_in;
    let mut h = hit_in.h;
    let mut out = Outcome { dmg: -1, pp: to.table.as_ref().map(|_| (to.pp, to.pp_count)), ..Default::default() };

    let mut hit = if h < 0 {
        draws.draw() % 101
    } else if h == 0 {
        100
    } else {
        let given = h;
        h = -1;
        given
    };

    let (bbt, bat) = match by.abilities {
        Some(a) if Kind::of(by.ty) != Kind::None => a,
        _ => {
            hit = 100;
            (Abilities { p_hit: 999, m_hit: 999, ..Default::default() }, [0; 6])
        }
    };

    let npd = (Kind::of(by.ty) == Kind::Player && by.no_death) || *forbid;

    let tk = Kind::of(to.ty);
    if tk == Kind::None {
        return out;
    }
    let tbt = to.abilities;
    let tat = to.attributes;

    let mut adef = 0;
    if let Some(tb) = &to.table {
        let ex = tb.exdefense;
        if ex != 0 {
            let pairs = [
                (1, tbt.p_def >= tb.abilities.p_def),
                (2, tbt.m_def >= tb.abilities.m_def),
            ];
            for (bit, at_or_above) in pairs {
                if ex & bit != 0 && sk.ty & bit != 0 && at_or_above {
                    adef |= bit;
                }
            }
            for i in 0..6 {
                let bit = 4 << i;
                if ex & bit != 0 && sk.ty & bit != 0 && tat[i] >= tb.attributes[i] {
                    adef |= bit;
                }
            }
            if ex & 0x100 != 0 {
                adef = 0;
            }
        }
    }

    let physical = sk.ty & 1 != 0;
    if !physical && sk.ty & 2 == 0 {
        return out;
    }
    // The branch's own fields: (attack, defence, hit, evasion, PP defence, the adef mask).
    let (atk, def, ahit, eva, block) = if physical {
        (bbt.p_atk, tbt.p_def, bbt.p_hit, tbt.p_eva, 0xFD)
    } else {
        (bbt.m_atk, tbt.m_def, bbt.m_hit, tbt.m_eva, 0xFE)
    };

    out.roll = Some(HitRoll { drawn: hit, bonus: (ahit + sk.hit - eva * 2 / 3) / 10, hit: ahit, skill_hit: sk.hit, evasion: eva });
    let mut dmg;
    if hit < 5 {
        dmg = -1;
    } else if hit >= 95 {
        dmg = 1;
        hit = 100;
    } else {
        hit += (ahit + sk.hit - eva * 2 / 3) / 10;
        if hit < 50 {
            dmg = -1;
            hit = hit.max(0);
        } else {
            dmg = 1;
            hit = hit.min(100);
        }
    }

    let mut rec = 0;
    if dmg > 0 {
        let mut elem = [0i32; 6];
        if adef & block == 0 {
            dmg = curve(atk + sk.atk, def).wrapping_mul(hit) / 100;
            if dmg <= 0 {
                dmg = 1;
            }
            for i in 0..6 {
                if sk.ty & (4 << i) == 0 {
                    continue;
                }
                if sk.attributes[i] != 0 {
                    elem[i] = curve((sk.attributes[i] + bat[i]) / 10, tat[i] / 10);
                }
                if elem[i] < 0 {
                    elem[i] = 0;
                } else if tat[i] >= MAX_STAT {
                    rec += (elem[i] / 10).max(1);
                }
            }
            dmg = elem.iter().sum::<i32>() + dmg;
            dmg = dmg.wrapping_mul(sk.rate) / 100;
            dmg = ((dmg as f32) * mag) as i32;
            dmg = dmg.min(MAX_DAMAGE);
        } else {
            dmg = 0;
        }

        if h < 0 && *plcol && adef & block == 0 {
            if let Some(tb) = &to.table {
                let pp_damage = |div: i32, cap_before_mag: bool| -> i32 {
                    if adef != 0 {
                        return 0;
                    }
                    let mut p = curve(atk + sk.atk, if physical { tb.p_def_pp } else { tb.m_def_pp }).wrapping_mul(hit) / div;
                    if p <= 0 {
                        p = 1;
                    }
                    p = elem.iter().sum::<i32>() + p;
                    p = p.wrapping_mul(sk.rate) / 100;
                    if cap_before_mag {
                        p = p.min(MAX_DAMAGE);
                        ((p as f32) * mag) as i32
                    } else {
                        p = ((p as f32) * mag) as i32;
                        p.min(MAX_DAMAGE)
                    }
                };
                let (mut pp, mut count) = (to.pp, to.pp_count);
                if to.ty & 0x60 != 0 {
                    if !tb.drain_check && count == 0 && pp >= 0 && tb.max_pp >= 0 && !npd {
                        pp = short(pp + pp_damage(100, false));
                        if pp >= tb.max_pp {
                            pp = tb.max_pp;
                            if to.hp - dmg > 0 {
                                count = 300;
                                pp = 0;
                                out.protect = true;
                            }
                        }
                    }
                } else if to.ty & 0x80 != 0 && count == 0 && pp >= 0 && tb.max_pp >= 0 && !npd {
                    pp = short(pp + pp_damage(80, physical));
                    if pp >= tb.max_pp {
                        count = 300;
                        pp = 0;
                        out.protect = true;
                    }
                }
                out.pp = Some((pp, count));
            }
        }

        // Physical hits only: the attacker's conditions.
        if physical && h < 0 && sk.cost == 0 && adef & block == 0 {
            let c = &by.conditions;
            if c.critical != 0 && draws.draw() % 100 <= c.critical {
                dmg += dmg;
                out.critical = true;
            }
            if c.dying != 0 && to.ty & 0x80 == 0 && to.ent && draws.draw() % 100 <= c.dying {
                let hp = to.hp * 3 / 4;
                if dmg < hp {
                    dmg = hp;
                }
            }
            if c.drain_hp != 0 && draws.draw() % 100 <= c.drain_hp {
                out.drain_hp = Some(if to.hp < dmg { (to.hp + 1) / 2 } else { (dmg + 1) / 2 });
            }
            if c.drain_sp != 0 && draws.draw() % 100 <= c.drain_sp {
                let dsp = if to.hp < dmg { (to.hp + 1) / 2 } else { (dmg + 1) / 2 };
                out.drain_sp = Some(dsp.min(to.sp));
            }
            // Retail: the target's flag, the attacker's chance.
            if to.invincible != 0 && draws.draw() % 100 <= c.invincible {
                dmg = 0;
            }
        }
    }

    out.dmg = dmg;
    out.rec = rec;
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::Recorded;

    // Made-up numbers (no game data in the repository).
    fn player(p_atk: i32) -> Attacker {
        Attacker {
            ty: 1,
            abilities: Some((Abilities { p_atk, p_hit: 50, m_atk: 30, m_hit: 50, ..Default::default() }, [0; 6])),
            conditions: Conditions::default(),
            no_death: false,
        }
    }

    fn enemy() -> Target {
        Target {
            ty: 0x20,
            hp: 100,
            sp: 0,
            abilities: Abilities { p_def: 20, p_eva: 30, m_def: 10, m_eva: 30, ..Default::default() },
            attributes: [0; 6],
            invincible: 0,
            ent: true,
            table: Some(Table { max_pp: 50, p_def_pp: 10, m_def_pp: 10, ..Default::default() }),
            pp: 0,
            pp_count: 0,
        }
    }

    fn slash() -> Skill {
        Skill { atk: 10, hit: 20, ty: 1, rate: 100, ..Default::default() }
    }

    fn hit(by: Attacker, to: Target, skill: Skill) -> Hit {
        Hit { by, to, skill, mag: 1.0, h: -1, forbid: false, plcol: false }
    }

    #[test]
    fn physical_hit() {
        // roll 70 + (50 + 20 - 30*2/3)/10 = 75; 40*40/40 = 40; 40*75/100 = 30
        let mut d = Recorded::new(&[70]);
        let o = calc(&hit(player(30), enemy(), slash()), &mut d);
        assert_eq!((o.dmg, o.rec, d.used, d.overrun), (30, 0, 1, 0));
        assert_eq!(o.roll, Some(HitRoll { drawn: 70, bonus: 5, hit: 50, skill_hit: 20, evasion: 30 }));
    }

    #[test]
    fn rolls_at_the_ends() {
        let mut d = Recorded::new(&[4]);
        assert_eq!(calc(&hit(player(30), enemy(), slash()), &mut d).dmg, -1);
        let mut d = Recorded::new(&[100]);
        assert_eq!(calc(&hit(player(30), enemy(), slash()), &mut d).dmg, 40);
    }

    #[test]
    fn critical_doubles_and_takes_a_draw() {
        let mut by = player(30);
        by.conditions.critical = 50;
        let mut d = Recorded::new(&[100, 10]);
        let o = calc(&hit(by, enemy(), slash()), &mut d);
        assert_eq!((o.dmg, o.critical, d.used), (80, true, 2));
    }

    #[test]
    fn magic_takes_no_condition_draws() {
        let mut by = player(30);
        by.conditions.critical = 100;
        let sk = Skill { atk: 10, hit: 20, ty: 2, rate: 100, ..Default::default() };
        let mut d = Recorded::new(&[100]);
        let o = calc(&hit(by, enemy(), sk), &mut d);
        assert_eq!((o.critical, d.used), (false, 1));
    }

    #[test]
    fn pp_fills_and_protects() {
        let mut hh = hit(player(30), enemy(), slash());
        hh.plcol = true;
        hh.to.pp = 45;
        let mut d = Recorded::new(&[100]);
        let o = calc(&hh, &mut d);
        // 40*40/20 = 80 PP: full, and the hit (40) doesn't kill: protected
        assert_eq!((o.pp, o.protect), (Some((0, 300)), true));
    }

    #[test]
    fn gimmick_attacker_still_draws() {
        let by = Attacker { ty: 0x100, abilities: None, conditions: Conditions::default(), no_death: false };
        let mut d = Recorded::new(&[3]);
        let o = calc(&hit(by, enemy(), slash()), &mut d);
        // the roll is drawn (3, a miss) and then fixed at 100
        assert_eq!((d.used, o.dmg > 0), (1, true));
    }

    #[test]
    fn element_at_the_cap_heals() {
        let mut to = enemy();
        to.attributes[2] = MAX_STAT;
        let sk = Skill { atk: 10, hit: 20, ty: 1 | 0x10, rate: 100, ..Default::default() };
        let mut d = Recorded::new(&[100]);
        let o = calc(&hit(player(30), to, sk), &mut d);
        assert_eq!(o.rec, 1);
    }
}
