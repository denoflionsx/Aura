//! A field this server owns (docs/mmo-server.md, milestone 3): an `imoq_world::Zone` and what the
//! clients need to follow it. Each field speaks as a virtual peer of its own, because a client takes
//! one place per server peer (docs/wire-protocol.md 3.4, gotcha 5).
//!
//! The field's enemy kinds are its own: the three its keywords and the game's server give
//! (`imoq_world::fieldgen`, milestone 4a). The players' games say which kinds they loaded and
//! with which animations (kFieldKinds), which is all the server takes from them; a kind of the
//! field's that a game didn't load is logged. (Tables without the keyword tables, as the tests'
//! made-up ones: the games' kinds.)
//!
//! Where they come from is the field's own layout too (`imoq_world::layout`, 4b): its magic circle
//! spots, as the game lays them out from the keywords and the first player's story (crisis,
//! hacked: kFieldKinds). As the game fills them (4c): a spot that isn't a portal holds a free
//! group from the start (`entryObject`: a kind of the three, 1..esize of it on a ring of 300, the
//! members after the first maybe of another kind); a portal opens when a player comes within 3000
//! (kCircle, so the players' own copies open), and 50 frames on holds a box one time in eight or
//! else a group (`entryCircleObject`). Changed from the game for a shared world: a group that's
//! all gone comes back `--respawn` seconds on, out of players' sight, and a used portal can open
//! again after as long. Without a layout (tables without the keyword tables) the milestone-3
//! spawners: rings round where the first player stood.
//!
//! A dungeon floor is a field too (milestone 6b): one per party (`party`, its leader), the floor's
//! rooms in floor coordinates, laid out once a player's game says its volume and which dungeon
//! (kFieldKinds). Each player is told the floor's peer runs the room they are in (`rooms`), as
//! the room-by-room game takes one place per server peer.

use imoq_net::Peer;
use crate::proto::{self, Affect, EnemyEntry, Place};
use imoq_data::stats::Gear;
use imoq_data::Tables;
use imoq_world::dungeon::{Dungeon, GimKind};
use imoq_world::fieldgen::FieldCode;
use imoq_world::layout::{Layout, Story};
use imoq_world::{dist2d, EnemyId, Event, Player, PlayerId, Who, Zone, FRAMES_PER_SECOND};
use std::sync::Arc;

/// How far from a player its snapshots reach (the engine owner's 10000).
pub const SNAPSHOT_REACH: f32 = 10000.0;
/// A spawner fills as a magic circle opens: only with a player this near (gmcircle.cpp: 3000).
pub const OPEN_RANGE: f32 = 3000.0;
/// Without a layout, spawners lie this far from where the first player arrived (not on the gate).
pub const SPAWN_NEAR: f32 = 3500.0; // (beyond OPEN_RANGE: none fills on arrival)
pub const SPAWN_FAR: f32 = 7000.0;
/// Frames from a portal opening to what it holds coming out (gmcircle.cpp: 30, then 20).
pub const PORTAL_FRAMES: u64 = 50;
/// A group's members stand this far round its spot (`entryObject`).
pub const GROUP_RING: f32 = 300.0;
/// Game frames after a player enters a field during which their game's HP counts (what their HP
/// did on the way, in town or the gate, isn't the server's to undo).
pub const ENTRY_FRAMES: u64 = 2 * FRAMES_PER_SECOND as u64;

/// Something for the network layer to send.
#[derive(Debug, PartialEq)]
pub enum Out {
    /// To one player (a peer), reliable or not.
    To { peer: Peer, data: Vec<u8>, reliable: bool },
    /// To one player, reliable, with the bytes at these offsets naming players: each written as
    /// that player's id in the receiver's game (0xFE when it doesn't see them).
    Naming { peer: Peer, data: Vec<u8>, ids: Vec<(usize, Peer)> },
    Log(String),
    /// A key item the server gave a player (a box's, won): into their story's copy, whose
    /// conditions ask for it (G22's remedies: `ccEvItem` 15:54-57)
    KeyItem { peer: Peer, id: u16 },
    /// An event statue's own item, for whichever of `players` is on a quest that wants it: the
    /// server answers with `give_statue_item`. `used`: the statue was used just now (none: a
    /// player who came to its floor after).
    StatueItem { item: i32, name: String, players: Vec<Peer>, used: Option<StatueUse> },
    /// The story's boss fell to these players.
    BossBeaten { code: i32, players: Vec<Peer> },
}

/// Heals a player's game may report: up to their most HP's worth in each 45 frames (the engine
/// server took one per 45 frames, which undid a second heal close after); how often kHp is
/// resent; the allowance for other gains: 5% of the most HP every 5 seconds.
pub const HEAL_FRAMES: u64 = 45;
pub const HP_RESEND_FRAMES: u64 = 15;
pub const OTHER_GAIN_FRAMES: u64 = 5 * FRAMES_PER_SECOND as u64;
/// A roll closes after this long; whoever hasn't chosen passes (online.cpp: kLootSeconds).
pub const LOOT_FRAMES: u64 = 30 * FRAMES_PER_SECOND as u64;
/// How near a box an opening must be reported (net_enemies.cpp: box_at's 80), and how near its
/// opener (an opening reaches a box 120 away, with slack for their report's lag).
pub const BOX_NEAR: f32 = 80.0;
pub const BOX_REACH: f32 = 800.0;
/// How near a Spring of Myst a player's game must say they were: the game lets Action reach it
/// from its width (500) + 300 + the player's (45) from its middle (gamectrl.cpp), and the server's
/// copy of where they stand can be a few steps behind.
pub const SPRING_REACH: f32 = 1200.0;
/// How near a statue's place its user's game must say it was (a large model).
pub const STATUE_NEAR: f32 = 300.0;
/// A place's script enemies, at most (the engine's kMaxSpawned).
pub const SCRIPT_ENEMIES: usize = 64;

/// Whether a player may have opened a floor's box or used its statue: their last position is
/// near it, or the room their game last said they were in is its room. (Positions come a few
/// times a second, and a warp or a run up to it outpaces them; the room is told on entry.)
fn in_reach(gim: [f32; 3], room: usize, me: [f32; 3], here: Option<i8>) -> bool {
    dist2d(gim, me) < BOX_REACH || here == Some(room as i8)
}
/// Most unopened boxes a field keeps (the oldest go: their copies stay shut).
pub const MOST_DROPS: usize = 64;
/// The faces a thing left in the field stands on (`ccLandHitCheck`'s mask in entctrl.cpp).
const FLOORS: u32 = 0x2000_0002;
/// How long a skill's payment covers its hits (a spell's cast and its hits after).
pub const PAID_FRAMES: u64 = 600;
/// `--log-rolls` (and the console's `rolls on|off`): every player hit's roll in the log.
pub static LOG_ROLLS: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);
/// kAffect p2 flag: a hit by the player's AI party member (a cast member in their own party),
/// not their own character.
pub const AI_MEMBER: i32 = 0x100;
/// AI members' hits with a costly skill taken in `PAID_FRAMES` (a skill hits a few times; three
/// members): more are refused as a skill nobody paid for.
pub const AI_SKILL_HITS: usize = 60;
/// How long a source of items (a roll won, a Data Drain) covers the gain their game reports.
pub const CREDIT_FRAMES: u64 = 60 * FRAMES_PER_SECOND as u64;
/// A story step's gift is credited when the step is sent (its scene gives it while it plays, before
/// the game says it played), for as long as a scene can run.
pub const STORY_CREDIT_FRAMES: u64 = 15 * 60 * FRAMES_PER_SECOND as u64;
/// Such a gift's `Credit::why`.
pub const EVENT_GIFT: &str = "an event";
/// How long an item's use (a loss in their bag) and a claim for it (a skill an item cast, an
/// item's SP) wait for each other: their game reports its bag every 10 frames.
pub const USE_FRAMES: u64 = 120;
/// Most SP regeneration their reports may still claim (three of the game's ticks at its fastest:
/// its count's phase differs from the server's).
pub const SP_CREDIT_TICKS: i32 = 3;
/// How long after a boss's drain their game's report of its loss is absorbed (it sets it as the
/// drain's Influence 13 reaches it).
pub const DRAIN_CREDIT_FRAMES: u64 = 10 * FRAMES_PER_SECOND as u64;

/// The server's hold on a player's HP.
#[derive(Default)]
pub struct HpWatch {
    pub sent: Option<(i32, i32)>,
    pub sent_frame: u64,
    pub last_heal: Option<u64>,
    pub healed: i32,
    pub entered: u64,
    pub allowance: i32,
    pub allowance_frame: Option<u64>,
    /// Their conditions last sent (`kCond`: the signature) and when.
    pub cond_sent: Option<u64>,
    pub cond_sent_frame: u64,
    /// Condition reports not taken, logged so far.
    pub cond_refused: u32,
    /// HP the server's copy regenerated that their report may claim (beyond the allowance).
    pub regen_credit: i32,
    /// A boss drain's cut the server made (`DrainCut`) and when: their game's report of the same
    /// loss is absorbed by it, not taken twice.
    pub drain_credit: i32,
    pub drain_frame: u64,
    /// SP last sent (kSp) and when; SP gains the server's copy had that their reports may claim;
    /// item gains in the window that began at `sp_item_frame`.
    pub sp_sent: Option<(i32, i32)>,
    pub sp_sent_frame: u64,
    pub sp_credit: i32,
    pub sp_item_frame: Option<u64>,
    pub sp_items: i32,
    /// Skills they paid for (or an item cast) and when: a hit with a skill needs one.
    pub paid: Vec<(i32, u64)>,
    /// Hits with a skill that cost SP by their AI party members (BlackRose: kAffect p2 `AI_MEMBER`),
    /// and when: their SP is their game's own, so none is paid here; `AI_SKILL_HITS` a window.
    pub ai_hits: Vec<u64>,
    /// Hits the zone refused (out of reach, ...), logged so far.
    pub hits_refused: u32,
    /// Hits on an enemy id the field doesn't have (gone, or their game's ids not the server's).
    pub hits_unknown: u32,
    /// SP reports not taken, logged so far.
    pub sp_refused: u32,
}

/// A box the server left (an enemy's or a portal's), unopened.
pub struct Drop {
    pub num: u16,
    /// 0 Treasure, 1 Risky Treasure.
    pub gimmick: i16,
    /// `entRoot`: 1 an enemy's, 2 a portal's.
    pub root: i16,
    pub pos: [f32; 3],
    pub dir: f32,
    /// The portal that held it (it doesn't open again while its box is shut).
    pub spawner: Option<usize>,
    /// Players whose games have it.
    pub told: Vec<Peer>,
    /// What it holds, the server's `AreaItem` roll (category << 16 | id, name); None when the
    /// tables lack the box lists or the field's keywords, and the opener's game rolls.
    pub item: Option<(i32, String)>,
    /// A Risky Treasure's trap (`param[2]`: 0-2, as gmbox.cpp picks one); -1 none.
    pub trap: i32,
    /// A Risky Treasure's item once its trap is disarmed (`item` is what it holds sprung).
    pub disarmed: Option<(i32, String)>,
}

/// What a dungeon floor's party has used of it (mmo-server 6d): its boxes opened (by their
/// index in the layout's `gims`), its statue, and its portals opened (by spawner index). The server keeps it across the floor closing
/// while the dungeon has a floor open (main.rs), as one visit of the game's keeps its dungeon.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct FloorState {
    pub boxes: std::collections::BTreeSet<usize>,
    /// Portals that have opened: the game keeps them gone for the visit, so a floor closed and
    /// made again (its party back from another floor) opens none of them again (2026-12-21: they
    /// came out unseen, the games having no portal there).
    pub portals: std::collections::BTreeSet<usize>,
    pub statue: bool,
    /// Who has had their own copy of the statue's quest item (`give_statue_item`).
    pub copies: std::collections::BTreeSet<Peer>,
}

/// A statue just used: by whom, the party's players in its room (who roll), the party (who hears
/// how it went), and where it is.
#[derive(Clone, Debug, PartialEq)]
pub struct StatueUse {
    pub by: Peer,
    pub rollers: Vec<Peer>,
    pub party: Vec<Peer>,
    pub pos: [f32; 3],
}

/// A roll for a box's item among its opener's party here (online.cpp: LootRoll).
pub struct Roll {
    pub id: u16,
    pub item: i32,
    pub name: String,
    pub players: Vec<Peer>,
    /// Who hears the result: the opener and their party, as the box was opened.
    pub party: Vec<Peer>,
    pub choices: std::collections::BTreeMap<Peer, u8>,
    pub started: u64,
}

/// A player and the others in their party, the player first.
fn with_party(peer: Peer, party: &[Peer]) -> Vec<Peer> {
    std::iter::once(peer).chain(party.iter().copied().filter(|&p| p != peer)).collect()
}

/// What a spawner is.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum SpotKind {
    /// A magic circle spot that isn't a portal: a free group.
    Group,
    /// A Magic Portal.
    Portal,
    /// Without a layout: one enemy, filled when a player comes near.
    Ring,
}

pub struct Spawner {
    pub pos: [f32; 3],
    pub kind: SpotKind,
    /// What it holds now.
    pub members: Vec<EnemyId>,
    /// From when it may fill (again).
    pub due: u64,
    /// A portal opening: when what it holds comes out.
    pub opens_at: Option<u64>,
    /// Whether it has filled before (a free group's first comes whoever is near).
    pub filled: bool,
    /// Whether nobody has been near since it was used, so it may fill again once `due` (a player
    /// standing at a portal they emptied doesn't get the next lot at once).
    pub again: bool,
    /// A dungeon floor's: the room it is in. It opens only for a player in that room, and once.
    pub room: Option<usize>,
    /// An event's portal (0xc, milestone 7e2): what it holds, (type: 0 enemies, 1 a box; the
    /// kind or box; how many), once.
    pub fixed: Option<(i32, i32, i32)>,
}

impl Spawner {
    fn new(pos: [f32; 3], kind: SpotKind, due: u64) -> Spawner {
        Spawner { pos, kind, members: Vec::new(), due, opens_at: None, filled: false, again: true, room: None, fixed: None }
    }
}

pub struct Field {
    /// Where (a dungeon floor's with block -1: the floor as one zone).
    pub place: Place,
    /// A dungeon floor's party (its leader's peer); None for a field everyone shares.
    pub party: Option<Peer>,
    /// Which of the field's dungeons it is (a field type 4 has two), for a party's floor.
    pub dungeon_no: u8,
    /// An event dungeon's floor: event flag 314.62 of the story its games follow (the dungeon in
    /// its usual look, `SetDungeonTypeFromField`).
    pub unhacked: bool,
    /// A hand-made event map (7e2b): its event area and the block whose walls it has.
    pub map: Option<(i32, i32)>,
    /// A boss stage (7f): its event area (1-12), where the story's boss fights.
    pub stage: Option<i32>,
    /// A dungeon floor's layout, once a player's game has said its volume (kFieldKinds).
    pub dungeon: Option<Dungeon>,
    /// A dungeon floor's players' rooms, as last told to them (kServe with that block).
    pub rooms: std::collections::BTreeMap<Peer, i8>,
    /// Where each player's game last said they were, in its own coordinates. The server's copy
    /// (`unwrap_pos`) runs on across the seams, any number of field sizes away after a long walk
    /// one way; what is sent to a game goes in the copy nearest this (`for_game`), as its own
    /// folding takes back only one field size (an untargetable enemy, a field away).
    pub reported: std::collections::BTreeMap<Peer, [f32; 3]>,
    /// The virtual peer it speaks as.
    pub peer: Peer,
    pub zone: Zone,
    /// What its keywords made on the game's server (None: keywords not in the tables).
    pub code: Option<FieldCode>,
    /// The kinds its keywords give (`FieldCode::enemy_kinds`; empty: none known).
    pub own_kinds: Vec<i32>,
    /// The kinds it may hold, each with the animations its model has (a kind twice in the
    /// field's window is drawn twice as often, as `ccRandomRegisterEnemy` draws).
    pub kinds: Vec<(i32, u16)>,
    /// Its layout, once the first player's story is known (kFieldKinds).
    pub layout: Option<Layout>,
    pub spawners: Vec<Spawner>,
    /// Players here: peer ids (also the zone's player ids).
    pub players: Vec<Peer>,
    /// The game's server it was laid out for (Δ, Θ).
    pub server: i8,
    /// Its number for the scripts (7h5; 0 until they've been told of it).
    pub script_id: u32,
    /// Enemies the scripts made here (at most `SCRIPT_ENEMIES`).
    pub script_spawned: usize,
    /// Enemies that died here since the scripts last heard: kind, the player who last hit it, where.
    pub kills: Vec<(i32, Option<Peer>, [f32; 3])>,
    /// Who last hit each enemy (for `kills`).
    last_hit: std::collections::BTreeMap<EnemyId, Peer>,
    /// Who sent each enemy's latest hit and whether an AI party member of theirs made it
    /// (`AI_MEMBER`): the shown number says so (`T_SHOW_ONLY` p1 `SHOWN_BY` and their id, p2 = 1 for an AI member),
    /// for UI mods' damage source on every game.
    hit_from: std::collections::BTreeMap<EnemyId, (Peer, bool)>,
    /// Game frames since the last player left (it closes after a while).
    pub empty_frames: u32,
    pub killed: Vec<EnemyId>,
    /// Players a spell holds, as last told (`kAffect` 5 when it starts, 6 when it stops).
    held: Vec<(PlayerId, EnemyId)>,
    /// Enemies' hits on players by kind since the last report: [landed, missed, of them spells].
    tally: std::collections::BTreeMap<i32, [u32; 3]>,
    /// Players' hits on enemies by kind since the last log: landed, blocked (0: an enemy's
    /// `Exdefense`), missed.
    struck: std::collections::BTreeMap<i32, [u32; 3]>,
    tally_frames: u64,
    /// Per player: their HP is the server's (kHp), changes their game makes come as kHpDelta.
    pub hp: std::collections::BTreeMap<Peer, HpWatch>,
    /// The boss's going told (its last state, 7f).
    boss_gone_sent: bool,
    /// The enemies the story's steps brought (group, step), a drained one's new self in its place.
    event_made: Vec<((i32, usize), EnemyId)>,
    /// Per player: their items (mmo-server 5e).
    pub bags: std::collections::BTreeMap<Peer, Bag>,
    population: usize,
    respawn_frames: u64,
    pub drops: Vec<Drop>,
    next_drop: u16,
    pub rolls: Vec<Roll>,
    next_roll: u16,
    /// A dungeon floor's boxes opened and statue used (6d).
    pub used: FloorState,
    /// Players told what is used here (as they arrive on the floor).
    told_used: Vec<Peer>,
    /// Each player's breakables broken since they last entered their room (`breaks` indices).
    broken: std::collections::BTreeMap<Peer, std::collections::BTreeSet<usize>>,
    /// Where each player picked Grunty food up here (each player's own, as their game laid it out).
    foods: std::collections::BTreeMap<Peer, Vec<[f32; 3]>>,
    /// What the Spring of Myst here gave each player (once a field, up to three: `SetFountain`, `FountainMenu2`).
    springs: std::collections::BTreeMap<Peer, Vec<i32>>,
    /// Players whose record (the server's, `Account::springs`) has this field's spring from an
    /// earlier visit: it gives them nothing (the game hides a used spring: `CheckFountain`).
    pub spring_spent: std::collections::BTreeSet<Peer>,
}

/// A player's items as the server keeps them while they're here (mmo-server 5e): taken from their
/// first report here, then gains only as far as something here gave them (`credits`).
#[derive(Clone, Debug, Default)]
pub struct Bag {
    pub items: std::collections::BTreeMap<(u8, u16), u8>,
    pub known: bool,
    pub credits: Vec<Credit>,
    /// Items gone from it lately (one of each may back a claim), and when.
    pub used: Vec<((u8, u16), u64)>,
    /// Claims for an item's use waiting for it (`USE_FRAMES`).
    pub claims: Vec<(ItemClaim, u64)>,
    /// Hits and conditions of a skill whose claim is still waiting: taken once it's settled.
    pub held: Vec<Affect>,
}
/// Most of them held for a player.
pub const MOST_HELD: usize = 64;

impl Bag {
    /// Whether a claim for an item that cast `skill` is waiting.
    fn claimed(&self, skill: i32) -> bool {
        self.claims.iter().any(|&(c, _)| c == ItemClaim::Skill(skill))
    }
}

/// What their game said an item did, which needs that item gone from their bag.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum ItemClaim {
    /// It cast this skill (`kSpDelta` kind 4: a Health Drink's Repth, a scroll's spell).
    Skill(i32),
    /// It gave this much SP (`kSpDelta` kind 1: the souls, the wine, the coffee).
    Sp(i32),
}

impl ItemClaim {
    /// Whether using `item` does this: an item whose skill it is (useitem.cpp: categories 10, 11
    /// cast their table's skill), or an item that gives SP (10:18-22).
    pub fn fits(&self, tables: &Tables, item: (u8, u16)) -> bool {
        match *self {
            ItemClaim::Skill(s) => matches!(item.0, 10 | 11) && tables.items[item.0 as usize - 10].get(item.1 as usize).is_some_and(|i| i.skill_id == s),
            ItemClaim::Sp(_) => item.0 == 10 && (18..=22).contains(&item.1),
        }
    }
}

/// A source of an item: one of `any_of`, once, until `until`.
#[derive(Clone, Debug)]
pub struct Credit {
    pub any_of: Vec<(u8, u16)>,
    pub until: u64,
    pub why: &'static str,
}

/// SP an item (or a skill or condition) gave, taken as heals are: up to the most SP in each 45
/// frames. Why not all of it was taken, if it wasn't.
fn item_sp(p: &mut Player, w: &mut HpWatch, amount: i32, frame: u64) -> Option<String> {
    if w.sp_item_frame.is_none_or(|f| frame >= f + HEAL_FRAMES) {
        w.sp_item_frame = Some(frame);
        w.sp_items = 0;
    }
    let got = amount.min(p.max_sp - w.sp_items).max(0);
    w.sp_items += got;
    p.sp = (p.sp + got).min(p.max_sp);
    (got < amount).then(|| "more SP than the most in 45 frames".to_string())
}

/// An item code (`category << 16 | id`) as a bag's key.
pub fn item_key(code: i32) -> Option<(u8, u16)> {
    ((0..16).contains(&(code >> 16)) && code >= 0).then(|| ((code >> 16) as u8, (code & 0xFFFF) as u16))
}

/// The wire id of an enemy (never 0).
/// An affect on zone player `p` for their game: theirs as it is, or, on an AI party member
/// (`ai_parts`), its player's as `T_ON_AI` + t with its party slot in p2.
pub fn affect_for(p: PlayerId, id: u16, t: i32, mut a: [i32; 3]) -> (Peer, Vec<u8>) {
    match imoq_world::ai_parts(p) {
        Some((owner, slot)) => {
            a[2] = slot as i32;
            (owner as Peer, Affect { id, t: proto::T_ON_AI + t, p: a }.encode())
        }
        None => (p as Peer, Affect { id, t, p: a }.encode()),
    }
}

/// The player a kAffect's p1 names (`Out::Naming`); an AI party member has no id of its own there
/// and stays 0xFE (nobody the receiver sees).
fn named_player(p: Option<PlayerId>) -> Vec<(usize, Peer)> {
    p.filter(|&p| imoq_world::ai_parts(p).is_none()).map(|p| (proto::AFFECT_P1, p as Peer)).into_iter().collect()
}

pub fn wire_id(id: EnemyId) -> u16 {
    ((id - 1) % 65535 + 1) as u16
}

impl Field {
    /// Its enemies alive (the metrics).
    pub fn enemy_count(&self) -> usize {
        self.zone.enemies.iter().filter(|e| e.alive()).count()
    }

    /// Its enemies alive as the players' games report theirs (base type bits, base id): a
    /// story's conditions on its events' enemies.
    pub fn story_enemies(&self) -> Vec<(i32, i32)> {
        self.zone.enemies.iter().filter(|e| e.alive()).map(|e| (e.table.param.base.ty, e.table.param.base.id)).collect()
    }

    /// Whether an enemy a story's step brought still lives here (`Facts::served_active`).
    pub fn event_fight(&self) -> bool {
        self.zone.enemies.iter().any(|e| e.alive() && self.event_made.iter().any(|m| m.1 == e.id))
    }

    /// The enemies a step brought, taken away: it plays again and brings them anew (the floor stays
    /// open a minute, and the next visit found two of them).
    pub fn drop_event(&mut self, step: (i32, usize)) {
        let made = std::mem::take(&mut self.event_made);
        self.zone.enemies.retain(|e| !made.contains(&(step, e.id)));
        self.event_made = made.into_iter().filter(|m| m.0 != step).collect();
    }

    /// Whether a story's boss fights here (the metrics).
    pub fn has_boss(&self) -> bool {
        self.zone.boss.is_some()
    }

    #[cfg_attr(not(test), allow(dead_code))]
    pub fn new(tables: Arc<Tables>, place: Place, server: i8, peer: Peer, population: usize, respawn_s: u32, seed: u64) -> Field {
        Field::new_in(tables, place, server, peer, population, respawn_s, seed, imoq_world::fieldgen::StandIns::default())
    }

    /// `new` for a story's event area: its stand-ins (area 71's after event 217, 47's in Vol. 3).
    #[allow(clippy::too_many_arguments)]
    pub fn new_in(tables: Arc<Tables>, place: Place, server: i8, peer: Peer, population: usize, respawn_s: u32, seed: u64, stand: imoq_world::fieldgen::StandIns) -> Field {
        let code = FieldCode::of_zone_in(&tables.world, place.zone, server as i32, place.area == 2, stand);
        let own_kinds = code.as_ref().map(|c| c.enemy_kinds(&tables.world)).unwrap_or_default();
        let map = (place.area == 1 && place.zone < 0 && imoq_world::handmade::map_models(-place.zone, 0).is_some()).then_some((-place.zone, 0));
        let terrain = map.and_then(|(c, b)| imoq_world::handmade::terrain(&tables.world, c, b)).map(|(t, _)| Arc::new(t));
        let mut zone = Zone::new(tables, seed);
        // testing: a debug build's runs (their party takes no damage, their hits kill), the same here
        zone.mercy = std::env::var_os("IMOQ_MMO_TEST_MERCY").is_some_and(|v| v != "0");
        zone.drain_after = std::env::var("IMOQ_MMO_TEST_DRAIN_AFTER").ok().and_then(|v| v.parse().ok()).unwrap_or(0);
        zone.boss_hit = std::env::var("IMOQ_MMO_TEST_BOSS_HIT").ok().and_then(|v| v.parse().ok()).unwrap_or(0);
        zone.terrain = terrain;
        Field {
            place,
            party: None,
            dungeon_no: 0,
            unhacked: false,
            map,
            stage: (place.area == 1 && place.zone < 0 && place.story >= 0 && imoq_world::boss::stage_archive(-place.zone).is_some()).then_some(-place.zone),
            dungeon: None,
            rooms: std::collections::BTreeMap::new(),
            reported: std::collections::BTreeMap::new(),
            peer,
            code,
            own_kinds,
            zone,
            kinds: Vec::new(),
            server,
            script_id: 0,
            script_spawned: 0,
            kills: Vec::new(),
            last_hit: Default::default(),
            hit_from: Default::default(),
            layout: None,
            spawners: Vec::new(),
            players: Vec::new(),
            empty_frames: 0,
            killed: Vec::new(),
            held: Vec::new(),
            tally: std::collections::BTreeMap::new(),
            struck: std::collections::BTreeMap::new(),
            tally_frames: 0,
            hp: std::collections::BTreeMap::new(),
            boss_gone_sent: false,
            event_made: Vec::new(),
            bags: std::collections::BTreeMap::new(),
            population,
            respawn_frames: respawn_s as u64 * FRAMES_PER_SECOND as u64,
            drops: Vec::new(),
            next_drop: 1,
            rolls: Vec::new(),
            next_roll: 1,
            used: FloorState::default(),
            told_used: Vec::new(),
            broken: std::collections::BTreeMap::new(),
            foods: std::collections::BTreeMap::new(),
            springs: std::collections::BTreeMap::new(),
            spring_spent: std::collections::BTreeSet::new(),
        }
    }

    /// A player's reported position, moved by whole field sizes to the copy nearest where the
    /// server had them (or, arriving, nearest the spawners): their coordinates stay continuous
    /// across the field's seams, so distances to enemies stay true.
    pub fn unwrap_pos(&self, peer: Peer, pos: [f32; 3]) -> [f32; 3] {
        let near = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos).or_else(|| self.layout.as_ref().map(|l| l.start)).or_else(|| {
            let n = self.spawners.len() as f32;
            (n > 0.0).then(|| {
                let s = self.spawners.iter().fold([0.0f32; 3], |a, s| [a[0] + s.pos[0], a[1] + s.pos[1], 0.0]);
                [s[0] / n, s[1] / n, 0.0]
            })
        });
        let Some(near) = near else { return pos };
        self.near_copy(pos, near)
    }

    /// `pos` in the copy nearest where player `peer`'s game says they are (`reported`; the
    /// server's copy of them if it hasn't said yet).
    pub fn for_game(&self, peer: Peer, pos: [f32; 3]) -> [f32; 3] {
        let at = self.reported.get(&peer).copied().or_else(|| self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos));
        at.map_or(pos, |at| self.near_copy(pos, at))
    }

    /// `pos` moved by whole field sizes to the copy nearest `to` (the field wraps at its edges).
    pub fn near_copy(&self, pos: [f32; 3], to: [f32; 3]) -> [f32; 3] {
        imoq_world::near_copy(self.zone.wrap, pos, to)
    }

    pub fn wrapped_dist(&self, a: [f32; 3], b: [f32; 3]) -> f32 {
        self.zone.dist(a, b)
    }

    pub fn has(&self, peer: Peer) -> bool {
        self.players.contains(&peer)
    }

    /// A player arrives; how many cleared spots came back for them (`refresh_spawners`).
    pub fn enter(&mut self, p: Player) -> usize {
        let peer = p.id as Peer;
        let refreshed = if self.players.is_empty() { self.refresh_spawners() } else { 0 };
        if !self.players.contains(&peer) {
            self.players.push(peer);
        }
        self.zone.add_player(p);
        self.empty_frames = 0;
        let frame = self.zone.frame;
        self.hp.entry(peer).or_default().entered = frame;
        refreshed
    }

    /// Nobody here: what was cleared comes back for whoever arrives next, as a field the game
    /// makes anew on each visit has it. An empty field stays open a while (FIELD_CLOSE_FRAMES)
    /// with its spawners waiting out `respawn_frames`: a player downed there and back at once
    /// found the portals they'd cleared gone and nothing coming (2026-12-18). Event portals and
    /// dungeon rooms (once each) and an unopened box's portal stay as they are.
    fn refresh_spawners(&mut self) -> usize {
        let frame = self.zone.frame;
        let mut n = 0;
        for (i, s) in self.spawners.iter_mut().enumerate() {
            let waiting = s.members.is_empty() && s.opens_at.is_none() && (frame < s.due || !s.again);
            if waiting && s.fixed.is_none() && s.room.is_none() && !self.drops.iter().any(|d| d.spawner == Some(i)) {
                s.due = frame;
                s.again = true;
                n += 1;
            }
        }
        n
    }

    /// Whether a player's game's own HP counts still (just arrived).
    pub fn arriving(&self, peer: Peer) -> bool {
        self.hp.get(&peer).is_some_and(|w| self.zone.frame < w.entered + ENTRY_FRAMES)
    }

    /// What a leaving player is still owed (a story's gift, a Data Drain's item, a roll won), and the
    /// frames each still has: it goes with them (`Server::leave_field`). A drain's item came as the
    /// story loaded the field again, and was taken back (G360, 2026-12-22).
    pub fn gifts_left(&self, peer: Peer) -> Vec<(Credit, u64)> {
        let frame = self.zone.frame;
        self.bags.get(&peer).map_or_else(Vec::new, |b| b.credits.iter().filter(|c| c.until > frame).map(|c| (c.clone(), c.until - frame)).collect())
    }

    pub fn leave(&mut self, peer: Peer) {
        self.players.retain(|&p| p != peer);
        for d in &mut self.drops {
            d.told.retain(|&p| p != peer); // (back later: their game has a new field)
        }
        // their rolls go on without them (step decides one everyone left has chosen in)
        for r in &mut self.rolls {
            r.players.retain(|&p| p != peer);
            r.choices.remove(&peer);
        }
        self.hp.remove(&peer);
        self.bags.remove(&peer);
        self.rooms.remove(&peer);
        self.reported.remove(&peer);
        self.broken.remove(&peer);
        self.told_used.retain(|&p| p != peer);
        self.zone.remove_player(peer as PlayerId);
    }

    /// A dungeon floor's player went into another room: their game has only that room's
    /// boxes, so the ones the server left there are sent again as they come back (`send_drops`).
    pub fn room_changed(&mut self, peer: Peer) {
        for d in &mut self.drops {
            d.told.retain(|&p| p != peer);
        }
        self.broken.remove(&peer); // (their game puts the room's breakables back)
    }

    /// Whether this is a dungeon floor.
    pub fn is_floor(&self) -> bool {
        self.place.area == 2
    }

    /// A dungeon floor: a player's game's kinds, volume and dungeon. The first with a volume lays
    /// the dungeon out; the kinds are kept for the floor's circles (6c).
    pub fn take_floor_kinds(&mut self, peer: Peer, kinds: &[(i32, u16)], volume: Option<u8>, dungeon: Option<u8>) -> Vec<Out> {
        let mut out = self.lay_out_floor(peer, volume, dungeon);
        if self.dungeon.is_some() && self.kinds.is_empty() && self.spawners.is_empty() {
            self.set_up_floor(peer, kinds, &mut out);
        }
        out
    }

    /// The floor's circles, walls and kinds, once laid out (milestone 6c): its own kinds (the
    /// field's list at the keywords' rank plus floor + 1, a forest's without), a Magic Portal at
    /// each circle marker, opening once for a player in its room, and its rooms' walls.
    fn set_up_floor(&mut self, peer: Peer, kinds: &[(i32, u16)], out: &mut Vec<Out>) {
        let tables = self.zone.tables.clone();
        let Some(d) = &self.dungeon else { return };
        let f = self.place.floor as usize;
        let bonus = if d.ty == 8 || d.ty == 9 { 0 } else { f as i32 + 1 };
        let terrain = d.floor_terrain(&tables.world, f);
        let tris: usize = terrain.models.iter().map(|m| m.mesh.polys.len()).sum();
        let circles: Vec<([f32; 3], usize)> = d.gims.iter().filter(|g| g.floor == f && g.kind == GimKind::Circle).map(|g| (g.pos, g.room)).collect();
        out.push(Out::Log(format!("{}: {} wall and floor meshes ({tris} triangles)", self.name(), terrain.models.len())));
        self.zone.terrain = Some(Arc::new(terrain));
        if let Some(fl) = d.floors.get(f) {
            self.zone.rooms = Some(Arc::new(fl.cells.iter().map(|c| c.here).collect()));
        }
        if let Some(code) = &self.code {
            self.own_kinds = code.enemy_kinds_at(&tables.world, bonus);
        }
        if !self.choose_kinds(peer, kinds, out) {
            out.push(Out::Log(format!("{}: no kind to fill its circles with", self.name())));
            return;
        }
        let frame = self.zone.frame;
        for &(pos, room) in &circles {
            let mut sp = Spawner::new(pos, SpotKind::Portal, frame);
            sp.room = Some(room);
            self.spawners.push(sp);
        }
        let rooms: std::collections::BTreeSet<usize> = circles.iter().map(|c| c.1).collect();
        out.push(Out::Log(format!(
            "{}: enemy kinds {:?} (rank + {bonus}); {} circles in {} rooms",
            self.name(),
            self.kinds.iter().map(|k| k.0).collect::<Vec<_>>(),
            circles.len(),
            rooms.len()
        )));
    }

    /// Lays the dungeon out from the first kinds message with a volume.
    fn lay_out_floor(&mut self, peer: Peer, volume: Option<u8>, dungeon: Option<u8>) -> Vec<Out> {
        let mut out = Vec::new();
        let (Some(volume), Some(index)) = (volume, dungeon) else {
            return out;
        };
        if let Some(d) = &self.dungeon {
            if d.volume != volume as i32 || d.index != index as usize {
                out.push(Out::Log(format!(
                    "{}: player {peer}'s game has volume {volume}, dungeon {index}; the floor was laid out for volume {}, dungeon {}",
                    self.name(),
                    d.volume,
                    d.index
                )));
            }
            return out;
        }
        let Some(code) = &self.code else {
            out.push(Out::Log(format!("{}: keywords not in the tables, no layout", self.name())));
            return out;
        };
        match Dungeon::of_field(&self.zone.tables.world, code, index as usize, volume as i32, self.unhacked) {
            Some(d) => {
                let f = self.place.floor as usize;
                let rooms = d.floors.get(f).map_or(0, |fl| fl.rooms.iter().flatten().count());
                out.push(Out::Log(format!(
                    "{}: laid out (type {}, {} floors, volume {volume}, dungeon {index}): {rooms} rooms here, {} boxes, {} circles",
                    self.name(),
                    d.ty,
                    d.floors.len(),
                    d.gims.iter().filter(|g| g.floor == f && g.kind == imoq_world::dungeon::GimKind::Box).count(),
                    d.gims.iter().filter(|g| g.floor == f && g.kind == imoq_world::dungeon::GimKind::Circle).count()
                )));
                if d.floors.get(f).is_none() {
                    out.push(Out::Log(format!("{}: the layout has no floor {f}", self.name())));
                }
                self.dungeon = Some(d);
                // where its players are, as the layout has it
                for p in &self.zone.players {
                    let at = self.room_at(p.pos).map_or("no room".to_string(), |r| format!("room {r}"));
                    let told = self.rooms.get(&(p.id as Peer)).copied().unwrap_or(-1);
                    out.push(Out::Log(format!("{}: player {} in room {told}; the layout has {at} at {:.0},{:.0}", self.name(), p.id, p.pos[0], p.pos[1])));
                }
            }
            None => out.push(Out::Log(format!("{}: no layout for it", self.name()))),
        }
        out
    }

    /// How the log names it.
    pub fn name(&self) -> String {
        match self.party {
            Some(l) if self.dungeon_no > 0 => format!("dungeon {} ({}) floor {} (party of player {l})", self.place.zone, self.dungeon_no + 1, self.place.floor),
            Some(l) => format!("dungeon {} floor {} (party of player {l})", self.place.zone, self.place.floor),
            None => format!("field {}", self.place.zone),
        }
    }

    /// A hand-made map whose map changes with the block (7e2b): its walls follow a player into
    /// another block (a party moves together, by its story's scene changes).
    pub fn map_block(&mut self, block: i32) -> Option<Out> {
        let (code, now) = self.map?;
        if !imoq_world::handmade::has_blocks(code) || (block > 0) == (now > 0) || block < 0 {
            return None;
        }
        let (t, _) = imoq_world::handmade::terrain(&self.zone.tables.world, code, block)?;
        let n = t.models.len();
        self.zone.terrain = Some(Arc::new(t));
        self.map = Some((code, block));
        Some(Out::Log(format!("{}: block {block}'s walls now ({n} meshes)", self.name())))
    }

    /// A dungeon floor: the room the layout has at `pos` (its grid cell's), if laid out.
    pub fn room_at(&self, pos: [f32; 3]) -> Option<usize> {
        self.dungeon.as_ref()?.room_at(self.place.floor as usize, pos)
    }

    /// A player's game says which enemy kinds it loaded here. The first list sets the field up.
    pub fn take_kinds(&mut self, peer: Peer, kinds: &[(i32, u16)], story: Story) -> Vec<Out> {
        let tables = self.zone.tables.clone();
        if !self.kinds.is_empty() {
            return Vec::new();
        }
        let mut out = Vec::new();
        if !self.choose_kinds(peer, kinds, &mut out) {
            return out;
        }
        self.lay_out(peer, story, &tables, out)
    }

    /// The kinds it holds: its own (`own_kinds`) that the player's game loaded and the server
    /// can run, with their animations. False when none.
    fn choose_kinds(&mut self, peer: Peer, kinds: &[(i32, u16)], out: &mut Vec<Out>) -> bool {
        let tables = self.zone.tables.clone();
        // Usable: in the tables, with HP, standing and moving animations, and an attack (or spell)
        // that reaches from where the server's movement (race 1's, ccEnemy1) stops it: atkRangeB.
        // Kinds that keep farther away (a bat, Long Lived) close in by their own race's code, which
        // milestone 4 ports; until then they would stand off and never fight.
        let reaches = |k: i32, anims: u16| {
            let Some(e) = tables.enemy(k) else { return false };
            let named = |s: &imoq_data::Skill| s.ty != -1 && s.name.is_some();
            let mut reach = 0.0f32;
            for (slot, sk) in [(0u16, Some(e.skill.atc0.clone())), (1, Some(e.skill.atc1.clone())), (2, tables.skill(e.skill.mag0).cloned().filter(|_| e.skill.mag0 > 0)), (3, tables.skill(e.skill.mag1).cloned().filter(|_| e.skill.mag1 > 0))] {
                if let Some(sk) = sk.filter(|sk| named(sk) && anims & (1 << slot) != 0) {
                    reach = reach.max(sk.trigger_range);
                }
            }
            reach >= e.think.atk_range_b
        };
        // the field's own kinds, with the animations the game reported (a kind it didn't load
        // can't be shown there)
        let wanted: Vec<(i32, u16)> = if self.own_kinds.is_empty() {
            kinds.to_vec()
        } else {
            let (have, missing): (Vec<i32>, Vec<i32>) = self.own_kinds.iter().partition(|k| kinds.iter().any(|(c, _)| c == *k));
            if !missing.is_empty() {
                out.push(Out::Log(format!("{}: player {peer}'s game didn't load the field's kinds {missing:?} (it loaded {:?})", self.name(), kinds.iter().map(|k| k.0).collect::<Vec<_>>())));
            }
            have.iter().filter_map(|k| kinds.iter().find(|(c, _)| c == k).copied()).collect()
        };
        let (usable, left): (Vec<(i32, u16)>, Vec<(i32, u16)>) =
            wanted.into_iter().filter(|&(k, a)| tables.enemy(k).is_some_and(|e| e.param.max_hp > 0) && a & 0xC0 == 0xC0).partition(|&(k, a)| reaches(k, a));
        if !left.is_empty() {
            let names: Vec<String> = left.iter().map(|&(k, _)| format!("{k} {}", tables.enemy(k).and_then(|e| e.param.base.name.clone()).unwrap_or_default())).collect();
            out.push(Out::Log(format!("{}: left out (their race's movement isn't ported yet): {}", self.name(), names.join(", "))));
        }
        if usable.is_empty() {
            return false;
        }
        self.kinds = usable;
        // the server's own animations (milestone 4e) against what the game loaded
        for &(k, a) in &self.kinds {
            let mine = self.zone.kind_anims(k);
            let name = tables.enemy(k).and_then(|e| e.param.base.name.clone()).unwrap_or_default();
            if mine.mask() != a || mine.loaded == 0 {
                out.push(Out::Log(format!(
                    "{}: kind {k} {name}: animations {:#05x} here ({} read from the base), {a:#05x} in the game",
                    self.name(),
                    mine.mask(),
                    mine.loaded
                )));
            }
        }
        true
    }

    /// A field's layout from its keywords and the first player's story: its walls, and its
    /// circles as spawners (or, without the keyword tables, rings round that player).
    fn lay_out(&mut self, peer: Peer, story: Story, tables: &Arc<Tables>, mut out: Vec<Out>) -> Vec<Out> {
        let frame = self.zone.frame;
        let whose = if self.own_kinds.is_empty() { format!("from player {peer}'s game") } else { "its own".into() };
        let kinds_text = format!("{:?}", self.kinds.iter().map(|k| k.0).collect::<Vec<_>>());
        if self.stage.is_some() {
            out.push(Out::Log(format!("{}: a boss stage: only its boss, when its event comes", self.name())));
            return out;
        }
        if self.map.is_some() {
            // (a hand-made map: no circles; its enemies are its events')
            out.push(Out::Log(format!("{}: enemy kinds {kinds_text} ({whose}); a hand-made map: enemies only from its events", self.name())));
            return out;
        }
        if let Some(code) = &self.code {
            // (an event area's field: `game->field` is its number, and all its circles are portals)
            let story = imoq_world::layout::Story { numbered: self.place.zone < 0, ..story };
            let l = Layout::generate(code, &tables.world, story);
            if let Some(objects) = tables.world.objects.get(code.field_type as usize) {
                let terrain = imoq_world::collide::Terrain::new(&l, objects, story.hacked);
                out.push(Out::Log(format!("{}: {} object walls and floors", self.name(), terrain.models.len())));
                self.zone.terrain = Some(Arc::new(terrain));
            }
            // (the tutorial's field, event area 14, lays its spots out but puts nothing on them:
            // world.cpp; its portals are the event's)
            let empty = code.event_area == 14;
            self.zone.no_death = empty; // (and nobody is downed there: Zone::no_death)
            if !empty {
                for c in &l.circles {
                    self.spawners.push(Spawner::new(c.pos, if c.portal { SpotKind::Portal } else { SpotKind::Group }, frame));
                }
            }
            let portals = if empty { 0 } else { l.circles.iter().filter(|c| c.portal).count() };
            let groups = if empty { 0 } else { l.circles.len() - portals };
            out.push(Out::Log(format!(
                "{}: enemy kinds {kinds_text} ({whose}); laid out for player {peer}'s story (crisis {}, hacked {}): start {:.0},{:.0}, {} portals and {} groups",
                self.name(),
                story.crisis as u8,
                story.hacked,
                l.start[0],
                l.start[1],
                portals,
                groups
            )));
            if !empty {
                let at: Vec<String> = l.circles.iter().filter(|c| c.portal).map(|c| format!("{:.0},{:.0}", c.pos[0], c.pos[1])).collect();
                out.push(Out::Log(format!("{}: its portals at {}", self.name(), at.join(" "))));
            }
            self.layout = Some(l);
            return out;
        }
        let at = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos).unwrap_or_default();
        let n = self.population;
        for i in 0..n {
            let ring = SPAWN_NEAR + (SPAWN_FAR - SPAWN_NEAR) * self.zone.rng.unit();
            let a = (i as f32 + 0.8 * self.zone.rng.unit()) * std::f32::consts::TAU / n.max(1) as f32;
            self.spawners.push(Spawner::new([at[0] + ring * a.cos(), at[1] + ring * a.sin(), at[2]], SpotKind::Ring, frame));
        }
        out.push(Out::Log(format!("{}: enemy kinds {kinds_text} ({whose}); {n} spawners round {:.0},{:.0}", self.name(), at[0], at[1])));
        out
    }

    /// `entryObject(ep, n)`: n of one kind, alone at pos or round it on a ring of 300.
    fn spawn_ring(&mut self, kind: i32, n: i32, pos: [f32; 3], yaw: f32) -> Vec<EnemyId> {
        if n <= 1 {
            return self.spawn_one(kind, pos, yaw).into_iter().collect();
        }
        let step = std::f32::consts::TAU / n as f32;
        let mut out = Vec::new();
        for i in 0..n.min(8) {
            let a = imoq_world_wrap(yaw + step * i as f32 + step / 2.0);
            out.extend(self.spawn_member(kind, [pos[0] + GROUP_RING * a.cos(), pos[1] + GROUP_RING * a.sin(), pos[2]], a, i));
        }
        out
    }

    /// An event's magic portal (0xc) at pos: opens as any portal does, holding what it was given.
    pub fn event_portal(&mut self, pos: [f32; 3], ty: i32, code: i32, n: i32) -> Vec<Out> {
        let mut sp = Spawner::new(pos, SpotKind::Portal, self.zone.frame);
        sp.fixed = Some((ty, code, n.max(1)));
        self.spawners.push(sp);
        vec![Out::Log(format!("{}: an event's portal at {:.0},{:.0} ({} {code} x{})", self.name(), pos[0], pos[1], if ty == 1 { "box" } else { "kind" }, n.max(1)))]
    }

    /// An event's enemies (0xb types 5, 6): n of kind `code` at pos, now.
    pub fn event_enemies(&mut self, step: (i32, usize), code: i32, n: i32, pos: [f32; 3], yaw: f32) -> Vec<Out> {
        let got = self.spawn_ring(code, n.max(1), pos, yaw);
        self.event_made.extend(got.iter().map(|&id| (step, id)));
        vec![Out::Log(format!("{}: the event's enemies: kind {code} x{} at {:.0},{:.0}", self.name(), got.len(), pos[0], pos[1]))]
    }

    /// A script's enemy (7h5): one of a kind the field has loaded, at pos (on the ground there,
    /// once the layout is known), facing a random way. Err when the kind isn't loaded here.
    pub fn spawn_script(&mut self, kind: i32, pos: [f32; 3]) -> Result<bool, String> {
        if !self.kinds.iter().any(|&(k, _)| k == kind) {
            return Err(format!("kind {kind} isn't loaded in {}", self.name()));
        }
        if self.script_spawned >= SCRIPT_ENEMIES {
            return Ok(false);
        }
        let z = self.layout.as_ref().map_or(pos[2], |l| l.ground(pos[0], pos[1]));
        let yaw = self.zone.rng.unit() * std::f32::consts::TAU;
        let made = self.spawn_one(kind, [pos[0], pos[1], z], yaw).is_some();
        self.script_spawned += made as usize;
        Ok(made)
    }

    /// One enemy of a kind the field holds, at pos facing yaw.
    fn spawn_one(&mut self, kind: i32, pos: [f32; 3], yaw: f32) -> Option<EnemyId> {
        self.zone.spawn(kind, pos, yaw)
    }

    /// A group's member `part` (`enePart`: its place round the ring).
    fn spawn_member(&mut self, kind: i32, pos: [f32; 3], yaw: f32, part: i32) -> Option<EnemyId> {
        self.zone.spawn_in_group(kind, pos, yaw, part)
    }

    /// `ccRandomRegisterEnemy`: one of the field's kinds.
    fn random_kind(&mut self) -> i32 {
        self.kinds[(self.zone.rng.next_u64() % self.kinds.len() as u64) as usize].0
    }

    fn esize(&self, kind: i32) -> i32 {
        self.zone.tables.enemy(kind).map_or(1, |e| e.entry.esize.max(1))
    }

    /// `entryObject` for a group: a kind of the field's, 1..esize of it (a 4 never alone, a 3 alone
    /// only half as often), round pos on a ring of 300 facing out; the members after the first may
    /// be another kind of group size 3 or 4. `yaw` turns the ring (the game's dirc less 90 degrees).
    fn spawn_group(&mut self, pos: [f32; 3], yaw: f32) -> Vec<EnemyId> {
        let mut kind = self.random_kind();
        let esize = self.esize(kind);
        let mut n = (self.zone.rng.next_u64() % esize as u64) as i32 + 1;
        if (esize == 4 && n == 1) || (esize == 3 && n == 1 && self.zone.rng.coin()) {
            n = 2;
        }
        if n == 1 {
            return self.spawn_one(kind, pos, yaw).into_iter().collect();
        }
        let step = std::f32::consts::TAU / n as f32;
        let mut out = Vec::new();
        for i in 0..n {
            let a = imoq_world_wrap(yaw + step * i as f32 + step / 2.0);
            let at = [pos[0] + GROUP_RING * a.cos(), pos[1] + GROUP_RING * a.sin(), pos[2]];
            out.extend(self.spawn_member(kind, at, a, i));
            let next = self.random_kind();
            if matches!(self.esize(next), 3 | 4) {
                kind = next;
            }
        }
        out
    }

    /// A kHpDelta: a change to the player's HP their game made beyond the server's own hits,
    /// judged as the engine server judges it (server_world.cpp): losses taken; heals one per 45
    /// frames; a revival only when down; other gains from an allowance. The rest is undone by the
    /// next kHp.
    /// A boss's drain cut the player's HP on the server by `cut`: their game's report of the same
    /// loss, in the next `DRAIN_CREDIT_FRAMES`, isn't taken again (gap 2, found live on Innis:
    /// the member was cut twice, 615 to 310 by the server and to 11 by their report).
    pub fn drain_cut(&mut self, peer: Peer, cut: i32) {
        if let Some(w) = self.hp.get_mut(&peer) {
            w.drain_credit = cut;
            w.drain_frame = self.zone.frame;
        }
    }

    pub fn take_hp_delta(&mut self, peer: Peer, amount: i32, kind: u8) -> Vec<Out> {
        let frame = self.zone.frame;
        let (Some(p), Some(w)) = (self.zone.players.iter_mut().find(|p| p.id == peer as PlayerId), self.hp.get_mut(&peer)) else { return Vec::new() };
        let before = p.hp;
        let why = if amount < 0 {
            // (a boss drain's cut the server already made: their game reports it too)
            let mut amount = amount;
            if w.drain_credit > 0 && frame < w.drain_frame + DRAIN_CREDIT_FRAMES {
                let absorbed = (-amount).min(w.drain_credit);
                w.drain_credit -= absorbed;
                amount += absorbed;
            }
            p.hp = (p.hp + amount).max(0);
            None
        } else {
            match kind {
                _ if frame < w.entered + ENTRY_FRAMES => {
                    p.hp = (p.hp + amount).min(p.max_hp); // (just arrived: their game's counts)
                    None
                }
                1 if p.hp > 0 => {
                    if w.last_heal.is_none_or(|f| frame >= f + HEAL_FRAMES) {
                        w.last_heal = Some(frame);
                        w.healed = 0;
                    }
                    let got = amount.min(p.max_hp - w.healed).max(0);
                    w.healed += got;
                    p.hp = (p.hp + got).min(p.max_hp);
                    (got < amount).then_some("more healing than the most HP in 45 frames")
                }
                1 => Some("a heal while down"),
                2 if p.hp == 0 => {
                    p.hp = amount.min(p.max_hp);
                    None
                }
                2 => Some("a revival while up"),
                _ => {
                    if w.allowance_frame.is_none_or(|f| frame >= f + OTHER_GAIN_FRAMES) {
                        w.allowance = p.max_hp / 20;
                        w.allowance_frame = Some(frame);
                    }
                    // (their regeneration, as the server's copy had it, first)
                    let regen = amount.min(w.regen_credit);
                    w.regen_credit -= regen;
                    let got = regen + (amount - regen).min(w.allowance);
                    w.allowance -= got - regen;
                    p.hp = (p.hp + got).min(p.max_hp);
                    (got < amount).then_some("a gain beyond the allowance")
                }
            }
        };
        match why {
            Some(why) => vec![Out::Log(format!("{}: player {peer}'s HP +{amount} (kind {kind}) not taken: {why}", self.name()))],
            None if p.hp == 0 && before > 0 => vec![Out::Log(format!("{}: player {peer} is down", self.name()))],
            None => Vec::new(),
        }
    }

    /// A kSpDelta: a change to their SP their game made. A skill's cost is checked against the
    /// table and the SP the server has, and remembered (its hits need it); a loss is taken; an
    /// item's gain as heals are (the most SP in 45 frames); other gains only as the server's copy
    /// regenerated. What isn't taken the next kSp puts back.
    pub fn take_sp_delta(&mut self, peer: Peer, amount: i32, kind: u8, skill: i32) -> Vec<Out> {
        let frame = self.zone.frame;
        let tables = self.zone.tables.clone();
        // (milestone 5e3: a skill an item cast, or an item's SP, waits for that item's use, once
        // their game has reported their bag here)
        let claim = match kind {
            proto::SP_SCROLL if tables.skill(skill).is_some() => Some(ItemClaim::Skill(skill)),
            proto::SP_ITEM if amount > 0 => Some(ItemClaim::Sp(amount)),
            _ => None,
        };
        let settled = self.hp.get(&peer).is_some_and(|w| frame >= w.entered + ENTRY_FRAMES);
        if let Some(c) = claim.filter(|_| settled) {
            if let Some(bag) = self.bags.get_mut(&peer).filter(|b| b.known) {
                bag.claims.push((c, frame));
                return self.settle_claims(peer);
            }
        }
        let (Some(p), Some(w)) = (self.zone.players.iter_mut().find(|p| p.id == peer as PlayerId), self.hp.get_mut(&peer)) else { return Vec::new() };
        let arriving = frame < w.entered + ENTRY_FRAMES;
        let why = match kind {
            proto::SP_SPEND => {
                let cost = tables.skill(skill).map(|s| s.cost);
                match cost {
                    None => Some("no such skill".to_string()),
                    Some(c) if c != -amount => Some(format!("skill {skill} costs {c}, not {}", -amount)),
                    Some(c) if c > p.sp && !arriving => Some(format!("skill {skill} costs {c}, the server has {}", p.sp)),
                    Some(c) => {
                        p.sp = (p.sp - c).max(0);
                        w.paid.retain(|&(_, f)| frame < f + PAID_FRAMES);
                        w.paid.push((skill, frame));
                        None
                    }
                }
            }
            proto::SP_SCROLL => {
                // (an item cast it: milestone 5e checks the item went)
                if tables.skill(skill).is_some() {
                    w.paid.retain(|&(_, f)| frame < f + PAID_FRAMES);
                    w.paid.push((skill, frame));
                    None
                } else {
                    Some("no such skill".to_string())
                }
            }
            _ if amount <= 0 => {
                p.sp = (p.sp + amount).max(0);
                None
            }
            _ if arriving => {
                p.sp = (p.sp + amount).min(p.max_sp);
                None
            }
            proto::SP_ITEM | proto::SP_GIVEN => item_sp(p, w, amount, frame),
            _ => {
                let got = amount.min(w.sp_credit).max(0);
                w.sp_credit -= got;
                p.sp = (p.sp + got).min(p.max_sp);
                (got < amount).then(|| format!("a gain of {amount} beyond the regeneration ({got} allowed)"))
            }
        };
        match why {
            Some(why) => {
                w.sp_refused += 1;
                if w.sp_refused <= 40 {
                    vec![Out::Log(format!("{}: player {peer}'s SP {amount:+} (kind {kind}) not taken: {why}", self.name()))]
                } else {
                    Vec::new()
                }
            }
            // (the SP a boss's drain took, back from their game: seen in boss tests)
            None if amount < 0 && kind != proto::SP_SPEND && self.zone.boss.is_some() && std::env::var_os("IMOQ_LOG_BOSS").is_some() => {
                vec![Out::Log(format!("{}: player {peer}'s SP {amount:+} (kind {kind}) taken", self.name()))]
            }
            None => Vec::new(),
        }
    }

    /// Claims for an item's use matched to the items gone from their bag: a skill an item cast is
    /// paid for, an item's SP taken (as heals are). A claim no use has come for in `USE_FRAMES` is
    /// refused (the skill's hits aren't taken; the SP the next kSp puts back).
    fn settle_claims(&mut self, peer: Peer) -> Vec<Out> {
        let frame = self.zone.frame;
        let zone = self.name();
        let tables = self.zone.tables.clone();
        let Some(Bag { used, claims, .. }) = self.bags.get_mut(&peer) else { return Vec::new() };
        let mut out = Vec::new();
        let mut granted = Vec::new();
        claims.retain(|&(c, at)| {
            if let Some(i) = used.iter().position(|&(item, _)| c.fits(&tables, item)) {
                granted.push((c, at, used.remove(i).0));
                false
            } else if frame >= at + USE_FRAMES {
                let what = match c {
                    ItemClaim::Skill(s) => format!("skill {s} cast by an item"),
                    ItemClaim::Sp(a) => format!("{a} SP from an item"),
                };
                out.push(Out::Log(format!("{zone}: player {peer} claimed {what} with no item used: refused")));
                false
            } else {
                true
            }
        });
        used.retain(|&(_, f)| frame < f + USE_FRAMES);
        for (c, at, item) in granted {
            let (Some(p), Some(w)) = (self.zone.players.iter_mut().find(|p| p.id == peer as PlayerId), self.hp.get_mut(&peer)) else { break };
            match c {
                ItemClaim::Skill(s) => {
                    w.paid.retain(|&(_, f)| frame < f + PAID_FRAMES);
                    w.paid.push((s, at));
                    out.push(Out::Log(format!("{zone}: player {peer} used item {}:{} for skill {s}", item.0, item.1)));
                }
                ItemClaim::Sp(a) => {
                    let why = item_sp(p, w, a, frame);
                    out.push(Out::Log(format!("{zone}: player {peer} used item {}:{} for {a} SP{}", item.0, item.1, why.map_or(String::new(), |w| format!(" (not all taken: {w})")))));
                }
            }
        }
        // what waited with them: taken now, or refused with its claim
        if let Some(bag) = self.bags.get_mut(&peer) {
            let (wait, now): (Vec<_>, Vec<_>) = std::mem::take(&mut bag.held).into_iter().partition(|a| bag.claimed(a.p[1]));
            bag.held = wait;
            for a in now {
                out.extend(self.take_affect(peer, &a));
            }
        }
        out
    }

    /// Whether a player's hit with `skill` is paid for: a skill with a cost needs its kSpDelta
    /// (or a scroll's) in the last `PAID_FRAMES`.
    fn paid(&self, peer: Peer, skill: i32) -> bool {
        let cost = self.zone.tables.skill(skill).map_or(0, |s| s.cost);
        if cost <= 0 || self.arriving(peer) {
            return true;
        }
        let frame = self.zone.frame;
        self.hp.get(&peer).is_some_and(|w| w.paid.iter().any(|&(s, f)| s == skill && frame < f + PAID_FRAMES))
    }

    /// Who made a hit, a condition or a hold on `enemy`: an AI party member's (`AI_MEMBER`; their
    /// game doesn't say which) is that player's member nearest it, as the zone keeps it (`ai_id`):
    /// its reach, stats and HP, not the player's. (Worked out as the player's, a member fighting
    /// beside an enemy the player stood back from was refused, out of reach, or down with Kite
    /// down: an enemy the party couldn't hurt, hurting them.) The player's own otherwise, and when
    /// their game hasn't told the server its members (kAi).
    fn hitter(&self, peer: Peer, a: &Affect, enemy: EnemyId) -> PlayerId {
        let me = peer as PlayerId;
        if a.p[2] & AI_MEMBER == 0 {
            return me;
        }
        let Some(at) = self.zone.enemies.iter().find(|e| e.id == enemy).map(|e| e.pos) else { return me };
        self.zone
            .players
            .iter()
            .filter(|p| p.ai_of == Some(me) && p.alive())
            .min_by(|x, y| self.zone.dist(x.pos, at).total_cmp(&self.zone.dist(y.pos, at)))
            .map_or(me, |p| p.id)
    }

    /// An AI party member's hit (`AI_MEMBER`): its skill's SP is the member's, which their game
    /// keeps (no kSpDelta comes for it), so it's taken up to `AI_SKILL_HITS` in `PAID_FRAMES`.
    fn ai_paid(&mut self, peer: Peer, a: &Affect) -> bool {
        if a.p[2] & AI_MEMBER == 0 {
            return false;
        }
        let frame = self.zone.frame;
        let Some(w) = self.hp.get_mut(&peer) else { return false };
        w.ai_hits.retain(|&f| frame < f + PAID_FRAMES);
        if w.ai_hits.len() >= AI_SKILL_HITS {
            return false;
        }
        w.ai_hits.push(frame);
        true
    }

    fn send_sp(&mut self, out: &mut Vec<Out>) {
        let frame = self.zone.frame;
        for p in &self.zone.players {
            let Some(w) = self.hp.get_mut(&(p.id as Peer)) else { continue };
            let now = (p.sp, p.max_sp);
            if w.sp_sent != Some(now) || frame >= w.sp_sent_frame + HP_RESEND_FRAMES {
                w.sp_sent = Some(now);
                w.sp_sent_frame = frame;
                out.push(Out::To { peer: p.id as Peer, data: proto::sp(p.sp, p.max_sp), reliable: true });
            }
        }
    }

    /// kAi: player `peer`'s AI party members as their game has them. Each is in the zone as a
    /// player (`ai_of`), for enemies to choose as the game's do; one no longer reported leaves.
    /// Their HP, stats and gear are their game's word (it works their hits out on them).
    pub fn take_ai(&mut self, peer: Peer, members: &[proto::AiMember]) -> Vec<Out> {
        let mut out = Vec::new();
        let Some(owner) = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos) else { return out };
        let tables = self.zone.tables.clone();
        for m in members {
            let id = imoq_world::ai_id(peer as PlayerId, m.slot);
            let gear = Gear { head: m.equip[0], body: m.equip[1], arm: m.equip[2], leg: m.equip[3], weapon: m.weapon, job: m.job };
            let elm = crate::element(&m.elm);
            // (their game reports it near Kite: the copy nearest where the server has him)
            let pos = self.near_copy(m.pos, owner);
            let max_hp = m.max_hp.max(1);
            let hp = m.hp.clamp(0, max_hp);
            if let Some(p) = self.zone.player_mut(id) {
                p.pos = pos;
                p.yaw = m.yaw;
                p.hp = hp;
                p.max_hp = max_hp;
                p.sp = m.sp.max(0);
                p.max_sp = p.max_sp.max(p.sp);
                p.level = m.level;
                if p.elm != elm || p.gear != gear {
                    p.elm = elm;
                    p.gear = gear;
                    p.restat(&tables);
                }
                continue;
            }
            let mut p = Player::new(&tables, id, pos, m.level, max_hp, m.sp.max(0), elm, gear);
            p.hp = hp;
            p.yaw = m.yaw;
            p.ai_of = Some(peer as PlayerId);
            p.cond_known = true; // (none from the server: their game keeps its conditions)
            self.zone.add_player(p);
            out.push(Out::Log(format!("{}: player {peer}'s AI party member (slot {}, level {}, HP {hp} of {max_hp}) is here", self.name(), m.slot, m.level)));
        }
        let gone: Vec<PlayerId> = self
            .zone
            .players
            .iter()
            .filter(|p| p.ai_of == Some(peer as PlayerId) && !members.iter().any(|m| imoq_world::ai_id(peer as PlayerId, m.slot) == p.id))
            .map(|p| p.id)
            .collect();
        for id in gone {
            self.zone.remove_one(id);
            out.push(Out::Log(format!("{}: player {peer}'s AI party member (slot {}) left", self.name(), id & 3)));
        }
        out
    }

    /// A kCondUp: their game's conditions, judged as the engine server judged them (cond::judge):
    /// the first as they came; then new ailments always, gains with a skill claimed, ailments
    /// gone with a cure claimed or as they ran out. What isn't taken the next kCond puts back.
    pub fn take_cond_up(&mut self, peer: Peer, claims: u8, n: &imoq_world::cond::Note) -> Vec<Out> {
        use imoq_world::cond;
        let tables = self.zone.tables.clone();
        let name = self.name();
        let (Some(p), Some(w)) = (self.zone.players.iter_mut().find(|p| p.id == peer as PlayerId), self.hp.get_mut(&peer)) else { return Vec::new() };
        if !p.alive() {
            return Vec::new();
        }
        let mut out = Vec::new();
        let effects = [n.cond[2], n.cond[3], n.cond[4], n.cond[5], n.cond[6]];
        let taken = if !p.cond_known {
            p.cond_known = true;
            out.push(Out::Log(format!("{}: player {peer}'s conditions as they came: {:016x}", name, n.sig())));
            *n
        } else {
            let now = p.ct.to_note(p.effects);
            let (j, refused) = cond::judge(&now, &p.cond_last, n, claims);
            if let Some(why) = refused {
                w.cond_refused += 1;
                if w.cond_refused <= 40 {
                    out.push(Out::Log(format!("{}: player {peer}'s conditions: {why}, not taken", name)));
                }
            }
            j
        };
        p.cond_last = *n;
        p.effects = effects;
        let temp = p.ct.temp;
        p.ct = cond::State::from_note(&taken);
        if p.ct.temp != temp {
            p.restat(&tables);
        }
        out
    }

    /// kCond to each player whose conditions (as the server keeps them) changed, or every 15
    /// frames; none before their first report.
    fn send_cond(&mut self, out: &mut Vec<Out>) {
        let frame = self.zone.frame;
        for p in &self.zone.players {
            let Some(w) = self.hp.get_mut(&(p.id as Peer)) else { continue };
            if !p.cond_known {
                continue;
            }
            let n = p.ct.to_note(p.effects);
            let sig = n.sig();
            if w.cond_sent != Some(sig) || frame >= w.cond_sent_frame + HP_RESEND_FRAMES {
                w.cond_sent = Some(sig);
                w.cond_sent_frame = frame;
                out.push(Out::To { peer: p.id as Peer, data: proto::cond(&n), reliable: true });
            }
        }
    }

    /// kHp to each player whose HP changed, or every 15 frames.
    fn send_hp(&mut self, out: &mut Vec<Out>) {
        let frame = self.zone.frame;
        for p in &self.zone.players {
            let Some(w) = self.hp.get_mut(&(p.id as Peer)) else { continue };
            let now = (p.hp, p.max_hp);
            if w.sent != Some(now) || frame >= w.sent_frame + HP_RESEND_FRAMES {
                w.sent = Some(now);
                w.sent_frame = frame;
                out.push(Out::To { peer: p.id as Peer, data: proto::hp(p.hp, p.max_hp), reliable: true });
            }
        }
    }

    /// A kAffect a player sent this field.
    pub fn take_affect(&mut self, peer: Peer, a: &Affect) -> Vec<Out> {
        if !self.has(peer) {
            return Vec::new();
        }
        // An item cast its skill and their bag, reported every 10 frames, hasn't shown the item
        // gone yet (a tarot's condition lands at once): it waits with the claim.
        if matches!(a.t, proto::T_HIT | 0x11 | 0x12) && a.p[2] & AI_MEMBER == 0 && !self.paid(peer, a.p[1]) {
            if let Some(bag) = self.bags.get_mut(&peer).filter(|b| b.claimed(a.p[1]) && b.held.len() < MOST_HELD) {
                bag.held.push(*a);
                return Vec::new();
            }
        }
        if a.id as u32 == imoq_world::boss::WIRE_ID && self.zone.boss.is_some() {
            return self.affect_boss(peer, a);
        }
        let part = (a.id as u32).wrapping_sub(imoq_world::boss::WIRE_ID + 1) as usize;
        if part < imoq_world::boss::LEAVES && self.zone.boss.is_some() {
            return self.affect_part(peer, part, a);
        }
        let Some(enemy) = self.zone.enemies.iter().find(|e| wire_id(e.id) == a.id).map(|e| e.id) else {
            // (one just gone is usual; many are their game's enemies not being the server's)
            let mut out = Vec::new();
            if a.t == proto::T_HIT {
                if let Some(w) = self.hp.get_mut(&peer) {
                    w.hits_unknown += 1;
                    let n = w.hits_unknown;
                    if n <= 20 || n % 100 == 0 {
                        let ids: Vec<u16> = self.zone.enemies.iter().map(|e| wire_id(e.id)).collect();
                        out.push(Out::Log(format!("{}: player {peer}'s hit on enemy {}: no such enemy here ({n} so far; here: {ids:?})", self.name(), a.id)));
                    }
                }
            }
            return out;
        };
        match a.t {
            proto::T_HIT | 0x11 | 0x12 if !self.paid(peer, a.p[1]) && !self.ai_paid(peer, a) => {
                // a skill with a cost they never paid for (kSpDelta)
                let miss = Affect { id: a.id, t: proto::T_SHOW_ONLY + proto::T_HIT, p: [-1, 0, 0] }.encode();
                let mut out = vec![Out::To { peer, data: miss, reliable: true }];
                if let Some(w) = self.hp.get_mut(&peer) {
                    w.sp_refused += 1;
                    if w.sp_refused <= 40 {
                        out.push(Out::Log(format!("{}: player {peer}'s skill {} on enemy {} refused: not paid for", self.name(), a.p[1], a.id)));
                    }
                }
                out
            }
            proto::T_HIT => {
                // The client worked its own number out; the server's roll decides, with the skill
                // the client says it used, checked by the zone. The hitter's game shows only what
                // the server sends (step: the hit; here: a refusal, shown as a miss).
                self.zone.last_roll = None;
                self.hit_from.insert(enemy, (peer, a.p[2] & AI_MEMBER != 0));
                let by = self.hitter(peer, a, enemy);
                self.zone.player_hit(by, enemy, a.p[1]);
                let mut rolled = Vec::new();
                if LOG_ROLLS.load(std::sync::atomic::Ordering::Relaxed) {
                    if let Some((r, dmg)) = self.zone.last_roll.take() {
                        let how = if r.drawn < 5 { "under 5: a miss".to_string() } else if r.drawn >= 95 { "95 or more: a hit".to_string() } else { format!("{} + {} = {}, needs 50", r.drawn, r.bonus, r.drawn + r.bonus) };
                        rolled.push(Out::Log(format!(
                            "{}: roll: player {peer} skill {} on enemy {}: drew {} ({how}); bonus = (hit {} + skill {} - evasion {} * 2/3) / 10 = {}: {}",
                            self.name(),
                            a.p[1],
                            a.id,
                            r.drawn,
                            r.hit,
                            r.skill_hit,
                            r.evasion,
                            r.bonus,
                            if dmg < 0 { "MISS".to_string() } else { format!("hit for {dmg}") }
                        )));
                    }
                }
                let refused = self.zone.events.iter().find_map(|e| match e {
                    Event::Refused { player, why } if *player == by => Some(*why),
                    _ => None,
                });
                if let Some(why) = refused {
                    let miss = Affect { id: a.id, t: proto::T_SHOW_ONLY + proto::T_HIT, p: [-1, 0, 0] }.encode();
                    let mut out = vec![Out::To { peer, data: miss, reliable: true }];
                    // (where the server has both, for reports of hits shown as misses)
                    let me = self.zone.players.iter().find(|p| p.id == by).map(|p| p.pos);
                    let it = self.zone.enemies.iter().find(|e| e.id == enemy).map(|e| (e.pos, e.table.param.base.width));
                    if let (Some(w), Some(me), Some((pos, width))) = (self.hp.get_mut(&peer), me, it) {
                        w.hits_refused += 1;
                        if w.hits_refused <= 40 {
                            out.push(Out::Log(format!(
                                "{}: player {peer}'s {}hit (skill {}) on enemy {} refused: {why} ({:.0} apart, its width {width:.0})",
                                self.name(),
                                if by != peer as PlayerId { "AI party member's " } else { "" },
                                a.p[1],
                                a.id,
                                self.zone.dist(me, pos)
                            )));
                        }
                    }
                    out.extend(rolled);
                    return out;
                }
                rolled
            }
            // a condition skill took on it (their game set it on its copy): the server's copy too,
            // and the snapshots' condition bits show it to everyone
            0x11 | 0x12 => {
                let took = self.zone.player_condition(self.hitter(peer, a, enemy), enemy, a.p[1]);
                vec![Out::Log(format!("{}: player {peer}'s condition skill {} on enemy {}: {took:?}", self.name(), a.p[1], a.id))]
            }
            // protection worn: the server works PP out with its own hits
            proto::T_PROTECT => Vec::new(),
            // a skill of theirs holding it in place this frame (sent each frame it does)
            5 => {
                // (one dead by now: its killer's game says so a while longer)
                let lives = self.zone.enemies.iter().any(|e| e.id == enemy && e.dead == 0);
                // (in the tutorial's field every hold is the lesson's: games from before
                // HOLD_SCENE don't say so)
                let scene = a.p[1] == proto::HOLD_SCENE || self.zone.no_death;
                if !lives || self.zone.player_hold(self.hitter(peer, a, enemy), enemy, scene) {
                    Vec::new()
                } else {
                    vec![Out::Log(format!("{}: player {peer}'s hold on enemy {} refused", self.name(), a.id))]
                }
            }
            proto::T_DRAIN => match {
                let kind = self.zone.enemies.iter().find(|e| e.id == enemy).map(|e| e.kind);
                self.zone.drain(peer as PlayerId, enemy).map(|_| kind)
            } {
                Some(kind) => {
                    // its reward: one of the kind's three items, as the Data Drain menu draws one
                    // (DataDrainMenu: ccGetEnemyParam's item[0..2])
                    let any_of: Vec<(u8, u16)> = kind.and_then(|k| self.zone.tables.enemy(k)).map(|e| e.param.item.iter().filter_map(|&c| item_key(c)).collect()).unwrap_or_default();
                    if !any_of.is_empty() {
                        self.credit(peer, any_of, "a Data Drain");
                    }
                    self.credit_drain_book(peer, CREDIT_FRAMES);
                    Vec::new() // (step tells: Event::Drained)
                }
                None => {
                    let why = self.zone.events.iter().rev().find_map(|e| match e {
                        Event::Refused { player, why } if *player == peer as PlayerId => Some(*why),
                        _ => None,
                    });
                    vec![Out::Log(format!("{}: player {peer}'s Data Drain on enemy {} refused: {}", self.name(), a.id, why.unwrap_or("?")))]
                }
            },
            t => vec![Out::Log(format!("{}: player {peer}'s affect {t} on enemy {} not handled yet", self.name(), a.id))],
        }
    }

    /// A kAffect on the story's boss (7f): a hit (worked out here), or Kite's Data Drain.
    fn affect_boss(&mut self, peer: Peer, a: &Affect) -> Vec<Out> {
        let miss = || Affect { id: a.id, t: proto::T_SHOW_ONLY + proto::T_HIT, p: [-1, 0, 0] }.encode();
        match a.t {
            proto::T_HIT if !self.paid(peer, a.p[1]) => vec![Out::To { peer, data: miss(), reliable: true }],
            proto::T_HIT => {
                let before = self.zone.events.len();
                self.zone.player_hit_boss(peer as PlayerId, a.p[1]);
                // (only this hit's refusal: a drain's this frame isn't)
                let refused = self.zone.events[before..].iter().any(|e| matches!(e, Event::Refused { player, .. } if *player == peer as PlayerId));
                if refused {
                    return vec![Out::To { peer, data: miss(), reliable: true }];
                }
                Vec::new()
            }
            proto::T_DRAIN => {
                let took = self.zone.drain_boss(peer as PlayerId);
                // its reward: the boss's own item (DataDrainMenu: ccGetBossParam's item[0])
                let code = self.zone.boss.as_ref().map(|b| b.code);
                if let Some(k) = took.then_some(code).flatten().and_then(|c| self.zone.tables.bosses.get(c as usize)).and_then(|p| item_key(p.item[0])) {
                    self.credit(peer, vec![k], "a boss's Data Drain");
                    self.credit_drain_book(peer, CREDIT_FRAMES);
                }
                vec![Out::Log(format!("{}: player {peer}'s Data Drain on the boss: {}", self.name(), if took { "its Epitaph" } else { "refused" }))]
            }
            21 => {
                let took = self.zone.drain_ended_boss();
                vec![Out::Log(format!("{}: player {peer}'s Data Drain on the boss ended: {}", self.name(), if took { "its HP cut" } else { "no drain took" }))]
            }
            proto::T_PROTECT => Vec::new(),
            t => vec![Out::Log(format!("{}: player {peer}'s affect {t} on the boss not handled yet", self.name()))],
        }
    }

    /// A kAffect on the boss's part `n` (Magus's leaf, Gorre's brother): a hit; on a brother,
    /// a Data Drain and its end are the boss's (others are the player's game's own).
    fn affect_part(&mut self, peer: Peer, n: usize, a: &Affect) -> Vec<Out> {
        let miss = || Affect { id: a.id, t: proto::T_SHOW_ONLY + proto::T_HIT, p: [-1, 0, 0] }.encode();
        match a.t {
            proto::T_HIT if !self.paid(peer, a.p[1]) => vec![Out::To { peer, data: miss(), reliable: true }],
            proto::T_HIT => {
                let before = self.zone.events.len();
                self.zone.player_hit_part(peer as PlayerId, n, a.p[1]);
                let refused = self.zone.events[before..].iter().any(|e| matches!(e, Event::Refused { player, .. } if *player == peer as PlayerId));
                if refused {
                    return vec![Out::To { peer, data: miss(), reliable: true }];
                }
                Vec::new()
            }
            proto::T_DRAIN | 21 if self.zone.boss.as_ref().is_some_and(|b| b.code == 4) => self.affect_boss(peer, a),
            _ => Vec::new(),
        }
    }

    /// The story's boss comes in (7f, the event's `AddEntry` type 7): at the player's place,
    /// facing their way, with its stage's centre.
    #[cfg(test)]
    pub fn spawn_boss(&mut self, code: i32, at: [f32; 3], yaw: f32) -> Vec<Out> {
        self.spawn_boss_at(code, at, yaw, false)
    }

    /// ... at its last stage when `last` (Corbenik's, once event status 55 is 1).
    pub fn spawn_boss_at(&mut self, code: i32, at: [f32; 3], yaw: f32, last: bool) -> Vec<Out> {
        // (one already gone gives way: Corbenik's thread comes again for its last stage)
        if self.zone.boss.as_ref().is_some_and(|b| !b.down()) {
            return Vec::new();
        }
        self.boss_gone_sent = false;
        let center = self
            .stage
            .and_then(imoq_world::boss::stage_archive)
            .and_then(|a| imoq_data::world::dummy_pos(&self.zone.tables.dirs, "event", a, imoq_world::boss::STAGE_CENTER))
            .unwrap_or([0.0; 3]);
        self.zone.boss_field = self.stage.unwrap_or(0);
        if !self.zone.spawn_boss_at(code, at, yaw, center, last) {
            return vec![Out::Log(format!("{}: boss {code} isn't run here (not ported, or no table)", self.name()))];
        }
        vec![Out::Log(format!("{}: boss {code} came in at {:.0},{:.0} (centre {:.0},{:.0})", self.name(), at[0], at[1], center[0], center[1]))]
    }

    /// The boss's HP, place and facing to everyone here (net_enemies.cpp kBossState, kBossPos;
    /// 7f kBossFace), every 5 frames while it's here and once as it goes.
    fn send_boss(&mut self, out: &mut Vec<Out>) {
        let Some((hp, max_hp, pos, yaw, down)) = self.zone.boss_state() else { return };
        if self.zone.frame % 5 != 0 && !down {
            return;
        }
        if down && self.boss_gone_sent {
            return;
        }
        self.boss_gone_sent = down;
        let id = imoq_world::boss::WIRE_ID as u16;
        let state = Affect { id, t: proto::T_BOSS_STATE, p: [hp, max_hp, if down { 0 } else { 1 }] }.encode();
        let at = Affect { id, t: proto::T_BOSS_POS, p: [pos[0] as i32, pos[1] as i32, pos[2] as i32] }.encode();
        let face = Affect { id, t: proto::T_BOSS_FACE, p: [(yaw * 10430.378) as i32, 0, 0] }.encode();
        let (pp, count) = self.zone.boss.as_ref().map_or((0, 0), |b| b.gauge());
        let gauge = Affect { id, t: proto::T_BOSS_GAUGE, p: [pp, count, 0] }.encode();
        for &o in &self.players {
            out.push(Out::To { peer: o, data: state.clone(), reliable: false });
            if !down {
                out.push(Out::To { peer: o, data: at.clone(), reliable: false });
                out.push(Out::To { peer: o, data: face.clone(), reliable: false });
                out.push(Out::To { peer: o, data: gauge.clone(), reliable: false });
            }
        }
    }

    /// One game frame.
    pub fn step(&mut self) -> Vec<Out> {
        let mut out = Vec::new();
        let frame = self.zone.frame;
        // claims for an item's use that waited too long (milestone 5e3)
        if frame % 30 == 0 {
            let waiting: Vec<Peer> = self.bags.iter().filter(|(_, b)| !b.claims.is_empty()).map(|(&p, _)| p).collect();
            for p in waiting {
                out.extend(self.settle_claims(p));
            }
        }
        // fill spawners that are due (an event's portal holds its own; the others the field's kinds)
        {
            for i in 0..self.spawners.len() {
                let (pos, kind, due, empty, opens_at, filled, room, fixed) = {
                    let s = &self.spawners[i];
                    (s.pos, s.kind, s.due, s.members.is_empty(), s.opens_at, s.filled, s.room, s.fixed)
                };
                if fixed.is_none() && self.kinds.is_empty() {
                    continue;
                }
                if kind == SpotKind::Portal && opens_at.is_none() && empty && !filled && self.used.portals.contains(&i) {
                    continue; // (opened on an earlier stay on this floor; one opening now still fills)
                }
                // (a dungeon floor's: only players in its room)
                let in_room = |p: &Player| room.is_none() || self.rooms.get(&(p.id as Peer)).is_some_and(|&b| b >= 0 && Some(b as usize) == room);
                let nearest = self.zone.players.iter().filter(|p| p.alive() && !p.unlisted && in_room(p)).map(|p| (self.wrapped_dist(p.pos, pos), p.yaw)).min_by(|a, b| a.0.total_cmp(&b.0));
                let near = nearest.is_some_and(|n| n.0 <= OPEN_RANGE);
                let boxed = self.drops.iter().any(|d| d.spawner == Some(i));
                // (beaten: it comes back only once nobody has been near it since; a portal doesn't
                // while anyone is in the field)
                if empty && frame >= due && !near {
                    self.spawners[i].again = true;
                }
                if !empty || frame < due || boxed || !self.spawners[i].again {
                    // (why a portal a player stands at stays shut: logged each 20 seconds)
                    if kind == SpotKind::Portal && opens_at.is_none() && near && frame % 600 == 0 {
                        let why = if !empty {
                            let left: Vec<String> = self.spawners[i].members.iter().map(|&m| match self.zone.enemies.iter().find(|e| e.id == m) {
                                Some(e) => format!("{} at {:.0},{:.0}", wire_id(m), e.pos[0], e.pos[1]),
                                None => format!("{} (gone)", wire_id(m)),
                            }).collect();
                            format!("its enemies live: {}", left.join(", "))
                        } else if boxed {
                            "its box isn't opened".to_string()
                        } else if due == u64::MAX {
                            "cleared: it's back once everyone has left".to_string()
                        } else if frame < due {
                            format!("it opens again in {} s", (due - frame) / FRAMES_PER_SECOND as u64)
                        } else {
                            "it opens again once everyone has left it".to_string()
                        };
                        out.push(Out::Log(format!("{}: the portal at {:.0},{:.0} stays shut: {why}", self.name(), pos[0], pos[1])));
                    }
                    continue;
                }
                let members = match kind {
                    SpotKind::Ring if near => {
                        let k = self.random_kind();
                        let yaw = self.zone.rng.unit() * std::f32::consts::TAU;
                        self.spawn_one(k, pos, yaw).into_iter().collect()
                    }
                    // the first right away, as the game's; again only out of the players' sight
                    SpotKind::Group if !filled || !near => self.spawn_group(pos, -std::f32::consts::FRAC_PI_2),
                    SpotKind::Portal => match opens_at {
                        None if near => {
                            self.spawners[i].opens_at = Some(frame + PORTAL_FRAMES);
                            if self.is_floor() {
                                self.used.portals.insert(i);
                            }
                            let m = proto::circle(pos);
                            for &o in &self.players {
                                out.push(Out::To { peer: o, data: m.clone(), reliable: true });
                            }
                            out.push(Out::Log(format!("{}: a portal at {:.0},{:.0} opens", self.name(), pos[0], pos[1])));
                            continue;
                        }
                        Some(t) if frame >= t && fixed.is_some() => {
                            // an event's: what it was given, once (entryCircleObject's params)
                            let (ty, code, n) = fixed.unwrap();
                            let s = &mut self.spawners[i];
                            s.opens_at = None;
                            s.filled = true;
                            s.due = u64::MAX;
                            let yaw = nearest.map_or(0.0, |n| n.1);
                            if ty == 1 {
                                self.add_drop(code as i16, 2, pos, yaw, Some(i), &mut out);
                                continue;
                            }
                            out.push(Out::Log(format!("{}: the event's portal at {:.0},{:.0} holds kind {code} x{n}", self.name(), pos[0], pos[1])));
                            self.spawn_ring(code, n, pos, yaw)
                        }
                        Some(t) if frame >= t => {
                            self.spawners[i].opens_at = None;
                            if self.zone.rng.next_u64() & 7 == 3 {
                                // a box (entryCircleObject: Treasure or Risky Treasure, facing the
                                // opener); the portal waits until it's opened
                                self.spawners[i].filled = true;
                                self.spawners[i].again = false;
                                self.spawners[i].due = u64::MAX; // (cleared, as below)
                                let gimmick = (self.zone.rng.next_u64() & 1) as i16;
                                let dir = nearest.map_or(0.0, |n| n.1);
                                self.add_drop(gimmick, 2, pos, dir, Some(i), &mut out);
                                continue;
                            }
                            // the ring turns with the player who opened it (obj->plDirc)
                            let yaw = nearest.map_or(0.0, |n| n.1);
                            self.spawn_group(pos, yaw)
                        }
                        _ => continue,
                    },
                    _ => continue,
                };
                if !members.is_empty() {
                    let s = &mut self.spawners[i];
                    s.members = members;
                    s.filled = true;
                }
            }
        }
        self.zone.step();
        self.tally_frames += 1;
        if self.tally_frames >= 60 * FRAMES_PER_SECOND as u64 {
            self.tally_frames = 0;
            if !self.tally.is_empty() {
                let t: Vec<String> = self.tally.iter().map(|(k, [l, m, c])| format!("kind {k} {l} landed {m} missed ({c} spells)")).collect();
                out.push(Out::Log(format!("{}: enemies' hits the last minute: {}", self.name(), t.join(", "))));
                self.tally.clear();
            }
            if !self.struck.is_empty() {
                let t: Vec<String> = self.struck.iter().map(|(k, [l, b, m])| format!("kind {k} {l} landed {b} blocked {m} missed")).collect();
                out.push(Out::Log(format!("{}: players' hits the last minute: {}", self.name(), t.join(", "))));
                self.struck.clear();
            }
        }
        // held by a spell: told when it starts and when it stops (the boss's hold, t 5 and 6)
        let now = self.zone.held.clone();
        for &(p, e) in &now {
            if !self.held.iter().any(|h| h.0 == p) {
                let (peer, data) = affect_for(p, wire_id(e), 5, [0; 3]);
                out.push(Out::To { peer, data, reliable: true });
            }
        }
        for &(p, e) in &self.held {
            if !now.iter().any(|h| h.0 == p) {
                let (peer, data) = affect_for(p, wire_id(e), 6, [0; 3]);
                out.push(Out::To { peer, data, reliable: true });
            }
        }
        self.held = now;
        for ev in self.zone.take_events() {
            match ev {
                Event::Hit { by, to: Who::Enemy(e), dmg, .. } => {
                    // (p1, p2 of the shown number: who hit it; p1's low byte is written as the
                    // hitter's id in each receiver's game, which numbers players its own way)
                    let mut from = [0, 0];
                    let mut ids = Vec::new();
                    if let Who::Player(p) = by {
                        let p = imoq_world::ai_parts(p).map_or(p, |(owner, _)| owner); // (an AI member's: its player's)
                        self.last_hit.insert(e, p as Peer);
                        let ai = self.hit_from.get(&e).is_some_and(|&(q, ai)| q == p as Peer && ai);
                        from = [proto::SHOWN_BY | 0xFE, ai as i32];
                        ids.push((proto::AFFECT_P1, p as Peer));
                    }
                    if let Some(en) = self.zone.enemies.iter().find(|x| x.id == e) {
                        self.struck.entry(en.kind).or_default()[if dmg > 0 {
                            0
                        } else if dmg == 0 {
                            1
                        } else {
                            2
                        }] += 1;
                    }
                    // everyone here sees the server's number, the hitter too
                    let show = Affect { id: wire_id(e), t: proto::T_SHOW_ONLY + proto::T_HIT, p: [dmg, from[0], from[1]] }.encode();
                    for &o in &self.players {
                        out.push(Out::Naming { peer: o, data: show.clone(), ids: ids.clone() });
                    }
                }
                Event::Hit { by: Who::Enemy(e), to: Who::Player(p), dmg, skill, .. } => {
                    if let Some(en) = self.zone.enemies.iter().find(|x| x.id == e) {
                        let t = self.tally.entry(en.kind).or_default();
                        t[if dmg == -1 { 1 } else { 0 }] += 1;
                        if skill != -1 {
                            t[2] += 1;
                        }
                    }
                    // the player's game takes it with its own hit reaction (skill -1: an attack)
                    // (an AI party member's: its player's game takes it on the member)
                    let (peer, hit) = affect_for(p, wire_id(e), proto::T_HIT, [dmg, -1, 0]);
                    out.push(Out::To { peer, data: hit, reliable: true });
                }
                Event::Died { enemy, kind, .. } => {
                    out.push(Out::Log(format!("{}: enemy {} (kind {kind}) died", self.name(), wire_id(enemy))));
                    let at = self.zone.enemies.iter().find(|x| x.id == enemy).map_or([0.0; 3], |x| x.pos);
                    let by = self.last_hit.remove(&enemy);
                    self.hit_from.remove(&enemy);
                    if self.kills.len() < 256 {
                        self.kills.push((kind, by, at));
                    }
                }
                // 7f: the boss's doings, for the players' copies
                Event::BossCame { code, hp, max_hp, .. } => out.push(Out::Log(format!("{}: boss {code} fights (HP {hp} of {max_hp})", self.name()))),
                Event::BossAct { act, anim } => {
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t: proto::T_BOSS_ACT, p: [act as i32, anim as i32, 0] }.encode();
                    for &o in &self.players {
                        out.push(Out::To { peer: o, data: m.clone(), reliable: true });
                    }
                    if std::env::var_os("IMOQ_LOG_BOSS").is_some() {
                        out.push(Out::Log(format!("{}: boss action {act}{}", self.name(), if anim { "" } else { " (its animation kept)" })));
                    }
                }
                Event::BossPart { n, pos } => {
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16 + 1 + n as u16, t: proto::T_BOSS_PART, p: [pos[0] as i32, pos[1] as i32, pos[2] as i32] }.encode();
                    for &o in &self.players {
                        out.push(Out::To { peer: o, data: m.clone(), reliable: false });
                    }
                }
                Event::Note(s) => {
                    if std::env::var_os("IMOQ_LOG_BOSS").is_some() {
                        out.push(Out::Log(format!("{}: {s}", self.name())));
                    }
                }
                Event::BossPartSkill { on, id, by } => {
                    // (p1 -2 - n: its part n)
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t: proto::T_BOSS_SKILL, p: [id, -2 - on, by] }.encode();
                    for &o in &self.players {
                        out.push(Out::To { peer: o, data: m.clone(), reliable: true });
                    }
                }
                Event::BossSkill { on, id, by } => {
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t: proto::T_BOSS_SKILL, p: [id, on.map_or(-1, |_| 0xFE), by] }.encode();
                    let ids = named_player(on);
                    for &o in &self.players {
                        out.push(Out::Naming { peer: o, data: m.clone(), ids: ids.clone() });
                    }
                }
                Event::BossSp { player, lost } => {
                    // (their game takes it as the hit's drain does, and reports the SP it lost)
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t: 4, p: [lost, 0, 0] }.encode();
                    out.push(Out::To { peer: player as Peer, data: m, reliable: true });
                    if std::env::var_os("IMOQ_LOG_BOSS").is_some() {
                        out.push(Out::Log(format!("{}: the boss's hit drained {lost} SP from player {player}", self.name())));
                    }
                }
                Event::DrainCut { player, cut } => self.drain_cut(player as Peer, cut),
                Event::BossAffect { player, t } => {
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t, p: [0; 3] }.encode();
                    out.push(Out::To { peer: player as Peer, data: m, reliable: true });
                }
                Event::BossHint { kind, a } => {
                    // (the one it targets: a player, named in each receiver's game's own way)
                    let who = (kind == imoq_world::boss::hint::TARGET && a >= 0).then_some(a as PlayerId);
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t: proto::T_BOSS_HINT, p: [kind, who.map_or(a, |_| 0xFE), 0] }.encode();
                    let ids = named_player(who);
                    for &o in &self.players {
                        out.push(Out::Naming { peer: o, data: m.clone(), ids: ids.clone() });
                    }
                    if std::env::var_os("IMOQ_LOG_BOSS").is_some() {
                        out.push(Out::Log(format!("{}: boss hint {kind}: {a}", self.name())));
                    }
                }
                Event::BossLeaf { n, what } => {
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t: proto::T_BOSS_LEAF, p: [n, what, 0] }.encode();
                    for &o in &self.players {
                        out.push(Out::To { peer: o, data: m.clone(), reliable: true });
                    }
                    if std::env::var_os("IMOQ_LOG_BOSS").is_some() {
                        out.push(Out::Log(format!("{}: boss leaf {n}: {what}", self.name())));
                    }
                }
                Event::BossDrain { player, stream } => {
                    let m = Affect { id: imoq_world::boss::WIRE_ID as u16, t: proto::T_BOSS_DRAIN, p: [stream, 0, 0] }.encode();
                    out.push(Out::To { peer: player as Peer, data: m, reliable: true });
                    out.push(Out::Log(format!("{}: the boss's scene (stream {stream}) for player {player}", self.name())));
                }
                Event::BossGone => {
                    out.push(Out::Log(format!("{}: the boss has gone", self.name())));
                    // (Corbenik goes for good at its last stage)
                    if let Some(b) = self.zone.boss.as_ref().filter(|b| b.code != 7 || b.corbenik_stage() == 2) {
                        out.push(Out::BossBeaten { code: b.code, players: self.players.iter().copied().collect() });
                    }
                }
                Event::Dropped { gimmick, pos, dir, .. } => self.add_drop(gimmick as i16, 1, pos, dir, None, &mut out),
                Event::Drained { player, from, to, kind } => {
                    // it stands in the spawner's place of the one drained, and the story's
                    for m in self.event_made.iter_mut().filter(|m| m.1 == from) {
                        m.1 = to;
                    }
                    for s in &mut self.spawners {
                        for m in &mut s.members {
                            if *m == from {
                                *m = to;
                            }
                        }
                    }
                    out.push(Out::Log(format!("{}: player {player} Data Drained enemy {}: now {} (kind {kind})", self.name(), wire_id(from), wire_id(to))));
                }
                Event::Refused { player, why } => out.push(Out::Log(format!("{}: player {player}'s hit refused: {why}", self.name()))),
                // a condition skill took on them: their game sets it as the skill does
                Event::Condition { by: Who::Enemy(e), player, skill, took } => {
                    if let Some((t, _)) = took.affect().filter(|(t, _)| *t != 3) {
                        let (peer, m) = affect_for(player, wire_id(e), t, [0, skill, 0]);
                        out.push(Out::To { peer, data: m, reliable: true });
                    }
                }
                Event::Cure { by: Who::Enemy(e), player, skill } => {
                    let (peer, m) = affect_for(player, wire_id(e), 0x10, [0, skill, 0]);
                    out.push(Out::To { peer, data: m, reliable: true });
                }
                // their game's report of the same gain is allowed for
                Event::RegenSp { player, amount } => {
                    let most = self.zone.players.iter().find(|p| p.id == player).map_or(0, |p| p.max_sp);
                    if let Some(w) = self.hp.get_mut(&(player as Peer)) {
                        w.sp_credit = (w.sp_credit + amount).min(((most / 20).max(1) * SP_CREDIT_TICKS).max(amount));
                    }
                }
                Event::Regen { player, amount } => {
                    let most = self.zone.players.iter().find(|p| p.id == player).map_or(0, |p| p.max_hp);
                    if let Some(w) = self.hp.get_mut(&(player as Peer)) {
                        w.regen_credit = (w.regen_credit + amount).min(most / 10);
                    }
                }
                _ => {}
            }
        }
        self.send_boss(&mut out);
        // experience: while the dying enemy is still in the snapshots
        // (when the game gives it: its down animation's 90 frames played, act 9)
        for e in self.zone.enemies.iter().filter(|e| e.act == 9) {
            if !self.killed.contains(&e.id) {
                self.killed.push(e.id);
                let m = Affect { id: wire_id(e.id), t: proto::T_KILLED, p: [0; 3] }.encode();
                for &o in &self.players {
                    out.push(Out::To { peer: o, data: m.clone(), reliable: true });
                }
            }
        }
        // the gone: their spawners wait, then fill again
        let alive: Vec<EnemyId> = self.zone.enemies.iter().map(|e| e.id).collect();
        self.killed.retain(|id| alive.contains(id));
        let respawn = self.zone.frame + self.respawn_frames;
        for s in &mut self.spawners {
            if !s.members.is_empty() && s.members.iter().all(|id| !alive.contains(id)) {
                s.members.clear();
                // (a dungeon's circle is used once, as the game's)
                // a portal stays cleared while anyone is in the field, as the game's do for a visit
                // (`refresh_spawners` has them back once everyone has left)
                s.due = if s.room.is_some() || s.kind == SpotKind::Portal { u64::MAX } else { respawn };
                s.again = false;
            }
        }
        if self.players.is_empty() {
            self.empty_frames += 1;
        }
        self.send_hp(&mut out);
        self.send_sp(&mut out);
        self.send_cond(&mut out);
        self.send_drops(&mut out);
        self.send_used(&mut out);
        self.expire_rolls(&mut out);
        if self.zone.frame % (10 * FRAMES_PER_SECOND as u64) == 0 && !self.players.is_empty() {
            let ps: Vec<String> = self.zone.players.iter().map(|p| format!("player {} at {:.0},{:.0} hp {} sp {}", p.id, p.pos[0], p.pos[1], p.hp, p.sp)).collect();
            let es: Vec<String> = self.zone.enemies.iter().map(|e| format!("{}:k{} {:.0},{:.0},{:.0} act {} hp {}", wire_id(e.id), e.kind, e.pos[0], e.pos[1], e.pos[2], e.act, e.hp)).collect();
            out.push(Out::Log(format!("{}: {}; enemies [{}]; kinds {:?}", self.name(), ps.join(", "), es.join(" "), self.kinds)));
        }
        out
    }

    /// A box left at `pos`: kept until opened, and sent to the players here (`send_drops`).
    fn add_drop(&mut self, gimmick: i16, root: i16, pos: [f32; 3], dir: f32, spawner: Option<usize>, out: &mut Vec<Out>) {
        self.add_drop_trapped(gimmick, root, pos, dir, spawner, None, out);
    }

    /// The staff's `chest`: a box 300 in front of player `peer`, a Risky Treasure with `trap`
    /// (0 an explosion, 1 and 2 its spells; None as it rolls) or a Treasure, as an enemy leaves one.
    pub fn staff_box(&mut self, peer: Peer, risky: bool, trap: Option<i32>) -> Result<Vec<Out>, String> {
        let p = self.zone.players.iter().find(|p| p.id == peer as PlayerId).ok_or("they aren't in a field the server runs")?;
        let (yaw, at) = (p.yaw, p.pos);
        let pos = [at[0] + 300.0 * yaw.cos(), at[1] + 300.0 * yaw.sin(), at[2]];
        let mut out = Vec::new();
        self.add_drop_trapped(if risky { 1 } else { 0 }, 1, pos, yaw, None, trap.filter(|_| risky), &mut out);
        Ok(out)
    }

    fn add_drop_trapped(&mut self, gimmick: i16, root: i16, pos: [f32; 3], dir: f32, spawner: Option<usize>, trap_is: Option<i32>, out: &mut Vec<Out>) {
        // on the floor under it, as the game's (`entryObject`, land -1): a portal or an enemy can be
        // above it or, on a platform, just below
        let pos = [pos[0], pos[1], self.zone.terrain.as_ref().map_or(pos[2], |t| t.land(pos, FLOORS))];
        let num = self.next_drop;
        self.next_drop = self.next_drop.wrapping_add(1).max(1);
        if self.drops.len() >= MOST_DROPS {
            self.drops.remove(0);
        }
        let (item, trap) = self.roll_box(gimmick);
        let trap = trap_is.unwrap_or(trap);
        let disarmed = if gimmick == 1 { self.roll_list(1) } else { None };
        self.drops.push(Drop { num, gimmick, root, pos, dir, spawner, told: Vec::new(), item, trap, disarmed });
        let what = if gimmick == 1 { "Risky Treasure" } else { "Treasure" };
        let from = if root == 2 { "a portal" } else { "an enemy" };
        let holds = self.drops.last().and_then(|d| d.item.as_ref()).map_or(String::new(), |(_, n)| format!(": {n}"));
        let trapped = if gimmick == 1 { format!(", trap {trap}") } else { String::new() };
        out.push(Out::Log(format!("{}: {from} left a box ({what}, drop {num}{holds}{trapped}) at {:.0},{:.0}", self.name(), pos[0], pos[1])));
        self.send_drops(out);
    }

    /// What a new box holds and its trap, as the opener's game would roll them (gmbox.cpp's trap,
    /// `ItemBoxMenu`/`TrapBoxMenu`'s `AreaItem`): a Treasure box from `ItemBoxList`, or 1 in 8
    /// from `DangerItemBoxList`; a Risky Treasure from `SukaItemBoxList` when its trap goes off
    /// (disarmed, it's a Treasure that had one: `DangerItemBoxList`, `Drop::disarmed`).
    fn roll_box(&mut self, gimmick: i16) -> (Option<(i32, String)>, i32) {
        let rng = &mut self.zone.rng;
        let trap = if gimmick == 1 { [0, 0, 1, 2][(rng.next_u64() & 3) as usize] } else { -1 };
        let ltype = match gimmick {
            1 => 2,
            _ if rng.next_u64() & 7 == 0 => 1,
            _ => 0,
        };
        (self.roll_list(ltype), trap)
    }

    /// One of the five items list `ltype` has for this place (`AreaItem`).
    fn roll_list(&mut self, ltype: u8) -> Option<(i32, String)> {
        let roll = (self.zone.rng.next_u64() % 5) as i32;
        let floor = self.place.floor as i32;
        self.code.as_ref().and_then(|c| c.box_item(&self.zone.tables.world, ltype, floor, roll)).map(|b| (b.code, b.name.clone()))
    }

    /// Whether list `ltype` can give `item` here.
    fn listed(&self, ltype: u8, item: i32) -> bool {
        let floor = self.place.floor as i32;
        self.code.as_ref().is_some_and(|c| (0..5).any(|r| c.box_item(&self.zone.tables.world, ltype, floor, r).is_some_and(|b| b.code == item)))
    }

    /// Each box to each player here whose game doesn't have it yet (once their field is up).
    fn send_drops(&mut self, out: &mut Vec<Out>) {
        let ready: Vec<(Peer, [f32; 3])> = self
            .players
            .iter()
            .filter(|&&p| !self.arriving(p))
            .filter_map(|&p| self.zone.players.iter().find(|q| q.id == p as PlayerId).map(|q| (p, self.for_game(p, q.pos))))
            .collect();
        let wrap = self.zone.wrap;
        // (a floor's: only to players in the box's room, whose game makes it there)
        let rooms: Vec<Option<i8>> = self.drops.iter().map(|d| self.is_floor().then(|| self.room_at(d.pos).map_or(-1, |r| r as i8))).collect();
        for (d, room) in self.drops.iter_mut().zip(rooms) {
            for &(p, at) in &ready {
                if room.is_some_and(|r| self.rooms.get(&p) != Some(&r)) {
                    continue;
                }
                if !d.told.contains(&p) {
                    d.told.push(p);
                    let pos = imoq_world::near_copy(wrap, d.pos, at);
                    out.push(Out::To { peer: p, data: proto::drop(d.gimmick, d.root, d.num, [-1, if d.gimmick == 1 { -1 } else { d.item.as_ref().map_or(-1, |i| i.0) }, d.trap, -1], pos, d.dir), reliable: true });
                }
            }
        }
    }

    /// A player's kLoot: a box opened (the server's own, near them: they and their party here
    /// roll for what it holds; for anyone else here it opens, without a roll), or a choice in a
    /// roll. `party`: the others in the player's party, wherever they are.
    pub fn take_loot(&mut self, peer: Peer, party: &[Peer], loot: proto::Loot) -> Vec<Out> {
        if !self.has(peer) {
            return Vec::new();
        }
        let mut out = Vec::new();
        match loot {
            proto::Loot::Opened { item, pos, name } => {
                let Some(me) = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos) else { return out };
                let at = self.near_copy(pos, me);
                let found = self.drops.iter().position(|d| self.wrapped_dist(d.pos, at) < BOX_NEAR && self.wrapped_dist(d.pos, me) < BOX_REACH);
                // (item: category << 16 | id)
                let category = item >> 16;
                if found.is_none() && self.is_floor() && (0..16).contains(&category) && (item & 0xFFFF) < 0x1000 {
                    self.open_floor_box(peer, party, item, at, me, &name, &mut out);
                    return out;
                }
                let Some(i) = found.filter(|_| (0..16).contains(&category) && (item & 0xFFFF) < 0x1000) else {
                    out.push(Out::Log(format!("{}: player {peer} opened a box the server didn't leave at {:.0},{:.0} ({name}): refused", self.name(), pos[0], pos[1])));
                    return out;
                };
                let d = self.drops.remove(i);
                // what the box holds is the server's roll (their game's only without the box lists)
                // (a Risky Treasure's depends on its trap: the opener's game rolls from the list it has
                // come to, which tells the server whether it was disarmed)
                let disarmed = d.gimmick == 1 && !self.listed(2, item) && self.listed(1, item);
                let trap = match (d.gimmick, self.listed(1, item), self.listed(2, item)) {
                    (1, true, false) => ", its trap disarmed",
                    (1, false, true) => ", its trap sprung",
                    _ => "",
                };
                let (item, name) = match if disarmed { d.disarmed.clone() } else { d.item.clone() } {
                    Some((code, n)) => {
                        if code != item && d.gimmick != 1 {
                            out.push(Out::Log(format!("{}: player {peer}'s game put {name} in drop {}, not the server's {n}: the server's goes", self.name(), d.num)));
                        }
                        (code, if n.is_empty() { name } else { n })
                    }
                    None => (item, name),
                };
                // only players whose games have the box see it open, and only the opener's party rolls
                let with = with_party(peer, party);
                let players: Vec<Peer> = with.iter().copied().filter(|p| self.has(*p) && d.told.contains(p)).take(4).collect();
                for p in self.players.iter().copied().filter(|p| d.told.contains(p) && !players.contains(p)) {
                    out.push(Out::To { peer: p, data: proto::loot_gone(4, self.for_game(p, d.pos)), reliable: true });
                }
                out.push(Out::Log(format!("{}: player {peer} opened drop {} ({name}{trap}) for {} player(s)", self.name(), d.num, players.len())));
                self.start_roll(item, name, d.pos, players, with, &mut out);
            }
            proto::Loot::Statue { pos, .. } => self.use_statue(peer, party, pos, &mut out),
            proto::Loot::Broke { item, pos } => self.break_object(peer, item, pos, &mut out),
            proto::Loot::Food { item, pos } => self.pick_food(peer, item, pos, &mut out),
            proto::Loot::Spring { item, thrown, pos } => self.spring_gift(peer, thrown, item, pos, &mut out),
            proto::Loot::Time { .. } => {} // (main.rs: use_time_statue, with their best times)
            proto::Loot::Choice { id, choice } => {
                let Some(i) = self.rolls.iter().position(|r| r.id == id && r.players.contains(&peer)) else { return out };
                let choice = if (1..=3).contains(&choice) { choice } else { proto::LOOT_PASS };
                let r = &mut self.rolls[i];
                r.choices.entry(peer).or_insert(choice);
                if r.choices.len() >= r.players.len() {
                    let r = self.rolls.remove(i);
                    self.decide(r, &mut out);
                } else {
                    let r = &self.rolls[i];
                    self.send_picks(r, &mut out);
                }
            }
        }
        out
    }

    /// A roll for `item` (found at `pos`) among `players`: each is offered it (their game's copy
    /// of the box opens) and chooses. `party` hears how it went. With one player there (alone, or
    /// with AI members only) there's nothing to ask: the box opens and the item is theirs.
    fn start_roll(&mut self, item: i32, name: String, pos: [f32; 3], players: Vec<Peer>, party: Vec<Peer>, out: &mut Vec<Out>) {
        let id = self.next_roll;
        self.next_roll = (self.next_roll + 1) & 0x7FFF;
        self.next_roll = self.next_roll.max(1);
        if let [one] = players[..] {
            out.push(Out::To { peer: one, data: proto::loot_gone(4, self.for_game(one, pos)), reliable: true });
            let choices = std::iter::once((one, 1)).collect();
            self.decide(Roll { id, item, name, players, party: vec![one], choices, started: self.zone.frame }, out);
            return;
        }
        for &p in &players {
            let ppos = self.for_game(p, pos);
            out.push(Out::To { peer: p, data: proto::loot_offer(id, item, ppos, &name), reliable: true });
        }
        let r = Roll { id, item, name, players, party, choices: std::collections::BTreeMap::new(), started: self.zone.frame };
        self.send_picks(&r, out);
        self.rolls.push(r);
    }

    /// A dungeon floor's own box (a layout's box place), opened by a player near it: once for
    /// the party. What it holds is the server's roll (`ItemBoxList`, on this floor), and the
    /// party's players in its room roll for it; everyone on the floor hears it is open (kLoot 6). Their
    /// games laid the floor out alike (`fieldrand`), so each has the box there; whether a place
    /// held a box or food in theirs (`SetItemBox`'s draw after the rooms' own) the server
    /// doesn't follow, and takes a box at any box place.
    fn open_floor_box(&mut self, peer: Peer, party: &[Peer], item: i32, at: [f32; 3], me: [f32; 3], name: &str, out: &mut Vec<Out>) {
        let f = self.place.floor as usize;
        let here = self.rooms.get(&peer).copied();
        let found = self.dungeon.as_ref().and_then(|d| {
            d.gims.iter().enumerate().find(|(_, g)| g.floor == f && g.kind == GimKind::Box && dist2d(g.pos, at) < BOX_NEAR && in_reach(g.pos, g.room, me, here)).map(|(i, g)| (i, g.pos, g.room, g.item, d.volume))
        });
        let Some((i, pos, room, preset, volume)) = found else {
            out.push(Out::Log(format!("{}: player {peer} opened a box at {:.0},{:.0} ({name}) where the floor has no box place or drop now (another may have taken it): refused", self.name(), at[0], at[1])));
            return;
        };
        if !self.used.boxes.insert(i) {
            out.push(Out::Log(format!("{}: player {peer} opened box {i} again ({name}): it is open already", self.name())));
            out.push(Out::To { peer, data: proto::loot_gone(0, pos), reliable: true });
            return;
        }
        // (`ItemBoxMenu`: an event box's own item, but Quarantine rolls Putrid Hot-blooded
        // Scaffold's (field 31) from Vol. 2 on; its are the remedies for Vol. 1's event 22)
        let own = (preset != 0 && !(self.place.zone == -31 && volume >= 2)).then(|| self.zone.tables.item_by_edit_code(preset)).flatten();
        let (rolled, _) = match own {
            Some(it) => (Some(it), -1),
            None => self.roll_box(0),
        };
        let (item, name) = match rolled {
            Some((code, n)) => {
                if code != item {
                    out.push(Out::Log(format!("{}: player {peer}'s game put {name} in box {i}, not the server's {n}: the server's goes", self.name())));
                }
                (code, if n.is_empty() { name.to_string() } else { n })
            }
            None => (item, name.to_string()),
        };
        let with = with_party(peer, party);
        let players: Vec<Peer> = with.iter().copied().filter(|p| self.has(*p) && self.rooms.get(p) == Some(&(room as i8))).take(4).collect();
        out.push(Out::Log(format!("{}: player {peer} opened box {i} in room {room} ({name}) for {} player(s)", self.name(), players.len())));
        for &p in &self.players {
            out.push(Out::To { peer: p, data: proto::loot_gone(0, pos), reliable: true });
        }
        if item >> 16 == 15 {
            // a key item (an event's: G22's remedies) is the opener's, not rolled for: passed
            // on or missed, it would be gone and the story stuck
            let mut r = Roll { id: self.next_roll, item, name, players: vec![peer], party: with, choices: std::collections::BTreeMap::new(), started: self.zone.frame };
            self.next_roll = ((self.next_roll + 1) & 0x7FFF).max(1);
            r.choices.insert(peer, 1);
            self.decide(r, out);
            return;
        }
        self.start_roll(item, name, pos, players, with, out);
    }

    /// A player used the floor's statue (`ItemIdolMenu`): once for the party. What it gives is
    /// the server's draw (`AreaItem`: the third from `idolItemList`, the first two from
    /// `idolSubItemList`), and the party's players in its room roll for each, as for a box. An
    /// event statue's own third item may be one a quest wants: the server knows who is on that
    /// quest (`Out::StatueItem`), and each of them gets one.
    fn use_statue(&mut self, peer: Peer, party: &[Peer], at: [f32; 3], out: &mut Vec<Out>) {
        let Some(me) = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos) else { return };
        let f = self.place.floor as usize;
        let here = self.rooms.get(&peer).copied();
        let found = self.dungeon.as_ref().and_then(|d| d.gims.iter().find(|g| g.floor == f && g.kind == GimKind::Statue && dist2d(g.pos, at) < STATUE_NEAR && in_reach(g.pos, g.room, me, here)).map(|g| (g.pos, g.room)));
        let Some((pos, room)) = found else {
            out.push(Out::Log(format!("{}: player {peer} used a statue at {:.0},{:.0} where the floor has none: refused", self.name(), at[0], at[1])));
            return;
        };
        if self.used.statue {
            out.push(Out::Log(format!("{}: player {peer} used the statue again: refused", self.name())));
            out.push(Out::To { peer, data: proto::loot_gone(1, pos), reliable: true });
            return;
        }
        self.used.statue = true;
        let with = with_party(peer, party);
        let rollers: Vec<Peer> = with.iter().copied().filter(|p| self.has(*p) && self.rooms.get(p) == Some(&(room as i8))).take(4).collect();
        out.push(Out::Log(format!("{}: player {peer} used the statue, for {} player(s)", self.name(), rollers.len())));
        for &p in &self.players {
            out.push(Out::To { peer: p, data: proto::loot_gone(1, pos), reliable: true });
        }
        // (the third first, as the game's menu gives them)
        match self.statue_item() {
            Some((item, name)) => {
                let players = with.iter().copied().filter(|&p| self.has(p) && !self.arriving(p)).collect();
                out.push(Out::StatueItem { item, name, players, used: Some(StatueUse { by: peer, rollers: rollers.clone(), party: with.clone(), pos }) });
            }
            None => self.roll_statue(4, &rollers, &with, pos, out),
        }
        for _ in 0..2 {
            self.roll_statue(5, &rollers, &with, pos, out);
        }
    }

    /// The floor's statue's own item, an event dungeon's (`SetIDOL`: its room's `itemID`).
    fn statue_item(&self) -> Option<(i32, String)> {
        let f = self.place.floor as usize;
        let g = self.dungeon.as_ref()?.gims.iter().find(|g| g.floor == f && g.kind == GimKind::Statue && g.item != 0)?;
        self.zone.tables.item_by_edit_code(g.item)
    }

    /// One of the statue's items from list `ltype`, rolled for.
    fn roll_statue(&mut self, ltype: u8, rollers: &[Peer], party: &[Peer], pos: [f32; 3], out: &mut Vec<Out>) {
        match self.roll_list(ltype) {
            Some((item, name)) => self.start_statue_roll(item, name, pos, rollers.to_vec(), party.to_vec(), out),
            None => out.push(Out::Log(format!("{}: the statue has no list {ltype} here: nothing from it", self.name()))),
        }
    }

    /// `start_roll` for an item of the statue's (alone, it's theirs: no box to open).
    pub fn start_statue_roll(&mut self, item: i32, name: String, pos: [f32; 3], players: Vec<Peer>, party: Vec<Peer>, out: &mut Vec<Out>) {
        match players[..] {
            [] => {}
            [one] => self.give_one(one, item, name, out),
            _ => self.start_roll(item, name, pos, players, party, out),
        }
    }

    /// An item that is one player's, with no roll to choose in.
    fn give_one(&mut self, peer: Peer, item: i32, name: String, out: &mut Vec<Out>) {
        let id = self.next_roll;
        self.next_roll = ((self.next_roll + 1) & 0x7FFF).max(1);
        let r = Roll { id, item, name, players: vec![peer], party: vec![peer], choices: std::iter::once((peer, 1)).collect(), started: self.zone.frame };
        self.decide(r, out);
    }

    /// `Out::StatueItem` answered (main.rs): `wanting` of its players are on a quest that wants
    /// the item, and each gets one, once. With none of them on it, it is rolled for as the
    /// statue's others; a key item is its user's then (as a box's: passed on, it would be gone).
    pub fn give_statue_item(&mut self, item: i32, name: &str, wanting: &[Peer], used: Option<StatueUse>) -> Vec<Out> {
        let mut out = Vec::new();
        let mut to: Vec<Peer> = wanting.to_vec();
        if let (true, Some(u)) = (to.is_empty(), used) {
            if item >> 16 != 15 {
                self.start_statue_roll(item, name.to_string(), u.pos, u.rollers, u.party, &mut out);
                return out;
            }
            to.push(u.by);
        }
        for p in to {
            if self.has(p) && self.used.copies.insert(p) {
                out.push(Out::Log(format!("{}: {name} from the statue is player {p}'s own", self.name())));
                self.give_one(p, item, name.to_string(), &mut out);
            }
        }
        out
    }

    /// A player broke a breakable (`ItemObjMenu`) and their game gave them `item`: a gain (5e1)
    /// when one of the floor's breakables is there, in their room, unbroken by them since they
    /// came in (their game puts the room's back on each entry), and the item is one
    /// `areaItemList` gives on this floor (`AreaItem(-1, 3)`). Breakables are each player's own:
    /// no roll, and nobody else hears of it.
    fn break_object(&mut self, peer: Peer, item: i32, at: [f32; 3], out: &mut Vec<Out>) {
        let Some(me) = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos) else { return };
        let f = self.place.floor as usize;
        let here = self.rooms.get(&peer).copied();
        let found = self.dungeon.as_ref().and_then(|d| d.breaks.iter().enumerate().find(|(_, g)| g.floor == f && dist2d(g.pos, at) < BOX_NEAR && in_reach(g.pos, g.room, me, here)).map(|(i, _)| i));
        let Some(i) = found else {
            out.push(Out::Log(format!("{}: player {peer} broke something at {:.0},{:.0} for {item:#x} where the floor has no breakable: not counted", self.name(), at[0], at[1])));
            return;
        };
        if !self.broken.entry(peer).or_default().insert(i) {
            out.push(Out::Log(format!("{}: player {peer} broke breakable {i} again for {item:#x}: not counted", self.name())));
            return;
        }
        let floor = self.place.floor as i32;
        let may: Vec<i32> = self.code.as_ref().map_or(Vec::new(), |c| (0..5).filter_map(|roll| c.box_item(&self.zone.tables.world, 3, floor, roll).map(|b| b.code)).collect());
        match item_key(item).filter(|_| may.contains(&item)) {
            Some(key) => {
                self.credit(peer, vec![key], "a breakable");
                out.push(Out::Log(format!("{}: player {peer} broke breakable {i}: {item:#x} counted", self.name())));
            }
            None => out.push(Out::Log(format!("{}: player {peer}'s breakable gave {item:#x}, not one it gives here ({may:x?}): not counted", self.name()))),
        }
    }

    /// Grunty food picked up (kLoot 10): each player's own, where their game laid it out (the
    /// server draws the field's food but keeps no places), so it's taken near them, one of the
    /// foods' key items (0x1A-0x29, `FoodMenu`), not twice at one place, `MAX_FOODS` a field.
    fn pick_food(&mut self, peer: Peer, item: i32, at: [f32; 3], out: &mut Vec<Out>) {
        const MAX_FOODS: usize = 24;
        let Some(me) = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos) else { return };
        let at = self.near_copy(at, me);
        let food = item >> 16 == 15 && (0x1A..=0x29).contains(&(item & 0xFFFF));
        let near = self.wrapped_dist(at, me) < BOX_REACH;
        let taken = self.foods.get(&peer).map_or(0, Vec::len);
        // (the game sends the food's own place, so the same food comes back at the same place;
        // within 200 took foods laid side by side, 146-190 apart, as one: issue #26)
        const SAME_FOOD: f32 = 40.0;
        let again = self.foods.get(&peer).is_some_and(|v| v.iter().any(|&p| dist2d(p, at) < SAME_FOOD));
        match item_key(item).filter(|_| food && near && !again && taken < MAX_FOODS) {
            Some(key) => {
                self.foods.entry(peer).or_default().push(at);
                self.credit(peer, vec![key], "Grunty food");
                out.push(Out::Log(format!("{}: player {peer} picked up food at {:.0},{:.0}: {item:#x} counted", self.name(), at[0], at[1])));
            }
            None => out.push(Out::Log(format!(
                "{}: player {peer}'s food at {:.0},{:.0} gave {item:#x}: not counted ({})",
                self.name(),
                at[0],
                at[1],
                if !food { "not a food" } else if !near { "not near them" } else if again { "taken there already" } else { "too many here" }
            ))),
        }
    }

    /// A Spring of Myst's gift (kLoot 11): the item thrown in for another of its kind (the
    /// same category of equipment, `FountainMenu`'s rank table), once a field for each player, as
    /// their game allows (`SetFountain`), near them.
    /// Whether the Spring of Myst here has given the player anything on this visit.
    pub fn spring_gave(&self, peer: Peer) -> bool {
        self.springs.get(&peer).is_some_and(|g| !g.is_empty())
    }

    fn spring_gift(&mut self, peer: Peer, thrown: i32, item: i32, at: [f32; 3], out: &mut Vec<Out>) {
        let Some(me) = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos) else { return };
        let at = self.near_copy(at, me);
        // What the spring gives (menu.cpp: FountainMenu2): the gold or the silver axe alone (a lie);
        // honest, one of the thrown kind (its table's next, the one before or itself); honest with
        // one it can't change, that back and both axes. Up to three, once per player and field.
        const AXES: [i32; 2] = [0x3003C, 0x3003D];
        let given = self.springs.entry(peer).or_default().clone();
        let kind = item >> 16 == thrown >> 16 && (0..10).contains(&(item >> 16));
        let may = (AXES.contains(&item) || item == thrown || kind)
            && !given.contains(&item)
            && given.len() < 3
            && !(given.is_empty() && self.spring_spent.contains(&peer))
            && !(kind && !AXES.contains(&item) && given.iter().any(|g| !AXES.contains(g)));
        let dist = self.wrapped_dist(at, me);
        let near = dist < SPRING_REACH;
        match item_key(item).filter(|_| may && near) {
            Some(key) => {
                self.springs.entry(peer).or_default().push(item);
                self.credit(peer, vec![key], "the Spring of Myst");
                out.push(Out::Log(format!("{}: player {peer}'s spring took {thrown:#x} and gave {item:#x}: counted", self.name())));
            }
            None => out.push(Out::Log(format!(
                "{}: player {peer}'s spring took {thrown:#x} and gave {item:#x}: not counted ({})",
                self.name(),
                if !near { format!("not near them: the spring at {:.0},{:.0}, they at {:.0},{:.0}, {dist:.0} apart", at[0], at[1], me[0], me[1]) } else if given.is_empty() && self.spring_spent.contains(&peer) { "used on an earlier visit".into() } else if !given.is_empty() { "the spring gave already".into() } else { "not what a spring gives".into() }
            ))),
        }
    }

    /// Whether this floor's statue is the Zeit Statue (`SetIDOL`: keywords with A 131, not a
    /// forest).
    pub fn time_statue_here(&self) -> bool {
        self.code.as_ref().is_some_and(|c| c.words[0] == 131) && self.dungeon.as_ref().is_some_and(|d| d.ty != 8 && d.ty != 9)
    }

    /// A player used the Zeit Statue (`TimeIdolMenu`), `frames` after leaving town by their
    /// game's count; `since_town` is the server's count (None when it didn't see them leave).
    /// Once for the party, as the other statues. The server judges the prizes from its own copy
    /// of the player's best times (`ranks`, updated as the game updates its save's) and the
    /// time, which may not be shorter than the server saw (2 s slack); each prize their game
    /// gave that the judgement gives too counts as a gain (5e1).
    pub fn use_time_statue(&mut self, peer: Peer, at: [f32; 3], frames: i32, items: &[i32], ranks: &mut crate::store::TimeRanks, name: &str, since_town: Option<u64>) -> Vec<Out> {
        let mut out = Vec::new();
        let Some(me) = self.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| p.pos) else { return out };
        let f = self.place.floor as usize;
        let here = self.rooms.get(&peer).copied();
        let found = self.dungeon.as_ref().and_then(|d| d.gims.iter().find(|g| g.floor == f && g.kind == GimKind::Statue && dist2d(g.pos, at) < STATUE_NEAR && in_reach(g.pos, g.room, me, here)).map(|g| g.pos));
        let Some(pos) = found.filter(|_| self.time_statue_here()) else {
            out.push(Out::Log(format!("{}: player {peer} used a Zeit Statue at {:.0},{:.0} where the floor has none: refused", self.name(), at[0], at[1])));
            return out;
        };
        if self.used.statue {
            out.push(Out::Log(format!("{}: player {peer} used the Zeit Statue again: refused", self.name())));
            out.push(Out::To { peer, data: proto::loot_gone(1, pos), reliable: true });
            return out;
        }
        self.used.statue = true;
        for &p in &self.players {
            out.push(Out::To { peer: p, data: proto::loot_gone(1, pos), reliable: true });
        }
        const SLACK: u64 = 2 * super::FRAMES_PER_SECOND as u64; // (both times in 60ths of a second)
        let t = frames.max(0) as u64;
        let t = match since_town {
            Some(s) if t + SLACK < s => {
                out.push(Out::Log(format!("{}: player {peer}'s time {t} is shorter than the {s} frames the server saw: the server's counts", self.name())));
                s
            }
            Some(_) | None => t,
        };
        let prizes = ranks.judge(name, t.min(u32::MAX as u64) as u32);
        let mut took = Vec::new();
        for &item in items {
            match item_key(item).filter(|_| prizes.contains(&item)) {
                Some(key) => {
                    self.credit(peer, vec![key], "the Zeit Statue");
                    took.push(format!("{item:#x}"));
                }
                None => out.push(Out::Log(format!("{}: player {peer}'s Zeit Statue prize {item:#x} isn't one of its {prizes:x?}: not counted", self.name()))),
            }
        }
        out.push(Out::Log(format!("{}: player {peer} used the Zeit Statue at {t} frames (place {}): {} counted ({})", self.name(), ranks.own, took.len(), took.join(", "))));
        out
    }

    /// Each player arriving on a dungeon floor hears which of its boxes are open and whether its
    /// statue is used (kLoot 6), once their game has the floor; in a field, which of its portals
    /// are cleared and not back yet (their game loads every one fresh, and shows them).
    fn send_used(&mut self, out: &mut Vec<Out>) {
        if !self.is_floor() {
            self.send_used_portals(out);
            return;
        }
        let Some(d) = &self.dungeon else { return };
        let f = self.place.floor as usize;
        let ready: Vec<Peer> = self.players.iter().copied().filter(|&p| !self.arriving(p) && !self.told_used.contains(&p)).collect();
        for p in ready {
            for &i in &self.used.boxes {
                out.push(Out::To { peer: p, data: proto::loot_gone(0, d.gims[i].pos), reliable: true });
            }
            for &i in &self.used.portals {
                // (one opened but not cleared yet is still there for this game)
                if let Some(s) = self.spawners.get(i).filter(|s| s.members.is_empty() && s.opens_at.is_none() && !self.drops.iter().any(|d| d.spawner == Some(i))) {
                    out.push(Out::To { peer: p, data: proto::loot_gone(2, s.pos), reliable: true });
                }
            }
            if self.used.statue {
                if let Some(g) = d.gims.iter().find(|g| g.floor == f && g.kind == GimKind::Statue) {
                    out.push(Out::To { peer: p, data: proto::loot_gone(1, g.pos), reliable: true });
                }
                if let Some((item, name)) = self.statue_item().filter(|_| !self.used.copies.contains(&p)) {
                    out.push(Out::StatueItem { item, name, players: vec![p], used: None });
                }
            }
            if !self.used.boxes.is_empty() || self.used.statue || !self.used.portals.is_empty() {
                out.push(Out::Log(format!(
                    "{}: told player {p} box(es) {:?} open, portal(s) {:?} used{}",
                    self.name(),
                    self.used.boxes,
                    self.used.portals,
                    if self.used.statue { ", the statue used" } else { "" }
                )));
            }
            self.told_used.push(p);
        }
    }

    /// A field's portals cleared, to each player arriving (kLoot 6, `what` 2): their game, which
    /// made the field fresh, takes its circles there away. They're back once everyone has left
    /// (`refresh_spawners`), for games that make the field anew. (Until 2026-12-20 they came back
    /// after `respawn_frames`, which the game never does, round an unopened box too.)
    fn send_used_portals(&mut self, out: &mut Vec<Out>) {
        let frame = self.zone.frame;
        let ready: Vec<Peer> = self.players.iter().copied().filter(|&p| !self.arriving(p) && !self.told_used.contains(&p)).collect();
        if ready.is_empty() {
            return;
        }
        let boxed = |i: usize| self.drops.iter().any(|d| d.spawner == Some(i));
        let used: Vec<[f32; 3]> = self
            .spawners
            .iter()
            .enumerate()
            .filter(|&(i, s)| s.kind == SpotKind::Portal && s.fixed.is_none() && s.members.is_empty() && s.opens_at.is_none() && (!s.again || frame < s.due || boxed(i)))
            .map(|(_, s)| s.pos)
            .collect();
        for p in ready {
            for &pos in &used {
                out.push(Out::To { peer: p, data: proto::loot_gone(2, pos), reliable: true });
            }
            if !used.is_empty() {
                out.push(Out::Log(format!("{}: told player {p} {} portal(s) cleared", self.name(), used.len())));
            }
            self.told_used.push(p);
        }
    }

    fn send_picks(&self, r: &Roll, out: &mut Vec<Out>) {
        let picks: Vec<(Peer, u8)> = r.players.iter().map(|&p| (p, r.choices.get(&p).copied().unwrap_or(0))).collect();
        let (m, ids) = proto::loot_picks(r.id, &picks);
        for &p in &r.players {
            if self.has(p) {
                out.push(Out::Naming { peer: p, data: m.clone(), ids: ids.clone() });
            }
        }
    }

    fn expire_rolls(&mut self, out: &mut Vec<Out>) {
        let now = self.zone.frame;
        while let Some(i) = self.rolls.iter().position(|r| now >= r.started + LOOT_FRAMES || r.choices.len() >= r.players.len()) {
            let r = self.rolls.remove(i);
            self.decide(r, out); // whoever hasn't chosen passes
        }
    }

    /// online.cpp `decide`: need beats greed; the best choice's highest d100 wins, ties among it
    /// rolling again; all passing, nobody gets it.
    /// Something here gave a player one of `any_of` (a roll they won, a Data Drain).
    pub fn credit(&mut self, peer: Peer, any_of: Vec<(u8, u16)>, why: &'static str) {
        self.credit_for(peer, any_of, why, CREDIT_FRAMES);
    }

    /// A boss this server doesn't run yet (the player's game does): its Data Drain's item
    /// (ccGetBossParam's item[0]) may come while the fight lasts.
    pub fn credit_game_boss(&mut self, peer: Peer, code: i32) -> bool {
        let Some(k) = self.zone.tables.bosses.get(code as usize).and_then(|p| item_key(p.item[0])) else { return false };
        self.credit_for(peer, vec![k], "their game's boss's Data Drain", STORY_CREDIT_FRAMES);
        self.credit_drain_book(peer, STORY_CREDIT_FRAMES);
        true
    }

    /// A Data Drain's Ryu Book: the game gives the next of key items 273-280 when its drain count
    /// reaches 10, 20, ... 80 (menu.cpp, after DataDrainMenu), whatever was drained; one a drain.
    fn credit_drain_book(&mut self, peer: Peer, frames: u64) {
        self.credit_for(peer, (273..=280).map(|id| (15u8, id as u16)).collect(), "a Data Drain's Ryu Book", frames);
    }

    /// `credit` with its own window: a story scene's gift comes while the scene plays, which can
    /// be minutes (`STORY_CREDIT_FRAMES`).
    pub fn credit_for(&mut self, peer: Peer, any_of: Vec<(u8, u16)>, why: &'static str, frames: u64) {
        let until = self.zone.frame + frames;
        self.bags.entry(peer).or_default().credits.push(Credit { any_of, until, why });
    }

    /// kInventory: a player's items as their game has them. The first report here is taken
    /// whole (what they brought); after it, losses are taken (a use, a discard), and each gain
    /// needs a source here (`credit`), or the server takes it back (kTakeItem).
    pub fn take_inventory(&mut self, peer: Peer, list: &[((u8, u16), u8)]) -> Vec<Out> {
        if !self.has(peer) {
            return Vec::new();
        }
        let frame = self.zone.frame;
        let zone = self.name();
        let bag = self.bags.entry(peer).or_default();
        bag.credits.retain(|c| c.until > frame);
        let mut out = Vec::new();
        let new: std::collections::BTreeMap<(u8, u16), u8> = list.iter().copied().filter(|&(_, n)| n > 0).collect();
        if !bag.known {
            bag.known = true;
            out.push(Out::Log(format!("{zone}: player {peer} brought {} kinds of item ({} in all)", new.len(), new.values().map(|&n| n as u32).sum::<u32>())));
            bag.items = new;
            return out;
        }
        let mut kept = new.clone();
        for (&k, &n) in &new {
            let old = bag.items.get(&k).copied().unwrap_or(0);
            let mut refused = 0u8;
            for _ in old..n {
                match bag.credits.iter().position(|c| c.any_of.contains(&k)) {
                    Some(i) => {
                        let c = bag.credits.remove(i);
                        out.push(Out::Log(format!("{zone}: player {peer} gained item {}:{} from {}", k.0, k.1, c.why)));
                    }
                    None => refused += 1,
                }
            }
            if refused > 0 {
                out.push(Out::Log(format!("{zone}: player {peer} gained item {}:{} x{refused} from nothing here: taken back", k.0, k.1)));
                out.push(Out::To { peer, data: proto::take_item(k, refused), reliable: true });
                kept.insert(k, n - refused);
            }
        }
        for (&k, &n) in &bag.items {
            for _ in kept.get(&k).copied().unwrap_or(0)..n {
                bag.used.push((k, frame));
            }
        }
        kept.retain(|_, n| *n > 0);
        bag.items = kept;
        out.extend(self.settle_claims(peer));
        out
    }

    fn decide(&mut self, r: Roll, out: &mut Vec<Out>) {
        let mut rolls: Vec<(Peer, u8, u8)> = r.players.iter().map(|&p| (p, r.choices.get(&p).copied().unwrap_or(proto::LOOT_PASS), 0)).collect();
        for x in rolls.iter_mut() {
            x.2 = (self.zone.rng.next_u64() % 100 + 1) as u8;
        }
        let best = rolls.iter().map(|x| x.1).min().unwrap_or(proto::LOOT_PASS);
        let mut winner: Option<Peer> = None;
        if best <= 2 {
            loop {
                let top = rolls.iter().filter(|x| x.1 == best).map(|x| x.2).max().unwrap_or(0);
                let tied: Vec<usize> = (0..rolls.len()).filter(|&i| rolls[i].1 == best && rolls[i].2 == top).collect();
                if tied.len() == 1 {
                    winner = Some(rolls[tied[0]].0);
                    break;
                }
                for i in tied {
                    rolls[i].2 = (self.zone.rng.next_u64() % 100 + 1) as u8;
                }
            }
        }
        if let Some(winner) = winner {
            if let Some(k) = item_key(r.item) {
                self.credit(winner, vec![k], "a roll won");
                if k.0 == 15 {
                    out.push(Out::KeyItem { peer: winner, id: k.1 });
                }
            }
        }
        let (m, ids) = proto::loot_result(r.id, r.item, winner, &rolls, &r.name);
        for &p in self.players.iter().filter(|p| r.party.contains(p)) {
            out.push(Out::Naming { peer: p, data: m.clone(), ids: ids.clone() });
        }
        out.push(Out::Log(format!("{}: roll {} for {}: {}", self.name(), r.id, r.name, if let Some(winner) = winner { format!("player {winner} wins") } else { "nobody wanted it".into() })));
    }

    /// The snapshot for one player: the nearest enemies within reach.
    pub fn snapshot(&self, peer: Peer, seq: u32) -> Option<Vec<u8>> {
        let me = self.zone.players.iter().find(|p| p.id == peer as PlayerId)?;
        // a dungeon floor: only the enemies in the player's room (their game has only that room)
        let room = if self.is_floor() { Some(*self.rooms.get(&peer)? as i32) } else { None };
        let mut list: Vec<(f32, EnemyEntry)> = self
            .zone
            .enemies
            .iter()
            .filter(|e| room.is_none_or(|r| self.room_at(e.pos).map(|x| x as i32) == Some(r)))
            .map(|e| {
                // in the copy of the field nearest where their game has them
                let pos = self.for_game(peer, e.pos);
                let entry = EnemyEntry {
                    id: wire_id(e.id),
                    kind: e.kind as i16,
                    anim: e.anim(),
                    // (1: just drained, held)
                    dead: if e.dead == 1 { 1 } else if e.alive() { 0 } else { 2 },
                    hp: e.hp.clamp(0, i16::MAX as i32) as i16,
                    max_hp: e.max_hp.min(i16::MAX as i32) as i16,
                    pp: e.pp as i16,
                    pp_count: e.pp_count as i16,
                    pos,
                    dir: e.dirc,
                    conditions: e.cond_bits(),
                };
                (self.wrapped_dist(e.pos, me.pos), entry)
            })
            .filter(|(d, _)| *d <= SNAPSHOT_REACH)
            .collect();
        list.sort_by(|a, b| a.0.total_cmp(&b.0));
        let entries: Vec<EnemyEntry> = list.into_iter().map(|(_, e)| e).collect();
        // a dungeon floor: about the player's room (6c sends only that room's enemies)
        let block = if self.is_floor() { *self.rooms.get(&peer)? } else { self.place.block };
        Some(proto::enemies(self.place.zone, self.place.floor, block, seq, &entries))
    }
}

/// An angle in -pi..pi.
fn imoq_world_wrap(a: f32) -> f32 {
    let mut a = a % std::f32::consts::TAU;
    if a > std::f32::consts::PI {
        a -= std::f32::consts::TAU;
    }
    if a < -std::f32::consts::PI {
        a += std::f32::consts::TAU;
    }
    a
}
