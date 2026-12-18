//! The zone's boss (milestone 7f, boss.rs): it thinks each frame with the players it sees, its
//! deeds land (boss.cpp `_ccBossSkillDamage`, its spells through the zone's), and players' hits
//! and Data Drains reach it.

use crate::boss::{self, Aim, Boss, Deed};
use crate::enemy::Mark;
use crate::{dist2d, motion, EnemyId, Event, PlayerId, Who, Zone, RANGE_SLACK};
use imoq_rules::damage::{self, Attacker, Hit, Table, Target};

/// The boss as an enemy id (its wire number): the spells and hits keyed on enemies take it.
pub const BOSS: EnemyId = boss::WIRE_ID;
/// Room for where Magus's leaves are (each hangs from a bone of its animation, which the server
/// doesn't pose: it puts them where Magus stands).
const LEAF_SLACK: f32 = 400.0;

impl Zone {
    /// The story's boss comes in (`ccBossEntryStart`), at `at` facing `yaw`: none for a boss
    /// not ported yet, or without its table.
    pub fn spawn_boss(&mut self, code: i32, at: [f32; 3], yaw: f32, center: [f32; 3]) -> bool {
        self.spawn_boss_at(code, at, yaw, center, false)
    }

    /// ... at its last stage when `last` (Corbenik's thread once event status 55 is 1).
    pub fn spawn_boss_at(&mut self, code: i32, at: [f32; 3], yaw: f32, center: [f32; 3], last: bool) -> bool {
        let Some((archive, names)) = boss::anim_names(code) else { return false };
        let Some(table) = self.tables.bosses.get(code as usize).cloned() else { return false };
        let anims = std::sync::Arc::new(imoq_data::anims::KindAnims::load_boss(&self.tables.dirs, archive, &names));
        let wave = imoq_data::anims::KindAnims::load_boss(&self.tables.dirs, boss::WAVE.0, &[boss::WAVE.1]).slots.into_iter().next().flatten();
        let Some(mut b) = Boss::new(code, &table, anims, wave, at, yaw, center) else { return false };
        if let Some(leaf) = self.tables.bosses.get(11) {
            b.init_leaves(leaf.max_hp); // (Magus's: ccGetBossParam(11))
        }
        if code == 7 {
            // (Corbenik's second stage: boss08_b.cpp's animations and table 8; its seeds' table 44
            // and their burst, boss skill 31)
            let names: Vec<&str> = {
                let mut v = vec![""; 28];
                for (slot, name) in boss::CORBENIK_B_ANIMS {
                    v[slot] = name;
                }
                v
            };
            let anims_b = std::sync::Arc::new(imoq_data::anims::KindAnims::load_boss(&self.tables.dirs, boss::CORBENIK_ARCHIVE, &names));
            let hp_b = self.tables.bosses.get(8).map_or(25000, |t| t.max_hp);
            let seed_hp = self.tables.bosses.get(44).map_or(250, |t| t.max_hp);
            let burst = self.tables.boss_skills.get(31).map_or(0.0, |s| s.target_range);
            // (its last stage: boss08_c.cpp's animations, table 9, its Seekers' tables 45-47)
            let names: Vec<&str> = {
                let mut v = vec![""; 23];
                for (slot, name) in boss::CORBENIK_C_ANIMS {
                    v[slot] = name;
                }
                v
            };
            let anims_c = std::sync::Arc::new(imoq_data::anims::KindAnims::load_boss(&self.tables.dirs, boss::CORBENIK_ARCHIVE, &names));
            let hp_c = self.tables.bosses.get(9).map_or(27000, |t| t.max_hp);
            let killer_hp = boss::KILLER_TABLES.map(|c| self.tables.bosses.get(c as usize).map_or(500, |t| t.max_hp));
            b.corbenik_init(anims_b, hp_b, seed_hp, burst, anims_c, hp_c, killer_hp);
            if last {
                b.corbenik_last_stage(at);
            }
        }
        if let Some(level) = boss::kyvia_level(code) {
            // (Kyvia: its core's and minions' animations, the tables' HP, and its disc: the
            // field's dummy through its animation plus DMY_marker01)
            let load = |pairs: &[(usize, &str)]| {
                let mut v = vec![""; 23];
                for &(slot, name) in pairs {
                    v[slot] = name;
                }
                std::sync::Arc::new(imoq_data::anims::KindAnims::load_boss(&self.tables.dirs, boss::kyvia_archive(level), &v))
            };
            let core = load(&boss::KYVIA_CORE_ANIMS);
            let gomora = load(&boss::KYVIA_GOMORA_ANIMS);
            let hp: Vec<i32> = self.tables.bosses.iter().map(|t| t.max_hp).collect();
            let field = self.boss_field;
            let marker = imoq_data::world::dummy_pos(&self.tables.dirs, "event", boss::KYVIA_STAGE.0, boss::KYVIA_STAGE.1).unwrap_or([0.0, 0.0, 5000.0]);
            let track = boss::kyvia_disc_anim(field).and_then(|(anim, obj)| imoq_data::world::anim_track(&self.tables.dirs, "event", boss::KYVIA_STAGE.0, anim, obj)).unwrap_or_default();
            b.kyvia_init(boss::KyviaDisc::new(field, track, marker), core, gomora, hp);
        }
        self.events.push(Event::BossCame { code, hp: b.hp, max_hp: b.max_hp, pos: b.pos });
        self.boss = Some(b);
        self.boss_age = 0;
        true
    }

    fn boss_pcs(&self) -> Vec<boss::Pc> {
        // (AI party members aren't the server's bosses' to choose yet: their games' hits on them
        // and their scenes aren't sent)
        self.players.iter().filter(|p| !p.off_list() && p.ai_of.is_none()).map(|p| boss::Pc {
                id: p.id,
                pos: p.pos,
                dead: !p.alive(),
                hp: p.hp,
                abilities: {
                    let a = &p.real.battle_ability;
                    [a.p_atk as i32, a.p_def as i32, a.m_atk as i32, a.m_def as i32]
                },
            }).collect()
    }

    fn boss_table(&self, code: i32) -> Option<&imoq_data::MonsterParam> {
        self.tables.bosses.get(code as usize)
    }

    pub(crate) fn boss_attacker(&self) -> Option<Attacker> {
        let b = self.boss.as_ref()?;
        let t = self.boss_table(b.table_code())?;
        Some(Attacker { ty: t.base.ty, abilities: Some((t.elm.battle_ability.into(), t.elm.attribute.into())), conditions: Default::default(), no_death: false })
    }

    fn boss_target(&self) -> Option<Target> {
        let b = self.boss.as_ref()?;
        let t = self.boss_table(b.table_code())?;
        let (pp, pp_count) = b.gauge();
        Some(Target {
            ty: t.base.ty,
            hp: b.hp,
            sp: 0,
            abilities: t.elm.battle_ability.into(),
            attributes: t.elm.attribute.into(),
            invincible: 0,
            ent: false,
            table: Some(Table {
                abilities: t.elm.battle_ability.into(),
                attributes: t.elm.attribute.into(),
                exdefense: t.exdefense,
                max_pp: t.max_pp,
                p_def_pp: t.p_def_pp,
                m_def_pp: t.m_def_pp,
                drain_check: false,
            }),
            pp,
            pp_count,
        })
    }

    /// The boss's frame (after the enemies'), and what it did.
    pub(crate) fn step_boss(&mut self) {
        let Some(mut b) = self.boss.take() else { return };
        let pcs = self.boss_pcs();
        self.boss_age = self.boss_age.saturating_add(1);
        if self.mercy && !b.down() && self.boss_age >= self.drain_after {
            // (IMOQ_MMO_TEST_MERCY: common.cpp DebugHoldProtectBreak, as the debug build's copy:
            // its protection breaks at once and stays broken)
            // (not for a boss without a gauge: maxPP < 0, Corbenik's)
            let (pp, count) = b.gauge();
            if b.max_pp < 0 {
            } else if pp >= 0 && count == 0 {
                b.set_gauge(0, 300);
            } else if pp >= 0 && count == 1 {
                b.set_gauge(pp, 239);
            }
        }
        b.tick(&pcs, &mut self.rng);
        let stream = b.drain_stream();
        let deeds = b.take_deeds();
        let pos = b.pos;
        self.boss = Some(b);
        for d in deeds {
            match d {
                Deed::Act { act, anim } => self.events.push(Event::BossAct { act, anim }),
                Deed::Damage { skill, aim, atk, drain } => self.boss_damage(skill, aim, atk, drain),
                Deed::Skill { on, id } => {
                    if let Some(sk) = self.tables.skill(id).cloned() {
                        let target = on.map_or(Mark::Enemy(BOSS), Mark::Player);
                        self.begin_spell(BOSS, target, id, sk);
                    }
                    self.events.push(Event::BossSkill { on, id, by: 0 });
                }
                Deed::PartSkill { n, on: None, id } if self.boss.as_ref().is_some_and(|b| boss::kyvia_level(b.code).is_some()) => {
                    // (Kyvia's minion's Para Repth on its core: the heal is the boss's own)
                    self.events.push(Event::BossPartSkill { on: 0, id, by: n as i32 + 1 });
                }
                Deed::PartSkill { n, on, id } => {
                    let part = BOSS + 1 + n as EnemyId;
                    if let Some(sk) = self.tables.skill(id).cloned() {
                        let target = on.map_or(Mark::Enemy(BOSS), Mark::Player);
                        self.begin_spell(part, target, id, sk);
                    }
                    self.events.push(Event::BossSkill { on, id, by: n as i32 + 1 });
                }
                Deed::PartPos { n, pos } => self.events.push(Event::BossPart { n, pos }),
                Deed::Hold { player, on } => self.events.push(Event::BossAffect { player, t: if on { 5 } else { 6 } }),
                Deed::Drain(player) => self.events.push(Event::BossDrain { player, stream }),
                Deed::Drained(player) => {
                    // (Influence 13 on them: every condition; HP and SP to half at most, which their
                    // game sets and reports)
                    if let Some(p) = self.players.iter_mut().find(|p| p.id == player && p.alive()) {
                        let before = p.hp;
                        p.hp = p.hp.min(p.max_hp / 2);
                        let (hp, max_hp) = (p.hp, p.max_hp);
                        if before > hp {
                            self.events.push(Event::DrainCut { player, cut: before - hp });
                        }
                        self.events.push(Event::PlayerHp { player, hp, max_hp });
                    }
                    self.events.push(Event::BossAffect { player, t: 13 });
                }
                Deed::Lock(_) => {}
                Deed::Exit => self.events.push(Event::BossGone),
                Deed::Hint { kind, a } => self.events.push(Event::BossHint { kind, a }),
                Deed::Leaf { n, what } => self.events.push(Event::BossLeaf { n, what }),
                Deed::Scene(player, stream) => self.events.push(Event::BossDrain { player, stream }),
                Deed::DamageAs { skill, aim, table } => self.boss_damage_as(skill, aim, None, [0, 0], Some(table)),
                Deed::Strike(player, dmg) => {
                    if let Some(p) = self.players.iter_mut().find(|p| p.id == player && p.alive()) {
                        let dmg = if self.mercy { 0 } else { dmg };
                        p.hp = (p.hp - dmg).max(0);
                        let (hp, max_hp) = (p.hp, p.max_hp);
                        self.events.push(Event::Hit { by: Who::Enemy(BOSS), to: Who::Player(player), skill: -1, dmg, critical: false });
                        self.events.push(Event::PlayerHp { player, hp, max_hp });
                    }
                }
            }
        }
        let _ = pos;
    }

    /// `_ccBossSkillDamage`: boss skill `skill` at a player or a place. A positive range hits
    /// every player within it of the place (the boss's own place for a skill of type 0x2000; a
    /// skill of type 0x8000 at half), a negative one every player, none only its player.
    fn boss_damage(&mut self, skill: usize, aim: Aim, atk: Option<i32>, drain: [i32; 2]) {
        self.boss_damage_as(skill, aim, atk, drain, None)
    }

    /// A boss skill's hits, made with boss table `table`'s abilities if given (else the boss's).
    fn boss_damage_as(&mut self, skill: usize, aim: Aim, atk: Option<i32>, drain: [i32; 2], table: Option<i32>) {
        let Some(mut sk) = self.tables.boss_skills.get(skill).cloned() else { return };
        if let Some(a) = atk {
            sk.atk = a;
        }
        let Some(mut by) = self.boss_attacker() else { return };
        if let Some(t) = table.and_then(|c| self.boss_table(c)) {
            by.ty = t.base.ty;
            by.abilities = Some((t.elm.battle_ability.into(), t.elm.attribute.into()));
        }
        by.conditions.drain_hp = drain[0];
        by.conditions.drain_sp = drain[1];
        let bpos = self.boss.as_ref().map_or([0.0; 3], |b| b.pos);
        let range = sk.target_range;
        let half = sk.ty & 0x8000 != 0;
        let mut hit: Vec<(PlayerId, bool)> = Vec::new();
        match aim {
            Aim::Player(p) if range == 0.0 => hit.push((p, false)),
            _ if range < 0.0 => hit.extend(self.players.iter().filter(|p| p.alive() && !p.off_list() && p.ai_of.is_none()).map(|p| (p.id, false))),
            _ if range > 0.0 => {
                let centre = match aim {
                    _ if sk.ty & 0x2000 != 0 => bpos,
                    Aim::At(at) => at,
                    Aim::Player(p) => self.players.iter().find(|q| q.id == p).map_or(bpos, |q| q.pos),
                };
                let main = if let Aim::Player(p) = aim { Some(p) } else { None };
                for p in self.players.iter().filter(|p| p.alive() && !p.off_list() && p.ai_of.is_none()) {
                    // (DistXY: on the ground, less their width)
                    if dist2d(p.pos, centre) - motion::PLAYER_BODY_RADIUS <= range {
                        hit.push((p.id, half && main != Some(p.id)));
                    }
                }
            }
            _ => {}
        }
        for (pid, halve) in hit {
            let Some(pi) = self.players.iter().position(|p| p.id == pid && p.alive()) else { continue };
            let h = Hit { by: by.clone(), to: self.players[pi].target(), skill: sk.rules(), mag: 1.0, h: -1, forbid: false, plcol: true };
            let out = damage::calc(&h, &mut self.rng);
            let dmg = self.mercy_on_player(if halve { (out.dmg as f32 * 0.5) as i32 } else { out.dmg });
            let p = &mut self.players[pi];
            if dmg > 0 {
                p.hp = (p.hp - dmg).max(0);
            }
            let (hp, max_hp) = (p.hp, p.max_hp);
            self.events.push(Event::Hit { by: Who::Enemy(BOSS), to: Who::Player(pid), skill: -1, dmg, critical: out.critical });
            self.events.push(Event::PlayerHp { player: pid, hp, max_hp });
            // its drains (common.cpp CalcBattleDamage): the player's SP lost (their game takes it
            // and reports it), the boss's HP back
            if let Some(d) = out.drain_sp.filter(|&d| d > 0) {
                self.events.push(Event::BossSp { player: pid, lost: d });
            }
            if let Some(d) = out.drain_hp.filter(|&d| d > 0) {
                if let Some(b) = self.boss.as_mut() {
                    b.healed(d);
                }
            }
        }
    }

    /// A player's hit on the boss (`kAffect` 1 on its number): the damage rule's, with the skill
    /// their game says it used, in its reach.
    pub fn player_hit_boss(&mut self, id: PlayerId, skill: i32) {
        let Some(code) = self.boss.as_ref().map(|b| b.table_code()) else {
            self.events.push(Event::Refused { player: id, why: "no boss" });
            return;
        };
        let Some(pos) = self.boss.as_ref().filter(|b| b.targetable()).map(|b| b.pos) else {
            self.events.push(Event::Refused { player: id, why: "the boss isn't a target now" });
            return;
        };
        self.hit_boss_through(id, skill, code, pos, BOSS);
    }

    /// A player's hit on one of the boss's parts (`kAffect` 1 on `BOSS + 1 + n`): Magus's leaf
    /// or Gorre's brother.
    pub fn player_hit_part(&mut self, id: PlayerId, n: usize, skill: i32) {
        if self.boss.as_ref().is_some_and(|b| boss::kyvia_level(b.code).is_some()) {
            return self.player_hit_kyvia(id, n, skill);
        }
        let gorre = self.boss.as_ref().is_some_and(|b| b.code == 4);
        if !gorre {
            return self.player_hit_leaf(id, n, skill);
        }
        let Some(pos) = self.boss.as_ref().and_then(|b| b.brother(n)) else {
            self.events.push(Event::Refused { player: id, why: "the brother isn't a target now" });
            return;
        };
        self.hit_boss_through(id, skill, boss::BROTHER_TABLES[n], pos, BOSS + 1 + n as EnemyId);
    }

    /// A player's hit landing on the boss: the damage rule's against table `code` (the boss's,
    /// or Gorre's brother's: its own defences, the boss's HP and gauge) at `pos`, shown on `shown`.
    fn hit_boss_through(&mut self, id: PlayerId, skill: i32, code: i32, pos: [f32; 3], shown: EnemyId) {
        let Some(pi) = self.players.iter().position(|p| p.id == id) else { return };
        let Some(sk) = self.tables.skill(skill).cloned() else {
            self.events.push(Event::Refused { player: id, why: "no such skill" });
            return;
        };
        let (Some(mut to), Some(t)) = (self.boss_target(), self.boss_table(code).cloned()) else {
            self.events.push(Event::Refused { player: id, why: "no boss" });
            return;
        };
        if code != self.boss.as_ref().unwrap().table_code() {
            to.ty = t.base.ty;
            to.abilities = t.elm.battle_ability.into();
            to.attributes = t.elm.attribute.into();
            if let Some(tb) = to.table.as_mut() {
                tb.abilities = t.elm.battle_ability.into();
                tb.attributes = t.elm.attribute.into();
                tb.exdefense = t.exdefense;
                tb.max_pp = t.max_pp;
                tb.p_def_pp = t.p_def_pp;
                tb.m_def_pp = t.m_def_pp;
            }
        }
        if !self.players[pi].alive() {
            self.events.push(Event::Refused { player: id, why: "down" });
            return;
        }
        let reach = sk.trigger_range.max(sk.target_range) + t.base.width + RANGE_SLACK;
        if dist2d(self.players[pi].pos, pos) > reach {
            self.events.push(Event::Refused { player: id, why: "out of reach" });
            return;
        }
        let hit = Hit { by: self.players[pi].attacker(), to, skill: sk.rules(), mag: 1.0, h: -1, forbid: false, plcol: true };
        let mut out = damage::calc(&hit, &mut self.rng);
        out.dmg = self.mercy_by_player(out.dmg);
        let pcs = self.boss_pcs();
        let parity = self.frame & 1 == 1;
        let b = self.boss.as_mut().unwrap();
        if let Some((pp, count)) = out.pp {
            b.set_gauge(pp, count);
        }
        b.struck(1, out.dmg, &pcs, parity);
        if out.rec > 0 {
            b.healed(out.rec);
        }
        self.events.push(Event::Hit { by: Who::Player(id), to: Who::Enemy(shown), skill, dmg: out.dmg, critical: out.critical });
        let deeds = self.boss.as_mut().unwrap().take_deeds();
        for d in deeds {
            match d {
                Deed::Act { act, anim } => self.events.push(Event::BossAct { act, anim }),
                Deed::Hint { kind, a } => self.events.push(Event::BossHint { kind, a }),
                // (Corbenik's last stage at half its HP: its scene, 88)
                Deed::Scene(player, stream) => self.events.push(Event::BossDrain { player, stream }),
                _ => {}
            }
        }
    }

    /// A player's hit on Magus's leaf `n` (`kAffect` 1 on its number, `BOSS + 1 + n`): the damage
    /// rule's against its table (`ccGetBossParam(11)`), within reach of where the server put it
    /// (with room: the game's leaf hangs from a bone the server doesn't pose).
    pub fn player_hit_leaf(&mut self, id: PlayerId, n: usize, skill: i32) {
        let Some(pi) = self.players.iter().position(|p| p.id == id) else { return };
        let Some(sk) = self.tables.skill(skill).cloned() else {
            self.events.push(Event::Refused { player: id, why: "no such skill" });
            return;
        };
        let Some((pos, hp)) = self.boss.as_ref().and_then(|b| b.leaf(n)) else {
            self.events.push(Event::Refused { player: id, why: "the leaf isn't a target now" });
            return;
        };
        let killers = self.boss.as_ref().is_some_and(|b| b.code == 7 && b.corbenik_stage() == 2);
        let code = match self.boss.as_ref() {
            _ if killers => boss::KILLER_TABLES[n.min(boss::KILLERS - 1)],
            Some(b) if b.code == 7 => boss::SEED_TABLE,
            _ => 11,
        };
        let Some(t) = self.tables.bosses.get(code as usize).cloned() else { return };
        if !self.players[pi].alive() {
            self.events.push(Event::Refused { player: id, why: "down" });
            return;
        }
        let reach = sk.trigger_range.max(sk.target_range) + 300.0 + LEAF_SLACK + RANGE_SLACK;
        if dist2d(self.players[pi].pos, pos) > reach {
            self.events.push(Event::Refused { player: id, why: "out of reach" });
            return;
        }
        let to = Target {
            ty: t.base.ty,
            hp,
            sp: 0,
            abilities: t.elm.battle_ability.into(),
            attributes: t.elm.attribute.into(),
            invincible: 0,
            ent: false,
            table: None,
            pp: 0,
            pp_count: 0,
        };
        let hit = Hit { by: self.players[pi].attacker(), to, skill: sk.rules(), mag: 1.0, h: -1, forbid: false, plcol: true };
        let mut out = damage::calc(&hit, &mut self.rng);
        out.dmg = self.mercy_by_player(out.dmg);
        let pcs = self.boss_pcs();
        let b = self.boss.as_mut().unwrap();
        if killers {
            b.killer_struck(n, out.dmg, &pcs);
        } else {
            b.leaf_struck(n, out.dmg);
        }
        self.events.push(Event::Hit { by: Who::Player(id), to: Who::Enemy(BOSS + 1 + n as EnemyId), skill, dmg: out.dmg, critical: out.critical });
        for d in self.boss.as_mut().unwrap().take_deeds() {
            if let Deed::Leaf { n, what } = d {
                self.events.push(Event::BossLeaf { n, what });
            }
        }
    }

    /// A player's hit on Kyvia's part `n` (0 its core, 1-5 its minions): the damage rule's
    /// against its table now (the core's shield: 0x20 against physical attacks, 0x21 magic).
    pub fn player_hit_kyvia(&mut self, id: PlayerId, n: usize, skill: i32) {
        let Some(pi) = self.players.iter().position(|p| p.id == id) else { return };
        let Some(sk) = self.tables.skill(skill).cloned() else {
            self.events.push(Event::Refused { player: id, why: "no such skill" });
            return;
        };
        let Some((pos, code, hp)) = self.boss.as_ref().and_then(|b| b.kyvia_part(n)) else {
            self.events.push(Event::Refused { player: id, why: "Kyvia's part isn't a target now" });
            return;
        };
        let Some(t) = self.tables.bosses.get(code as usize).cloned() else { return };
        if !self.players[pi].alive() {
            self.events.push(Event::Refused { player: id, why: "down" });
            return;
        }
        let reach = sk.trigger_range.max(sk.target_range) + t.base.width + LEAF_SLACK + RANGE_SLACK;
        if dist2d(self.players[pi].pos, pos) > reach {
            let me = self.players[pi].pos;
            self.events.push(Event::Note(format!("player {id} at {:.0},{:.0},{:.0}: Kyvia's part {n} at {:.0},{:.0},{:.0}", me[0], me[1], me[2], pos[0], pos[1], pos[2])));
            self.events.push(Event::Refused { player: id, why: "out of reach" });
            return;
        }
        let to = Target {
            ty: t.base.ty,
            hp,
            sp: 0,
            abilities: t.elm.battle_ability.into(),
            attributes: t.elm.attribute.into(),
            invincible: 0,
            ent: false,
            table: None,
            pp: 0,
            pp_count: 0,
        };
        let hit = Hit { by: self.players[pi].attacker(), to, skill: sk.rules(), mag: 1.0, h: -1, forbid: false, plcol: true };
        let mut out = damage::calc(&hit, &mut self.rng);
        out.dmg = self.mercy_by_player(out.dmg);
        let parity = self.frame & 1 == 1;
        self.boss.as_mut().unwrap().kyvia_part_struck(n, out.dmg, parity);
        self.events.push(Event::Hit { by: Who::Player(id), to: Who::Enemy(BOSS + 1 + n as EnemyId), skill, dmg: out.dmg, critical: out.critical });
        for d in self.boss.as_mut().unwrap().take_deeds() {
            if let Deed::Leaf { n, what } = d {
                self.events.push(Event::BossLeaf { n, what });
            }
        }
    }

    /// A player's Data Drain on the boss (`kAffect` 13): taken while its protection is broken.
    pub fn drain_boss(&mut self, id: PlayerId) -> bool {
        let Some(b) = self.boss.as_mut() else { return false };
        if !b.drained() {
            self.events.push(Event::Refused { player: id, why: "the boss's protection isn't broken" });
            return false;
        }
        for d in b.take_deeds() {
            if let Deed::Act { act, anim } = d {
                self.events.push(Event::BossAct { act, anim });
            }
        }
        true
    }

    /// The end of a player's Data Drain on the boss (`kAffect` 21, after 13).
    pub fn drain_ended_boss(&mut self) -> bool {
        let pcs = self.boss_pcs();
        let Some(b) = self.boss.as_mut() else { return false };
        if !b.drain_took() {
            return false; // (only after a drain that took)
        }
        b.drain_ended(&pcs);
        for d in b.take_deeds() {
            match d {
                Deed::Act { act, anim } => self.events.push(Event::BossAct { act, anim }),
                Deed::Hint { kind, a } => self.events.push(Event::BossHint { kind, a }),
                _ => {}
            }
        }
        true
    }

    /// A boss's part as a spell's caster or mark (Corbenik's Seeker `BOSS + 1 + n`): where it is
    /// and its table.
    pub(crate) fn boss_part(&self, id: EnemyId) -> Option<([f32; 3], i32)> {
        let b = self.boss.as_ref()?;
        if boss::kyvia_level(b.code).is_some() && id > BOSS && id <= BOSS + boss::KYVIA_PARTS as EnemyId {
            return b.kyvia_caster((id - BOSS - 1) as usize);
        }
        if b.code != 7 || b.corbenik_stage() != 2 || id <= BOSS || id > BOSS + boss::KILLERS as EnemyId {
            return None;
        }
        let n = (id - BOSS - 1) as usize;
        b.killer(n).map(|(pos, _)| (pos, boss::KILLER_TABLES[n]))
    }

    /// A boss part's attack (its table's abilities).
    pub(crate) fn boss_part_attacker(&self, id: EnemyId) -> Option<Attacker> {
        let (_, code) = self.boss_part(id)?;
        let t = self.boss_table(code)?;
        Some(Attacker { ty: t.base.ty, abilities: Some((t.elm.battle_ability.into(), t.elm.attribute.into())), conditions: Default::default(), no_death: false })
    }

    /// The boss's HP, most HP, place and whether it has gone, for the players' copies.
    pub fn boss_state(&self) -> Option<(i32, i32, [f32; 3], f32, bool)> {
        self.boss.as_ref().map(|b| (b.hp, b.max_hp, b.pos, b.yaw, b.down()))
    }
}
