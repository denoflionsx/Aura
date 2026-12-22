//! The game's application messages (channel 1), as docs/wire-protocol.md lays them out: the ones
//! this server reads or writes. Little-endian, packed.

use imoq_net::Peer;
pub const APP_CHANNEL: u8 = 1;

pub const K_INFO: u8 = 1;
/// Chat to everyone (the server's: its console's `say`), and a private line (`kick`'s reason).
pub const K_CHAT: u8 = 3;
pub const K_TELL: u8 = 41;
/// A line to the party, sent to each member.
pub const K_PARTY_CHAT: u8 = 42;
/// A trade's steps between two players (net_trade.cpp): the server only follows the offer and its answer.
pub const K_TRADE: u8 = 16;
pub const TRADE_OFFER: u8 = 3;
pub const TRADE_ANSWER: u8 = 4;
pub const TRADE_DONE: u8 = 1;
/// kMail (17): one mail (`[17, face u8, title str8, from str8, body_len u16, body]`).
pub const K_MAIL: u8 = 17;
/// Protocol 4 (wire-protocol.md 7.7): a chat line from someone not in view, a tell and a mail
/// by lasting player id.
pub const K_SAID: u8 = 50;
pub const K_TELL_TO: u8 = 51;
pub const K_MAIL_TO: u8 = 53;
/// Town channels: S → C the town's channels and the server's total; C → S a channel wanted.
pub const K_CHANNELS: u8 = 52;
/// The name a player goes by on this server (unique: `NAME#2` when another account has theirs).
pub const K_NAMED: u8 = 54;
/// Character slots (wire-protocol.md 7.12): the account's characters, a choice on their screen,
/// and the code that links another device.
pub const K_SLOTS: u8 = 55;
pub const K_SLOT_DO: u8 = 56;
pub const K_LINK_CODE: u8 = 57;
/// Staff (roles.rs, moves.rs): the sender's role as the server has it (S → C, from the player it's
/// about; from the server itself: the receiver's own), and a place the receiver's game is to go to.
pub const K_STAFF: u8 = 58;
pub const K_MOVE: u8 = 59;
/// kAi (60, a game to its field's server): its AI party members (`AiMember`), 0-2 of them; and
/// `T_ON_AI` + t back, an enemy's affect t on one of them (p2: its party slot).
pub const K_AI: u8 = 60;
/// The bytes of each kAi member.
pub const AI_MEMBER_SIZE: usize = 68;
pub const SLOT_PICK: u8 = 0;
pub const SLOT_DELETE: u8 = 1;
pub const SLOT_CODE: u8 = 2;
pub const SLOT_LINK: u8 = 3;
pub const SLOT_LIST: u8 = 4;
pub const K_STATE: u8 = 2;
/// An invitation to a party, between two games (only its type is read here).
pub const K_INVITE: u8 = 4;
/// A party as its leader tells each member (relayed: the server reads it for dungeon instances),
/// and a player leaving one.
pub const K_PARTY: u8 = 6;
pub const K_LEAVE: u8 = 7;
pub const K_ENEMIES: u8 = 10;
pub const K_CIRCLE: u8 = 11;
pub const K_AFFECT: u8 = 12;
pub const K_DROP: u8 = 13;
pub const K_LOOT: u8 = 14;
pub const K_BBS: u8 = 18;
pub const K_HP: u8 = 22;
pub const K_HP_DELTA: u8 = 23;
pub const K_COND_UP: u8 = 24;
pub const K_COND: u8 = 25;
pub const K_SERVER: u8 = 20;
/// A player's items as their game has them (with what Kite wears: mmo-server 5e), and the server
/// taking some back.
pub const K_TALK: u8 = 31;
pub const K_CLASS: u8 = 61;
/// kExchange: a script's exchange (`player:exchange`): `[63, ticket u16, taken u8, given u8,
/// (category u8, id u16, n u8)...]`; their game's answer `[63, ticket u16, result u8 (0 done, 1 they
/// don't carry it, 2 no room in the bag, 3 busy), slots short u8]`. (62 is the Archipelago branch's.)
pub const K_EXCHANGE: u8 = 63;
/// kRandomizer (randomizer.rs; 62 is another branch's): the server to the player's game: [64, 0,
/// on u8] report from now on, or no more; [64, 1, number u16, program str8, world str8, seed str8,
/// slot str8, abilities u8] ask the player whether their save is bound to that, and what it starts
/// with (1: the Data Drain); [64, 2, ...] a gift (`randomizer_gift`); [64, 3, colour u32, text str16]
/// a line to show (colour 0: none, else 1 << 24 | RGB). Their game: [64, 0, ...] what
/// `parse_randomizer_report` reads; [64, 1, number u16, answer u8] 0 no, 1 yes (and it's done), 2
/// asking already; [64, 2, first u16, all u16, kills u8...] kills by monster number, from `first`;
/// [64, 3, save u32, gift u32, why u8] a gift has no room yet: 1 in the storage, 2 in the bag.
pub const K_RANDOMIZER: u8 = 64;
pub const RANDOMIZER_ON: u8 = 0;
pub const RANDOMIZER_ASK: u8 = 1;
pub const RANDOMIZER_REPORT: u8 = 0;
pub const RANDOMIZER_ANSWER: u8 = 1;
pub const RANDOMIZER_KILLS: u8 = 2;
pub const RANDOMIZER_GIFT: u8 = 2;
pub const RANDOMIZER_LINE: u8 = 3;
pub const RANDOMIZER_WAITING: u8 = 3;
/// ... the rules to the game (`randomizer_rules`); from it, [64, 4, save u32, item u16, count u8]: a key
/// item it tops up by the rules' `keep`.
pub const RANDOMIZER_RULES: u8 = 4;
pub const RANDOMIZER_KEPT: u8 = 4;
/// ... the stock to the game (`randomizer_stock`); from it, [64, 5, first u16, all u16, each: traded u8,
/// id str8]: the entries the save has bought (0) and traded for (1), from number `first` of `all`.
pub const RANDOMIZER_STOCK: u8 = 5;
pub const RANDOMIZER_TAKEN: u8 = 5;
/// ... the members a save starts with (`randomizer_members`), ahead of the question that has them.
pub const RANDOMIZER_MEMBERS: u8 = 6;
/// Whom the player blocked (safety.rs).
pub const K_BLOCKED: u8 = 65;
pub const K_DIALOG_ANSWER: u8 = 33;
pub const K_INVENTORY: u8 = 34;
pub const K_GIVE_ITEM: u8 = 35;
pub const K_TAKE_ITEM: u8 = 36;
pub const K_SERVE: u8 = 21;
pub const K_ACCOUNT: u8 = 38;
pub const K_CHARACTER: u8 = 39;
pub const K_CHARACTER_UP: u8 = 40;
/// mmo-server only: a player's field's loaded enemy kinds (port/net/online.cpp).
pub const K_FIELD_KINDS: u8 = 43;
/// mmo-server only: a player's SP as the server keeps it, and changes their game made.
pub const K_SP: u8 = 44;
pub const K_SP_DELTA: u8 = 45;
/// kSpDelta kinds: a skill's cost (with the skill), an item's gain, another gain, a loss, a skill
/// an item cast (a scroll: nothing paid, the skill allowed), SP a skill or condition gave (a
/// drain, SP regeneration).
pub const SP_SPEND: u8 = 0;
pub const SP_ITEM: u8 = 1;
#[cfg_attr(not(test), allow(dead_code))]
pub const SP_OTHER: u8 = 2;
#[cfg_attr(not(test), allow(dead_code))]
pub const SP_LOSS: u8 = 3;
pub const SP_SCROLL: u8 = 4;
pub const SP_GIVEN: u8 = 5;

pub const SERVER_KEEPS: u8 = 4;
/// mmo-server 7d: the server runs every player's story; their games follow it.
pub const SERVER_STORY: u8 = 8;

/// The account behind a player's key has character slots: kAccount is answered with kSlots.
pub const SERVER_SLOTS: u8 = 16;
/// A new character must be a New Game's (`--fresh-characters`): their game says so beforehand.
pub const SERVER_FRESH: u8 = 32;
/// Players keep their own saves, and their games show them: their stories run here from those.
pub const SERVER_SHOW: u8 = 64;

/// A party's note (kind, then its record): the story's are the server's to its players (7d).
pub const K_MEMBER: u8 = 19;
/// An action the story owner's game tried (`CheckOperate`): to the server running its story.
pub const K_OPERATE: u8 = 29;
/// mmo-server 7d, a player to the server: what their game sees that the story's conditions read
/// (a section), a step it has played, and a story change it made outside events.
pub const K_STORY_FACTS: u8 = 46;
pub const K_STORY_DONE: u8 = 47;
pub const K_STORY_INPUT: u8 = 48;
/// The owner's Archipelago room and a player's slot in it, both ways (slots.rs).
pub const K_ROOM: u8 = 62;
/// The server to a player: it runs their story from now (1: their game follows it), or not (0).
pub const K_STORY_ON: u8 = 49;
/// kMember kinds the story uses (net_story.cpp): a step to play, an answer, a load phase passed.
pub const NOTE_STEP: u8 = 8;
pub const NOTE_ANSWER: u8 = 9;
pub const NOTE_PHASE: u8 = 10;
/// The story waits for the party to reach the owner's boss stage (the members' games follow its
/// event point seconds behind): the games hold their loads while these come (one short: how many
/// are still on their way).
pub const NOTE_WAIT: u8 = 18;
/// kStoryFacts sections.
pub const FACTS_CORE: u8 = 0;
pub const FACTS_POINTS: u8 = 1;
pub const FACTS_MARKERS: u8 = 2;
pub const FACTS_BAG: u8 = 3;
pub const FACTS_ENEMIES: u8 = 4;
pub const FACTS_GIMMICKS: u8 = 5;
/// kStoryInput kinds: a BBS post's state, a mail's, a news item's.
pub const INPUT_BBS: u8 = 0;
pub const INPUT_MAIL: u8 = 1;
pub const INPUT_NEWS: u8 = 2;
/// ... and whether their game holds their party's leader's story in place of theirs (value 1 or 0).
pub const INPUT_BORROW: u8 = 3;
/// ... on to the next volume after a clear (the value: the volumes cleared)
pub const INPUT_NEXT_VOLUME: u8 = 4;

/// kAffect types.
pub const T_HIT: i32 = 1;
pub const T_SHOW_ONLY: i32 = 1000;
/// In a shown number's p1: its low byte is the player who hit, as their id in the receiver's game
/// (0xFE: one it doesn't see).
pub const SHOWN_BY: i32 = 0x100;
/// Where a kAffect's p1 is in its bytes: its low byte holds a player's id for `Out::Naming`.
pub const AFFECT_P1: usize = 7;
pub const T_KILLED: i32 = 2000;
/// A player's Data Drain on an enemy.
pub const T_DRAIN: i32 = 13;
/// A hold (type 5)'s p1 when a scene plays in the holder's game (net_enemies.cpp: the event's
/// hold, evmng.cpp ccThEvHold): the enemy stays still, as the game's thinks keep a held one in a
/// puppet show (Enemy::hold).
pub const HOLD_SCENE: i32 = 1;
/// Protection a player's hit wore (their game's count: the server wears its own).
pub const T_PROTECT: i32 = 3000;
/// The story's boss (net_enemies.cpp, milestone 6d): its HP, most HP and 1 while it's there;
/// where it is.
pub const T_BOSS_STATE: i32 = 6000;
/// + t: an enemy's affect t on the player's AI party member in party slot p2 (kAi).
pub const T_ON_AI: i32 = 7000;
pub const T_BOSS_POS: i32 = 6001;
/// 7f: its new action (`p0` the action, `p1` 1 with its animation), its Data Drain on the
/// player told (their game plays the scene), a skill it casts (`p0` the skill, `p1` the player
/// it's on, -1 itself) and its facing (`p0` the angle in 1/10430 radians).
pub const T_BOSS_ACT: i32 = 6002;
pub const T_BOSS_DRAIN: i32 = 6003;
pub const T_BOSS_SKILL: i32 = 6004;
pub const T_BOSS_FACE: i32 = 6005;
/// 7f: its protection gauge and count (the copy's Data Drain menu offers the drain by it).
pub const T_BOSS_GAUGE: i32 = 6006;
/// 7f: what a copy is to show of the server boss's decision (`p0` the kind, `p1` its value:
/// imoq_world::boss::hint). T_BOSS_DRAIN's `p0` is the scene's stream (0: Skeith's, 20).
pub const T_BOSS_HINT: i32 = 6007;
/// 7f: Magus's leaf `p0` took order `p1` (imoq_world::boss::leaf_order: drop 24, count again 25,
/// burst 26, gone 27, wither 28) or was broken (14). Hits on leaf n come as kAffect on boss id
/// + 1 + n.
pub const T_BOSS_LEAF: i32 = 6008;
/// Where the boss's part is (its number `WIRE_ID + 1 + n`): x, y, z (Corbenik's Seekers).
pub const T_BOSS_PART: i32 = 6009;

/// kLoot kinds: a player opened a box; an offer; a player's choice; the result; who chose what.
pub const LOOT_OPENED: u8 = 1;
pub const LOOT_OFFER: u8 = 2;
pub const LOOT_CHOICE: u8 = 3;
pub const LOOT_RESULT: u8 = 4;
pub const LOOT_PICKS: u8 = 5;
/// kLoot 6, server → player: a dungeon floor's box opened, or its statue used, here (`item`: 0 a
/// box, 1 the statue); their game's copy opens, no roll.
pub const LOOT_GONE: u8 = 6;
/// kLoot 7, player → server: they used a dungeon's statue at `pos`, and its items their game gave.
pub const LOOT_STATUE: u8 = 7;
/// kLoot 8, player → server: breaking the barrel (pot, body, egg) at `pos` gave them `item`
/// (`ItemObjMenu`'s 1 in 3).
pub const LOOT_BROKE: u8 = 8;
/// kLoot 9, player → server: they used a dungeon's Zeit Statue at `pos`, `item` frames after
/// leaving town (`gameCnt[2]`), and the prizes their game gave (`TimeIdolMenu`).
pub const LOOT_TIME: u8 = 9;
/// kLoot 10, player → server: Grunty food on the field at `pos` gave them `item` (`FoodMenu`: key
/// item 0x1A-0x29 by the food's kind).
pub const LOOT_FOOD: u8 = 10;
/// kLoot 11, player → server: the Spring of Myst at `pos` took `thrown` and gave `item`
/// (`FountainMenu`: the same kind of equipment, another rank).
pub const LOOT_SPRING: u8 = 11;
/// A roll's choices: 1 need, 2 greed, 3 pass.
pub const LOOT_PASS: u8 = 3;

/// kCharacter replies and kCharacterUp kinds.
pub const CHAR_NEW: u8 = 0;
pub const CHAR_KEPT: u8 = 1;
pub const CHAR_SAVED: u8 = 2;
pub const CHAR_REFUSED: u8 = 3;
pub const UP_FIRST: u8 = 0;
pub const UP_SAVE: u8 = 1;
/// A save the game sends by itself as what the character has changes.
pub const UP_AUTO: u8 = 2;
/// Their own save, shown to a server that keeps none (`SERVER_SHOW`), for their story to run there.
pub const UP_SHOW: u8 = 3;
/// A save: Infection's file (0x8530 bytes) plus the port's extensions, in parts of 1000.
pub const CHAR_PART: usize = 1000;
pub const CHAR_FILE_MIN: usize = 0x8530;
pub const CHAR_FILE_MAX: usize = 0x8530 + 0x854 + 0x8000;

/// Most enemies one snapshot carries (the client's kMaxNetEnemies).
pub const MAX_SNAPSHOT: usize = 29;

fn i16_at(d: &[u8], o: usize) -> i32 {
    i16::from_le_bytes([d[o], d[o + 1]]) as i32
}
fn i32_at(d: &[u8], o: usize) -> i32 {
    i32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]])
}
fn u32_at(d: &[u8], o: usize) -> u32 {
    u32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]])
}
/// The game's facing (`dirc[2]`, ccGetDirc: atan2 + pi/2, in -pi..pi) from the server's yaw (0
/// along +x, as imoq_world has it), and back.
#[cfg_attr(not(test), allow(dead_code))] // (enemies keep the game's own angle now)
pub fn game_dir(yaw: f32) -> f32 {
    let mut d = yaw + std::f32::consts::FRAC_PI_2;
    if d > std::f32::consts::PI {
        d -= std::f32::consts::TAU;
    }
    if d < -std::f32::consts::PI {
        d += std::f32::consts::TAU;
    }
    d
}

pub fn server_yaw(dir: f32) -> f32 {
    let mut y = dir - std::f32::consts::FRAC_PI_2;
    if y < -std::f32::consts::PI {
        y += std::f32::consts::TAU;
    }
    y
}

fn f32_at(d: &[u8], o: usize) -> f32 {
    f32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]])
}

/// Reads a record front to back; `None` once it runs short.
struct Reader<'a> {
    d: &'a [u8],
    at: usize,
}

impl Reader<'_> {
    fn take(&mut self, n: usize) -> Option<&[u8]> {
        let b = self.d.get(self.at..self.at + n)?;
        self.at += n;
        Some(b)
    }
    fn i8(&mut self) -> Option<i32> {
        Some(self.take(1)?[0] as i8 as i32)
    }
    fn u8(&mut self) -> Option<usize> {
        Some(self.take(1)?[0] as usize)
    }
    fn i16(&mut self) -> Option<i32> {
        let b = self.take(2)?;
        Some(i16::from_le_bytes([b[0], b[1]]) as i32)
    }
    fn i32(&mut self) -> Option<i32> {
        let b = self.take(4)?;
        Some(i32::from_le_bytes([b[0], b[1], b[2], b[3]]))
    }
    fn f32(&mut self) -> Option<f32> {
        let b = self.take(4)?;
        Some(f32::from_le_bytes([b[0], b[1], b[2], b[3]]))
    }
}

/// kStoryFacts (46): [46, section, ...], into the facts the server keeps for that player; the
/// section, if it read whole. Sections (all little-endian):
/// - 0 core: status i8, area i8, town i8, field i16, dungeon i8, floor i8, block i8, server i8,
///   phase i8, the gate's words 3 i16, operations forbidden i32, the last answer (msg i16,
///   select i16), Kite in the player's space 3 f32, party size i8, each cast member's place in the
///   party 21 i8, party slots 1-2 (id i16, cast i16), the zone's cast 5 i16, circles i8, the boss
///   (entry i16, -1 none; down u8), an active object i8, the open menu i8, the pad i32, the volume
///   i8, parody u8, friendship 21 i16.
/// - 1 event points: n u8, then n of (number i16, floor i16, block i16).
/// - 2 markers: n u8, then n of (number i16, x, y, z f32).
/// - 3 Kite's bag: 40 of (category u8, id i16, count i16).
/// - 4 enemies: n u8, then n of (type bits i32, id i16).
/// - 5 gimmicks: n u8, then n of (type bits i32, id i16, objFlag i8, cmndFlag i8).
pub fn parse_story_facts(d: &[u8], f: &mut imoq_world::story::Facts) -> Option<u8> {
    let mut r = Reader { d, at: 2 };
    let section = *d.get(1)?;
    match section {
        FACTS_CORE => {
            let mut n = imoq_world::story::Facts { points: std::mem::take(&mut f.points), markers: std::mem::take(&mut f.markers), bag: std::mem::take(&mut f.bag), enemies: std::mem::take(&mut f.enemies), gimmicks: std::mem::take(&mut f.gimmicks), ..Default::default() };
            n.status = r.i8()?;
            n.area = r.i8()?;
            n.town = r.i8()?;
            n.field = r.i16()?;
            n.dungeon = r.i8()?;
            n.floor = r.i8()?;
            n.block = r.i8()?;
            n.server = r.i8()?;
            n.phase = r.i8()?;
            n.words = [r.i16()?, r.i16()?, r.i16()?];
            n.operate = r.i32()?;
            n.operate_set = -1;
            n.msg = (r.i16()?, r.i16()?);
            n.kite = [r.f32()?, r.f32()?, r.f32()?];
            n.party = r.i8()?;
            n.places = (0..21).map(|_| r.i8()).collect::<Option<_>>()?;
            n.slots = (0..2).map(|_| Some((r.i16()?, r.i16()?))).collect::<Option<_>>()?;
            n.cast = (0..5).map(|_| r.i16()).collect::<Option<_>>()?;
            n.circles = r.i8()?;
            let (boss, down) = (r.i16()?, r.u8()?);
            n.boss = (boss >= 0).then_some((boss, down != 0));
            n.active = r.i8()?;
            n.menu = r.i8()?;
            n.pad = r.i32()?;
            n.volume = r.i8()?;
            n.parody = r.u8()? != 0;
            n.friendship = (0..21).map(|_| r.i16()).collect::<Option<_>>()?;
            n.unlisted = r.u8() == Some(0); // (7e2: older games don't say; listed)
            n.scene = r.u8().map_or(-1, |b| b as i32);
            *f = n;
        }
        FACTS_POINTS => {
            let k = r.u8()?;
            f.points = (0..k).map(|_| Some((r.i16()?, r.i16()?, r.i16()?))).collect::<Option<_>>()?;
        }
        FACTS_MARKERS => {
            let k = r.u8()?;
            f.markers = (0..k).map(|_| Some((r.i16()?, [r.f32()?, r.f32()?, r.f32()?]))).collect::<Option<_>>()?;
        }
        FACTS_BAG => {
            f.bag = (0..40).map(|_| Some((r.u8()? as i32, r.i16()?, r.i16()?))).collect::<Option<_>>()?;
        }
        FACTS_ENEMIES => {
            let k = r.u8()?;
            f.enemies = (0..k).map(|_| Some((r.i32()?, r.i16()?))).collect::<Option<_>>()?;
        }
        FACTS_GIMMICKS => {
            let k = r.u8()?;
            f.gimmicks = (0..k).map(|_| Some((r.i32()?, r.i16()?, r.i8()?, r.i8()?))).collect::<Option<_>>()?;
        }
        _ => return None,
    }
    Some(section)
}

/// kStoryDone (47): [47, group i16, step i16, played u8].
pub fn parse_story_done(d: &[u8]) -> Option<(i32, usize, bool)> {
    let mut r = Reader { d, at: 1 };
    let (grp, ev, played) = (r.i16()?, r.i16()?, r.u8()?);
    (ev >= 0).then_some((grp, ev as usize, played != 0))
}

/// kStoryInput (48): [48, kind u8 (INPUT_*), a i16, b i16, value i8]: a BBS post (thread a, post
/// b), a mail (number a) or a news item (number a) set to value by the player's game.
pub fn parse_story_input(d: &[u8]) -> Option<(u8, i32, i32, i32)> {
    let mut r = Reader { d, at: 1 };
    Some((r.u8()? as u8, r.i16()?, r.i16()?, r.i8()?))
}

/// kOperate (29): [29, num i8, the target's type bits i32, its story id i16 (-1 none), where it
/// stands 3 f32].
pub fn parse_operate(d: &[u8]) -> Option<(i32, i32, i32)> {
    let mut r = Reader { d, at: 1 };
    let (num, t, code) = (r.i8()?, r.i32()?, r.i16()?);
    Some((num, t, code))
}

/// A kMember note: [19, kind, shorts...].
pub fn member_note(kind: u8, shorts: &[i32]) -> Vec<u8> {
    let mut m = vec![K_MEMBER, kind];
    for &v in shorts {
        m.extend_from_slice(&(v as i16).to_le_bytes());
    }
    m
}

/// A place in The World (wire-protocol 4.1): area 0 town, 1 field, 2 dungeon.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Place {
    pub area: i8,
    pub zone: i32,
    pub floor: i8,
    pub block: i8,
    pub story: i8,
}

/// kState (44 bytes).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct State {
    pub area: i8,
    pub town: i8,
    pub zone: i32,
    pub floor: i8,
    pub block: i8,
    pub hp: i32,
    pub sp: i32,
    pub time_ms: u32,
    pub pos: [f32; 3],
    pub yaw: f32,
    /// The game's server (Δ, Θ: `game->server`), which takes part in laying a field out.
    pub server: i8,
    pub story: i8,
}

impl State {
    pub fn parse(d: &[u8]) -> Option<State> {
        if d.len() != 44 || d[0] != K_STATE {
            return None;
        }
        Some(State {
            area: d[2] as i8,
            town: d[3] as i8,
            zone: i32_at(d, 4),
            floor: d[8] as i8,
            block: d[9] as i8,
            hp: i16_at(d, 10),
            sp: i16_at(d, 12),
            time_ms: u32_at(d, 14),
            pos: [f32_at(d, 18), f32_at(d, 22), f32_at(d, 26)],
            yaw: server_yaw(f32_at(d, 38)),
            server: d[42] as i8,
            story: d[43] as i8,
        })
    }

    pub fn place(&self) -> Place {
        Place { area: self.area, zone: self.zone, floor: self.floor, block: self.block, story: self.story }
    }
}

/// One of a player's AI party members, as their game reports it (kAi).
#[derive(Clone, Debug, PartialEq)]
pub struct AiMember {
    /// Its party slot (1 or 2).
    pub slot: u8,
    pub job: i32,
    pub weapon: i32,
    pub level: i32,
    pub hp: i32,
    pub max_hp: i32,
    pub sp: i32,
    /// battleAbility 8, attribute 6, tolerance 2 (as kInfo's).
    pub elm: [i32; 16],
    /// head, body, arm, leg.
    pub equip: [i32; 4],
    pub pos: [f32; 3],
    pub yaw: f32,
}

/// kAi: [60, n, n members of `AI_MEMBER_SIZE`]: slot 1, job 1, weapon 2, level 2, HP 2, most HP 2,
/// SP 2, elm 16 x 2, equip 4 x 2, position 3 x 4, the way it faces 4 (`dirc[2]`).
pub fn parse_ai(d: &[u8]) -> Option<Vec<AiMember>> {
    if d.len() < 2 || d[0] != K_AI || d[1] > 2 || d.len() != 2 + d[1] as usize * AI_MEMBER_SIZE {
        return None;
    }
    let mut out = Vec::new();
    for k in 0..d[1] as usize {
        let o = 2 + k * AI_MEMBER_SIZE;
        let slot = d[o];
        if !(1..=2).contains(&slot) || out.iter().any(|m: &AiMember| m.slot == slot) {
            return None;
        }
        let mut elm = [0; 16];
        for (j, v) in elm.iter_mut().enumerate() {
            *v = i16_at(d, o + 12 + 2 * j);
        }
        let mut equip = [0; 4];
        for (j, v) in equip.iter_mut().enumerate() {
            *v = i16_at(d, o + 44 + 2 * j);
        }
        let pos = [f32_at(d, o + 52), f32_at(d, o + 56), f32_at(d, o + 60)];
        if pos.iter().any(|v| !v.is_finite()) {
            return None;
        }
        out.push(AiMember {
            slot,
            job: d[o + 1] as i8 as i32,
            weapon: i16_at(d, o + 2),
            level: i16_at(d, o + 4),
            hp: i16_at(d, o + 6),
            max_hp: i16_at(d, o + 8),
            sp: i16_at(d, o + 10),
            elm,
            equip,
            pos,
            yaw: server_yaw(f32_at(d, o + 64)),
        });
    }
    Some(out)
}

/// kInfo (95 bytes): a player's look and record.
#[derive(Clone, Debug, PartialEq)]
pub struct Info {
    pub job: i32,
    pub weapon: i32,
    pub level: i32,
    pub max_hp: i32,
    pub max_sp: i32,
    pub name: String,
    /// battleAbility 8, attribute 6, tolerance 2.
    pub elm: [i32; 16],
    /// head, body, arm, leg.
    pub equip: [i32; 4],
}

impl Info {
    pub fn parse(d: &[u8]) -> Option<Info> {
        if d.len() != 95 || d[0] != K_INFO {
            return None;
        }
        let name = d[31..54].iter().take_while(|&&c| c != 0).filter(|c| c.is_ascii_graphic() || **c == b' ').map(|&c| c as char).collect();
        let mut elm = [0; 16];
        for (k, v) in elm.iter_mut().enumerate() {
            *v = i16_at(d, 55 + 2 * k);
        }
        let mut equip = [0; 4];
        for (k, v) in equip.iter_mut().enumerate() {
            *v = i16_at(d, 87 + 2 * k);
        }
        Some(Info { job: d[22] as i8 as i32, weapon: i16_at(d, 23), level: i16_at(d, 25), max_hp: i16_at(d, 27), max_sp: i16_at(d, 29), name, elm, equip })
    }
}

/// kChannels' reasons: sent periodically or as asked; the channel asked for is full; kept with
/// the party (a member can't move alone; a party arriving shares); kept as the wish for the next
/// town (not in one).
pub const CH_OK: u8 = 0;
pub const CH_FULL: u8 = 1;
pub const CH_PARTY: u8 = 2;
pub const CH_KEPT: u8 = 3;
/// A listing of another town's channels (asked for at the gate), not the player's own.
pub const CH_LISTING: u8 = 4;

/// kChannels (52), server to player: [52, town i8, channel u8, count u8, players u16 × count,
/// total u16, cap u16, why u8] (town -1, channel 0, count 0 outside towns).
pub fn channels(town: i8, channel: u8, counts: &[usize], total: usize, cap: usize, why: u8) -> Vec<u8> {
    let counts = &counts[..counts.len().min(255)];
    let mut m = vec![K_CHANNELS, town as u8, channel, counts.len() as u8];
    for &n in counts {
        m.extend_from_slice(&(n.min(u16::MAX as usize) as u16).to_le_bytes());
    }
    m.extend_from_slice(&(total.min(u16::MAX as usize) as u16).to_le_bytes());
    m.extend_from_slice(&(cap.min(u16::MAX as usize) as u16).to_le_bytes());
    m.push(why);
    m
}

/// The longest name kInfo holds (its 24 bytes end with a 0).
pub const NAME_MAX: usize = 23;

/// `name` (n 1), or `name#n` cut to fit kInfo.
pub fn tagged_name(name: &str, n: u32) -> String {
    let name: String = name.chars().take(NAME_MAX).collect();
    if n <= 1 {
        return name;
    }
    let tag = format!("#{n}");
    format!("{}{tag}", name.chars().take(NAME_MAX - tag.len()).collect::<String>().trim_end())
}

/// A kInfo with its name replaced.
pub fn info_named(d: &[u8], name: &str) -> Vec<u8> {
    let mut m = d.to_vec();
    if m.len() == 95 {
        m[31..55].fill(0);
        let b = name.as_bytes();
        m[31..31 + b.len().min(NAME_MAX)].copy_from_slice(&b[..b.len().min(NAME_MAX)]);
    }
    m
}

/// kAffect (11 bytes).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Affect {
    pub id: u16,
    pub t: i32,
    pub p: [i32; 3],
}

impl Affect {
    pub fn parse(d: &[u8]) -> Option<Affect> {
        if d.len() != 11 || d[0] != K_AFFECT {
            return None;
        }
        Some(Affect { id: u16::from_le_bytes([d[1], d[2]]), t: i16_at(d, 3), p: [i16_at(d, 5), i16_at(d, 7), i16_at(d, 9)] })
    }

    /// Every value is cut to 16 bits, as the game sends them.
    pub fn encode(&self) -> Vec<u8> {
        let mut m = vec![K_AFFECT];
        m.extend_from_slice(&self.id.to_le_bytes());
        for v in [self.t, self.p[0], self.p[1], self.p[2]] {
            m.extend_from_slice(&(v as i16).to_le_bytes());
        }
        m
    }
}

/// kHp: the HP the server keeps for this player (it takes over their HP: wire-protocol 4.6).
pub fn hp(hp: i32, max_hp: i32) -> Vec<u8> {
    let mut m = vec![K_HP];
    m.extend_from_slice(&(hp.clamp(0, i16::MAX as i32) as i16).to_le_bytes());
    m.extend_from_slice(&(max_hp.clamp(0, i16::MAX as i32) as i16).to_le_bytes());
    m
}

/// kSp: `[44, sp i16, maxsp i16]`.
pub fn sp(sp: i32, max_sp: i32) -> Vec<u8> {
    let mut m = vec![K_SP];
    m.extend_from_slice(&(sp.clamp(0, i16::MAX as i32) as i16).to_le_bytes());
    m.extend_from_slice(&(max_sp.clamp(0, i16::MAX as i32) as i16).to_le_bytes());
    m
}

/// kInventory: `[34, n u8, (category u8, id u16, count u8)×n]`.
pub fn parse_inventory(d: &[u8]) -> Option<Vec<((u8, u16), u8)>> {
    if d.len() < 2 || d[0] != K_INVENTORY || d.len() != 2 + d[1] as usize * 4 {
        return None;
    }
    Some((0..d[1] as usize).map(|i| { let o = 2 + i * 4; ((d[o], u16::from_le_bytes([d[o + 1], d[o + 2]])), d[o + 3]) }).collect())
}

/// kTakeItem: `[36, category u8, id u16, count u8]`: their game hands that many over.
pub fn take_item(item: (u8, u16), count: u8) -> Vec<u8> {
    let id = item.1.to_le_bytes();
    vec![K_TAKE_ITEM, item.0, id[0], id[1], count]
}

/// kSpDelta: `[45, amount i16, kind u8, skill i16]` (amount, kind, skill).
pub fn parse_sp_delta(d: &[u8]) -> Option<(i32, u8, i32)> {
    (d.len() == 6 && d[0] == K_SP_DELTA).then(|| (i16_at(d, 1), d[3], i16_at(d, 4)))
}

/// kHpDelta: a change to the player's HP their game made (amount, kind: 0 loss, 1 heal, 2 revive,
/// 3 other).
pub fn parse_hp_delta(d: &[u8]) -> Option<(i32, u8)> {
    (d.len() == 4 && d[0] == K_HP_DELTA).then(|| (i16_at(d, 1), d[3]))
}

/// kCondUp: a player's conditions as their game has them, with what changed them lately
/// (claims: 1 a cure, 2 a condition skill).
pub fn parse_cond_up(d: &[u8]) -> Option<(u8, imoq_world::cond::Note)> {
    (d.len() == 2 + imoq_world::cond::NOTE_SIZE && d[0] == K_COND_UP).then(|| imoq_world::cond::Note::parse(&d[2..]).map(|n| (d[1], n))).flatten()
}

/// kCond: their conditions as the server keeps them; their game takes them when they differ.
pub fn cond(n: &imoq_world::cond::Note) -> Vec<u8> {
    let mut m = vec![K_COND];
    m.extend_from_slice(&n.encode());
    m
}

/// kServer: this peer is a dedicated server; with SERVER_KEEPS, its 16-byte id follows.
pub fn server(flags: u8, id: &[u8; 16]) -> Vec<u8> {
    let mut m = vec![K_SERVER, flags];
    if flags & SERVER_KEEPS != 0 {
        m.extend_from_slice(id);
    }
    m
}

/// kServe (10 bytes): the place this server peer runs.
pub fn serve(on: bool, p: &Place) -> Vec<u8> {
    let mut m = vec![K_SERVE, on as u8, p.area as u8];
    m.extend_from_slice(&p.zone.to_le_bytes());
    m.extend_from_slice(&[p.floor as u8, p.block as u8, p.story as u8]);
    m
}

/// One enemy of a kEnemies snapshot (34 bytes).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct EnemyEntry {
    pub id: u16,
    pub kind: i16,
    pub anim: u8,
    pub dead: u8,
    pub hp: i16,
    pub max_hp: i16,
    pub pp: i16,
    pub pp_count: i16,
    pub pos: [f32; 3],
    pub dir: f32,
    pub conditions: u32,
}

/// kEnemies: header (12 bytes) and up to 29 entries.
pub fn enemies(zone: i32, floor: i8, block: i8, seq: u32, list: &[EnemyEntry]) -> Vec<u8> {
    let list = &list[..list.len().min(MAX_SNAPSHOT)];
    let mut m = vec![K_ENEMIES, list.len() as u8, floor as u8, block as u8];
    m.extend_from_slice(&zone.to_le_bytes());
    m.extend_from_slice(&seq.to_le_bytes());
    for e in list {
        m.extend_from_slice(&e.id.to_le_bytes());
        m.extend_from_slice(&e.kind.to_le_bytes());
        m.extend_from_slice(&[e.anim, e.dead]);
        for v in [e.hp, e.max_hp, e.pp, e.pp_count] {
            m.extend_from_slice(&v.to_le_bytes());
        }
        for v in e.pos {
            m.extend_from_slice(&v.to_le_bytes());
        }
        m.extend_from_slice(&e.dir.to_le_bytes());
        m.extend_from_slice(&e.conditions.to_le_bytes());
    }
    m
}

/// kFieldKinds: the place, the field's size (it wraps at its edges), and each kind with the
/// animations it has (bit a: animation a).
#[derive(Clone, Debug, PartialEq)]
pub struct FieldKinds {
    pub zone: i32,
    pub floor: i8,
    pub block: i8,
    pub size: [f32; 2],
    pub kinds: Vec<(i32, u16)>,
    /// What the player's story makes of the layout: the crisis, and `isHacked` (0, 2 or 3).
    pub crisis: bool,
    pub hacked: u8,
    /// In a dungeon: the player's volume (1-4: the room-size odds) and which of the field's
    /// dungeons (`game->dungeon`), which the layout needs (mmo-server 6b).
    pub volume: Option<u8>,
    pub dungeon: Option<u8>,
}

pub fn parse_field_kinds(d: &[u8]) -> Option<FieldKinds> {
    if d.len() < 16 || d[0] != K_FIELD_KINDS {
        return None;
    }
    let n = d[15] as usize;
    if ![16, 17, 19].map(|k| k + 4 * n).contains(&d.len()) {
        return None;
    }
    let story = d.get(16 + 4 * n).copied().unwrap_or(0);
    let (volume, dungeon) = (d.get(17 + 4 * n).copied(), d.get(18 + 4 * n).copied());
    let kinds = (0..n).map(|k| (i16_at(d, 16 + 4 * k), u16::from_le_bytes([d[18 + 4 * k], d[19 + 4 * k]]))).collect();
    let size = [f32_at(d, 7), f32_at(d, 11)].map(|v| if v.is_finite() && v > 0.0 { v } else { 0.0 });
    Some(FieldKinds { zone: i32_at(d, 1), floor: d[5] as i8, block: d[6] as i8, size, kinds, crisis: story & 1 != 0, hacked: story >> 4, volume, dungeon })
}

/// kParty from its leader: the leader and the members (`[6, leader, n, member x n, owner]`).
pub fn parse_party(d: &[u8]) -> Option<(u8, Vec<u8>)> {
    if d.len() < 3 || d[0] != K_PARTY || d.len() < 3 + d[2] as usize {
        return None;
    }
    Some((d[1], d[3..3 + d[2] as usize].to_vec()))
}

/// Where a guest's message names players (the host rewrites these bytes from the
/// sender's ids into each receiver's): kState's story owner (byte 43), kParty's leader, members
/// and owner, and whom a party member's skill or item is on (kMember's action note, net_actions.cpp
/// `ActionNote`: `[19, 1, id i16, type, target, ref i16, ..]`, the target 2 for a player: everyone is
/// 1 to themselves, so unchanged a skill on oneself played on each other player's own Kite, and an
/// Antidote cured them).
pub fn peer_fields(channel: u8, d: &[u8]) -> Vec<usize> {
    if channel != 1 {
        return Vec::new();
    }
    match d.first() {
        Some(&K_STATE) if d.len() >= 44 => vec![43],
        Some(&K_PARTY) if d.len() >= 3 => {
            let n = d[2] as usize;
            (1..2).chain(3..(3 + n + 1).min(d.len())).collect()
        }
        Some(&K_MEMBER) if d.len() >= 8 && d[1] == 1 && d[5] == 2 => vec![6],
        _ => Vec::new(),
    }
}

/// kCircle: a magic circle opened at pos (the clients open their own copy within 200 units).
pub fn circle(pos: [f32; 3]) -> Vec<u8> {
    let mut d = vec![K_CIRCLE];
    for v in pos {
        d.extend_from_slice(&v.to_le_bytes());
    }
    d
}

/// kDrop: an item left in the field (`imoq_drop`: type 1 a gimmick, `id` 0 Treasure or 1 Risky
/// Treasure; entRoot 1 an enemy's, 2 a portal's; `drop` the server's number; `params` the
/// entry's: [1] the item the server rolled for it and [2] a Risky Treasure's trap, -1 where the
/// player's game rolls as it does).
pub fn drop(gimmick: i16, root: i16, num: u16, params: [i32; 4], pos: [f32; 3], dir: f32) -> Vec<u8> {
    let mut d = vec![K_DROP];
    for v in [1i16, gimmick, root, num as i16] {
        d.extend_from_slice(&v.to_le_bytes());
    }
    for v in params {
        d.extend_from_slice(&v.to_le_bytes());
    }
    for v in pos {
        d.extend_from_slice(&v.to_le_bytes());
    }
    d.extend_from_slice(&dir.to_le_bytes());
    d
}

/// A kLoot message from a player: what they sent, by kind.
#[derive(Debug, PartialEq)]
pub enum Loot {
    /// They opened a box at `pos` and their game put `item` (category << 16 | id) in it.
    Opened { item: i32, pos: [f32; 3], name: String },
    /// Breaking a breakable at `pos` gave them `item`.
    Broke { item: i32, pos: [f32; 3] },
    /// Grunty food at `pos` gave them `item`.
    Food { item: i32, pos: [f32; 3] },
    /// The Spring of Myst at `pos` took `thrown` and gave `item`.
    Spring { item: i32, thrown: i32, pos: [f32; 3] },
    /// They used the Zeit Statue at `pos`, `frames` after leaving town; the prizes it gave.
    Time { frames: i32, pos: [f32; 3], items: Vec<i32> },
    /// Their choice in roll `id`.
    Choice { id: u16, choice: u8 },
    /// They used the statue at `pos`, which gave these (category << 16 | id; up to 3).
    Statue { pos: [f32; 3], items: Vec<i32> },
}

/// [64, 0, save u32, place u8, server i8, level i16, class u8, gp i32, infection i16, applied u32,
/// nine counters i32, character str8, world str8, seed str8, slot str8] (the names UTF-8).
pub fn parse_randomizer_report(d: &[u8]) -> Option<crate::randomizer::Report> {
    const NAMES: usize = 21 + 9 * 4;
    if d.len() < NAMES {
        return None;
    }
    let mut at = NAMES;
    let mut name = || {
        let n = *d.get(at)? as usize;
        let text = d.get(at + 1..at + 1 + n)?;
        at += 1 + n;
        Some(String::from_utf8_lossy(text).into_owned())
    };
    Some(crate::randomizer::Report {
        name: name()?,
        bound: [name()?, name()?, name()?],
        save: u32_at(d, 2),
        place: d[6],
        server: d[7] as i8,
        level: i16_at(d, 8) as i16,
        class: d[10],
        gp: i32_at(d, 11),
        infection: i16_at(d, 15) as i16,
        applied: u32_at(d, 17),
        counters: std::array::from_fn(|i| i32_at(d, 21 + i * 4)),
    })
}

/// The first monster's number, how many there are, and the kills of those from it on.
pub fn parse_randomizer_kills(d: &[u8]) -> Option<(usize, usize, &[u8])> {
    let head = d.get(2..6)?;
    let (first, all) = (u16::from_le_bytes([head[0], head[1]]) as usize, u16::from_le_bytes([head[2], head[3]]) as usize);
    let part = &d[6..];
    (all <= 4096 && first + part.len() <= all).then_some((first, all, part))
}

/// `skip`, the story steps done from the start: [group u16, how many u8, each one's bit u8] each.
pub fn randomizer_ask(number: u16, names: &[&str], abilities: u8, skip: &[(i32, Vec<u8>)]) -> Vec<u8> {
    let mut m = vec![K_RANDOMIZER, RANDOMIZER_ASK];
    m.extend_from_slice(&number.to_le_bytes());
    for n in names {
        m.push(n.len() as u8);
        m.extend_from_slice(n.as_bytes());
    }
    m.push(abilities);
    for (group, bits) in skip {
        m.extend_from_slice(&(*group as u16).to_le_bytes());
        m.push(bits.len() as u8);
        m.extend_from_slice(bits);
    }
    m
}

/// [64, 6, the question's number u16, how many u8, each: member id u8, level u8 (0: as it is), head,
/// body, arms, legs and weapon i16 (-1: as it is)].
pub fn randomizer_members(number: u16, members: &[crate::randomizer::Member]) -> Vec<u8> {
    let mut m = vec![K_RANDOMIZER, RANDOMIZER_MEMBERS];
    m.extend_from_slice(&number.to_le_bytes());
    m.push(members.len() as u8);
    for x in members {
        m.extend_from_slice(&[x.id, x.level]);
        x.gear.iter().for_each(|g| m.extend_from_slice(&g.to_le_bytes()));
    }
    m
}

/// [64, 4, save u32, which there are u8 (1 servers, 2 members, 4 areas, 8 Ryu Books, 16 class, 32 mail
/// read), servers u8, books u8, class u8, members u32, counters paused u16, areas' count u16, each
/// u16, key items' count u8, each: id u16, count u8].
pub fn randomizer_rules(save: u32, r: &crate::randomizer::Rules) -> Vec<u8> {
    let has = [r.servers.is_some(), r.members.is_some(), r.areas.is_some(), r.books.is_some(), r.class.is_some(), r.read_mail];
    let mut m = vec![K_RANDOMIZER, RANDOMIZER_RULES];
    m.extend_from_slice(&save.to_le_bytes());
    m.push(has.iter().enumerate().map(|(i, &h)| (h as u8) << i).sum());
    m.extend_from_slice(&[r.servers.unwrap_or(0), r.books.unwrap_or(0), r.class.unwrap_or(0)]);
    m.extend_from_slice(&r.members.unwrap_or(0).to_le_bytes());
    m.extend_from_slice(&r.paused.to_le_bytes());
    let areas = r.areas.as_deref().unwrap_or_default();
    m.extend_from_slice(&(areas.len() as u16).to_le_bytes());
    m.extend(areas.iter().flat_map(|a| a.to_le_bytes()));
    m.push(r.keep.len() as u8);
    for (id, count) in &r.keep {
        m.extend_from_slice(&id.to_le_bytes());
        m.push(*count);
    }
    m
}

/// [64, 5, save u32, from u16, all u16, bytes...] each: the stock's bytes (`randomizer::stock_bytes`)
/// from `from` on, of `all`.
pub fn randomizer_stock(save: u32, bytes: &[u8]) -> Vec<Vec<u8>> {
    const PART: usize = 1000;
    let part = |(i, b): (usize, &[u8])| {
        let mut m = vec![K_RANDOMIZER, RANDOMIZER_STOCK];
        m.extend_from_slice(&save.to_le_bytes());
        m.extend_from_slice(&((i * PART) as u16).to_le_bytes());
        m.extend_from_slice(&(bytes.len() as u16).to_le_bytes());
        m.extend_from_slice(b);
        m
    };
    bytes.chunks(PART).enumerate().map(part).collect()
}

/// The first one's number, how many there are, and those from it on (traded for, not bought; its id).
pub fn parse_randomizer_taken(d: &[u8]) -> Option<(usize, usize, Vec<(bool, String)>)> {
    let head = d.get(2..6)?;
    let (first, all) = (u16::from_le_bytes([head[0], head[1]]) as usize, u16::from_le_bytes([head[2], head[3]]) as usize);
    let (mut at, mut out) = (6, Vec::new());
    while at < d.len() {
        let n = *d.get(at + 1)? as usize;
        out.push((d[at] != 0, String::from_utf8_lossy(d.get(at + 2..at + 2 + n)?).into_owned()));
        at += 2 + n;
    }
    (first + out.len() <= all).then_some((first, all, out))
}

/// [64, 2, save u32, number u32, kind u8, to u8 (1 the bag), category u8, id u16, count i32,
/// colour u32, text str16]: gift `number` for that save (kind: `randomizer::Gives`' order).
pub fn randomizer_gift(save: u32, number: u32, g: &crate::randomizer::Gift) -> Vec<u8> {
    use crate::randomizer::Gives;
    let (kind, bag, category, id, count) = match g.gives {
        Gives::Nothing => (0, false, 0, 0, 0),
        Gives::Item { item, count, bag } => (1, bag, item.0, item.1, count as i32),
        Gives::KeyItem { id, count } => (2, false, 15, id, count as i32),
        Gives::Area(code) => (3, false, 0, code, 1),
        Gives::Infection(by) => (4, false, 0, 0, by),
        Gives::Gp(n) => (5, false, 0, 0, n),
        Gives::DataDrain => (6, false, 0, 0, 1),
    };
    let mut m = vec![K_RANDOMIZER, RANDOMIZER_GIFT];
    m.extend_from_slice(&save.to_le_bytes());
    m.extend_from_slice(&number.to_le_bytes());
    m.extend_from_slice(&[kind, bag as u8, category]);
    m.extend_from_slice(&id.to_le_bytes());
    m.extend_from_slice(&count.to_le_bytes());
    put_line(&mut m, &g.line);
    m
}

pub fn randomizer_line(line: &crate::randomizer::Line) -> Vec<u8> {
    let mut m = vec![K_RANDOMIZER, RANDOMIZER_LINE];
    put_line(&mut m, line);
    m
}

fn put_line(m: &mut Vec<u8>, line: &crate::randomizer::Line) {
    m.extend_from_slice(&line.colour.map_or(0, |c| 1 << 24 | c).to_le_bytes());
    m.extend_from_slice(&(line.text.len() as u16).to_le_bytes());
    m.extend_from_slice(line.text.as_bytes());
}

fn str8(d: &[u8], at: usize) -> String {
    let Some(&n) = d.get(at) else { return String::new() };
    let end = (at + 1 + n as usize).min(d.len());
    d[at + 1..end].iter().map(|&c| if (0x20..0x7F).contains(&c) { c as char } else { '?' }).take(40).collect()
}

pub fn parse_loot(d: &[u8]) -> Option<Loot> {
    if d.len() < 5 || d[0] != K_LOOT {
        return None;
    }
    let id = u16::from_le_bytes([d[2], d[3]]);
    match d[1] {
        LOOT_OPENED if d.len() >= 21 => {
            let f = |o: usize| f32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
            Some(Loot::Opened { item: i32_at(d, 4), pos: [f(8), f(12), f(16)], name: str8(d, 20) })
        }
        LOOT_CHOICE => Some(Loot::Choice { id, choice: d[4] }),
        LOOT_STATUE if d.len() >= 21 => {
            let f = |o: usize| f32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
            let n = (d[20] as usize).min(3);
            (d.len() >= 21 + 4 * n).then(|| Loot::Statue { pos: [f(8), f(12), f(16)], items: (0..n).map(|i| i32_at(d, 21 + 4 * i)).collect() })
        }
        LOOT_BROKE if d.len() >= 20 => {
            let f = |o: usize| f32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
            Some(Loot::Broke { item: i32_at(d, 4), pos: [f(8), f(12), f(16)] })
        }
        LOOT_FOOD if d.len() >= 20 => {
            let f = |o: usize| f32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
            Some(Loot::Food { item: i32_at(d, 4), pos: [f(8), f(12), f(16)] })
        }
        LOOT_SPRING if d.len() >= 24 => {
            let f = |o: usize| f32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
            Some(Loot::Spring { item: i32_at(d, 4), pos: [f(8), f(12), f(16)], thrown: i32_at(d, 20) })
        }
        LOOT_TIME if d.len() >= 21 => {
            let f = |o: usize| f32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
            let n = (d[20] as usize).min(5);
            (d.len() >= 21 + 4 * n).then(|| Loot::Time { frames: i32_at(d, 4), pos: [f(8), f(12), f(16)], items: (0..n).map(|i| i32_at(d, 21 + 4 * i)).collect() })
        }
        _ => None,
    }
}

fn loot_head(kind: u8, id: u16, item: i32) -> Vec<u8> {
    let mut d = vec![K_LOOT, kind];
    d.extend_from_slice(&id.to_le_bytes());
    d.extend_from_slice(&item.to_le_bytes());
    d
}

fn push_str8(d: &mut Vec<u8>, s: &str) {
    let b: Vec<u8> = s.bytes().take(40).collect();
    d.push(b.len() as u8);
    d.extend_from_slice(&b);
}

/// kLoot 2: roll `id` for `item` from the box at `pos`.
pub fn loot_offer(id: u16, item: i32, pos: [f32; 3], name: &str) -> Vec<u8> {
    let mut d = loot_head(LOOT_OFFER, id, item);
    for v in pos {
        d.extend_from_slice(&v.to_le_bytes());
    }
    push_str8(&mut d, name);
    d
}

/// kLoot 6: the box (`what` 0) or statue (1) at `pos` is opened or used already, or a field's
/// portal there is cleared (2) or back (3), or a box was just opened that the receiver isn't asked
/// about, by another party or by them with nobody to roll against (4: their copy opens once,
/// nothing kept).
pub fn loot_gone(what: i32, pos: [f32; 3]) -> Vec<u8> {
    let mut d = loot_head(LOOT_GONE, 0, what);
    for v in pos {
        d.extend_from_slice(&v.to_le_bytes());
    }
    d
}

/// kLoot 5: who rolls and what each has chosen so far (0 not yet). The players' bytes are
/// written per receiver (their ids there): the second value lists where and who.
pub fn loot_picks(id: u16, picks: &[(Peer, u8)]) -> (Vec<u8>, Vec<(usize, Peer)>) {
    let mut d = vec![K_LOOT, LOOT_PICKS];
    d.extend_from_slice(&id.to_le_bytes());
    d.push(picks.len() as u8);
    let mut ids = Vec::new();
    for &(p, c) in picks {
        ids.push((d.len(), p));
        d.extend([0xFE, c]);
    }
    (d, ids)
}

/// kLoot 4: the result (winner None: nobody wanted it), each player's choice and roll; player
/// bytes as `loot_picks`.
pub fn loot_result(id: u16, item: i32, winner: Option<Peer>, rolls: &[(Peer, u8, u8)], name: &str) -> (Vec<u8>, Vec<(usize, Peer)>) {
    let mut d = loot_head(LOOT_RESULT, id, item);
    let mut ids = Vec::new();
    match winner {
        Some(w) => {
            ids.push((d.len(), w));
            d.push(0xFE);
        }
        None => d.push(0xFF),
    }
    d.push(rolls.len() as u8);
    for &(p, c, r) in rolls {
        ids.push((d.len(), p));
        d.extend([0xFE, c, r]);
    }
    push_str8(&mut d, name);
    (d, ids)
}

/// kSaid / kTellTo from the server: `[type, player u32, name str8, text str8]`.
pub fn said(kind: u8, player: u32, name: &str, text: &str) -> Vec<u8> {
    let mut d = vec![kind];
    d.extend_from_slice(&player.to_le_bytes());
    push_str8(&mut d, name);
    let t: Vec<u8> = text.bytes().take(200).collect();
    d.push(t.len() as u8);
    d.extend_from_slice(&t);
    d
}

/// As `said`, with the speaker's role after it (older games read no further than the text).
pub fn said_by(kind: u8, player: u32, name: &str, text: &str, role: u8) -> Vec<u8> {
    let mut d = said(kind, player, name, text);
    if role > 0 {
        d.push(role);
    }
    d
}

/// kMove (59): [59, area i8, town i8, zone i32, floor i8, block i8, the field's dungeon u8, server
/// i8, position 3 f32, 1 to stay in the party u8]: where a player stands, for another's game to go to.
pub fn moved(s: &State, dungeon: u8, keep_party: bool) -> Vec<u8> {
    let mut d = vec![K_MOVE, s.area as u8, s.town as u8];
    d.extend_from_slice(&s.zone.to_le_bytes());
    d.extend_from_slice(&[s.floor as u8, s.block as u8, dungeon, s.server as u8]);
    for v in s.pos {
        d.extend_from_slice(&v.to_le_bytes());
    }
    d.push(keep_party as u8);
    d
}

/// A character's name without a staff tag of its own making (`[GM] Elk`): the tag is the server's.
pub fn untagged(name: &str) -> String {
    let mut n = name.trim();
    while let Some((open, rest)) = n.chars().next().filter(|c| "[(<{".contains(*c)).map(|c| (c, &n[1..])) {
        let close = match open { '[' => ']', '(' => ')', '<' => '>', _ => '}' };
        let Some((tag, after)) = rest.split_once(close) else { break };
        let tag: String = tag.chars().filter(|c| c.is_ascii_alphanumeric()).collect::<String>().to_ascii_lowercase();
        if !["gm", "mod", "moderator", "admin", "gamemaster", "staff", "server", "discord"].contains(&tag.as_str()) {
            break;
        }
        n = after.trim_start();
    }
    if n.is_empty() { "Player".into() } else if n.len() == name.trim().len() { name.to_string() } else { n.to_string() }
}

/// A kChat line's text (`[3] + text`).
pub fn chat_text(d: &[u8]) -> Option<String> {
    (d.len() > 1 && d[0] == K_CHAT).then(|| String::from_utf8_lossy(&d[1..d.len().min(71)]).into_owned())
}

/// kTellTo from a game: `[51, player u32, text str8]`.
pub fn parse_tell_to(d: &[u8]) -> Option<(u32, String)> {
    if d.len() < 6 || d[0] != K_TELL_TO {
        return None;
    }
    let player = u32::from_le_bytes([d[1], d[2], d[3], d[4]]);
    let n = d[5] as usize;
    let text = d.get(6..6 + n)?;
    Some((player, String::from_utf8_lossy(text).into_owned()))
}

/// kMailTo from a game: `[53, player u32, face u8, title str8, body_len u16, body]`, as the
/// kMail it is delivered as (from `from`).
pub fn mail_to_mail(d: &[u8], from: &str) -> Option<(u32, Vec<u8>)> {
    if d.len() < 7 || d[0] != K_MAIL_TO {
        return None;
    }
    let player = u32::from_le_bytes([d[1], d[2], d[3], d[4]]);
    let face = d[5];
    let tn = d[6] as usize;
    let title = d.get(7..7 + tn)?;
    let at = 7 + tn;
    let bl = u16::from_le_bytes([*d.get(at)?, *d.get(at + 1)?]) as usize;
    let body = d.get(at + 2..at + 2 + bl)?;
    if title.len() > 24 || body.len() > 400 {
        return None;
    }
    let mut m = vec![K_MAIL, face];
    push_str8(&mut m, &String::from_utf8_lossy(title));
    push_str8(&mut m, from);
    m.extend_from_slice(&(body.len() as u16).to_le_bytes());
    m.extend_from_slice(body);
    Some((player, m))
}

/// A kBbs post's id (its first string), which posts are told apart by.
pub fn bbs_id(d: &[u8]) -> Option<String> {
    if d.len() < 6 || d[0] != K_BBS {
        return None;
    }
    let n = d[1] as usize;
    let id = d.get(2..2 + n)?;
    (!id.is_empty()).then(|| String::from_utf8_lossy(id).into_owned())
}

/// A save's parts as kCharacter (CHAR_KEPT) messages.
pub fn character_parts(file: &[u8]) -> Vec<Vec<u8>> {
    let parts = file.len().div_ceil(CHAR_PART);
    file.chunks(CHAR_PART).enumerate().map(|(i, c)| [&[K_CHARACTER, CHAR_KEPT, i as u8, parts as u8][..], c].concat()).collect()
}

/// kSlots: [55, slots u8, note str8, then each: 0 empty, or 1 (2: a name the game's menus can't
/// type: DELETE confirms its deletion), name str8, level u8, class u8, volume u8, days since it was
/// last saved u16, 1 the latest saved].
pub fn slots(list: &[Option<crate::accounts::Summary>], note: &str, now: i64) -> Vec<u8> {
    let text = |s: &str| -> Vec<u8> { s.chars().map(|c| if (' '..='~').contains(&c) && c != '%' { c as u8 } else { b'?' }).take(80).collect() };
    let latest = list.iter().flatten().max_by_key(|s| (s.updated, -(s.slot as i32))).map(|s| s.slot);
    let mut m = vec![K_SLOTS, list.len() as u8];
    let str8 = |m: &mut Vec<u8>, s: &str| {
        let t = text(s);
        m.push(t.len() as u8);
        m.extend(t);
    };
    str8(&mut m, note);
    for s in list {
        let Some(s) = s else {
            m.push(0);
            continue;
        };
        m.push(if crate::accounts::typable(&s.name) { 1 } else { 2 });
        str8(&mut m, &s.name);
        m.extend([s.level.clamp(0, 255) as u8, s.job.clamp(0, 255) as u8, s.volume.clamp(0, 255) as u8]);
        m.extend((((now - s.updated) / 86400).clamp(0, 65535) as u16).to_le_bytes());
        m.push((Some(s.slot) == latest) as u8);
    }
    m
}

/// kLinkCode: [57, minutes it's good for u8, the code].
pub fn link_code(minutes: u8, code: &str) -> Vec<u8> {
    [&[K_LINK_CODE, minutes][..], code.as_bytes()].concat()
}

pub fn character_reply(what: u8, why: &str) -> Vec<u8> {
    [&[K_CHARACTER, what][..], why.as_bytes()].concat()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn statue_use_and_gone_notices() {
        let mut d = vec![K_LOOT, LOOT_STATUE, 0, 0, 0, 0, 0, 0];
        for v in [10.0f32, 20.0, 30.0] {
            d.extend_from_slice(&v.to_le_bytes());
        }
        d.push(3);
        for item in [0x60i32, 0x61, 0x10001] {
            d.extend_from_slice(&item.to_le_bytes());
        }
        assert_eq!(parse_loot(&d), Some(Loot::Statue { pos: [10.0, 20.0, 30.0], items: vec![0x60, 0x61, 0x10001] }));
        assert_eq!(parse_loot(&d[..d.len() - 1]), None, "short of its items");
        let g = loot_gone(1, [1.0, 2.0, 3.0]);
        assert_eq!(g.len(), 20);
        assert_eq!((g[1], i32_at(&g, 4)), (LOOT_GONE, 1));
    }

    #[test]
    fn breakable_and_zeit_statue_notices() {
        let mut d = vec![K_LOOT, LOOT_BROKE, 0, 0];
        d.extend_from_slice(&0x0002_0005i32.to_le_bytes());
        for v in [1.0f32, 2.0, 3.0] {
            d.extend_from_slice(&v.to_le_bytes());
        }
        assert_eq!(parse_loot(&d), Some(Loot::Broke { item: 0x0002_0005, pos: [1.0, 2.0, 3.0] }));
        let mut d = vec![K_LOOT, LOOT_SPRING, 0, 0];
        d.extend_from_slice(&0x0000_0002i32.to_le_bytes());
        for v in [1.0f32, 2.0, 3.0] {
            d.extend_from_slice(&v.to_le_bytes());
        }
        d.extend_from_slice(&0x0000_0001i32.to_le_bytes());
        assert_eq!(parse_loot(&d), Some(Loot::Spring { item: 2, thrown: 1, pos: [1.0, 2.0, 3.0] }));
        d[1] = LOOT_FOOD;
        d.truncate(20);
        assert_eq!(parse_loot(&d), Some(Loot::Food { item: 2, pos: [1.0, 2.0, 3.0] }));
        let mut d = vec![K_LOOT, LOOT_TIME, 0, 0];
        d.extend_from_slice(&7200i32.to_le_bytes());
        for v in [1.0f32, 2.0, 3.0] {
            d.extend_from_slice(&v.to_le_bytes());
        }
        d.push(2);
        for v in [0x40i32, 0x9_0042] {
            d.extend_from_slice(&v.to_le_bytes());
        }
        assert_eq!(parse_loot(&d), Some(Loot::Time { frames: 7200, pos: [1.0, 2.0, 3.0], items: vec![0x40, 0x9_0042] }));
        assert_eq!(parse_loot(&d[..24]), None, "the items cut short");
    }

    #[test]
    fn story_messages_read() {
        use imoq_world::story::Facts;
        let mut core = vec![K_STORY_FACTS, FACTS_CORE, 5, 1, 0xFF];
        core.extend_from_slice(&17i16.to_le_bytes());
        core.extend_from_slice(&[0xFF, 0xFF, 0xFF, 3, 5]);
        for w in [2i16, 15, 28] {
            core.extend_from_slice(&w.to_le_bytes());
        }
        core.extend_from_slice(&0x200i32.to_le_bytes());
        core.extend_from_slice(&[7, 0, 1, 0]);
        for v in [1.0f32, 2.0, 3.0] {
            core.extend_from_slice(&v.to_le_bytes());
        }
        core.push(1);
        core.extend(std::iter::repeat(0xFFu8).take(21));
        core.extend(std::iter::repeat(0xFFu8).take(8));
        core.extend_from_slice(&[0, 0]);
        core.extend(std::iter::repeat(0xFFu8).take(8));
        core.push(2);
        core.extend_from_slice(&(-1i16).to_le_bytes());
        core.push(0);
        core.extend_from_slice(&[1, 0xFF]);
        core.extend_from_slice(&0i32.to_le_bytes());
        core.extend_from_slice(&[1, 0]);
        core.extend(std::iter::repeat(0u8).take(42));
        assert_eq!(core.len(), 132, "the core section's size (both ends)");
        let mut f = Facts { bag: vec![(1, 2, 3)], ..Default::default() };
        assert_eq!(parse_story_facts(&core, &mut f), Some(FACTS_CORE));
        assert_eq!((f.status, f.area, f.town, f.field, f.phase, f.words, f.operate, f.msg), (5, 1, -1, 17, 5, [2, 15, 28], 0x200, (7, 1)));
        assert_eq!((f.kite, f.party, f.cast[0], f.circles, f.boss, f.active, f.menu, f.volume), ([1.0, 2.0, 3.0], 1, 0, 2, None, 1, -1, 1));
        assert_eq!(f.bag, vec![(1, 2, 3)], "the core leaves the other sections");
        assert_eq!(parse_story_facts(&core[..core.len() - 1], &mut f), None);
        let mut g = vec![K_STORY_FACTS, FACTS_GIMMICKS, 1];
        g.extend_from_slice(&0x100000i32.to_le_bytes());
        g.extend_from_slice(&(29i16).to_le_bytes());
        g.extend_from_slice(&[1, 0]);
        assert_eq!(parse_story_facts(&g, &mut f), Some(FACTS_GIMMICKS));
        assert_eq!(f.gimmicks, vec![(0x100000, 29, 1, 0)]);
        assert_eq!(parse_story_done(&[K_STORY_DONE, 14, 0, 2, 0, 1]), Some((14, 2, true)));
        assert_eq!(parse_story_input(&[K_STORY_INPUT, INPUT_BBS, 3, 0, 0, 0, 3]), Some((INPUT_BBS, 3, 0, 3)));
        assert_eq!(member_note(NOTE_PHASE, &[1, 17, -1, 0, 1]), vec![K_MEMBER, NOTE_PHASE, 1, 0, 17, 0, 0xFF, 0xFF, 0, 0, 1, 0]);
    }

    #[test]
    fn sizes_match_the_game() {
        let p = Place { area: 1, zone: 12_034_056, floor: -1, block: -1, story: -1 };
        assert_eq!(serve(true, &p).len(), 10);
        let e = EnemyEntry { id: 1, kind: 2, anim: 6, dead: 0, hp: 5, max_hp: 9, pp: 0, pp_count: 0, pos: [1.0, 2.0, 3.0], dir: 0.5, conditions: 0 };
        assert_eq!(enemies(1, -1, -1, 7, &[e; 3]).len(), 12 + 34 * 3);
        assert_eq!(enemies(1, -1, -1, 7, &[e; 40]).len(), 12 + 34 * 29);
        let a = Affect { id: 3, t: T_KILLED, p: [70000, -1, 0] };
        let b = Affect::parse(&a.encode()).unwrap();
        assert_eq!((b.id, b.t, b.p), (3, 2000, [70000i32 as i16 as i32, -1, 0]));
        assert_eq!(server(0, &[0; 16]), vec![K_SERVER, 0]);
        assert_eq!(server(SERVER_KEEPS, &[9; 16]).len(), 18);
        // facing +y: the game's dirc is pi (ccGetDirc: atan2(1, 0) + pi/2), and back
        let d = game_dir(std::f32::consts::FRAC_PI_2);
        assert!((d.abs() - std::f32::consts::PI).abs() < 1e-5);
        assert!((server_yaw(d).sin() - 1.0).abs() < 1e-5);
    }

    #[test]
    fn states_and_kinds_parse() {
        let mut d = vec![0u8; 44];
        d[0] = K_STATE;
        d[2] = 1;
        d[3] = 0xFF;
        d[4..8].copy_from_slice(&5_006_007i32.to_le_bytes());
        d[8] = 0xFF;
        d[9] = 0xFF;
        d[10..12].copy_from_slice(&321i16.to_le_bytes());
        d[18..22].copy_from_slice(&100.5f32.to_le_bytes());
        d[43] = 0xFF;
        let s = State::parse(&d).unwrap();
        assert_eq!(s.place(), Place { area: 1, zone: 5_006_007, floor: -1, block: -1, story: -1 });
        assert_eq!((s.hp, s.pos[0]), (321, 100.5));
        let mut k = vec![K_FIELD_KINDS];
        k.extend_from_slice(&42i32.to_le_bytes());
        k.extend_from_slice(&[0xFF, 0xFF]);
        k.extend_from_slice(&48000f32.to_le_bytes());
        k.extend_from_slice(&f32::NAN.to_le_bytes());
        k.extend_from_slice(&[2, 7, 0, 0xFF, 0x07, 9, 1, 0x41, 0]);
        assert_eq!(parse_field_kinds(&k), Some(FieldKinds { zone: 42, floor: -1, block: -1, size: [48000.0, 0.0], kinds: vec![(7, 0x7FF), (0x109, 0x41)], crisis: false, hacked: 0, volume: None, dungeon: None }));
        k.push(0x31); // the story: crisis, isHacked 3
        assert_eq!(parse_field_kinds(&k).map(|f| (f.crisis, f.hacked)), Some((true, 3)));
        k.extend_from_slice(&[4, 1]); // in a dungeon: volume 4, the field's second dungeon
        assert_eq!(parse_field_kinds(&k).map(|f| (f.volume, f.dungeon)), Some((Some(4), Some(1))));
        k.truncate(k.len() - 3);
        assert_eq!(parse_party(&[K_PARTY, 3, 2, 3, 5, 0xFF]), Some((3, vec![3, 5])));
        assert_eq!(parse_party(&[K_PARTY, 3, 2, 3]), None);
        assert_eq!(parse_field_kinds(&k[..19]), None);
        let parts = character_parts(&vec![1u8; 2500]);
        assert_eq!(parts.len(), 3);
        assert_eq!(&parts[2][..4], &[K_CHARACTER, CHAR_KEPT, 2, 3]);
        assert_eq!(parts[2].len(), 4 + 500);
    }
}
