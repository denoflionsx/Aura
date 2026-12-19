//! The zone works out spells' calls (spell.rs) as the game's functions do: who of a side stands
//! within a spell's `targetRange` of its centre (`DistXY`: on the ground, less their width), and
//! what each gets (skill.cpp: ccSkillDamage, ccSkillDamage2, ccSkillRecovery,
//! ccSkillModifyCondition, RecoverySystem, ccSkillHold).

use crate::cond::{self, Took};
use crate::enemy::{self, Mark};
use crate::spell::{Call, Seen, Side, Spell, SpellView};
use crate::{dist2d, near_copy, motion, Event, Who, Zone};
use imoq_rules::damage::{self, Hit};

impl SpellView for Zone {
    fn seen(&self, m: Mark) -> Option<Seen> {
        match m {
            Mark::Player(id) => self.players.iter().find(|p| p.id == id).map(|p| Seen { pos: p.pos, width: motion::PLAYER_BODY_RADIUS, height: 0.0, dead: if p.alive() { 0 } else { 2 } }),
            Mark::Enemy(crate::zone_boss::BOSS) => self.boss.as_ref().and_then(|b| {
                let t = self.tables.bosses.get(b.code as usize)?;
                Some(Seen { pos: b.pos, width: t.base.width, height: t.base.height, dead: if b.targetable() { 0 } else { 2 } })
            }),
            Mark::Enemy(id) => match self.boss_part(id) {
                Some((pos, code)) => self.tables.bosses.get(code as usize).map(|t| Seen { pos, width: t.base.width, height: t.base.height, dead: 0 }),
                None => self.enemies.iter().find(|e| e.id == id).map(|e| Seen { pos: e.pos, width: e.table.param.base.width, height: e.table.param.base.height, dead: e.dead }),
            },
        }
    }
}

impl Zone {
    /// An enemy's cast (`ccSkillRequest`): its spell begins.
    pub(crate) fn begin_spell(&mut self, eid: crate::EnemyId, target: Mark, id: i32, param: imoq_data::Skill) {
        let Some(c) = self.seen(Mark::Enemy(eid)) else { return };
        let t = self.seen(target).map(|s| (target, s.pos));
        self.spells.push(Spell::new(id, param, Mark::Enemy(eid), c.pos, t));
    }

    /// Each spell's frame (`ccThSkill`), in the order they began.
    pub(crate) fn step_spells(&mut self) {
        let mut spells = std::mem::take(&mut self.spells);
        for sp in spells.iter_mut() {
            let mut rng = std::mem::replace(&mut self.rng, crate::rng::Rng::new(0));
            let calls = sp.main(&*self, &mut rng);
            self.rng = rng;
            for c in calls {
                self.call(sp, c);
            }
        }
        spells.retain(|s| !s.end);
        spells.append(&mut self.spells); // (any begun meanwhile)
        self.spells = spells;
    }

    /// Those of a side alive within `range` of `centre` (`DistXY`), in the game's list order.
    fn near(&self, side: Side, centre: [f32; 3], range: f32) -> Vec<Mark> {
        let mut out = Vec::new();
        match side {
            Side::Players => {
                for p in self.players.iter().filter(|p| p.alive()) {
                    if dist2d(near_copy(self.wrap, p.pos, centre), centre) - motion::PLAYER_BODY_RADIUS <= range {
                        out.push(Mark::Player(p.id));
                    }
                }
            }
            Side::Enemies => {
                for e in self.enemies.iter().filter(|e| e.dead == 0) {
                    if dist2d(near_copy(self.wrap, e.pos, centre), centre) - e.table.param.base.width <= range {
                        out.push(Mark::Enemy(e.id));
                    }
                }
            }
        }
        out
    }

    fn side_of(m: Mark) -> Side {
        match m {
            Mark::Player(_) => Side::Players,
            Mark::Enemy(_) => Side::Enemies,
        }
    }

    /// A spell's centre: its caster with `0x2000`, else the target (or the spot).
    fn centre(&self, sp: &Spell, target: Option<Mark>, pos: [f32; 3]) -> [f32; 3] {
        if sp.param.ty & 0x2000 != 0 {
            return sp.c_pos;
        }
        target.and_then(|t| self.seen(t)).map_or(pos, |s| s.pos)
    }

    fn call(&mut self, sp: &mut Spell, c: Call) {
        let Some(Mark::Enemy(by)) = sp.creator else { return };
        let range = sp.param.target_range;
        let half = sp.param.ty & 0x8000 != 0;
        match c {
            Call::Damage { target } => {
                if range > 0.0 {
                    let centre = self.centre(sp, Some(target), sp.t_pos);
                    for m in self.near(Self::side_of(target), centre, range) {
                        let mag = if half && m != target { 0.5 } else { 1.0 };
                        self.spell_hit(by, m, sp, mag);
                    }
                } else if self.seen(target).is_some_and(|s| s.dead == 0) {
                    self.spell_hit(by, target, sp, 1.0);
                }
            }
            Call::DamageAt { pos } => {
                if range > 0.0 {
                    let centre = if sp.param.ty & 0x2000 != 0 { sp.c_pos } else { pos };
                    for m in self.near(sp.side, centre, range) {
                        self.spell_hit(by, m, sp, if half { 0.5 } else { 1.0 });
                    }
                }
            }
            Call::Damage2 { target, pos } => {
                if range > 0.0 {
                    let centre = if sp.param.ty & 0x2000 != 0 { sp.c_pos } else { pos };
                    for m in self.near(sp.side, centre, range) {
                        let mag = if half && Some(m) != target { 0.5 } else { 1.0 };
                        self.spell_hit(by, m, sp, mag);
                    }
                } else if let Some(t) = target.filter(|t| self.seen(*t).is_some()) {
                    self.spell_hit(by, t, sp, 1.0);
                }
            }
            Call::Recovery { target, pos, param } => {
                // (the caster's side: an enemy's heal heals enemies)
                let amount = |zone: &Zone, m: Mark| match sp.id {
                    150 | 153 => 150,
                    151 | 154 => 400,
                    152 | 155 => zone.seen(m).map_or(0, |_| match m {
                        Mark::Enemy(id) => zone.enemies.iter().find(|e| e.id == id).map_or(0, |e| e.max_hp),
                        Mark::Player(id) => zone.players.iter().find(|p| p.id == id).map_or(0, |p| p.max_hp),
                    }),
                    295 => param,
                    _ => 0,
                };
                let ms = if range > 0.0 {
                    let centre = self.centre(sp, target, pos);
                    self.near(Side::Enemies, centre, range)
                } else {
                    target.into_iter().collect()
                };
                for m in ms {
                    let n = amount(self, m);
                    self.affect(by, m, 7, n);
                }
            }
            Call::ModifyCondition { target } => {
                let ms = if range > 0.0 {
                    let centre = self.seen(target).map_or(sp.t_pos, |s| s.pos);
                    self.near(Self::side_of(target), centre, range)
                } else {
                    vec![target]
                };
                for m in ms {
                    if self.resists(m, sp.id) {
                        continue;
                    }
                    self.condition_on(by, m, sp);
                }
            }
            Call::Recover { target } => self.recover(by, target, sp.id),
            Call::Hold { target, pos } => {
                let ms = if range > 0.0 {
                    let centre = self.centre(sp, target, pos);
                    match target {
                        Some(t) => self.near(Self::side_of(t), centre, range),
                        None => self.near(sp.side, centre, range),
                    }
                } else {
                    target.into_iter().collect()
                };
                for m in ms {
                    match m {
                        Mark::Enemy(id) => {
                            if let Some(e) = self.enemies.iter_mut().find(|e| e.id == id) {
                                e.ct.hold = 1;
                            }
                        }
                        Mark::Player(id) => self.held.push((id, by)),
                    }
                }
            }
            Call::PaySp => {
                if let Some(e) = self.enemies.iter_mut().find(|e| e.id == by) {
                    e.sp = (e.sp - sp.param.cost).max(0);
                }
            }
        }
    }

    /// `ccCheckConditionSkillSuccess`: body or spirit tolerance resists some skills.
    fn resists(&mut self, m: Mark, sid: i32) -> bool {
        let (body, spirit) = match m {
            Mark::Player(id) => match self.players.iter().find(|p| p.id == id) {
                Some(p) => (p.real.tolerance.body, p.real.tolerance.spirit),
                None => return true,
            },
            Mark::Enemy(crate::zone_boss::BOSS) => match self.boss.as_ref().and_then(|b| self.tables.bosses.get(b.code as usize)) {
                Some(t) => (t.elm.tolerance.body, t.elm.tolerance.spirit),
                None => return true,
            },
            Mark::Enemy(id) => match self.enemies.iter().find(|e| e.id == id) {
                Some(e) => (e.real.tolerance.body, e.real.tolerance.spirit),
                None => return true,
            },
        };
        !crate::rng::CcRand::cond_success(&mut self.rng, sid, body, spirit)
    }

    /// `_ccSkillModifyCondition` from an enemy's spell: an enemy's own state, or a player's (their
    /// game sets it, told by the hit).
    fn condition_on(&mut self, by: crate::EnemyId, m: Mark, sp: &Spell) {
        match m {
            Mark::Enemy(crate::zone_boss::BOSS) => {} // (a boss's conditions: not kept yet)
            Mark::Enemy(id) => {
                let (pcs, allies) = self.view_from(self.seen(m).map_or([0.0; 3], |s| s.pos), [0, 0]);
                let active = self.enemies.len() as i32;
                let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
                if let Some(e) = self.enemies.iter_mut().find(|e| e.id == id) {
                    e.modify_condition(sp.id, &sp.param, &view);
                }
            }
            Mark::Player(id) => {
                let took = if cond::resisted_by(sp.id).is_some() || sp.param.ty & 0x30000 != 0 { self.player_took(id, sp) } else { Took::Nothing };
                self.events.push(Event::Condition { by: Who::Enemy(by), player: id, skill: sp.id, took });
            }
        }
    }

    /// `_ccSkillModifyCondition` on a player: set on the server's copy (their game sets the same,
    /// told by the hit).
    fn player_took(&mut self, id: crate::PlayerId, sp: &Spell) -> Took {
        let tables = self.tables.clone();
        let Some(p) = self.players.iter_mut().find(|p| p.id == id) else { return Took::Nothing };
        let temp = p.ct.temp;
        let took = cond::modify(&mut p.ct, sp.id, &sp.param, false);
        if p.ct.temp != temp {
            p.restat(&tables);
        }
        took
    }

    /// `RecoverySystem` on its target.
    fn recover(&mut self, by: crate::EnemyId, m: Mark, sid: i32) {
        match m {
            Mark::Enemy(crate::zone_boss::BOSS) => {
                if sid == 180 {
                    if let Some(b) = self.boss.as_mut() {
                        b.healed(b.max_hp);
                    }
                }
            }
            Mark::Enemy(id) => {
                let (pcs, allies) = self.view_from(self.seen(m).map_or([0.0; 3], |s| s.pos), [0, 0]);
                let active = self.enemies.len() as i32;
                let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
                let Some(e) = self.enemies.iter_mut().find(|e| e.id == id) else { return };
                let c = &mut e.ct;
                let mut n = 0;
                let mut clear = |t: &mut i32, tm: &mut i32| {
                    if *t < 0 {
                        *t = 0;
                        *tm = 0;
                        n += 1;
                    }
                };
                let (tb, ib) = (&mut c.temp.battle_ability, &mut c.time.battle_ability);
                let (ta, ia) = (&mut c.temp.attribute, &mut c.time.attribute);
                match sid {
                    178 => {
                        clear(&mut tb.p_atk, &mut ib.p_atk);
                        clear(&mut tb.p_def, &mut ib.p_def);
                        clear(&mut tb.p_hit, &mut ib.p_hit);
                        clear(&mut ta.soil, &mut ia.soil);
                        clear(&mut ta.water, &mut ia.water);
                        clear(&mut ta.fire, &mut ia.fire);
                        clear(&mut ta.wind, &mut ia.wind);
                        clear(&mut ta.thunder, &mut ia.thunder);
                        clear(&mut ta.dark, &mut ia.dark);
                        for t in [&mut c.poison, &mut c.paralysis] {
                            if *t != 0 {
                                *t = 0;
                                n += 1;
                            }
                        }
                        if c.speed_value < 1.0 {
                            c.speed = 0;
                            c.speed_value = 1.0;
                            n += 1;
                        }
                        if n > 0 {
                            e.entry_affect(0x10, 0, &view);
                        }
                    }
                    179 => {
                        clear(&mut tb.m_atk, &mut ib.m_atk);
                        clear(&mut tb.m_def, &mut ib.m_def);
                        clear(&mut tb.m_hit, &mut ib.m_hit);
                        for t in [&mut c.charm, &mut c.confusion, &mut c.sleep, &mut c.curse] {
                            if *t != 0 {
                                *t = 0;
                                n += 1;
                            }
                        }
                        if n > 0 {
                            e.entry_affect(0x10, 0, &view);
                        }
                    }
                    180 => {
                        e.hp = e.max_hp;
                        e.sp = 0;
                        e.entry_affect(20, 0, &view);
                    }
                    _ => {}
                }
            }
            Mark::Player(id) => self.events.push(Event::Cure { by: Who::Enemy(by), player: id, skill: sid }),
        }
    }

    /// `EntryAffect(by, t, p0)` on someone (a heal: 7).
    fn affect(&mut self, by: crate::EnemyId, m: Mark, t: i32, p0: i32) {
        match m {
            Mark::Enemy(crate::zone_boss::BOSS) => {
                if let Some(b) = self.boss.as_mut() {
                    match t {
                        7 | 9 => b.healed(p0),
                        5 | 6 => b.held(t == 5),
                        _ => {}
                    }
                }
            }
            Mark::Enemy(id) => {
                let (pcs, allies) = self.view_from(self.seen(m).map_or([0.0; 3], |s| s.pos), [0, 0]);
                let active = self.enemies.len() as i32;
                let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
                if let Some(e) = self.enemies.iter_mut().find(|e| e.id == id) {
                    e.entry_affect(t, p0, &view);
                }
            }
            Mark::Player(id) => {
                if t == 7 {
                    if let Some(p) = self.players.iter_mut().find(|p| p.id == id) {
                        p.hp = (p.hp + p0).min(p.max_hp);
                        let (hp, max_hp) = (p.hp, p.max_hp);
                        self.events.push(Event::PlayerHp { player: id, hp, max_hp });
                    }
                }
                let _ = by;
            }
        }
    }

    /// `CalcBattleDamage` then `EntryAffect(.., 1, damage, sid)`: a spell's hit, `mag` its share.
    fn spell_hit(&mut self, by: crate::EnemyId, m: Mark, sp: &Spell, mag: f32) {
        let attacker = if by == crate::zone_boss::BOSS {
            let Some(a) = self.boss_attacker() else { return };
            a
        } else if let Some(a) = self.boss_part_attacker(by) {
            a
        } else {
            let Some(e) = self.enemies.iter().find(|e| e.id == by) else { return };
            e.attacker()
        };
        match m {
            Mark::Player(pid) => {
                let Some(pi) = self.players.iter().position(|p| p.id == pid && p.alive()) else { return };
                let hit = Hit { by: attacker, to: self.players[pi].target(), skill: sp.param.rules(), mag, h: -1, forbid: false, plcol: true };
                let mut out = damage::calc(&hit, &mut self.rng);
                out.dmg = self.mercy_on_player(out.dmg);
                let floor = self.player_hp_floor();
                let p = &mut self.players[pi];
                if out.dmg > 0 {
                    p.hp = (p.hp - out.dmg).max(floor.min(p.hp));
                }
                p.hp = (p.hp + out.rec).min(p.max_hp);
                let (hp, max_hp) = (p.hp, p.max_hp);
                self.events.push(Event::Hit { by: Who::Enemy(by), to: Who::Player(pid), skill: sp.id, dmg: out.dmg, critical: out.critical });
                self.events.push(Event::PlayerHp { player: pid, hp, max_hp });
            }
            Mark::Enemy(tid) => {
                let Some(ti) = self.enemies.iter().position(|t| t.id == tid && t.dead == 0) else { return };
                let hit = Hit { by: attacker, to: self.enemies[ti].as_target(), skill: sp.param.rules(), mag, h: -1, forbid: false, plcol: true };
                let out = damage::calc(&hit, &mut self.rng);
                let (pcs, allies) = self.view_from(self.enemies[ti].pos, [0, 0]);
                let active = self.enemies.len() as i32;
                let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
                let t = &mut self.enemies[ti];
                t.struck(out.dmg, &view);
                let (kind, level, dead) = (t.kind, t.table.param.base.level, !t.alive());
                self.events.push(Event::Hit { by: Who::Enemy(by), to: Who::Enemy(tid), skill: sp.id, dmg: out.dmg, critical: out.critical });
                if dead {
                    self.events.push(Event::Died { enemy: tid, kind, level });
                }
            }
        }
    }
}
