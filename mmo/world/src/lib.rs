//! Zones for the from-scratch server (docs/mmo-server.md, milestone 3): one field's enemies and
//! players, simulated a game frame at a time (the game's logic runs at 30 frames a second), with
//! every hit worked out by `imoq_rules`.
//!
//! A zone takes players' intents (where they are, what they hit with which skill) and gives out
//! events (spawns, enemy states, hits, deaths) for the network layer to send. It knows nothing of
//! the network.
//!
//! Positions are the game's world units: x and y on the ground, z up; facing is the yaw in
//! radians (`dirc[2]`), 0 along +x.

pub mod enemy;
pub mod collide;
pub mod cond;
pub mod dungeon;
mod dungeon_rooms;
pub mod edit_dungeons;
pub mod fieldgen;
pub mod boss;
pub mod zone_boss;
pub mod handmade;
pub mod layout;
pub mod motion;
pub mod rng;
pub mod spell;
pub mod story;
pub mod story_runner;
mod zone_spells;

use enemy::{Deed, Enemy, Mark};
use imoq_data::stats::{self, Gear};
use imoq_data::{Element, Tables};
use imoq_rules::damage::{self, Attacker, Conditions, Hit, Kind, Target};
use rng::Rng;
use std::collections::HashMap;
use std::sync::Arc;

/// The game's own frames (`Zone::step`s) a second: in The World it runs at `SetFrameRate(2)`, every
/// other 59.94 Hz field (mother.cpp `ccSetupNewGame`). Speeds, attacks and conditions count these.
pub const FRAMES_PER_SECOND: u32 = 30;

pub type PlayerId = u32;

/// A player's AI party member's id: the player's in its top half, party slot `slot` (1 or 2) in
/// its low bits, above every player's (a connection's or place's number, below 0xF100).
pub fn ai_id(owner: PlayerId, slot: u8) -> PlayerId {
    (owner << 16) | 0xFFF0 | (slot as PlayerId & 3)
}

/// The player and party slot of an AI party member's id (`ai_id`); None for a player's.
pub fn ai_parts(id: PlayerId) -> Option<(PlayerId, u8)> {
    (id & 0xFFFC == 0xFFF0).then(|| (id >> 16, (id & 3) as u8))
}
pub type EnemyId = u32;

/// The player character type the damage rule reads (`base->type & 7`: Kite's).
pub const PLAYER_TYPE: i32 = 1;

/// A player in a zone: where they are and their record, from which the zone works out their real
/// stats the way the game does.
#[derive(Clone, Debug)]
pub struct Player {
    /// A player's AI party member (BlackRose and the rest: their game's, which reports it,
    /// `ai_id`): the player it follows. Enemies choose it as they choose a player (the game's
    /// party members are all on its target list); its HP is its game's.
    pub ai_of: Option<PlayerId>,
    /// Off the target list: an event holding the scene took Kite off it (their game says,
    /// milestone 7e2): enemies don't choose them and portals don't open for them.
    pub unlisted: bool,
    /// Their game has gone quiet here (no state for a while: the server says, `Field::quiet`):
    /// off the target list as with `unlisted`. Their position here is stale, so enemies would
    /// fight a still copy of them while their game, unheard, fought on (players saw enemies they
    /// couldn't hurt down them).
    pub quiet: bool,
    pub id: PlayerId,
    pub pos: [f32; 3],
    pub yaw: f32,
    pub hp: i32,
    pub max_hp: i32,
    pub sp: i32,
    /// Their most SP (their record's: kInfo).
    pub max_sp: i32,
    pub level: i32,
    /// The record's own stats (`ccSpcParam::elm`) and gear.
    pub elm: Element,
    pub gear: Gear,
    /// Worked out from the record (`stats::player_real`, `player_conditions`).
    pub real: Element,
    pub conditions: Conditions,
    /// Their conditions as the server keeps them (4g3): set by enemies' condition skills, run
    /// down here, and judged from their game's reports (`kCondUp`).
    pub ct: cond::State,
    /// Whether their game has reported its conditions yet (`kCond` waits for that: until then
    /// the server's copy may be missing what they came with).
    pub cond_known: bool,
    /// Their last report, and the gear's battle effects in it (their game's own).
    pub cond_last: cond::Note,
    pub effects: [i16; 5],
}

impl Player {
    pub fn new(tables: &Tables, id: PlayerId, pos: [f32; 3], level: i32, max_hp: i32, sp: i32, elm: Element, gear: Gear) -> Player {
        let mut p = Player {
            id,
            pos,
            yaw: 0.0,
            hp: max_hp,
            max_hp,
            sp,
            max_sp: sp,
            level,
            elm,
            gear,
            real: Element::default(),
            conditions: Conditions::default(),
            ct: cond::State::default(),
            cond_known: false,
            cond_last: cond::Note::default(),
            effects: [0; 5],
            unlisted: false,
            quiet: false,
            ai_of: None,
        };
        p.restat(tables);
        p
    }

    pub fn restat(&mut self, tables: &Tables) {
        self.real = stats::player_real(tables, &self.elm, &self.gear, &self.ct.temp);
        self.conditions = stats::player_conditions(tables, &self.gear);
    }

    pub fn alive(&self) -> bool {
        self.hp > 0
    }

    /// Off the target list: an event's scene holds them (`unlisted`) or their game went quiet.
    pub fn off_list(&self) -> bool {
        self.unlisted || self.quiet
    }

    /// As an enemy sees them, from `at` (its copy of the field).
    fn as_pc(&self, wrap: [f32; 2], at: [f32; 3], mags: [i32; 2], unlisted: bool) -> enemy::Pc {
        let t = &self.real.tolerance;
        enemy::Pc {
            id: self.id,
            pos: near_copy(wrap, self.pos, at),
            dead: !self.alive() || unlisted, // (off the target list: no enemy's to choose)
            hp: self.hp,
            level: self.level,
            width: motion::PLAYER_BODY_RADIUS,
            tolerance: t.body + t.spirit,
            body: t.body,
            spirit: t.spirit,
            has: has_bits(&self.ct, mags),
        }
    }

    fn attacker(&self) -> Attacker {
        Attacker {
            ty: PLAYER_TYPE,
            abilities: Some((self.real.battle_ability.into(), self.real.attribute.into())),
            conditions: self.conditions,
            no_death: false,
        }
    }

    fn target(&self) -> Target {
        Target {
            ty: PLAYER_TYPE,
            hp: self.hp,
            sp: self.sp,
            abilities: self.real.battle_ability.into(),
            attributes: self.real.attribute.into(),
            invincible: 0,
            ent: true, // (retail's read lands on the player's loaded weapon: common.cpp, the dying check)
            table: None,
            pp: 0,
            pp_count: 0,
        }
    }
}

/// What a zone tells the network layer.
#[derive(Clone, Debug, PartialEq)]
pub enum Event {
    /// An enemy appeared: its kind (an index into the enemy table) and where.
    Spawned { enemy: EnemyId, kind: i32, pos: [f32; 3], yaw: f32, hp: i32, max_hp: i32 },
    /// A hit: who on whom, with what (an enemy's: -1 an attack, else the spell), and the damage
    /// (-1 a miss, 0 blocked).
    Hit { by: Who, to: Who, skill: i32, dmg: i32, critical: bool },
    /// An enemy's HP reached 0: experience for the players who hit it (the game's own: the
    /// table's level, worked out by the players' games for now).
    Died { enemy: EnemyId, kind: i32, level: i32 },
    /// A player's HP changed (hits, drains, recovery).
    PlayerHp { player: PlayerId, hp: i32, max_hp: i32 },
    /// A player's intent was refused, and why.
    Refused { player: PlayerId, why: &'static str },
    /// Something for the server's log (`IMOQ_LOG_BOSS`).
    Note(String),
    /// A condition skill took on a player (their game sets it: `kAffect` 0x11 or 0x12).
    Condition { by: Who, player: PlayerId, skill: i32, took: cond::Took },
    /// A cure on a player (`kAffect` 0x10: 178 Antidote, 179 Restorative).
    Cure { by: Who, player: PlayerId, skill: i32 },
    /// A player's regeneration gave HP on the server's copy (their game reports the same gain:
    /// this much more of it is allowed).
    Regen { player: PlayerId, amount: i32 },
    /// SP their game gains that the server's copy gained too (regeneration as fast as the game
    /// gives it, `regeneSP`, a weapon's drain): this much more of their reported gains is
    /// allowed.
    RegenSp { player: PlayerId, amount: i32 },
    /// A player's Data Drain took: the enemy is gone and its drained kind stands in its place
    /// (the player's game plays the scene and gives its rewards).
    Drained { player: PlayerId, from: EnemyId, to: EnemyId, kind: i32 },
    /// A dead enemy left a box where it fell (`entryEnemyObject`: 1 in 4; gimmick 0 Treasure,
    /// 1 Risky Treasure).
    Dropped { enemy: EnemyId, gimmick: i32, pos: [f32; 3], dir: f32 },
    /// The story's boss came in (milestone 7f, zone_boss.rs).
    BossCame { code: i32, hp: i32, max_hp: i32, pos: [f32; 3] },
    /// The boss changed its action (`ChangeAction`; with its animation when `anim`).
    BossAct { act: i16, anim: bool },
    /// The boss cast a skill (`ccItemSkillRequest`) on a player, or on itself.
    /// `by`: 0 the boss, `n + 1` its part `n` (Corbenik's Seeker).
    BossSkill { on: Option<PlayerId>, id: i32, by: i32 },
    /// ... a boss part's cast on another of its parts (Kyvia's minion's Para Repth on its core).
    BossPartSkill { on: i32, id: i32, by: i32 },
    /// Where the boss's part `n` is (Corbenik's Seekers).
    BossPart { n: i32, pos: [f32; 3] },
    /// An affect from the boss on a player: 5 held, 6 let go, 13 drained.
    BossAffect { player: PlayerId, t: i32 },
    /// A boss's drain cut this player's HP by `cut` on the server; their game makes the same cut
    /// and reports it (a loss), which mustn't be taken again.
    DrainCut { player: PlayerId, cut: i32 },
    /// SP a boss's hit drained from a player (`Affect` 4 on them).
    BossSp { player: PlayerId, lost: i32 },
    /// The boss's Data Drain on a player: their game plays its scene (`stream`).
    BossDrain { player: PlayerId, stream: i32 },
    /// What the players' copies of the boss are to show of a decision it made (boss.rs
    /// `Deed::Hint`).
    BossHint { kind: i32, a: i32 },
    /// Magus's leaf `n` took an order or was broken (boss.rs `Deed::Leaf`).
    BossLeaf { n: i32, what: i32 },
    /// The boss has gone (its death played).
    BossGone,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Who {
    Player(PlayerId),
    Enemy(EnemyId),
}

pub struct Zone {
    pub tables: Arc<Tables>,
    pub frame: u64,
    pub players: Vec<Player>,
    pub enemies: Vec<Enemy>,
    pub rng: Rng,
    next_enemy: EnemyId,
    pub events: Vec<Event>,
    /// The field's width and height: it wraps at its edges, and a player's game reports their
    /// position in the copy nearest them (0: it doesn't wrap, or not known yet).
    pub wrap: [f32; 2],
    /// The field's ground and objects (milestone 4d); without, enemies walk a flat plane.
    pub terrain: Option<Arc<collide::Terrain>>,
    /// Each kind's animations, read when it first spawns.
    anims: HashMap<i32, Arc<imoq_data::anims::KindAnims>>,
    /// Spells under way (milestone 4g2).
    pub spells: Vec<spell::Spell>,
    /// Players a spell held this frame (`EntryAffect` 5), and whose spell.
    pub held: Vec<(PlayerId, EnemyId)>,
    /// A dungeon floor's rooms (milestone 6c): its grid, `[x * CELLS + y]`, each cell's room
    /// (`dungeon::NO_ROOM`: none). An enemy sees only the players and allies in its own room,
    /// as the room-by-room game has only one room's.
    pub rooms: Option<Arc<Vec<u16>>>,
    /// The story's boss, while it fights (milestone 7f).
    pub boss: Option<boss::Boss>,
    /// Testing (the server's IMOQ_MMO_TEST_MERCY): as the game's debug mode does it
    /// (common.cpp `DebugAffectAmount`), players take no damage and their landed hits do the
    /// most there is, so a debug build's test runs and the server agree. A Data Bug's protection
    /// breaks with the first that lands, for its Data Drain.
    pub mercy: bool,
    /// Enemies' hits leave players at 1 HP at least: the tutorial's field (event area 14), where
    /// a weak character downed had no way on (Orca's party stands by in it). Its holds count
    /// as the lesson's scene hold too (field.rs: proto::HOLD_SCENE, for games from before it).
    pub no_death: bool,
    /// Testing (the server's IMOQ_MMO_TEST_DRAIN_AFTER): with mercy, the boss's protection
    /// breaks only after this many ticks of its fight, so its moves play before the drain.
    pub drain_after: u32,
    /// Testing (the server's IMOQ_MMO_TEST_BOSS_HIT): with mercy, what a landed hit does to a
    /// boss or its parts in place of the most there is, so its fight runs its course (0: the most).
    pub boss_hit: i32,
    /// Ticks of the boss's fight.
    pub boss_age: u32,
    /// The event field the boss fights on (its stage: Kyvia's disc, fields 9-12).
    pub boss_field: i32,
    /// The last player hit's roll and its damage (-1 a miss), for `--log-rolls`.
    pub last_roll: Option<(imoq_rules::damage::HitRoll, i32)>,
}

/// How much farther than a skill's own range a player may be when the server takes their hit
/// (their position reaches the server a little late).
pub const RANGE_SLACK: f32 = 150.0;

/// How many frames back an enemy's places still count for a player's reach (half a second): their game
/// shows it where it was when the server's word left, and their hit takes as long to come back,
/// so a runner (the goblins of the tag events) is well past where they struck it.
pub const TRAIL_FRAMES: usize = FRAMES_PER_SECOND as usize / 2;

impl Zone {
    pub fn new(tables: Arc<Tables>, seed: u64) -> Zone {
        Zone { tables, frame: 0, players: Vec::new(), enemies: Vec::new(), rng: Rng::new(seed), next_enemy: 1, events: Vec::new(), wrap: [0.0; 2], terrain: None, anims: HashMap::new(), spells: Vec::new(), held: Vec::new(), rooms: None, boss: None, mercy: false, no_death: false, drain_after: 0, boss_hit: 0, boss_age: 0, boss_field: 0, last_roll: None }
    }

    /// The room a dungeon floor has at `pos` (None off its rooms, or in a field).
    pub fn room_of(&self, pos: [f32; 3]) -> Option<u16> {
        let cells = self.rooms.as_ref()?;
        let (x, y) = ((pos[0] / dungeon::CELL_UNITS).floor() as i32, (pos[1] / dungeon::CELL_UNITS).floor() as i32);
        if !(0..dungeon::CELLS).contains(&x) || !(0..dungeon::CELLS).contains(&y) {
            return None;
        }
        cells.get((x * dungeon::CELLS + y) as usize).copied().filter(|&r| r != dungeon::NO_ROOM)
    }

    /// An enemy of a kind at pos; None if the table has no such kind.
    pub fn spawn(&mut self, kind: i32, pos: [f32; 3], yaw: f32) -> Option<EnemyId> {
        self.spawn_in_group(kind, pos, yaw, 0)
    }

    /// `spawn` as a group's member `part` (`enePart`: a gold carrier's load depends on it).
    pub fn spawn_in_group(&mut self, kind: i32, pos: [f32; 3], yaw: f32, part: i32) -> Option<EnemyId> {
        let table = self.tables.enemy(kind)?.clone();
        let mut id = self.next_enemy;
        while (zone_boss::BOSS..=zone_boss::BOSS + boss::LEAVES as EnemyId).contains(&(id % 65535)) {
            id += 1; // (the boss's wire number and its leaves': not an enemy's)
        }
        self.next_enemy = id + 1;
        let tables = self.tables.clone();
        let anims = self.anims.entry(kind).or_insert_with(|| Arc::new(tables.enemy_anims(kind))).clone();
        let e = Enemy::new(id, kind, table, &tables, anims, pos, yaw, part, &mut self.rng);
        self.events.push(Event::Spawned { enemy: id, kind, pos, yaw, hp: e.hp, max_hp: e.max_hp });
        self.enemies.push(e);
        Some(id)
    }

    /// Each player's `ConditionTimeCount` on the server's copy: timers run down (a stat whose
    /// timer ends comes off their real stats). Their HP's and SP's changes are their game's to
    /// report; regeneration's gains are allowed for (`Event::Regen`, `Event::RegenSp`: SP at
    /// the game's fastest, standing out of battle, since the server knows neither as their game
    /// does).
    fn count_players_conditions(&mut self) {
        let tables = self.tables.clone();
        let frame = self.frame as u32;
        for p in self.players.iter_mut() {
            if !p.alive() {
                // down: their game clears them (player.cpp, act 9)
                if p.ct != cond::State::default() {
                    p.ct.clear();
                    p.restat(&tables);
                }
                continue;
            }
            let temp = p.ct.temp;
            let who = cond::Who::Player { quick_sp: true, in_battle: false, no_death: self.no_death };
            for t in p.ct.time_count(who, p.max_hp, p.max_sp, frame) {
                match t {
                    cond::Tick::Affect { t: 9, p0 } => self.events.push(Event::Regen { player: p.id, amount: p0 }),
                    cond::Tick::Sp(n) => self.events.push(Event::RegenSp { player: p.id, amount: n }),
                    _ => {}
                }
            }
            if p.ct.temp != temp {
                p.restat(&tables);
            }
        }
    }

    /// A kind's animations (as `spawn` reads them).
    pub fn kind_anims(&mut self, kind: i32) -> Arc<imoq_data::anims::KindAnims> {
        let tables = self.tables.clone();
        self.anims.entry(kind).or_insert_with(|| Arc::new(tables.enemy_anims(kind))).clone()
    }

    /// What the zone looks like from `at`: its players and enemies in the copy nearest.
    /// `mags`: the looker's spells (its table's mag0, mag1), for whether each already holds what
    /// they give (`has`).
    fn view_from(&self, at: [f32; 3], mags: [i32; 2]) -> (Vec<enemy::Pc>, Vec<enemy::Ally>) {
        // (a dungeon floor: only those in the same room)
        let room = self.rooms.as_ref().map(|_| self.room_of(at));
        let seen = |pos: [f32; 3]| room.is_none_or(|r| r.is_some() && self.room_of(pos) == r);
        // (an AI party member is off the list with its player: a scene holds the whole party)
        let unlisted = |p: &Player| p.off_list() || p.ai_of.is_some_and(|o| self.players.iter().any(|q| q.id == o && q.off_list()));
        let pcs = self.players.iter().filter(|p| seen(p.pos)).map(|p| p.as_pc(self.wrap, at, mags, unlisted(p))).collect();
        let allies = self
            .enemies
            .iter()
            .filter(|e| seen(e.pos))
            .map(|e| enemy::Ally { id: e.id, pos: near_copy(self.wrap, e.pos, at), dead: e.dead, life_rate: e.life_rate, width: e.table.param.base.width, has: has_bits(&e.ct, mags) })
            .collect();
        (pcs, allies)
    }

    pub fn player_mut(&mut self, id: PlayerId) -> Option<&mut Player> {
        self.players.iter_mut().find(|p| p.id == id)
    }

    pub fn add_player(&mut self, p: Player) {
        self.players.retain(|q| q.id != p.id);
        self.players.push(p);
    }

    /// A player leaves, and their AI party members with them.
    pub fn remove_player(&mut self, id: PlayerId) {
        let gone: Vec<PlayerId> = self.players.iter().filter(|p| p.id == id || p.ai_of == Some(id)).map(|p| p.id).collect();
        for g in gone {
            self.remove_one(g);
        }
    }

    /// One player or AI party member leaves.
    pub fn remove_one(&mut self, id: PlayerId) {
        self.players.retain(|p| p.id != id);
        for e in &mut self.enemies {
            e.forget(id);
        }
    }

    /// A player's move (the client predicts its own movement; the server takes it).
    pub fn move_player(&mut self, id: PlayerId, pos: [f32; 3], yaw: f32) {
        if let Some(p) = self.player_mut(id) {
            p.pos = pos;
            p.yaw = yaw;
        }
    }

    /// A player hits an enemy with a skill (1 the attack). The server checks the skill exists, the
    /// enemy is alive and within the skill's reach, and works the hit out itself.
    pub fn player_hit(&mut self, id: PlayerId, enemy: EnemyId, skill: i32) {
        let Some(pi) = self.players.iter().position(|p| p.id == id) else { return };
        let Some(sk) = self.tables.skill(skill).cloned() else {
            self.events.push(Event::Refused { player: id, why: "no such skill" });
            return;
        };
        let Some(ei) = self.enemies.iter().position(|e| e.id == enemy && e.alive()) else {
            self.events.push(Event::Refused { player: id, why: "no such enemy" });
            return;
        };
        if !self.players[pi].alive() {
            self.events.push(Event::Refused { player: id, why: "down" });
            return;
        }
        let reach = sk.trigger_range.max(sk.target_range) + self.enemies[ei].table.param.base.width + RANGE_SLACK;
        if self.trail_dist(self.players[pi].pos, ei) > reach {
            self.events.push(Event::Refused { player: id, why: "out of reach" });
            return;
        }
        let hit = Hit {
            by: self.players[pi].attacker(),
            to: self.enemies[ei].as_target(),
            skill: sk.rules(),
            mag: 1.0,
            h: -1,
            forbid: false,
            plcol: true,
        };
        let mut out = damage::calc(&hit, &mut self.rng);
        out.dmg = self.mercy_by_player(out.dmg);
        self.last_roll = out.roll.map(|r| (r, out.dmg));
        let mags = { let s = &self.enemies[ei].table.skill; [s.mag0, s.mag1] };
        let (pcs, allies) = self.view_from(self.enemies[ei].pos, mags);
        let active = self.enemies.len() as i32;
        let e = &mut self.enemies[ei];
        if let Some((pp, count)) = out.pp {
            e.pp = pp;
            e.pp_count = count;
            if self.mercy && out.dmg >= 0 && count == 0 && e.virus() {
                // (testing: its protection breaks at once, as common.cpp DebugHoldProtectBreak)
                (e.pp, e.pp_count) = (0, 300);
            }
        }
        let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
        e.struck(out.dmg, &view);
        e.hp = (e.hp + out.rec).min(e.max_hp);
        let (eid, kind, level, dead) = (e.id, e.kind, e.table.param.base.level, !e.alive());
        self.events.push(Event::Hit { by: Who::Player(id), to: Who::Enemy(eid), skill, dmg: out.dmg, critical: out.critical });
        let p = &mut self.players[pi];
        let before = p.hp;
        if let Some(d) = out.drain_hp {
            p.hp = (p.hp + d).min(p.max_hp);
        }
        if let Some(d) = out.drain_sp {
            // (their game drains the same on its copy and reports it)
            self.events.push(Event::RegenSp { player: id, amount: d });
        }
        if p.hp != before {
            self.events.push(Event::PlayerHp { player: id, hp: p.hp, max_hp: p.max_hp });
        }
        if dead {
            self.events.push(Event::Died { enemy: eid, kind, level });
        }
    }

    /// A player's Data Drain (`kAffect` 13) on an enemy whose protection is broken
    /// (`ccEnemyInfluence`, `entryDrainEnemy`): the enemy goes, its drained kind comes in its
    /// place facing its way, held untouchable for 60 frames (a race's first kind) or 30.
    pub fn drain(&mut self, id: PlayerId, enemy: EnemyId) -> Option<EnemyId> {
        let Some(pi) = self.players.iter().position(|p| p.id == id) else { return None };
        if !self.players[pi].alive() {
            self.events.push(Event::Refused { player: id, why: "down" });
            return None;
        }
        let Some(ei) = self.enemies.iter().position(|e| e.id == enemy && e.dead == 0) else {
            self.events.push(Event::Refused { player: id, why: "no such enemy" });
            return None;
        };
        if self.enemies[ei].pp_count <= 0 {
            self.events.push(Event::Refused { player: id, why: "protection not broken" });
            return None;
        }
        // (Data Drain, skill 2, reaches 2000)
        let range = self.tables.skill(2).map_or(2000.0, |s| s.trigger_range.max(s.target_range));
        if self.trail_dist(self.players[pi].pos, ei) > range + self.enemies[ei].table.param.base.width + RANGE_SLACK {
            self.events.push(Event::Refused { player: id, why: "out of reach" });
            return None;
        }
        let (kind, pos, yaw) = { let e = &self.enemies[ei]; (e.kind, e.pos, e.yaw()) };
        let to = self.tables.drain_id(kind);
        self.enemies.remove(ei);
        let new = self.spawn(to, pos, yaw)?;
        let held = if self.tables.drained_kind(to) { 60 } else { 30 };
        if let Some(e) = self.enemies.iter_mut().find(|e| e.id == new) {
            e.dead = 1;
            e.drain_cnt = held;
        }
        self.events.push(Event::Drained { player: id, from: enemy, to: new, kind: to });
        Some(new)
    }

    /// A game frame: every enemy thinks and moves; their attacks land.
    pub fn step(&mut self) {
        self.frame += 1;
        // (no enemy freezes far from players: a listed change)
        let active = self.enemies.len() as i32;
        let mut deeds = Vec::new();
        // the bodies a step is pushed off, kept up to date as each enemy moves
        let mut bodies: Vec<motion::Body> = self
            .enemies
            .iter()
            .filter(|e| e.dead == 0)
            .map(|e| motion::Body { enemy: e.id, pos: e.pos, radius: e.table.param.base.width, ty: e.table.param.base.ty })
            .chain(self.players.iter().filter(|p| p.alive()).map(|p| motion::Body { enemy: 0, pos: p.pos, radius: motion::PLAYER_BODY_RADIUS, ty: motion::PLAYER_BODY_TYPE }))
            .collect();
        let terrain = self.terrain.clone();
        for i in 0..self.enemies.len() {
            // each thinks with the zone in the copy of the field nearest it
            let at = self.enemies[i].pos;
            let mags = [self.enemies[i].table.skill.mag0, self.enemies[i].table.skill.mag1];
            let (pcs, allies) = self.view_from(at, mags);
            for b in bodies.iter_mut() {
                b.pos = near_copy(self.wrap, b.pos, at);
            }
            let world = motion::Surroundings { terrain: terrain.as_deref(), bodies: &bodies };
            let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
            let e = &mut self.enemies[i];
            if e.trail.len() >= TRAIL_FRAMES {
                e.trail.pop_front();
            }
            e.trail.push_back(e.pos);
            let done = e.step(&view, &mut self.rng, &world);
            e.exclusive(&self.tables, &mut self.rng);
            if let Some(b) = bodies.iter_mut().find(|b| b.enemy == e.id) {
                b.pos = e.pos;
            }
            deeds.extend(done.into_iter().map(|d| (e.id, d)));
        }
        for (eid, deed) in deeds {
            match deed {
                Deed::Hit { target: Mark::Player(p), skill } => self.enemy_hit(eid, p, &skill, None),
                Deed::Cast { target, skill_id, skill } => self.begin_spell(eid, target, skill_id, skill),
                // (mad: its own side, or itself)
                Deed::Hit { target: Mark::Enemy(t), skill } => self.enemy_hits_enemy(eid, t, &skill),
            }
        }
        self.step_boss();
        self.held.clear();
        self.step_spells();
        self.count_players_conditions();
        // gone once their death has played (`condition.dead` 3), 1 in 4 leaving a box
        // (`entryEnemyObject`)
        for i in 0..self.enemies.len() {
            if self.enemies[i].dead == 3 && rng::CcRand::cc_rand(&mut self.rng) & 3 == 0 {
                let gimmick = rng::CcRand::cc_rand(&mut self.rng) & 1;
                let e = &self.enemies[i];
                self.events.push(Event::Dropped { enemy: e.id, gimmick, pos: e.pos, dir: e.dirc });
            }
        }
        self.enemies.retain(|e| e.dead != 3);
    }

    /// A hit's damage on a player, with IMOQ_MMO_TEST_MERCY: none (a miss stays one).
    pub(crate) fn mercy_on_player(&self, dmg: i32) -> i32 {
        if self.mercy && dmg > 0 { 0 } else { dmg }
    }

    /// The least HP an enemy's hit leaves a player with: 1 where nobody dies (`no_death`), else 0.
    pub(crate) fn player_hp_floor(&self) -> i32 {
        if self.no_death { 1 } else { 0 }
    }

    /// A player's landed hit, with IMOQ_MMO_TEST_MERCY: the most there is (imoq::kMaxDamage).
    pub(crate) fn mercy_by_player(&self, dmg: i32) -> i32 {
        if self.mercy && dmg >= 0 { 9999 } else { dmg }
    }

    /// `mercy_by_player` for a hit on a boss or its parts: `boss_hit`, if it is set.
    pub(crate) fn mercy_on_boss(&self, dmg: i32) -> i32 {
        if self.mercy && dmg >= 0 && self.boss_hit > 0 { self.boss_hit } else { self.mercy_by_player(dmg) }
    }

    /// An enemy's attack lands on a player. A hit note has checked its reach; a spell (`cast`: its
    /// id; cast on its start note: it doesn't fly yet) reaches as far as its trigger range.
    fn enemy_hit(&mut self, eid: EnemyId, target: PlayerId, sk: &imoq_data::Skill, cast: Option<i32>) {
        let skill = cast.unwrap_or(-1);
        let Some(e) = self.enemies.iter().find(|e| e.id == eid) else { return };
        let Some(pi) = self.players.iter().position(|p| p.id == target && p.alive()) else { return };
        if cast.is_some() && self.dist(e.pos, self.players[pi].pos) > sk.trigger_range.max(sk.target_range) + e.table.param.base.width + 60.0 {
            self.events.push(Event::Hit { by: Who::Enemy(eid), to: Who::Player(target), skill, dmg: -1, critical: false });
            return; // (they stepped out of its reach)
        }
        let hit = Hit { by: e.attacker(), to: self.players[pi].target(), skill: sk.rules(), mag: 1.0, h: -1, forbid: false, plcol: true };
        let mut out = damage::calc(&hit, &mut self.rng);
        out.dmg = self.mercy_on_player(out.dmg);
        let floor = self.player_hp_floor();
        let p = &mut self.players[pi];
        if out.dmg > 0 {
            p.hp = (p.hp - out.dmg).max(floor.min(p.hp));
        }
        p.hp = (p.hp + out.rec).min(p.max_hp);
        let (hp, max_hp, pid) = (p.hp, p.max_hp, p.id);
        self.events.push(Event::Hit { by: Who::Enemy(eid), to: Who::Player(pid), skill, dmg: out.dmg, critical: out.critical });
        self.events.push(Event::PlayerHp { player: pid, hp, max_hp });
    }

    /// A player's condition skill took on an enemy (their game rolled the success; a skill of
    /// the condition kind, the enemy in its reach). What it told (`EntryAffect` 0x11, 0x12, or a
    /// fail when already held).
    pub fn player_condition(&mut self, id: PlayerId, enemy: EnemyId, skill: i32) -> Option<cond::Took> {
        let Some(pi) = self.players.iter().position(|p| p.id == id && p.alive()) else { return None };
        let sk = self.tables.skill(skill).cloned()?;
        if sk.ty & 0x30000 == 0 {
            self.events.push(Event::Refused { player: id, why: "not a condition skill" });
            return None;
        }
        let ei = self.enemies.iter().position(|e| e.id == enemy && e.dead == 0)?;
        let reach = sk.trigger_range.max(sk.target_range) + self.enemies[ei].table.param.base.width + RANGE_SLACK;
        if self.trail_dist(self.players[pi].pos, ei) > reach {
            self.events.push(Event::Refused { player: id, why: "out of reach" });
            return None;
        }
        let (pcs, allies) = self.view_from(self.enemies[ei].pos, [0, 0]);
        let active = self.enemies.len() as i32;
        let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
        Some(self.enemies[ei].modify_condition(skill, &sk, &view))
    }

    /// A player's game holding an enemy in place (`EntryAffect` 5: `ccSkillHold` each frame a
    /// skill's effect plays, or a scene's hold, `ccThEvHold`: Orca's tutorial lesson): its next tick
    /// held, as the game's `condition.hold` (cleared after each tick); `scene`: in a puppet show,
    /// which keeps it still too (`Enemy::hold`). Within the widest skill reach the tables have.
    pub fn player_hold(&mut self, id: PlayerId, enemy: EnemyId, scene: bool) -> bool {
        let Some(pos) = self.players.iter().find(|p| p.id == id && p.alive()).map(|p| p.pos) else { return false };
        let Some(ei) = self.enemies.iter().position(|e| e.id == enemy && e.dead == 0) else { return false };
        let widest = self.tables.skills.iter().map(|s| s.target_range.max(s.trigger_range)).fold(0.0f32, f32::max);
        if self.trail_dist(pos, ei) > widest + self.enemies[ei].table.param.base.width + RANGE_SLACK {
            self.events.push(Event::Refused { player: id, why: "out of reach" });
            return false;
        }
        self.enemies[ei].hold(scene);
        true
    }

    /// A mad enemy's attack lands on one of its own side, or on itself (`ccSkillDamage`: the
    /// game's damage rule between two enemies).
    fn enemy_hits_enemy(&mut self, eid: EnemyId, tid: EnemyId, sk: &imoq_data::Skill) {
        let Some(e) = self.enemies.iter().find(|e| e.id == eid) else { return };
        let Some(ti) = self.enemies.iter().position(|t| t.id == tid && t.dead == 0) else { return };
        let hit = Hit { by: e.attacker(), to: self.enemies[ti].as_target(), skill: sk.rules(), mag: 1.0, h: -1, forbid: false, plcol: true };
        let out = damage::calc(&hit, &mut self.rng);
        let (pcs, allies) = self.view_from(self.enemies[ti].pos, [0, 0]);
        let active = self.enemies.len() as i32;
        let view = enemy::View { pcs: &pcs, allies: &allies, active, frame: self.frame as u32 };
        let t = &mut self.enemies[ti];
        if let Some((pp, count)) = out.pp {
            t.pp = pp;
            t.pp_count = count;
        }
        t.struck(out.dmg, &view);
        t.hp = (t.hp + out.rec).min(t.max_hp);
        let (kind, level, dead) = (t.kind, t.table.param.base.level, !t.alive());
        self.events.push(Event::Hit { by: Who::Enemy(eid), to: Who::Enemy(tid), skill: -1, dmg: out.dmg, critical: out.critical });
        if dead {
            self.events.push(Event::Died { enemy: tid, kind, level });
        }
    }

    /// The distance on the ground the short way round (across a seam when that is shorter).
    pub fn dist(&self, a: [f32; 3], b: [f32; 3]) -> f32 {
        dist2d(near_copy(self.wrap, a, b), b)
    }

    /// How near `pos` is to enemy `ei`, where it is or was in the last `TRAIL_FRAMES`: what a
    /// player's hit, condition, hold or drain on it is measured by.
    fn trail_dist(&self, pos: [f32; 3], ei: usize) -> f32 {
        let e = &self.enemies[ei];
        e.trail.iter().chain([&e.pos]).map(|&p| self.dist(pos, p)).fold(f32::INFINITY, f32::min)
    }

    /// The events since the last call.
    pub fn take_events(&mut self) -> Vec<Event> {
        std::mem::take(&mut self.events)
    }
}

/// `pos` moved by whole field sizes to the copy nearest `to` (a field `wrap`s at its edges; 0:
/// that way it doesn't).
pub fn near_copy(wrap: [f32; 2], pos: [f32; 3], to: [f32; 3]) -> [f32; 3] {
    let mut out = pos;
    for k in 0..2 {
        if wrap[k] > 0.0 {
            out[k] -= wrap[k] * ((pos[k] - to[k]) / wrap[k]).round();
        }
    }
    out
}

pub fn dist2d(a: [f32; 3], b: [f32; 3]) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

/// The kind of target a character type is, for the damage rule's checks.
pub fn kind_of(ty: i32) -> Kind {
    Kind::of(ty)
}

#[cfg(test)]
mod tests;

/// `has` for a looker with spells `mags`: bit 0 when `st` holds what mag0 gives, bit 1 mag1.
fn has_bits(st: &cond::State, mags: [i32; 2]) -> u8 {
    let mut has = 0;
    for (k, m) in mags.into_iter().enumerate() {
        if m != 0 && cond::holds(st, m) {
            has |= 1 << k;
        }
    }
    has
}
