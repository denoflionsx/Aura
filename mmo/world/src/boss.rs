//! Bosses (docs/mmo-server.md, milestone 7f): a story's boss fight run by the server, as the
//! game's boss threads run one (boss.cpp `ccBoss`, and each boss's own: boss01.cpp `ccBoss01`).
//!
//! The players' games each run their own copy of the boss for what it shows (its event spawns it
//! there too), driven by what the server says: its actions (`Deed::Act`), its HP and where it is.
//! Their copy's own decisions and hits don't count (net_enemies.cpp); Kite's hits and Data Drain
//! on it come here.
//!
//! Ported: the base (patterns, stop times, targets, moving, HP with its cheat floor, the
//! protection gauge) and Skeith (boss 0). The others come one by one.
//!
//! Timings the game takes from its effects' lives (a magic attack's three effects, the death
//! effect) and from the drain scene a player's game plays are the measured ticks below
//! (`IMOQ_LOG_BOSS`, an offline fight), not worked out from the effects' own code.

use crate::enemy::AnimPos;
use crate::motion::{dirc as get_dirc, set_dirc};
use crate::rng::CcRand;
use crate::PlayerId;
use imoq_data::anims::KindAnims;
use std::f32::consts::{FRAC_PI_2, FRAC_PI_6, PI, TAU};
use std::sync::Arc;

/// The boss's number on the wire (net_enemies.cpp `kBossId`).
pub const WIRE_ID: u32 = 9999;

/// Each boss's archive and its thread's animation table (`Boss01AnmTbl`), plus the animations
/// it sets by name (from slot 22: `ANM_ex11mag0`).
pub fn anim_names(code: i32) -> Option<(&'static str, Vec<&'static str>)> {
    match code {
        0 => {
            let mut v = vec![""; 23];
            v[0] = "ANM_ex11nut0";
            v[1] = "ANM_ex11dmg0";
            v[2] = "ANM_ex11dmg1";
            v[3] = "ANM_ex11atc0";
            v[4] = "ANM_ex11atc1";
            v[12] = "ANM_ex1xnut0";
            v[13] = "ANM_ex1xatc0";
            v[14] = "ANM_ex1xdea0";
            v[22] = "ANM_ex11mag0";
            Some(("X11", v))
        }
        7 => {
            // (boss08.cpp boss08AnmTbl; its second stage's are loaded apart: corbenik_anims_b)
            let mut v = vec![""; 22];
            v[0] = "ANM_ex8nut1";
            v[21] = "ANM_ex8aatc0";
            Some(("X81", v))
        }
        6 => {
            // (boss07.cpp boss0xAnmTbl, and its rising past it)
            let mut v = vec![""; 28];
            v[0] = "ANM_ex71nut0";
            v[4] = "ANM_ex71atc0";
            v[12] = "ANM_ex7xnut0";
            v[13] = "ANM_ex7xatc0";
            v[14] = "ANM_ex7xdea0";
            v[21] = "ANM_ex71in0";
            v[tarvos::OUT_ANIM] = "ANM_ex71out0";
            Some(("X71", v))
        }
        5 => {
            // (boss06.cpp BOSS06AnmTbl, and its light ball's charge past it)
            let mut v = vec![""; 26];
            v[0] = "ANM_ex61nut0";
            v[1] = "ANM_ex61dmg0";
            v[2] = "ANM_ex61dmg1";
            v[3] = "ANM_ex61atc0";
            v[4] = "ANM_ex61atc1";
            v[5] = "ANM_ex61mag0";
            v[12] = "ANM_ex6xnut0";
            v[13] = "ANM_ex6xatc0";
            v[14] = "ANM_ex6xdea0";
            v[macha::CHARGE_ANIM] = "ANM_ex61efc0";
            Some(("X61", v))
        }
        4 => {
            // (boss05.cpp Boss05AnmTbl, and its brothers' waves past it)
            let mut v = vec![""; 27];
            v[3] = "ANM_ex51act1";
            v[12] = "ANM_ex5xnut";
            v[13] = "ANM_ex5xact";
            v[14] = "ANM_ex5xdea0";
            v[gorre::BROTHER_WAVE] = "ANM_ex51act2";
            v[gorre::BROTHER_WAVE + 1] = "ANM_ex52act2";
            Some(("X51", v))
        }
        3 => {
            // (boss04.cpp boss0xAnmTbl, and its prediction's text and its prediction past it)
            let mut v = vec![""; 28];
            v[0] = "ANM_ex41nut";
            v[4] = "ANM_ex41act2";
            v[12] = "ANM_ex4xnut";
            v[13] = "ANM_ex4xact1";
            v[14] = "ANM_ex4xdea0";
            v[fidchell::TEXT_ANIM] = "ANM_ex41txt1";
            v[fidchell::PREDICT_ANIM] = "ANM_ex41act1";
            Some(("X41", v))
        }
        2 => {
            // (boss03.cpp Boss03AnmTbl, and its leaves' drop animations past it)
            let mut v = vec![""; 34];
            v[0] = "ANM_ex31nut0";
            v[4] = "ANM_ex31atc3";
            v[12] = "ANM_ex3xnut0";
            v[13] = "ANM_ex3xatc0";
            v[14] = "ANM_ex3xdea0";
            v[25] = "ANM_ex31atc2";
            v[26] = "ANM_ex31grow";
            v[32] = "ANM_ex31atc0";
            v[33] = "ANM_ex31atc1";
            Some(("X31", v))
        }
        1 => {
            // (boss02.cpp boss02AnmTbl)
            let mut v = vec![""; 15];
            for i in [0, 3, 4] {
                v[i] = "ANM_ex21nut0";
            }
            for i in [1, 2, 7] {
                v[i] = "ANM_ex21dmg0";
            }
            v[12] = "ANM_ex2xnut0";
            v[14] = "ANM_ex2xdea0";
            Some(("X21", v))
        }
        12..=15 => kyvia::body_anims(code - 11),
        _ => None,
    }
}

/// The boss stage of event area `code` (world_man.cpp `eventAreaCCS`): its archive in
/// DATA.BIN/event, whose `DMY_center01` is the fight's centre.
pub fn stage_archive(code: i32) -> Option<&'static str> {
    Some(match code {
        1 => "SE1_5",
        2 => "SE2_3",
        3 => "SE2_4",
        4 => "SE3_2",
        5 => "SE3_4",
        6 => "SE4_3",
        7 => "SE4_5",
        8 => "SE4_7",
        9..=12 => "SE1_6",
        _ => return None,
    })
}

/// Whether the server runs boss `code` (the story's `AddEntry` type 7 code, `bossDefs`).
pub fn ported(code: i32) -> bool {
    (0..=7).contains(&code) || (12..=15).contains(&code)
}

/// The archives the bosses' rules read, beside the tables' own (a base made from the disc holds
/// just these: imoq_data::disc): their animations (zone_boss.rs `spawn_boss_at`), their stages'
/// centres (the server's field.rs) and Kyvia's disc.
pub fn archives() -> imoq_data::disc::Archives {
    let mut out = imoq_data::disc::Archives::new();
    let mut notes = |archive: &str, names: &mut dyn Iterator<Item = &str>| {
        let n = out.entry(format!("boss/{archive}")).or_default();
        for name in names {
            if !name.is_empty() && !n.notes.iter().any(|x| x == name) {
                n.notes.push(name.into());
            }
        }
    };
    notes(WAVE.0, &mut [WAVE.1].into_iter());
    for code in (0..=15).filter(|&c| ported(c)) {
        if let Some((archive, names)) = anim_names(code) {
            notes(archive, &mut names.into_iter());
        }
        if let Some(level) = kyvia_level(code) {
            notes(kyvia_archive(level), &mut KYVIA_CORE_ANIMS.iter().chain(&KYVIA_GOMORA_ANIMS).map(|a| a.1));
        }
    }
    notes(CORBENIK_ARCHIVE, &mut CORBENIK_B_ANIMS.iter().chain(&CORBENIK_C_ANIMS).map(|a| a.1));
    for field in 0..=15 {
        if let Some(a) = stage_archive(field) {
            let n = out.entry(format!("event/{a}")).or_default();
            if n.dummies.is_empty() {
                n.dummies.push(STAGE_CENTER.into());
            }
        }
        if let Some((anim, object)) = kyvia_disc_anim(field) {
            let n = out.entry(format!("event/{}", KYVIA_STAGE.0)).or_default();
            n.tracks.push((anim.into(), object.into()));
        }
    }
    out.entry(format!("event/{}", KYVIA_STAGE.0)).or_default().dummies.push(KYVIA_STAGE.1.into());
    out
}

/// The wave of Skeith's and others' blows: (archive, animation).
pub const WAVE: (&str, &str) = ("XEFFECT", "ANM_xx11wave");
/// Corbenik's later stages' archive.
pub const CORBENIK_ARCHIVE: &str = "X81";
/// The dummy at a boss stage's centre.
pub const STAGE_CENTER: &str = "DMY_center01";
/// Kyvia's stage and its disc's dummy.
pub const KYVIA_STAGE: (&str, &str) = ("SE1_6", "DMY_marker01");

/// Measured ticks (IMOQ_LOG_BOSS): how long the game waits on things the server doesn't run.
pub mod ticks {
    /// A scene's ticks from its frames: a stream plays its scene at 30 frames a second (its
    /// main part's CCS header `frames`; the `e` part beside it is its text), so a tick a
    /// frame, and the loading and the menu's fade around it (half a second). Checked against IMOQ_LOG_BOSS's `[stream]` lines (gap 6): streams
    /// 28, 29, 36, 37, 38 played within 180 ms of their frames at 30 a second.
    pub const fn scene(frames: i32) -> i32 {
        frames + 15
    }
    /// Skeith's magic: the force generators' life (`ccBossEffForceGeneratorCreate`, life 100).
    pub const FORCE: i32 = 130;
    /// ... the summoning ring after them (`ccBossEffAutoSamonRingCreate`).
    pub const RING: i32 = 60;
    /// ... the ice break (`ccBossEffIceBreak`: 1 + 61 + 61 ticks).
    pub const ICE: i32 = 123;
    /// Its death's second step, until its animation and the death effect (`BeginDeadEffect`)
    /// have both ended (Skeith, measured: 227).
    pub const DEAD: i32 = 227;
    /// The drain scene the target's game plays (stream 20: 351 frames) before its menu closes.
    pub const DRAIN_SCENE: i32 = scene(351);
    /// A spell the boss requests (`ccItemSkillRequest`) until it is over (`skillID` 0).
    pub const SKILL: i32 = 90;
    /// Innis's summoning scene (streams 39-41: 251 frames each) its target's game plays before
    /// its monsters come.
    pub const SUMMON_SCENE: i32 = scene(251);
    /// Innis's Data Drain scene (stream 42: 351 frames).
    pub const DRAIN_SCENE_INNIS: i32 = scene(351);
    /// Magus's Data Drain scene (stream 46: 351 frames).
    pub const DRAIN_SCENE_MAGUS: i32 = scene(351);
    /// Fidchell's Data Drain scene (stream 68: 351 frames).
    pub const DRAIN_SCENE_FIDCHELL: i32 = scene(351);
    /// Fidchell's predictions, from its animation's end to the hit: meteors, ice, thunder,
    /// quake (IMOQ_LOG_BOSS: action 5's step 2 by `m_predId`, 9 predictions in one fight: 127-128,
    /// 307-309, 185-186, 219).
    pub const PREDICT: [i32; 4] = [128, 308, 185, 219];
    /// Fidchell's skill attack, from its start to the spell: at least 30, and its start effect's
    /// end (`effSkillStart`; IMOQ_LOG_BOSS: action 24's step 1, 31 ticks each of 14 times, as
    /// here: the 30 decides).
    pub const SKILL_START: i32 = 30;
    /// Gorre's drain scene (stream 72: 351 frames) and talk scene (71: 531).
    pub const DRAIN_SCENE_GORRE: i32 = scene(351);
    pub const TALK_SCENE: i32 = scene(531);
    /// Gorre's curse's flash (`ccBossEffFinalPhotonFlash`), from its start to its end
    /// (IMOQ_LOG_BOSS: action 3's step 3, 71 ticks each of 13 times).
    pub const PHOTON_FLASH: i32 = 71;
    /// Gorre's skill attack, from its start to the spell: its start effect's end
    /// (`effSkillStart`; IMOQ_LOG_BOSS: action 20's step 1, 9 ticks each of 27 times).
    pub const GORRE_SKILL_START: i32 = 9;
    /// Macha's drain scene on a player (stream 98: 351 frames).
    pub const DRAIN_SCENE_MACHA: i32 = scene(351);
    /// Tarvos's drain scene (stream 104: 351 frames), its sacrifice's (103: 501) and its
    /// transfer's (102: 101, which everyone's game plays itself).
    pub const DRAIN_SCENE_TARVOS: i32 = scene(351);
    pub const SACRIFICE_SCENE: i32 = scene(501);
    pub const TRANSFER_SCENE: i32 = scene(101);
    /// Tarvos's phantom, from its start to its end (`ccBossEffPhantom`: its elements' flights and
    /// explosions): about 282 by its code.
    pub const PHANTOM: i32 = 300;
    /// Corbenik: its first stage's death scene (stream 106: 391 frames, everyone's), its
    /// barrier's crack (94: 361), its change (`ccBossEffTransform`), its star dust's effect, its root drain's effect,
    /// a seed's flash before it bursts (`ccBossEffFlush` 1000 to 0). The change measured (IMOQ_LOG_BOSS:
    /// 272, 2026-12-22); the star dust about 460 by its code.
    pub const CORBENIK_SCENE: i32 = scene(391);
    pub const CRACK_SCENE: i32 = scene(361);
    pub const TRANSFORM: i32 = 272;
    pub const STAR_DUST: i32 = 470;
    pub const ROOT_DRAIN: i32 = 120;
    pub const SEED_FLUSH: i32 = 30;
    /// A wave's hit after its landing (`WaveFuncCB` at the wave's frame 8, at 0x200: 4 ticks).
    pub const CORBENIK_WAVE_HIT: i32 = 4;
    /// Half the first stage's ground (a seed landing past it goes: `ccHitCheckLM`).
    pub const CORBENIK_STAGE: f32 = 3000.0;
    /// Its last stage: its Data Drain's scene (stream 107: 351 frames), a Seeker's fade (its root drain
    /// effect), its beams bouncing between its eyes (200 a tick through three to five of them):
    /// not measured yet. Its tera laser (`ccBossEffTeraLaser`): its callback 242 ticks in
    /// (170 + 1, 46 falling, 25), done at 379.
    pub const CORBENIK_DRAIN_SCENE: i32 = scene(351);
    /// Its last stage's change at half its HP (stream 88: 1771 frames), everyone's: the game's
    /// world stops for it (`Boss::scene_hold`).
    pub const CORBENIK_SUPER_SCENE: i32 = scene(1771);
    /// Kyvia's Megid Flame scenes (streams 0x30, 0x49, 0x6C, 0x6E: 251 frames each),
    /// everyone's (`Boss::scene_hold`), and Kyvia 4's rising again (0x55: 701 frames).
    pub const KYVIA_MEGID_SCENE: i32 = scene(251);
    pub const KYVIA_REBIRTH_SCENE: i32 = scene(701);
    pub const KILLER_FADE: i32 = 60;
    pub const REFRACT_LASER: i32 = 90;
    pub const TERA_LASER_HIT: i32 = 241;
    pub const TERA_LASER: i32 = 378;
    /// A summoned monster's burst, until its last shard has stopped (BreakMirror.cpp: the
    /// fastest of 60 shards, 130 at 55 degrees, needs four bounces at g 9.8 and dt 0.6).
    pub const MIRROR: i32 = 110;
}

/// A player as the boss sees them (`cmndPcRoot`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pc {
    pub id: PlayerId,
    pub pos: [f32; 3],
    pub dead: bool,
    pub hp: i32,
    /// Their physical and magic attack and defence (`SelectTarget`'s types 4 to 11).
    pub abilities: [i32; 4],
}

/// Where a boss skill's damage is aimed (`ccBossSkillDamage`'s character or position).
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Aim {
    Player(PlayerId),
    At([f32; 3]),
}

/// What the boss did this tick, for the zone to work out.
#[derive(Clone, Debug, PartialEq)]
pub enum Deed {
    /// `ChangeAction(act, _, anim)`: a new action (with its animation when `anim`); the players'
    /// copies play it.
    Act { act: i16, anim: bool },
    /// `ccBossSkillDamage`: boss skill `skill` (BossSkillTbl) aimed at a player or a place;
    /// `atk` its power when the boss changes it (Magus's blast).
    /// `drain`: the chances (percent) the boss's HP and SP drains take on each hit (its
    /// `condition.drainHP`, `drainSP` set around the call: Macha's waves).
    Damage { skill: usize, aim: Aim, atk: Option<i32>, drain: [i32; 2] },
    /// `ccItemSkillRequest`: skill `id` (the skill table) cast on a player, or on itself.
    Skill { on: Option<PlayerId>, id: i32 },
    /// `EntryAffect` 5 (held) or 6 (let go) on a player.
    Hold { player: PlayerId, on: bool },
    /// Its Data Drain on a player: their game plays the drain scene (`OpenDrainMenu`).
    Drain(PlayerId),
    /// ... and once it has played, affect 13 on them.
    Drained(PlayerId),
    /// `LockPlayer` / `UnlockPlayer`: every player held while it lasts.
    Lock(bool),
    /// Gone (`OnExit`): the story's "target gone" from now.
    Exit,
    /// What the players' copies are to show of a decision the server made (Innis: `innis::hint`).
    Hint { kind: i32, a: i32 },
    /// Magus's leaf `n`: an order it took (`magus::order`), or broken.
    Leaf { n: i32, what: i32 },
    /// A scene for a player (Gorre's talk: stream 71), as its drain's but no drain after.
    Scene(PlayerId, i32),
    /// A boss skill made with another boss table's abilities (Corbenik's seed's burst: 44).
    DamageAs { skill: usize, aim: Aim, table: i32 },
    /// A plain hit on a player of this much (`EntryAffect` 1: Tarvos's sacrifice, 9999).
    Strike(PlayerId, i32),
    /// Where its part `n` is (Corbenik's Seekers), for the copies.
    PartPos { n: i32, pos: [f32; 3] },
    /// Its part `n`'s cast (`ccItemSkillRequest` by a Seeker) on a player, or on the boss.
    PartSkill { n: usize, on: Option<PlayerId>, id: i32 },
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Who {
    Skeith,
    Innis,
    Magus,
    Fidchell,
    Gorre,
    Macha,
    Tarvos,
    Corbenik,
    Kyvia,
}

#[path = "boss_tarvos.rs"]
mod tarvos;
#[path = "boss_corbenik.rs"]
mod corbenik;
pub use corbenik::seed_order;
pub use corbenik::{B_ANIMS as CORBENIK_B_ANIMS, KILLERS, SEED_TABLE};
#[path = "boss_corbenik_c.rs"]
mod corbenik_c;
pub use corbenik_c::{killer_order, C_ANIMS as CORBENIK_C_ANIMS, KILLER_TABLES};

#[path = "boss_macha.rs"]
mod macha;

#[path = "boss_kyvia.rs"]
mod kyvia;
pub use kyvia::{part_order as kyvia_order, Disc as KyviaDisc, CORE_ANIMS as KYVIA_CORE_ANIMS, GOMORA_ANIMS as KYVIA_GOMORA_ANIMS, PARTS as KYVIA_PARTS};
pub use kyvia::{archive as kyvia_archive, disc_anim as kyvia_disc_anim, level_of as kyvia_level};

#[path = "boss_gorre.rs"]
mod gorre;
pub use gorre::{BROTHERS, BROTHER_TABLES};

#[path = "boss_fidchell.rs"]
mod fidchell;

#[path = "boss_magus.rs"]
mod magus;
pub use magus::{burst_ticks, order as leaf_order, LEAVES};

#[path = "boss_innis.rs"]
mod innis;
pub use innis::{hint, missile_ticks};

#[derive(Clone, Debug)]
pub struct Boss {
    pub code: i32,
    who: Who,
    pub hp: i32,
    pub max_hp: i32,
    pub pp: i32,
    pub max_pp: i32,
    pub pp_count: i32,
    pp_restore: i32,
    cheat_hp: bool,
    pub epitaph: bool,
    pub exit: bool,
    /// `condition.dead` set by `EraseCmndTarget`: not a target while it lasts.
    pub erased: bool,
    pub pos: [f32; 3],
    pub yaw: f32,
    pub act: i16,
    proc: i16,
    count: i32,
    forbid: i16,
    anim: usize,
    anim_pos: AnimPos,
    anm_status: bool,
    stop: bool,
    stop_count: i32,
    pub lock: bool,
    move_spd: f32,
    move_dirc: f32,
    move_vec: [f32; 3],
    target: Option<PlayerId>,
    target_pos: [f32; 3],
    target_dirc: f32,
    target_dist: f32,
    center: [f32; 3],
    center_dist: f32,
    center_dirc: f32,
    pat: &'static [i32],
    pat_index: usize,
    pat_num: i32,
    stop_time: i32,
    stop_counter: i32,
    dash_pos: [f32; 3],
    /// `skillID`: the spell it requested, until it is over (ticks left).
    skill_left: i32,
    /// Skeith: its pattern table (0 normal, 1 super, 2 Epitaph).
    pat_mode: i32,
    /// Skeith: its wave's animation (`m_anmw`), while it plays.
    wave: Option<AnimPos>,
    /// Ticks left on an effect it waits for (its magic, its death).
    effect_left: i32,
    /// Ticks the whole boss stands still for a scene everyone's game plays (the game's world
    /// stops while a stream plays: `ccRequestLoadStream` blocks)
    pub scene_hold: i32,
    held: Vec<PlayerId>,
    /// This tick's `ccRand` draw, for a pattern's pick (action 10's spell).
    rng_value: Option<u32>,
    anims: Arc<KindAnims>,
    wave_anim: Option<imoq_data::anims::Anim>,
    pub deeds: Vec<Deed>,
    /// Innis's own state.
    innis: Option<Box<innis::Innis>>,
    /// Magus's own state (its leaves).
    magus: Option<Box<magus::Magus>>,
    /// Fidchell's own state (its prediction).
    fidchell: Option<Box<fidchell::Fidchell>>,
    /// Gorre's own state (its brothers).
    gorre: Option<Box<gorre::Gorre>>,
    /// Macha's own state (its light ball, its spell).
    macha: Option<Box<macha::Macha>>,
    /// Tarvos's own state (its defence, its spikes).
    tarvos: Option<Box<tarvos::Tarvos>>,
    /// Corbenik's own state (its stage, its seeds, its barrier).
    corbenik: Option<Box<corbenik::Corbenik>>,
    /// Kyvia's own state (its disc, its core and its minions).
    kyvia: Option<Box<kyvia::Kyvia>>,
    /// Its animation draws no frame on (Tarvos's transfer while its scene plays).
    anim_held: bool,
    /// A Data Drain took (its Epitaph may come only when the drain ends: Tarvos).
    drain_took: bool,
    /// Its animation's speed (`frameSpd`: Magus's growth at 51, its laser held at 0).
    anim_spd: u32,
}

static SKEITH_NORMAL: [i32; 23] = [2, 30, 4, 14, 4, 14, 2, 60, 3, 2, 30, 4, 1, 2, 60, 6, 1000, 2, 30, 16, 6, 500, -1];
static SKEITH_SUPER: [i32; 40] = [2, 30, 15, 2, 60, 4, 14, 4, 14, 2, 60, 6, 500, 6, 1000, 2, 30, 16, 2, 120, 4, 1, 2, 30, 6, 1000, 2, 30, 16, 2, 30, 3, 2, 120, 4, 14, 3, 2, 100, -1];
static SKEITH_EPITAPH: [i32; 25] = [3, 2, 30, 11, 150, 2, 30, 7, 4, 1, 2, 30, 6, 1500, 3, 2, 30, 10, 3, 7, 4, 1, 2, 30, -1];

fn dist(a: [f32; 3], b: [f32; 3]) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2)).sqrt()
}

impl Boss {
    /// `ccBossEntryStart(code)` (the thread's constructor): at the player's place 500 units
    /// back (`pos[1] -= 500`), facing their way; `center` the stage's `DMY_center01`.
    pub fn new(code: i32, table: &imoq_data::MonsterParam, anims: Arc<KindAnims>, wave_anim: Option<imoq_data::anims::Anim>, at: [f32; 3], yaw: f32, center: [f32; 3]) -> Option<Boss> {
        let who = match code {
            0 => Who::Skeith,
            1 => Who::Innis,
            2 => Who::Magus,
            3 => Who::Fidchell,
            4 => Who::Gorre,
            5 => Who::Macha,
            6 => Who::Tarvos,
            7 => Who::Corbenik,
            12..=15 => Who::Kyvia,
            _ => return None,
        };
        // (Skeith 500 back; Innis 1500 ahead, 20 up: boss02.cpp's constructor)
        let pos = match who {
            Who::Skeith | Who::Magus | Who::Fidchell | Who::Gorre | Who::Macha | Who::Tarvos => [at[0], at[1] - 500.0, at[2]],
            Who::Corbenik => [at[0], at[1] - 500.0, at[2] + 10.0],
            Who::Innis => [at[0], at[1] + 1500.0, at[2] + 20.0],
            Who::Kyvia => at, // (kyvia_init: the stage's marker)
        };
        let mut b = Boss {
            code,
            who,
            hp: table.max_hp,
            max_hp: table.max_hp,
            pp: 0,
            max_pp: table.max_pp,
            pp_count: 0,
            pp_restore: 0,
            cheat_hp: true,
            epitaph: false,
            exit: false,
            erased: false,
            pos,
            yaw,
            act: 0,
            proc: 0,
            count: 0,
            forbid: 0,
            anim: 0,
            anim_pos: AnimPos::default(),
            anm_status: false,
            stop: false,
            stop_count: 0,
            lock: false,
            move_spd: 0.0,
            move_dirc: 0.0,
            move_vec: [0.0; 3],
            target: None,
            target_pos: [0.0; 3],
            target_dirc: 0.0,
            target_dist: 0.0,
            center,
            center_dist: 0.0,
            center_dirc: 0.0,
            pat: &[],
            pat_index: 0,
            pat_num: 13,
            stop_time: 0,
            stop_counter: 0,
            dash_pos: [0.0; 3],
            skill_left: 0,
            pat_mode: 0,
            wave: None,
            effect_left: 0,
            scene_hold: 0,
            held: Vec::new(),
            rng_value: None,
            anims,
            wave_anim,
            deeds: Vec::new(),
            innis: None,
            magus: None,
            fidchell: None,
            gorre: None,
            macha: None,
            tarvos: None,
            corbenik: None,
            kyvia: None,
            anim_held: false,
            drain_took: false,
            anim_spd: 256,
        };
        b.dash_pos = b.pos;
        b.change_action(0, 0, true);
        if who == Who::Kyvia {
            b.deeds.clear();
            return Some(b);
        }
        if who == Who::Corbenik {
            b.corbenik = Some(Box::default());
            b.corbenik_table(0, &[]);
            b.deeds.clear();
            return Some(b);
        }
        if who == Who::Tarvos {
            b.tarvos = Some(Box::default());
            b.tarvos_table(0, &[]);
            b.deeds.clear();
            return Some(b);
        }
        if who == Who::Macha {
            b.macha = Some(Box::default());
            b.macha_table(0, &[]);
            b.deeds.clear();
            return Some(b);
        }
        if who == Who::Gorre {
            b.gorre = Some(Box::new(gorre::Gorre::new()));
            b.erased = true; // (never a target itself: ccBoss05 makes no ccEntryCmnd, its brothers are)
            b.gorre_table(0, &[]);
            b.deeds.clear();
            return Some(b);
        }
        if who == Who::Fidchell {
            b.fidchell = Some(Box::default());
            b.fidchell_table(0, &[]); // (its constructor's ChangePatternTbl: no players yet)
            b.deeds.clear();
            return Some(b);
        }
        if who == Who::Magus {
            b.magus = Some(Box::new(magus::Magus::new(0)));
            b.pat = &magus::EPITAPH; // (SetPatternTbl: its only table, after its Epitaph)
            b.deeds.clear();
            return Some(b);
        }
        if who == Who::Innis {
            b.innis = Some(Box::new(innis::Innis::new(pos[2], b.hp)));
            b.deeds.clear();
            return Some(b);
        }
        b.set_stop_time(0);
        b.set_pat_mode(0, &[]);
        b.deeds.clear(); // (the players' copies start where their own constructor does)
        Some(b)
    }

    /// The boss table its hits are judged by and its attacks made with (`base`, `param.real`):
    /// its own, or Tarvos's defence's.
    pub fn table_code(&self) -> i32 {
        if self.who == Who::Tarvos {
            self.tarvos_table_code()
        } else if self.who == Who::Corbenik {
            self.corbenik_table_code()
        } else {
            self.code
        }
    }

    pub fn targetable(&self) -> bool {
        !self.exit && !self.erased
    }

    /// The story's `GetParamValue(0)` (the thread's `param[0]`): set once it has gone.
    pub fn down(&self) -> bool {
        self.exit
    }

    fn set_stop_time(&mut self, t: i32) {
        self.stop_time = t;
        self.stop_counter = 0;
    }

    /// `ChangeAction(n, forbid, af)`.
    fn change_action(&mut self, n: i16, forbid: i16, af: bool) {
        let chg = match forbid {
            0 => self.forbid == 0,
            1 => {
                self.forbid = 0;
                true
            }
            2 | 3 => {
                self.forbid = forbid;
                true
            }
            _ => false,
        };
        if !chg {
            // (Gorre's brothers take the order whatever; but not a hit's while Gorre waits for them to
            // end a wave or tornado: one landing in the tick before they hide stopped theirs, and
            // the fight with it)
            if self.who == Who::Gorre && self.gorre.is_some() && !(matches!(n, 1 | 2) && matches!(self.act, 4 | 13 | 21)) {
                self.gorre_order(n);
            }
            return;
        }
        self.act = n;
        self.proc = 0;
        self.count = 0;
        // (Magus sets its laser's animation itself, in its second step)
        // (Kyvia 4's last form has its own animations: kyvia::EX_ANIMS on)
        let slot = n as usize + if self.kyvia.as_ref().is_some_and(|k| k.fight) { kyvia::EX_ANIMS } else { 0 };
        let named = self.anims.get(slot).is_some() && !(self.who == Who::Magus && n == 25);
        if af && named {
            self.set_anim(slot);
            if !self.epitaph && n == 12 {
                self.epitaph = true;
            }
        }
        self.deeds.push(Deed::Act { act: n, anim: af && named });
        if self.who == Who::Gorre && self.gorre.is_some() {
            self.gorre_order(n);
        }
    }

    fn set_anim(&mut self, slot: usize) {
        self.anim = slot;
        self.anim_pos = AnimPos::default();
    }

    fn frame_now(&self) -> u32 {
        self.anim_pos.now
    }

    fn party_annihilated(&self, pcs: &[Pc]) -> bool {
        !pcs.iter().any(|p| !p.dead)
    }

    fn valid(&self, pcs: &[Pc], t: Option<PlayerId>) -> Option<Pc> {
        t.and_then(|id| pcs.iter().find(|p| p.id == id).copied())
    }

    /// `ccCheckTarget(t) && !t->condition.dead`.
    fn alive_target(&self, pcs: &[Pc], t: Option<PlayerId>) -> bool {
        self.valid(pcs, t).is_some_and(|p| !p.dead)
    }

    /// `SelectTarget(type, radius)`: 0 the nearest (`ccSearchNearPerson`), 1 the farthest, 2
    /// the most HP, 3 the least. (The ability and condition kinds, 4-14, aren't any ported
    /// boss's: as 0.)
    fn select_target(&mut self, pcs: &[Pc], ty: i32, radius: f32) -> Option<PlayerId> {
        if pcs.len() == 1 && pcs[0].dead {
            self.target_dirc = self.yaw;
            self.move_dirc = self.yaw;
            return None;
        }
        let alive = pcs.iter().filter(|p| !p.dead && p.hp > 0);
        let pick = match ty {
            1 => pcs.iter().filter(|p| !p.dead).max_by(|a, b| dist(self.pos, a.pos).total_cmp(&dist(self.pos, b.pos))),
            // (the first strictly highest or lowest, as the game walks them)
            2..=11 => {
                let key = |p: &Pc| if ty < 4 { p.hp } else { p.abilities[((ty - 4) / 2) as usize] };
                let most = ty % 2 == 0;
                alive.fold(None::<&Pc>, |best, p| match best {
                    Some(b) if (most && key(p) <= key(b)) || (!most && key(p) >= key(b)) => Some(b),
                    _ => Some(p),
                })
            }
            _ => pcs.iter().filter(|p| !p.dead && dist(self.pos, p.pos) <= radius).min_by(|a, b| dist(self.pos, a.pos).total_cmp(&dist(self.pos, b.pos))),
        };
        pick.filter(|p| ty < 2 || radius == 0.0 || dist(self.pos, p.pos) <= radius).map(|p| p.id)
    }

    fn calc_target_info(&mut self, pcs: &[Pc]) {
        if let Some(p) = self.valid(pcs, self.target) {
            self.target_pos = p.pos;
            self.target_dirc = get_dirc(self.pos, p.pos);
            self.target_dist = dist(self.pos, p.pos);
        }
    }

    fn hold(&mut self, player: PlayerId, on: bool) {
        self.deeds.push(Deed::Hold { player, on });
    }

    fn lock_player(&mut self) {
        self.lock = true;
        self.deeds.push(Deed::Lock(true));
    }

    fn unlock_player(&mut self) {
        if self.lock {
            self.deeds.push(Deed::Lock(false));
        }
        self.lock = false;
    }

    fn spd_up(&mut self, ms: f32, rate: f32) {
        if self.move_spd < ms {
            self.move_spd += rate;
            if self.move_spd >= ms {
                self.move_spd = ms;
            }
        }
    }

    fn spd_down(&mut self, ms: f32, rate: f32) {
        if self.move_spd > ms {
            self.move_spd -= rate;
            if self.move_spd <= ms {
                self.move_spd = ms;
            }
        }
    }

    fn erase_target(&mut self) {
        self.erased = true;
    }

    fn entry_target(&mut self) {
        if !self.exit {
            self.erased = false;
        }
    }

    // ---- patterns ----

    /// Skeith's `SetPatMode`: its table, its first pattern run (the index that returns is
    /// dropped: the table's first entry runs again at the next change).
    fn set_pat_mode(&mut self, m: i32, pcs: &[Pc]) {
        self.pat = match m {
            0 => &SKEITH_NORMAL,
            1 => &SKEITH_SUPER,
            _ => &SKEITH_EPITAPH,
        };
        self.pat_index = 0;
        let pat = self.pat;
        self.exec_pattern_index(pat, 0, pcs);
        self.pat_mode = m;
    }

    fn exec_pattern(&mut self, pat: i32, p0: i32, pcs: &[Pc]) {
        let tbl = [pat, p0, 0, 0, -1];
        self.exec_pattern_index(&tbl, 0, pcs);
    }

    fn change_next_pattern(&mut self, pcs: &[Pc]) {
        if self.who == Who::Corbenik && self.corbenik_next(pcs) {
            return;
        }
        let tbl = self.pat;
        if tbl.get(self.pat_index) == Some(&-1) {
            self.pat_index = 0;
        }
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        if !self.epitaph {
            self.change_action(0, 1, true);
        } else {
            self.change_action(12, 3, true);
        }
        self.pat_index = self.exec_pattern_index(tbl, self.pat_index, pcs);
    }

    /// The boss's `ExecPatternIndex` (Skeith's, then the base's for the rest).
    fn exec_pattern_index(&mut self, tbl: &[i32], idx: usize, pcs: &[Pc]) -> usize {
        match self.who {
            Who::Skeith => self.skeith_pattern(tbl, idx, pcs),
            Who::Innis => self.base_pattern(tbl, idx, pcs), // (none: its own list)
            Who::Magus => self.magus_pattern(tbl, idx, pcs),
            Who::Fidchell => self.fidchell_pattern(tbl, idx, pcs),
            Who::Gorre => self.gorre_pattern(tbl, idx, pcs),
            Who::Macha => self.macha_pattern(tbl, idx, pcs),
            Who::Tarvos => self.tarvos_pattern(tbl, idx, pcs),
            Who::Corbenik => self.corbenik_pattern(tbl, idx, pcs),
            Who::Kyvia => idx,
        }
    }

    fn skeith_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
        let mut index = start;
        let mut action = tbl[index];
        index += 1;
        if action == -1 {
            index = 1;
            action = tbl[0];
        }
        self.pat_num = action;
        match action {
            2 => {
                let st = tbl[index];
                index += 1;
                self.set_stop_time(st);
                if st == -1 && !self.party_annihilated(pcs) {
                    self.set_stop_time(30);
                }
                if !self.epitaph {
                    self.change_action(0, 1, true);
                } else {
                    self.change_action(12, 3, true);
                }
            }
            1 => {
                if !self.epitaph {
                    self.change_action(4, 3, true);
                } else {
                    self.change_action(13, 3, true);
                }
            }
            14 => self.change_action(3, 3, true),
            15 => self.change_action(5, 3, true),
            16 => self.change_action(6, 3, true),
            9 | 10 | 11 => {
                if action == 9 || action == 10 {
                    let ty = tbl[index];
                    index += 1;
                    self.target = self.select_target(pcs, ty, 999999.0);
                }
                if !self.alive_target(pcs, self.target) {
                    self.target = self.select_target(pcs, 3, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, 30, pcs);
                        return start;
                    }
                }
                self.calc_target_info(pcs);
                let (id, on) = if action == 10 {
                    let s = [0x9D, 0x9E, 0xA0];
                    (s[(self.rng_pick() % 3) as usize], self.target)
                } else {
                    let id = tbl[index];
                    index += 1;
                    (id, if action == 9 { self.target } else { None })
                };
                self.deeds.push(Deed::Skill { on, id });
                self.skill_left = ticks::SKILL;
                self.exec_pattern(2, -2, pcs);
            }
            _ => return self.base_pattern(tbl, start, pcs),
        }
        index
    }

    /// `ccBoss::ExecPatternIndex`.
    fn base_pattern(&mut self, tbl: &[i32], start: usize, pcs: &[Pc]) -> usize {
        let mut index = start;
        let mut pattern = tbl[index];
        index += 1;
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        if pattern == -1 {
            pattern = tbl[0];
            index = 1;
        }
        self.pat_num = pattern;
        let neutral = |b: &mut Boss| {
            if !b.epitaph {
                b.change_action(0, 3, true);
            } else {
                b.change_action(12, 3, true);
            }
        };
        match pattern {
            2 => {
                let mut st = tbl[index];
                index += 1;
                if st == -1 && !self.party_annihilated(pcs) {
                    st = 30;
                }
                self.set_stop_time(st);
                neutral(self);
            }
            4 => self.change_action(18, 3, true),
            3 => self.change_action(16, 3, true),
            7 => self.change_action(8, 3, true),
            5 => self.change_action(17, 3, true),
            6 => {
                // toward the centre by the table's distance (rotated by centreDirc - pi/2)
                let d = tbl[index] as f32;
                index += 1;
                let a = self.center_dirc - FRAC_PI_2;
                self.dash_pos = [self.pos[0] + d * a.cos(), self.pos[1] + d * a.sin(), self.pos[2]];
                self.change_action(7, 3, true);
            }
            8 => neutral(self),
            9 | 11 => {
                let ty = tbl[index];
                let id = tbl[index + 1];
                index += 2;
                if pattern == 9 {
                    self.target = self.select_target(pcs, ty, 999999.0);
                    if !self.alive_target(pcs, self.target) {
                        self.exec_pattern(2, 30, pcs);
                        return start;
                    }
                    self.calc_target_info(pcs);
                }
                self.deeds.push(Deed::Skill { on: if pattern == 9 { self.target } else { None }, id });
                self.skill_left = ticks::SKILL;
                self.exec_pattern(2, 30, pcs);
            }
            12 => {
                let id = tbl[index];
                index += 1;
                for p in pcs.iter().filter(|p| !p.dead) {
                    self.deeds.push(Deed::Skill { on: Some(p.id), id });
                }
                self.skill_left = ticks::SKILL;
                self.exec_pattern(2, -2, pcs);
            }
            _ => {
                if !self.epitaph {
                    self.change_action(0, 1, true);
                } else {
                    self.change_action(12, 3, true);
                }
            }
        }
        index
    }

    /// A draw of this tick's (`ccRand`): the tick's own value first, then further ones made from
    /// it, so two picks in one tick (a random target, then a spell) differ.
    fn rng_pick(&mut self) -> u32 {
        let v = self.rng_value.unwrap_or(0);
        self.rng_value = Some(v.wrapping_mul(1103515245).wrapping_add(12345) >> 8);
        v & 0x7FFF
    }
}

impl Boss {
    /// One fixed tick of the boss's thread (`ccBoss::Main` and the boss's own `Main`).
    pub fn tick(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        if self.exit {
            return;
        }
        if self.scene_hold > 0 {
            self.scene_hold -= 1;
            return;
        }
        // (Tarvos's drain takes nothing and its scene stops the game's world: it waits, as it
        // is, for the drain's end)
        if self.who == Who::Tarvos && self.drain_took && !self.epitaph {
            return;
        }
        // CalcReal(0): the protection count runs down; the gauge comes back at half, then 3/4
        if self.pp_count > 0 && self.pp >= 0 {
            self.pp_count -= 1;
            if self.pp_count <= 0 {
                self.pp_count = 0;
                self.pp_restore = (self.pp_restore + 1).min(2);
                self.pp = if self.pp_restore >= 2 { self.max_pp * 3 / 4 } else { self.max_pp / 2 };
            }
        }
        self.calc_target_info(pcs);
        self.center_dist = dist(self.pos, self.center);
        self.center_dirc = get_dirc(self.pos, self.center);
        if self.stop {
            self.stop_count += 1;
            if self.stop_count > 60 {
                self.stop_count = 0;
                self.stop = false;
            }
            self.move_spd = 0.0;
        } else {
            self.stop_count = 0;
        }
        if self.skill_left > 0 {
            self.skill_left -= 1;
        }
        if self.who == Who::Innis {
            self.innis_tick(pcs, rng);
        } else if self.who == Who::Magus {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.magus_tick(pcs, rng);
        } else if self.who == Who::Fidchell {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.fidchell_tick(pcs, rng);
        } else if self.who == Who::Gorre {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.gorre_tick(pcs, rng);
        } else if self.who == Who::Macha {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.macha_tick(pcs);
        } else if self.who == Who::Tarvos {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.tarvos_tick(pcs, rng);
        } else if self.who == Who::Corbenik {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.corbenik_tick(pcs, rng);
        } else if self.who == Who::Kyvia {
            self.kyvia_tick(pcs, rng);
        } else {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.think(pcs, rng);
            self.action(pcs);
        }
        if self.lock {
            for p in pcs {
                if !self.held.contains(&p.id) {
                    self.held.push(p.id);
                    self.hold(p.id, true);
                }
            }
        } else if !self.held.is_empty() {
            for p in std::mem::take(&mut self.held) {
                self.hold(p, false);
            }
        }
        // Move
        if self.move_spd != 0.0 {
            self.pos[0] += self.move_spd * self.move_dirc.sin();
            self.pos[1] -= self.move_spd * self.move_dirc.cos();
        }
        for k in 0..3 {
            self.pos[k] += self.move_vec[k];
        }
        // PreDrawAnm
        if let Some(a) = self.anims.get(self.anim).filter(|_| !self.anim_held) {
            self.anm_status = self.anim_pos.forward(a, self.anim_spd).0;
        }
        // Skeith's Main: the protection count holds while it locks the players or hides
        if self.who == Who::Skeith && (self.lock || self.erased) && !self.epitaph && self.pp_count > 0 {
            self.pp_count += 1;
        }
        if self.who == Who::Innis {
            self.innis_after(pcs);
        }
        if self.who == Who::Magus {
            self.magus_after(pcs);
        }
        if self.who == Who::Fidchell {
            self.fidchell_after();
        }
        if self.who == Who::Gorre {
            self.rng_value = Some(rng.cc_rand() as u32);
            self.gorre_after(pcs, rng);
        }
        if self.who == Who::Macha {
            self.macha_after();
        }
        if self.who == Who::Tarvos {
            self.tarvos_after();
        }
        if self.who == Who::Corbenik {
            self.corbenik_after();
        }
        if self.who == Who::Kyvia {
            self.kyvia_after(pcs, rng);
        }
    }

    /// Magus's leaves' HP (`ccGetBossParam(11)`).
    pub fn init_leaves(&mut self, hp: i32) {
        if let Some(m) = self.magus.as_mut() {
            for l in &mut m.leaves {
                l.hp = hp;
                l.max_hp = hp;
            }
        }
    }

    /// The stream its Data Drain's scene is (`OpenDrainMenu`): Skeith 20, Innis 42, Magus 46,
    /// Fidchell 68.
    pub fn drain_stream(&self) -> i32 {
        match self.who {
            Who::Skeith => 20,
            Who::Innis => 42,
            Who::Magus => 46,
            Who::Fidchell => 68,
            Who::Gorre => 72,
            Who::Macha => macha::DRAIN_STREAM,
            Who::Tarvos => tarvos::DRAIN_STREAM,
            Who::Corbenik | Who::Kyvia => 0,
        }
    }

    fn think(&mut self, pcs: &[Pc], rng: &mut impl CcRand) {
        match self.act {
            0 => self.think_neutral(pcs),
            1 | 2 => {
                self.think_neutral(pcs);
                if self.frame_now() == 0 {
                    self.change_action(0, 1, false);
                }
            }
            3 => self.cross_atk(pcs),
            4 => self.wave_atk(pcs),
            5 => self.drain_atk(pcs),
            6 => self.magic_atk(pcs),
            12 => self.think_epitaph_neutral(pcs),
            13 => self.epitaph_wave(pcs),
            18 => self.think_chase(pcs),
            16 => self.think_escape(pcs),
            17 => self.think_return(pcs),
            7 => self.think_dash(pcs),
            8 => self.think_wander(pcs),
            11 | 14 => {}
            _ => self.change_action(0, 0, true),
        }
        let _ = rng;
    }

    fn action(&mut self, pcs: &[Pc]) {
        match self.act {
            11 => {
                self.cheat_hp = false;
                self.set_pat_mode(2, pcs);
                self.change_action(12, 3, true);
                self.move_spd = 0.0;
            }
            14 => match self.proc {
                0 => {
                    self.move_spd = 0.0;
                    self.move_vec = [0.0; 3];
                    self.erased = true; // (ccDeleteCmnd)
                    self.effect_left = ticks::DEAD;
                    self.proc += 1;
                }
                1 => {
                    if self.effect_left > 0 {
                        self.effect_left -= 1;
                    }
                    if self.anm_status && self.effect_left == 0 {
                        self.proc += 1;
                    }
                }
                2 => {
                    let c = self.count;
                    self.count += 1;
                    if c >= 30 {
                        self.exit = true;
                        self.deeds.push(Deed::Exit);
                    }
                }
                _ => {}
            },
            9 | 10 | 19 => self.change_action(0, 0, true),
            _ => {}
        }
    }

    /// The stop time a neutral think waits out (`m_stopTime`): true while it waits.
    fn waiting(&mut self) -> bool {
        if self.stop_time > 0 {
            let c = self.stop_counter;
            self.stop_counter += 1;
            if c <= self.stop_time {
                return true;
            }
            self.stop_time = 0;
        } else if self.stop_time == -1 {
            return true;
        } else if self.stop_time == -2 {
            if self.skill_left > 0 {
                return true;
            }
            self.stop_time = 0;
        }
        false
    }

    fn think_neutral(&mut self, pcs: &[Pc]) {
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        if self.waiting() {
            return;
        }
        self.target = self.select_target(pcs, 0, 999999.0);
        if self.valid(pcs, self.target).is_some() {
            self.calc_target_info(pcs);
            self.change_next_pattern(pcs);
        }
    }

    fn think_epitaph_neutral(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        self.move_spd = 0.0;
        self.move_vec = [0.0; 3];
        self.yaw = set_dirc(self.yaw, self.move_dirc, 0x100);
        if self.waiting() {
            return;
        }
        self.target = self.select_target(pcs, 0, 999999.0);
        if self.valid(pcs, self.target).is_some() {
            self.calc_target_info(pcs);
            if self.pat_num == 8 && count < 300 && self.target_dist > 900.0 {
                return;
            }
            self.change_next_pattern(pcs);
        }
    }

    fn epitaph_wave(&mut self, _pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.wave = Some(AnimPos::default());
                self.proc += 1;
            }
            1 => {
                if self.frame_now() >= 29 {
                    let done = self.forward_wave();
                    if self.anm_status && done {
                        self.change_action(12, 3, true);
                        return;
                    }
                }
                let c = self.count;
                self.count += 1;
                if c == 30 {
                    self.deeds.push(Deed::Damage { skill: 1, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                }
            }
            _ => {}
        }
    }

    /// The wave's animation a step (at 0x200, as PreDrawAnm sets it): true once it has ended.
    fn forward_wave(&mut self) -> bool {
        let (Some(w), Some(a)) = (self.wave.as_mut(), self.wave_anim.as_ref()) else { return true };
        w.forward(a, 512).0
    }

    fn think_chase(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        match self.proc {
            0 => {
                self.spd_up(150.0, 150.0);
                self.erase_target();
                self.target = self.select_target(pcs, 0, 999999.0);
                self.calc_target_info(pcs);
                self.proc += 1;
            }
            1 => {
                if self.valid(pcs, self.target).is_some() {
                    self.move_dirc = self.target_dirc;
                    if self.target_dist < 400.0 {
                        self.change_next_pattern(pcs);
                        self.entry_target();
                        return;
                    }
                } else {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if self.valid(pcs, self.target).is_none() {
                        self.exec_pattern(2, -1, pcs);
                        self.entry_target();
                        return;
                    }
                    self.calc_target_info(pcs);
                }
                if cnt >= 90 {
                    self.proc += 1;
                }
                self.yaw = self.move_dirc;
            }
            _ => self.entry_target(),
        }
    }

    fn valid_area(&self) -> bool {
        match self.who {
            Who::Skeith | Who::Innis => dist(self.pos, self.center) < 1500.0,
            Who::Magus => self.magus_valid_area(),
            Who::Fidchell => self.fidchell_valid_area(),
            Who::Gorre => self.gorre_valid_area(),
            Who::Macha => self.macha_valid_area(),
            Who::Tarvos => self.tarvos_valid_area(),
            Who::Corbenik => self.corbenik_valid_area(),
            Who::Kyvia => true,
        }
    }

    fn think_escape(&mut self, pcs: &[Pc]) {
        let cnt = self.count;
        self.count += 1;
        if cnt > 90 {
            self.entry_target();
            self.change_next_pattern(pcs);
            return;
        }
        if self.stop {
            self.move_spd = 0.0;
            return;
        }
        if cnt == 0 {
            self.move_dirc = self.center_dirc;
            self.dash_pos[2] = self.center_dirc; // (m_actDirc[2])
        }
        let base = self.dash_pos[2];
        self.move_dirc = if self.proc != 0 { FRAC_PI_6 + base } else { base - FRAC_PI_6 };
        if cnt & 0x1F == 0 {
            self.proc ^= 1;
        }
        // (the game's limit: above pi it comes down; below pi it goes up, a full turn)
        if self.move_dirc > PI {
            self.move_dirc -= TAU;
        } else if self.move_dirc < PI {
            self.move_dirc += TAU;
        }
        self.move_spd = 35.0;
        if !self.valid_area() {
            self.change_next_pattern(pcs);
            self.entry_target();
        }
    }

    fn think_return(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                self.erase_target();
                self.spd_up(100.0, 100.0);
                self.move_dirc = self.center_dirc;
                self.proc += 1;
            }
            1 => {
                if self.center_dist < 400.0 {
                    self.move_spd = 0.0;
                    self.move_vec = [0.0; 3];
                    self.entry_target();
                    self.change_next_pattern(pcs);
                }
            }
            _ => {}
        }
    }

    fn think_wander(&mut self, pcs: &[Pc]) {
        if self.stop {
            self.move_spd = 0.0;
            return;
        }
        self.move_spd = 45.0;
        let c = self.count;
        self.count += 1;
        if c > 60 || !self.valid_area() {
            self.change_next_pattern(pcs);
            return;
        }
        if self.proc == 0 {
            self.move_dirc = PI + self.target_dirc;
            if !self.alive_target(pcs, self.target) {
                self.target = self.select_target(pcs, 0, 999999.0);
                if !self.alive_target(pcs, self.target) {
                    self.move_dirc = self.center_dirc;
                } else {
                    self.calc_target_info(pcs);
                    self.move_dirc = self.center_dirc + PI;
                }
            }
            if self.move_dirc < PI {
                self.move_dirc += TAU;
            } else if self.move_dirc > PI {
                self.move_dirc -= TAU;
            }
            self.proc += 1;
        }
    }

    fn think_dash(&mut self, pcs: &[Pc]) {
        self.spd_up(50.0, 50.0);
        if self.proc == 0 {
            self.erase_target();
            self.proc += 1;
        }
        match self.proc {
            1 => {
                if self.count > 120 {
                    self.proc += 1;
                    return;
                }
                self.move_dirc = get_dirc(self.pos, self.dash_pos);
                if dist(self.pos, self.dash_pos) < 200.0 {
                    self.proc += 1;
                }
                self.yaw = self.move_dirc;
                self.count += 1;
            }
            2 => {
                self.entry_target();
                self.change_next_pattern(pcs);
            }
            _ => {}
        }
    }

    fn cross_atk(&mut self, pcs: &[Pc]) {
        if self.alive_target(pcs, self.target) {
            let t = self.target.unwrap();
            if !self.held.contains(&t) {
                self.held.push(t);
                self.hold(t, true);
            }
            if self.frame_now() == 40 {
                self.deeds.push(Deed::Damage { skill: 0, aim: Aim::Player(t), atk: None, drain: [0, 0] });
                self.held.retain(|&p| p != t);
                self.hold(t, false);
            }
        }
        if self.anm_status {
            self.change_next_pattern(pcs);
        } else {
            self.spd_down(0.0, 5.0);
            self.yaw = set_dirc(self.yaw, self.target_dirc, 0x100);
        }
    }

    fn wave_atk(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                let c = self.count;
                self.count += 1;
                if 72 < c {
                    self.wave = Some(AnimPos::default());
                    self.count = 0;
                    self.proc += 1;
                }
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 25 {
                    self.deeds.push(Deed::Damage { skill: 1, aim: Aim::At(self.pos), atk: None, drain: [0, 0] });
                }
                let done = self.forward_wave();
                if self.anm_status && done {
                    self.change_next_pattern(pcs);
                }
            }
            _ => {}
        }
        self.spd_down(0.0, 5.0);
    }

    fn drain_atk(&mut self, pcs: &[Pc]) {
        let count = self.count;
        self.count += 1;
        if self.proc == 0 {
            self.target = self.select_target(pcs, 0, 999999.0);
            if self.valid(pcs, self.target).is_none() {
                self.target = self.select_target(pcs, 0, 999999.0);
                if self.target.is_none() {
                    self.change_next_pattern(pcs);
                    return;
                }
            }
            self.calc_target_info(pcs);
            self.lock_player();
            self.count = 0;
            self.proc += 1;
        }
        match self.proc {
            1 => {
                if count == 45 {
                    if let Some(t) = self.target {
                        self.deeds.push(Deed::Drain(t));
                    }
                    self.effect_left = ticks::DRAIN_SCENE;
                    self.count = 0;
                    self.proc += 1;
                }
            }
            2 => {
                if self.effect_left > 0 {
                    self.effect_left -= 1;
                } else {
                    let c = self.count;
                    self.count += 1;
                    if c >= 2 {
                        if let Some(t) = self.valid(pcs, self.target) {
                            self.deeds.push(Deed::Drained(t.id));
                        }
                        self.unlock_player();
                        self.change_next_pattern(pcs);
                    }
                }
            }
            _ => {}
        }
        self.spd_down(0.0, 5.0);
    }

    fn magic_atk(&mut self, pcs: &[Pc]) {
        match self.proc {
            0 => {
                if self.valid(pcs, self.target).is_none() {
                    self.target = self.select_target(pcs, 0, 999999.0);
                    if self.valid(pcs, self.target).is_none() {
                        self.change_next_pattern(pcs);
                        return;
                    }
                    self.calc_target_info(pcs);
                }
                self.lock_player();
                self.erase_target();
                self.set_anim(22);
                self.proc += 1;
            }
            1 => {
                let c = self.count;
                self.count += 1;
                if c == 30 {
                    self.effect_left = ticks::FORCE;
                    self.proc += 1;
                }
            }
            2 => {
                self.count += 1;
                if self.effect_left > 0 {
                    self.effect_left -= 1;
                } else {
                    self.effect_left = ticks::RING;
                    self.count = 0;
                    self.proc += 1;
                }
            }
            3 => {
                if self.effect_left > 0 {
                    self.effect_left -= 1;
                } else {
                    self.effect_left = ticks::ICE;
                    self.proc += 1;
                }
            }
            4 => {
                self.count += 1;
                if self.effect_left > 0 {
                    self.effect_left -= 1;
                } else {
                    self.entry_target();
                    self.unlock_player();
                    self.deeds.push(Deed::Damage { skill: 2, aim: Aim::At(self.target_pos), atk: None, drain: [0, 0] });
                    self.change_next_pattern(pcs);
                }
            }
            _ => {}
        }
    }

    // ---- what happens to it ----

    /// A hit's HP damage (`Affect` 1, or 3 a poison tick) after the damage rule, `parity` the
    /// game's frame count's lowest bit (which of its two hurt animations).
    pub fn struck(&mut self, t: i32, dmg: i32, pcs: &[Pc], parity: bool) {
        if self.who == Who::Gorre {
            return self.gorre_struck(t, dmg, pcs, parity);
        }
        if self.who == Who::Macha {
            return self.macha_struck(t, dmg, pcs, parity);
        }
        if self.who == Who::Corbenik {
            return self.corbenik_struck(t, dmg, pcs, parity);
        }
        if self.who == Who::Kyvia {
            return; // (its body: never a target; its core and minions are its parts)
        }
        if self.forbid == 2 || self.lock {
            return;
        }
        if self.party_annihilated(pcs) || dmg < 0 {
            return;
        }
        let mut hp = self.hp;
        if self.cheat_hp {
            hp -= dmg / 10;
            if hp < self.max_hp / 2 {
                hp = self.max_hp / 2;
            }
        } else {
            hp -= dmg;
        }
        if hp <= 0 {
            hp = 0;
            self.change_action(14, 2, true);
        } else if t == 1 {
            self.change_action(if parity { 1 } else { 2 }, 0, true);
        }
        self.hp = hp;
        if self.who == Who::Magus {
            self.magus_struck();
        }
        if self.who == Who::Fidchell {
            self.fidchell_struck(pcs);
        }
        if self.who == Who::Tarvos {
            self.tarvos_struck(pcs);
        }
        // Skeith: half its gauge filled, its super patterns
        if self.who == Who::Skeith && self.pat_mode == 0 && self.pp >= self.max_pp >> 1 {
            self.set_pat_mode(1, pcs);
        }
    }

    /// A heal (`Affect` 7, 9).
    pub fn healed(&mut self, amount: i32) {
        // (Corbenik's second stage takes its root drain's HP while it locks the players)
        let root_drain = self.who == Who::Corbenik && self.act == 22;
        if !root_drain && (self.forbid == 2 || self.lock) {
            return;
        }
        self.hp = (self.hp + amount).min(self.max_hp);
    }

    /// Kite's Data Drain (`Affect` 13): Skeith's Epitaph. Refused (false) unless its protection
    /// is broken, as the Data Drain menu offers it only then.
    pub fn drained(&mut self) -> bool {
        if self.forbid == 2 || self.lock || self.pp_count <= 0 || self.epitaph {
            return false;
        }
        self.drain_took = true;
        // (Tarvos's Affect 13 does nothing: its Epitaph comes when the drain ends)
        if self.who != Who::Tarvos {
            self.change_action(11, 2, true);
        }
        true
    }

    /// Whether a drain took, so its end counts (`Affect` 21).
    pub fn drain_took(&self) -> bool {
        self.epitaph || (self.who == Who::Tarvos && self.drain_took)
    }

    /// The Data Drain's end (`Affect` 21, its menu closing): a tenth of its HP, as most too, its
    /// gauge gone (-1); Skeith 4500. Taken whatever it's doing.
    pub fn drain_ended(&mut self, pcs: &[Pc]) {
        if self.who == Who::Tarvos {
            // (ccBoss07::Affect: nothing at all while it locks the players)
            if self.lock {
                return;
            }
            self.tarvos_drain_ended(pcs);
            self.pp = -1;
            self.pp_count = 0;
            return;
        }
        self.hp = self.max_hp / 10;
        self.max_hp /= 10;
        self.pp = -1;
        self.pp_count = 0;
        if self.who == Who::Skeith || self.who == Who::Magus {
            self.max_hp = 4500;
            self.hp = 4500;
        }
        if self.who == Who::Magus {
            self.anim_spd = 256;
        }
        if self.who == Who::Fidchell {
            self.max_hp = 5000;
            self.hp = 5000;
        }
        if self.who == Who::Gorre {
            self.max_hp = 6000;
            self.hp = 6000;
        }
    }

    /// Held by a player's spell (`Affect` 5) or let go (6).
    pub fn held(&mut self, on: bool) {
        // (Tarvos's Main lets go of a hold each tick)
        if self.forbid == 2 || self.lock || self.who == Who::Tarvos {
            return;
        }
        self.stop = on;
    }

    pub fn take_deeds(&mut self) -> Vec<Deed> {
        std::mem::take(&mut self.deeds)
    }

    /// The boss's look for the damage rule's target side (`ccBossParam`): its gauge and count.
    pub fn gauge(&self) -> (i32, i32) {
        (self.pp, self.pp_count)
    }

    pub fn set_gauge(&mut self, pp: i32, count: i32) {
        self.pp = pp;
        self.pp_count = count;
    }

    pub fn anim(&self) -> u8 {
        self.anim as u8
    }
}
