//! The story's interpreter (docs/mmo-server.md, milestone 7c): evmng.cpp's `ccEvent::Execute`
//! for what it changes in the story, over `imoq_data::story::Story`.
//!
//! The game runs a step's actions at one of three levels: 0 skips them (a step not taken), 1 is
//! flags only (`ccEventFlagSet`, the online catch-up), 2 plays the step (scenes, messages, menus,
//! world actions) and changes the story as it does. A few opcodes change the story differently at
//! 2 than at 1 (a BBS post or mail arrives new, not read), so `Level::Play` is level 2's story
//! changes and `Level::Flags` level 1's. What level 2 does to the world (spawns, warps, targets,
//! area codes) is milestone 7e's, and the scenes stay on the players' games.
//!
//! Changes outside the story (items, gold, skills, the crisis, the last town, talk counts and
//! friendship, all the character's) are returned as `Effect`s for the server to apply.

use imoq_data::events::{Command, Events, Script, BANK};
use imoq_data::story::{field, Story, Table};
use imoq_data::world::WorldTables;

/// Which of `Execute`'s levels.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Level {
    /// Level 1: flags only.
    Flags,
    /// Level 1 for a step a player missed, to keep up with their party's story: a protected gate's
    /// step (0x7c) leaves their virus cores and the gate as they are, as playing it does.
    CatchUp,
    /// Level 2's story changes: the step plays in the players' games.
    Play,
}

/// A change to the character outside the story.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Effect {
    /// `AddItem` (0x5d, 0x5e) of anything but a key item: `code` the character (0 Kite).
    Item { code: i32, category: i32, id: i32, num: i32 },
    /// `DelItem` (0x5f) of anything but a key item.
    TakeItem { code: i32, category: i32, id: i32, num: i32 },
    /// 0x5e at level 2: the GetItem menu gives the item (`category << 16 | id`).
    GetItemMenu { category: i32, id: i32 },
    /// 0x60: gold to a character, kept within 0 and 9,999,999.
    Gold { code: i32, num: i32 },
    /// 0x73.
    Crisis(i32),
    /// 0x7e, the bracelet: Kite's colour 1 and skill 2.
    Bracelet,
    /// 0x8e (`code` 1 in parody mode counts 0).
    TalkNum { code: i32, num: i32 },
    /// 0x95.
    Friendship { code: i32, num: i32 },
    /// 0x9b.
    LastTown(i32),
    /// 0x75 at level 2 (`SetEventPos`): an event position, for the entries after it. `floor` and
    /// `block` 9999 or more: `pos` (game units, the script's times 10) is from the player (Kite) as the entry is made.
    EventPos { floor: i32, block: i32, num: i32, dirc: i32, pos: [i32; 3] },
    /// 0xb at level 2 (`AddEntry`): a character (types 0-2), an NPC or merchant (3, 4), an enemy
    /// (5, 6: `code` its kind, `param` how many) or a boss (7) at event position `marker`.
    Entry { ty: i32, code: i32, marker: i32, param: i32 },
    /// 0xc at level 2 (`AddEntryMc`): a magic portal at event position `marker` holding
    /// `param` (at least 1) enemies of kind `code` (`ty` 0) or the box `code` (`ty` 1).
    Portal { ty: i32, code: i32, marker: i32, param: i32 },
    /// A location of the player's Archipelago slot reached (its id: `Held`).
    Found(u32),
    /// The ending their Archipelago slot plays for.
    Goal,
}

/// What an Archipelago room holds back of a player's story (archipelago/DEVELOPERS.md): the slot's
/// event locations, `group * 100000 + category * 1000 + id + 1` (+ 10000000 for Vol. 4's groups,
/// 300 and up). What an event would give there the
/// room sends instead; reaching it is a find. A keyword (category 16) or member address (17) the
/// room holds is held back from every event, not only the one that's its location. As the game
/// does it (port/game/archipelago.cpp: PC_ApGift, PC_ApKeyword, PC_ApMember, PC_ApEnding).
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Held {
    locations: std::collections::BTreeSet<u32>,
    keywords: std::collections::BTreeSet<i32>,
    members: std::collections::BTreeSet<i32>,
    /// The bracelet's Data Drain comes from the room.
    pub drain: bool,
    /// The event group whose ending is the goal (0: none).
    pub ending: i32,
}

impl Held {
    const KEYWORD: i32 = 16;
    const MEMBER: i32 = 17;
    /// Ids that aren't events' (statues, chests, milestones: the game's to tell). Vol. 4's events are past them.
    const OTHERS: std::ops::Range<u32> = 30_000_000..40_000_000;

    pub fn new(locations: impl IntoIterator<Item = u32>, drain: bool, ending: i32) -> Held {
        let mut h = Held { drain, ending, ..Default::default() };
        for l in locations {
            if l == 0 || Held::OTHERS.contains(&l) {
                continue;
            }
            let (category, id) = (((l - 1) / 1000 % 100) as i32, ((l - 1) % 1000) as i32);
            match category {
                Held::KEYWORD => drop(h.keywords.insert(id)),
                Held::MEMBER => drop(h.members.insert(id)),
                _ => {}
            }
            h.locations.insert(l);
        }
        h
    }

    /// How many of the slot's locations are events'.
    pub fn len(&self) -> usize {
        self.locations.len()
    }

    pub fn is_empty(&self) -> bool {
        self.locations.is_empty()
    }

    fn at(&self, grp: i32, category: i32, id: i32) -> Option<u32> {
        if grp < 0 || !(0..100).contains(&category) || !(0..1000).contains(&id) {
            return None;
        }
        let vol4 = if grp >= 300 { 10_000_000 } else { 0 };
        let l = (grp * 100_000 + category * 1000 + id + 1 + vol4) as u32;
        self.locations.contains(&l).then_some(l)
    }

    /// The location an event's gift to Kite is, if it's one.
    fn gift(&self, grp: i32, c: &Command) -> Option<u32> {
        let category = arg(c, "category");
        (arg(c, "code") == 0 && (0..=15).contains(&category)).then(|| self.at(grp, category, arg(c, "id"))).flatten()
    }
}

/// What the interpreter reads besides the story.
pub struct Ctx<'a> {
    pub world: &'a WorldTables,
    /// The save's `parodyFlag`.
    pub parody: bool,
}

/// `ccEventStepBit`: steps skip the two status bits once past the retail 62.
pub fn step_bit(step: usize) -> usize {
    if step < 62 {
        step
    } else {
        step + 2
    }
}

const COMPLETE: usize = 62;
const FINISHED: usize = 63;

fn arg(c: &Command, name: &str) -> i32 {
    c.arg(name).unwrap_or(0) as i32
}

/// Whether a step takes Kite off the target list before anything else about it: MenuBan (0x12)
/// before any MenuClr (0x13) or 0x42 (a character put on the list or off).
pub fn begins_banned(actions: &[imoq_data::events::Command]) -> bool {
    actions.iter().find(|c| matches!(c.tag, 0x12 | 0x13 | 0x42)).is_some_and(|c| c.tag == 0x12)
}

/// Whether a step brings the story's boss in (0xb, an entry of type 7: ccBossEntryStart).
pub fn brings_boss(actions: &[Command]) -> bool {
    actions.iter().any(|c| c.tag == 0xb && arg(c, "type") == 7)
}

/// What a step gives Kite from his bag's point of view (0x5d, 0x5e to character 0): (category,
/// id, count). The server credits these as gains where it keeps the bag (7e1). Key items
/// (category 15) are in the bag the game reports too, one of each (the hidden ground's). Not what
/// an Archipelago room holds.
pub fn gains(actions: &[Command], grp: i32, held: &Held) -> Vec<(i32, i32, i32)> {
    actions
        .iter()
        .filter(|c| c.kind == imoq_data::events::Kind::Action && (c.tag == 0x5d || c.tag == 0x5e))
        .filter(|c| arg(c, "code") == 0 && held.gift(grp, c).is_none())
        .map(|c| (arg(c, "category"), arg(c, "id"), if c.tag == 0x5e || arg(c, "category") == 15 { 1 } else { arg(c, "num").max(1) }))
        .collect()
}

/// The key items a step gives Kite or takes from him (0x5d, 0x5e, 0x5f): the story's own counts.
pub fn key_items(actions: &[Command]) -> impl Iterator<Item = i32> + '_ {
    actions
        .iter()
        .filter(|c| c.kind == imoq_data::events::Kind::Action && matches!(c.tag, 0x5d..=0x5f))
        .filter(|c| arg(c, "code") == 0 && arg(c, "category") == 15)
        .map(|c| arg(c, "id"))
}

/// The items the event scripts want of Kite, and the events that do: a step waits for him to hold
/// one (condition 33) or takes one from him (0x5f). By item code (category << 16 | id).
pub fn wanted_items(events: &Events) -> std::collections::BTreeMap<i32, Vec<i32>> {
    use imoq_data::events::Kind;
    let mut out: std::collections::BTreeMap<i32, Vec<i32>> = Default::default();
    for (&grp, script) in &events.scripts {
        for c in script.steps.iter().flat_map(|s| s.conditions.iter().chain(&s.actions)) {
            let wants = match c.kind {
                // (`item_condition`: at least one, or exactly so many)
                Kind::Condition => c.tag == 33 && arg(c, "num") >= 1 && arg(c, "comp") != 2,
                Kind::Action => c.tag == 0x5f,
                Kind::Context => false,
            };
            if wants && arg(c, "code") == 0 {
                let of = out.entry(arg(c, "category") << 16 | arg(c, "id")).or_default();
                if !of.contains(&(grp as i32)) {
                    of.push(grp as i32);
                }
            }
        }
    }
    out
}

/// Whether a story is on an event: its header lets it run, a step of it is done, and it isn't.
pub fn on_event(story: &Story, ctx: &Ctx, facts: &Facts, events: &Events, grp: i32) -> bool {
    let Some(script) = events.scripts.get(&(grp as usize)) else { return false };
    !story.event_bit(grp, COMPLETE)
        && !story.event_bit(grp, FINISHED)
        && (0..script.steps.len()).any(|ev| story.event_bit(grp, step_bit(ev)))
        && check_open(story, ctx, facts, &CurrentOpen::default(), grp, -1, &script.header)
}

/// `ccEvent::Execute` of one step's actions (`grp`, step `ev`) at a level. Returns the effects
/// outside the story. The step's own flag is set unless an action says it repeats (0x4).
pub fn execute(story: &mut Story, ctx: &Ctx, grp: i32, ev: usize, actions: &[Command], level: Level) -> Vec<Effect> {
    execute_held(story, ctx, grp, ev, actions, level, &Held::default())
}

/// `execute` for a player whose Archipelago room holds things back (`held`).
pub fn execute_held(story: &mut Story, ctx: &Ctx, grp: i32, ev: usize, actions: &[Command], level: Level, held: &Held) -> Vec<Effect> {
    let play = level == Level::Play;
    let mut out = Vec::new();
    let mut fset = true;
    for c in actions {
        match c.tag {
            0x1 => {
                let i = arg(c, "grp");
                let ig = if i < 0 { grp } else { i };
                story.set_event_bit(ig, FINISHED, true);
                if i == -2 {
                    story.set_event_bit(ig, COMPLETE, true);
                }
            }
            0x2 => {
                let num = arg(c, "num");
                if num >= 0 {
                    story.set_event_bit(grp, step_bit(num as usize), true);
                } else {
                    for i in 0..ev {
                        story.set_event_bit(grp, step_bit(i), true);
                    }
                }
            }
            0x3 => story.set_event_bit(grp, step_bit(arg(c, "num").max(0) as usize), false),
            0x4 => fset = false,
            0x66 => story.set_desktop_unlocked(field::WALLPAPERS, Table::Wallpaper, arg(c, "num")),
            0x67 => story.set_desktop_unlocked(field::BGMS, Table::Bgm, arg(c, "num")),
            0x68 | 0x6a => {
                let (th, msg) = (arg(c, "thread"), arg(c, "msg"));
                if !play {
                    story.set_bbs(th, msg, 3);
                } else if story.bbs(th, msg) == 0 {
                    story.set_bbs(th, msg, if c.tag == 0x68 { 1 } else { 7 }); // (0x6a: 7)
                }
            }
            0x69 => story.set_bbs(arg(c, "thread"), arg(c, "msg"), 0),
            0x6b | 0x6c | 0x6d => {
                let msg = arg(c, "msg");
                let ok = match c.tag {
                    0x6c => story.clears() <= grp / 50 / 2, // (clearFlag <= the group's volume)
                    0x6d => story.i32_at(field::MEMBER_SAVE) >> arg(c, "code") & 1 != 0,
                    _ => true,
                };
                if ok {
                    if !play {
                        story.read_new_mail(msg);
                    } else if story.mail_status(msg) == 0 {
                        story.new_mail(msg);
                    }
                }
            }
            0x6e => story.set_mail_status(arg(c, "msg"), 0),
            0x6f => {
                let n = arg(c, "news");
                if story.web_news(n) == 0 {
                    story.set_web_news(n, 1);
                }
            }
            0x70 => story.set_web_news(arg(c, "news"), 0),
            0x50 if held.members.contains(&arg(c, "code")) => out.extend(held.at(grp, Held::MEMBER, arg(c, "code")).map(Effect::Found)),
            0x4f | 0x50 => {
                let bit = 1 << arg(c, "code");
                or_i32(story, field::MEMBER_FLAG, bit);
                or_i32(story, field::MEMBER_EXP, bit);
            }
            0x51 => {
                let bit = 1 << arg(c, "code");
                or_i32(story, field::MEMBER_CALL, bit);
                if story.i32_at(field::MEMBER_CALL) < 0 {
                    or_i32(story, field::MEMBER_CALL_STORE, bit);
                }
            }
            0x52 => {
                let bit = 1 << arg(c, "code");
                if story.i32_at(field::MEMBER_CALL) >= 0 {
                    or_i32(story, field::MEMBER_CALL, bit);
                } else {
                    or_i32(story, field::MEMBER_CALL_STORE, bit);
                }
            }
            0x53 => {
                let bit = 1 << arg(c, "code");
                and_i32(story, field::MEMBER_CALL, !bit);
                if story.i32_at(field::MEMBER_CALL) < 0 {
                    and_i32(story, field::MEMBER_CALL_STORE, !bit);
                }
            }
            0x54 => {
                // StorePartyMemberCall, then every member's address cleared (bits 0-20)
                let call = story.i32_at(field::MEMBER_CALL);
                story.set_i32(field::MEMBER_CALL_STORE, call);
                story.set_i32(field::MEMBER_CALL, (call | i32::MIN) & !0x1F_FFFF);
            }
            0x55 => {
                let store = story.i32_at(field::MEMBER_CALL_STORE);
                story.set_i32(field::MEMBER_CALL, store);
                story.set_i32(field::MEMBER_CALL_STORE, 0);
            }
            0x56 => or_i32(story, field::MEMBER_EXP, 1 << arg(c, "code")),
            0x57 => and_i32(story, field::MEMBER_EXP, !(1 << arg(c, "code"))),
            // (0x59 adds it unseen: held back, and no find)
            0x59 | 0x5a if held.keywords.contains(&arg(c, "code")) => {
                if c.tag == 0x5a {
                    out.extend(held.at(grp, Held::KEYWORD, arg(c, "code")).map(Effect::Found));
                }
            }
            0x59 | 0x5a => {
                give_area(story, ctx, arg(c, "code"));
            }
            0x5b | 0x5c => {
                let code = arg(c, "code");
                if let Some(area) = event_area(story, ctx, code) {
                    story.set_gate_mark(area.server, code, c.tag == 0x5b);
                }
            }
            0x5d | 0x5e if held.gift(grp, c).is_some() => out.extend(held.gift(grp, c).map(Effect::Found)),
            0x5d | 0x5e => {
                let (code, category, id, num) = (arg(c, "code"), arg(c, "category"), arg(c, "id"), arg(c, "num"));
                if c.tag == 0x5e && play {
                    // (the game's item menu gives one; a key item is in the story's copy, which
                    // conditions read: G24's 15:61)
                    if code == 0 && category == 15 {
                        add_item(story, &mut out, code, category, id, 1);
                    }
                    out.push(Effect::GetItemMenu { category, id });
                } else {
                    // (0x5d at level 2 gives a party member's item to that member's own bag:
                    // the same item to the same character)
                    add_item(story, &mut out, code, category, id, num);
                }
            }
            0x5f => {
                let (code, category, id, num) = (arg(c, "code"), arg(c, "category"), arg(c, "id"), arg(c, "num"));
                if code == 0 && category == 15 {
                    del_key_item(story, id, num);
                } else {
                    out.push(Effect::TakeItem { code, category, id, num });
                }
            }
            0x60 => out.push(Effect::Gold { code: arg(c, "code"), num: arg(c, "num") }),
            0x75 if play => {
                let p = c.field("pos").unwrap_or(&[0, 0, 0]);
                let pos = [10 * p[0] as i32, 10 * p.get(1).copied().unwrap_or(0) as i32, 10 * p.get(2).copied().unwrap_or(0) as i32];
                out.push(Effect::EventPos { floor: arg(c, "floor"), block: arg(c, "block"), num: arg(c, "posnum"), dirc: arg(c, "dirc"), pos });
            }
            0xb if play => out.push(Effect::Entry { ty: arg(c, "type"), code: arg(c, "code"), marker: arg(c, "marker"), param: arg(c, "param") }),
            0xc if play => out.push(Effect::Portal { ty: arg(c, "type"), code: arg(c, "code"), marker: arg(c, "marker"), param: arg(c, "param") }),
            0xa7 => {
                let ty = arg(c, "type");
                if !(ctx.parody && ty == 2) {
                    let id = (arg(c, "id") - 1).max(0);
                    match ty {
                        0 => story.set_desktop_unlocked(field::WALLPAPERS, Table::Wallpaper, id),
                        1 => story.set_desktop_unlocked(field::BGMS, Table::Bgm, id),
                        2 => story.set_desktop_unlocked(field::MOVIES, Table::Movie, id),
                        _ => {}
                    }
                }
            }
            // the volume's end: its clear counted, then the staff
            // roll's (0x93, after it in every ending): the volume ended (the one before the
            // count) gives Vol. 3 and 4's wallpapers 57-66 and 77-86. The player's game asks whether
            // to go on, and says so (kStoryInput's INPUT_NEXT_VOLUME: `Story::go_on`)
            0x94 if play && !ctx.parody => {
                if held.ending == grp && grp > 0 {
                    out.push(Effect::Goal);
                }
                story.count_clear()
            }
            0x93 if play && !ctx.parody => {
                let ended = story.clears().clamp(1, 4);
                let first = match ended {
                    3 => Some(57),
                    4 => Some(77),
                    _ => None,
                };
                for id in first.into_iter().flat_map(|f| f..f + 10) {
                    story.set_desktop_unlocked(field::WALLPAPERS, Table::Wallpaper, id - 1);
                }
            }
            0x73 => out.push(Effect::Crisis((arg(c, "num") != 0) as i32)),
            0x7c if level == Level::Flags => {
                // A virus core used (level 1 only: at level 2 the player's gate hack breaks it)
                let code = arg(c, "code");
                story.break_protect(code);
                if let Some(area) = event_area(story, ctx, code) {
                    let p = area.protect;
                    for k in 0..4 {
                        if p[k * 2 + 1] != 0 {
                            del_key_item(story, p[k * 2], p[k * 2 + 1]);
                        }
                    }
                }
            }
            0x7d => {
                let t = story.i16_at(field::TOWN_MOVE) | (1 << arg(c, "town")) as i16;
                story.set_i16(field::TOWN_MOVE, t);
            }
            0x7e if held.drain => {}
            0x7e => out.push(Effect::Bracelet),
            0x80 => story.set_area_ban([arg(c, "field"), arg(c, "dungeon"), arg(c, "floor"), arg(c, "block")]),
            0x81 => story.clear_area_ban([arg(c, "field"), arg(c, "dungeon"), arg(c, "floor"), arg(c, "block")]),
            0x8a => story.set_event_status(arg(c, "index"), arg(c, "num")),
            0x8b | 0x8c => {
                let i = arg(c, "index");
                let n = story.event_status(i);
                story.set_event_status(i, if c.tag == 0x8b { n + arg(c, "num") } else { n - arg(c, "num") });
            }
            0x8d => story.break_protect(arg(c, "code")),
            0x8e => {
                let code = arg(c, "code");
                out.push(Effect::TalkNum { code, num: if code == 1 && ctx.parody { 0 } else { arg(c, "num") } });
            }
            0x95 => out.push(Effect::Friendship { code: arg(c, "code"), num: arg(c, "num") }),
            0x9b => out.push(Effect::LastTown(arg(c, "town"))),
            _ => {}
        }
    }
    if fset {
        story.set_event_bit(grp, step_bit(ev), true);
    }
    out
}

fn or_i32(story: &mut Story, at: usize, bits: i32) {
    let v = story.i32_at(at) | bits;
    story.set_i32(at, v);
}

fn and_i32(story: &mut Story, at: usize, mask: i32) {
    let v = story.i32_at(at) & mask;
    story.set_i32(at, v);
}

pub fn area_exists(story: &Story, ctx: &Ctx, code: i32) -> bool {
    event_area(story, ctx, code).is_some()
}

/// An event area onto its server's Word List, its words known; false when there's no such area.
pub fn give_area(story: &mut Story, ctx: &Ctx, code: i32) -> bool {
    let Some(area) = event_area(story, ctx, code) else { return false };
    let words: Vec<i32> = (0..3).filter_map(|p| ctx.world.event_area_word(area, p).map(|w| w.id)).collect();
    story.set_gate_list(area.server, code);
    for w in words {
        story.learn_keyword(w);
    }
    true
}

/// `FindEventAreaInfo` with the story's stand-ins.
fn event_area<'a>(story: &Story, ctx: &Ctx<'a>, code: i32) -> Option<&'a imoq_data::world::EventArea> {
    ctx.world.event_area(code, story.event_word(217) >> COMPLETE & 1 != 0, story.game_volume())
}

/// `ccSaveData::AddItem`: a key item (Kite's, category 15) is the story's, within 0 and 99.
fn add_item(story: &mut Story, out: &mut Vec<Effect>, code: i32, category: i32, id: i32, num: i32) {
    if code == 0 && category == 15 {
        let n = story.key_item(id);
        story.set_key_item(id, n + num.clamp(-n, 99 - n));
    } else {
        out.push(Effect::Item { code, category, id, num });
    }
}

/// `ccSaveData::DelItem` of a key item: down to 0.
fn del_key_item(story: &mut Story, id: i32, num: i32) {
    let n = story.key_item(id) - num;
    story.set_key_item(id, n.max(0));
}

/// `ccEventFlagSet`: every step of a group at level 1, unless it's finished or locked (bits 62,
/// 63). The conditions are skipped, as the game skips them.
pub fn flag_set(story: &mut Story, ctx: &Ctx, events: &Events, grp: i32) -> Vec<Effect> {
    let w = story.event_word(grp);
    if w >> COMPLETE & 1 != 0 || w >> FINISHED & 1 != 0 {
        return Vec::new();
    }
    let Some(script) = events.scripts.get(&(grp as usize)) else { return Vec::new() };
    run_all(story, ctx, script, Level::Flags)
}

fn run_all(story: &mut Story, ctx: &Ctx, script: &Script, level: Level) -> Vec<Effect> {
    let mut out = Vec::new();
    for (ev, step) in script.steps.iter().enumerate() {
        out.extend(execute(story, ctx, script.group as i32, ev, &step.actions, level));
    }
    out
}

// ---- conditions (CheckOpen) ----

/// What the game knows besides the story that its conditions read: the instance's place, its
/// leader's actions and position, its party and its zone. The server fills it from its zone (7d);
/// the game's recorder (IMOQ_LOG_EVENTS) writes it as the game saw it, which is how this is checked.
#[derive(Clone, Debug, Default, serde::Deserialize, PartialEq)]
#[serde(default)]
pub struct Facts {
    /// `game->GetStatus()`: 2 the desktop, 5 The World, ...
    pub status: i32,
    pub area: i32,
    pub town: i32,
    pub field: i32,
    pub dungeon: i32,
    pub floor: i32,
    pub block: i32,
    pub server: i32,
    /// The scene's load phase (`enablePhase`): 5 once it's up.
    pub phase: i32,
    /// The Chaos Gate's three words as entered (`areaCodeSet`), -1 none.
    pub words: [i32; 3],
    /// Operations forbidden (`operate`, a bit each) and the one just made (`operateSet`, -1 none).
    pub operate: i32,
    pub operate_set: i32,
    /// The Action target when `operate_set` is 9: its type bits and story id.
    pub target: Option<(i32, i32)>,
    /// The last message answered and the choice (`msgNum`, `msgSelect`).
    pub msg: (i32, i32),
    /// Event points: (number, floor, block).
    pub points: Vec<(i32, i32, i32)>,
    /// Markers by number, in the player's space (`ccTransPosW2P`), first match counts.
    pub markers: Vec<(i32, [f32; 3])>,
    /// Kite's position in the player's space.
    pub kite: [f32; 3],
    /// Party size and, per cast member 0-20, its place in the party (-1 none, `EV_MEMBER_PLACE`).
    pub party: i32,
    pub places: Vec<i32>,
    /// Party slots 1 and 2: (id, the cast member it stands for).
    pub slots: Vec<(i32, i32)>,
    /// The cast registered on the zone (`ccSpcManager`).
    pub cast: Vec<i32>,
    /// The zone's enemies (type bits, id) and gimmicks (type bits, id, objFlag, cmndFlag).
    pub enemies: Vec<(i32, i32)>,
    /// The enemies the server runs in the owner's field (type bits, id), and an event's still
    /// waiting for that field to open: conditions 28/29 of types 5 and 6 count them as well as the
    /// game's. (The game reports an event's enemy only once the server's has reached it: a step's
    /// "is it gone" came first and the event ended at once, the Gob Kings' tag.)
    pub served_enemies: Vec<(i32, i32)>,
    pub gimmicks: Vec<(i32, i32, i32, i32)>,
    /// Magic circles (`mcNum`).
    pub circles: i32,
    /// The boss: its entry code and whether it's down (`GetParamValue(0) != 0`), none `None`.
    pub boss: Option<(i32, bool)>,
    /// `ccCheckActiveObject()`.
    pub active: i32,
    /// `ccMenu->CheckMenuType()`, -1 none open.
    pub menu: i32,
    /// `PC_PadFixedPush(0)`.
    pub pad: i32,
    /// Kite's bag: (category, id, count), 40 slots.
    pub bag: Vec<(i32, i32, i32)>,
    /// Friendship per cast member 0-20.
    pub friendship: Vec<i32>,
    /// `volumeNum`.
    pub volume: i32,
    pub parody: bool,
    /// Kite off the target list (net_story.cpp `PC_StoryPlayersTargetable` 0): an event holds
    /// the scene. (Not read by any condition: the server's fields use it.)
    pub unlisted: bool,
    /// Scenes the game has started (`ccStartThEvent`, mod 256; -1 an older game that doesn't
    /// say): a new one at the same place (the top page, then the desktop) is a new load.
    pub scene: i32,
}

/// `ccEvent::currentOpen`: the contexts set so far in a script.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct CurrentOpen {
    pub phase: (i32, i32),
    pub status: i32,
    pub scene: [i32; 6],
    pub flag: i32,
    pub open_status: (i32, i32, i32),
    pub range: bool,
}

impl Default for CurrentOpen {
    /// `ClearCurrentOpen`.
    fn default() -> Self {
        CurrentOpen { phase: (-1, -1), status: -1, scene: [-1; 6], flag: -1, open_status: (-1, -1, -1), range: false }
    }
}

fn compare(v: i32, want: i32, comp: i32) -> bool {
    match comp {
        0 => v == want,
        1 => v >= want,
        2 => v <= want,
        _ => false,
    }
}

impl CurrentOpen {
    /// `SetCurrentOpen`.
    pub fn set(&mut self, c: &Command, facts: &Facts) {
        let a = |n| arg(c, n);
        match c.tag {
            3 => self.phase = (a("phase"), a("comp")),
            4 => {
                self.status = a("status");
                if self.status != 5 {
                    self.scene = [-1; 6];
                }
            }
            6 => self.scene = [a("area"), a("town"), a("field"), a("dungeon"), a("floor"), a("block")],
            7 => self.scene = [0, a("town"), -1, -1, -1, -1],
            8 => self.scene = [1, a("town"), a("field"), -1, -1, -1],
            9 => self.scene = [2, a("town"), a("field"), a("dungeon"), -1, -1],
            2 => self.flag = a("num"),
            5 => {
                if let Some(p) = facts.points.iter().find(|p| p.0 == a("num")) {
                    self.scene[4] = p.1;
                    self.scene[5] = p.2;
                }
            }
            10 | 11 => {
                self.open_status = (a("index"), a("num"), a("comp"));
                self.range = c.tag == 11;
            }
            _ => {}
        }
    }

    /// `CheckCurrentOpen`.
    pub fn check(&self, story: &Story, facts: &Facts, grp: i32) -> bool {
        if self.phase.0 >= 0 && !compare(facts.phase, self.phase.0, self.phase.1) {
            return false;
        }
        if self.status >= 0 && self.status != facts.status {
            return false;
        }
        let s = self.scene;
        if s[0] >= 0 {
            let here = [facts.area, facts.town, facts.field, facts.dungeon, facts.floor, facts.block];
            if s[0] != here[0] || (1..6).any(|k| s[k] >= 0 && s[k] != here[k]) {
                return false;
            }
        }
        if self.flag >= 0 && !story.event_bit(grp, step_bit(self.flag as usize)) {
            return false;
        }
        if self.open_status.0 >= 0 {
            let n = story.event_status(self.open_status.0);
            let ok = if self.range { n >= self.open_status.1 && n <= self.open_status.2 } else { compare(n, self.open_status.1, self.open_status.2) };
            if !ok {
                return false;
            }
        }
        true
    }
}

/// One condition (`CheckOpen`'s cases).
pub fn condition(story: &Story, ctx: &Ctx, facts: &Facts, grp: i32, c: &Command) -> bool {
    let a = |n| arg(c, n);
    let place = |code: i32| facts.places.get(code as usize).copied().unwrap_or(-1);
    match c.tag {
        1 => story.event_bit(a("grp"), COMPLETE),
        2 => story.event_bit(grp, step_bit(a("num").max(0) as usize)),
        3 => compare(facts.phase, a("phase"), a("comp")),
        4 => a("status") == facts.status,
        5 => facts.points.iter().find(|p| p.0 == a("num")).is_some_and(|p| p.1 == facts.floor && p.2 == facts.block),
        6 => [a("area"), a("town"), a("field"), a("dungeon"), a("floor"), a("block")] == [facts.area, facts.town, facts.field, facts.dungeon, facts.floor, facts.block],
        7 => facts.area == 0 && a("town") == facts.town,
        8 => facts.area == 1 && a("town") == facts.town && a("field") == facts.field,
        9 => facts.area == 2 && a("town") == facts.town && a("field") == facts.field && a("dungeon") == facts.dungeon,
        40 => a("floor") == facts.floor && a("block") == facts.block,
        10 => compare(story.event_status(a("index")), a("num"), a("comp")),
        11 => {
            let n = story.event_status(a("index"));
            n >= a("num") && n <= a("comp")
        }
        12 => {
            let except = a("except");
            if facts.words.iter().any(|&w| w < 0) {
                return false;
            }
            let Some(area) = event_area(story, ctx, a("code")) else { return false };
            let ids: Vec<i32> = (0..3).map(|p| ctx.world.event_area_word(area, p).map_or(-1, |w| w.id)).collect();
            if area.server == facts.server {
                if facts.words[..] == ids[..] {
                    except == 0
                } else {
                    except == 1
                }
            } else {
                except == 1
            }
        }
        13 => facts.operate_set == 9 && facts.target.is_some_and(|(ty, id)| ty & (1 << a("type")) != 0 && id == a("code")),
        14 => {
            let (num, except) = (a("num"), a("except"));
            // (`operate & (1 << operateSet)`: with operateSet -1 the PC's shift takes 31)
            let forbidden = facts.operate >> (facts.operate_set & 31) & 1 != 0;
            match except {
                0 if num == -1 => !forbidden,
                0 => num == facts.operate_set,
                1 if num == -1 => forbidden,
                1 => facts.operate_set != -1 && num != facts.operate_set,
                _ => false,
            }
        }
        15 => {
            let Some((_, pos)) = facts.markers.iter().find(|m| m.0 == a("marker")) else { return false };
            let d = ((pos[0] - facts.kite[0]).powi(2) + (pos[1] - facts.kite[1]).powi(2) + (pos[2] - facts.kite[2]).powi(2)).sqrt();
            let bounds = 10.0 * a("bounds") as f32;
            match a("comp") {
                0 => bounds == d,
                2 => !(bounds < d),
                1 => bounds <= d,
                _ => false,
            }
        }
        16 => facts.msg == (a("num"), a("select")),
        17 => story.bbs(a("thread"), a("msg")) == 3,
        18 => matches!(story.mail_status(a("msg")), 4..=6),
        19 => story.mail_status(a("msg")) == 4,
        20 => story.mail_status(a("msg")) == 5,
        21 => story.mail_status(a("msg")) == 6,
        22 => story.web_news(a("news")) == 3,
        23 => if a("code") == -1 { facts.party >= 2 } else { place(a("code")) != -1 },
        24 => if a("code") == -1 { facts.party < 2 } else { place(a("code")) == -1 },
        25 => facts.party == 2 && place(a("code")) != -1,
        26 => facts.slots.iter().any(|&(id, cast)| id != -1 && id != a("code") && cast != a("code")),
        27 => story.i32_at(field::MEMBER_CALL) >> a("code") & 1 != 0,
        28 | 29 => {
            let (ty, code) = (a("type"), a("code"));
            let present = match ty {
                2 if c.tag == 28 => return facts.cast.contains(&code),
                7 => return facts.boss.is_some_and(|(e, down)| e == code && down == (c.tag == 29)),
                5 | 6 => facts.enemies.iter().chain(&facts.served_enemies).any(|&(t, id)| t & (1 << ty) != 0 && id == code),
                20 => facts.gimmicks.iter().any(|&(t, id, _, _)| t & (1 << ty) != 0 && id == code),
                _ => false,
            };
            present == (c.tag == 28)
        }
        // (as written: `ccCheckActiveObject() == 0` fails it)
        30 => facts.active != 0 && !facts.gimmicks.iter().any(|&(t, _, obj, cmnd)| obj != 0 && t & 0x100000 != 0 && cmnd != 1),
        31 => facts.enemies.is_empty() && facts.circles == 0,
        32 => facts.menu == -1,
        33 => item_condition(story, facts, c),
        34 => compare(facts.friendship.get(a("code") as usize).copied().unwrap_or(0), a("num"), a("comp")),
        35 => facts.pad & a("pad") != 0,
        36 => false, // (no script uses it: an enemy's PP count)
        37 => story.i32_at(field::MEMBER_FLAG) >> a("code") & 1 != 0,
        38 => story.i32_at(field::MEMBER_SAVE) >> a("code") & 1 != 0,
        39 => compare(facts.volume, a("num"), a("comp")),
        _ => false,
    }
}

/// Condition 33: an item held (Kite's bag, then his key items), or not held.
fn item_condition(story: &Story, facts: &Facts, c: &Command) -> bool {
    let (code, cat, id, num, comp) = (arg(c, "code"), arg(c, "category"), arg(c, "id"), arg(c, "num"), arg(c, "comp"));
    // (only Kite's bag is recorded: the scripts ask of no one else)
    let bag: &[(i32, i32, i32)] = if code == 0 { &facts.bag } else { &[] };
    let held = bag.iter().find(|&&(ca, i, _)| ca == cat && i == id).map(|&(_, _, n)| n);
    let key = if code == 0 && cat == 15 { story.key_item(id) } else { 0 };
    if num == 0 && (comp == 2 || comp == 0) {
        // none of it
        return held.is_none() && key <= 0;
    }
    if held.is_some_and(|n| compare(n, num, comp)) {
        return true;
    }
    key > 0 && compare(key, num, comp)
}

/// `CheckOpen` of a list of conditions (`ev` -1: an event's header, which skips the context).
pub fn check_open(story: &Story, ctx: &Ctx, facts: &Facts, open: &CurrentOpen, grp: i32, ev: i32, conds: &[Command]) -> bool {
    if ev >= 0 && !open.check(story, facts, grp) {
        return false;
    }
    conds.iter().all(|c| condition(story, ctx, facts, grp, c))
}

/// A step that opened.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Opened {
    pub grp: i32,
    pub ev: usize,
    pub effects: Vec<Effect>,
}

/// `eventSub`: an event's steps in order, each not done checked and, opened, played (its story
/// changes made here; its scene is the players'). Returns the steps that opened.
pub fn event_sub(story: &mut Story, ctx: &Ctx, facts: &Facts, events: &Events, grp: i32) -> Vec<Opened> {
    let w = story.event_word(grp);
    if w >> COMPLETE & 1 != 0 || w >> FINISHED & 1 != 0 {
        return Vec::new();
    }
    let Some(script) = events.scripts.get(&(grp as usize)) else { return Vec::new() };
    if !check_open(story, ctx, facts, &CurrentOpen::default(), grp, -1, &script.header) {
        return Vec::new();
    }
    let mut open = CurrentOpen::default();
    let mut out = Vec::new();
    for (ev, step) in script.steps.iter().enumerate() {
        for c in &step.contexts {
            open.set(c, facts);
        }
        if !story.event_bit(grp, step_bit(ev)) && check_open(story, ctx, facts, &open, grp, ev as i32, &step.conditions) {
            let effects = execute(story, ctx, grp, ev, &step.actions, Level::Play);
            out.push(Opened { grp, ev, effects });
        }
    }
    out
}

/// Each volume's story precedes its sidequests. Only the active story bank runs.
pub fn frame_groups(story: &Story, volume: i32, parody: bool) -> Vec<i32> {
    let mut g = Vec::new();
    for bank in 0..8 {
        if bank % 2 == 1 || bank / 2 + 1 == volume {
            let start = bank * BANK as i32;
            g.extend(start..start + BANK as i32);
        }
    }
    if !parody {
        let done = |e: i32| story.event_bit(e, COMPLETE);
        let mut m = 1;
        if (done(100) && !done(101)) || (done(200) && !done(203)) {
            m = 0;
        }
        if done(203) && !done(308) {
            m = 2;
        }
        if m != 0 {
            g.extend((400..500).filter(|&grp| grp < 407 || grp >= 411 || m != 2));
        }
    }
    g
}

/// One frame of the event thread over the instance's story: every group's steps that open, in
/// order. (The game stops a pass when an event disables the manager mid-scene: the server learns
/// that from the scene's end, 7d.)
pub fn frame(story: &mut Story, ctx: &Ctx, facts: &Facts, events: &Events) -> Vec<Opened> {
    let mut out = Vec::new();
    for grp in frame_groups(story, facts.volume, ctx.parody) {
        out.extend(event_sub(story, ctx, facts, events, grp));
    }
    out
}

/// The steps that would open now, in the frame's order, without playing any (for checks and logs).
pub fn would_open(story: &Story, ctx: &Ctx, facts: &Facts, events: &Events) -> Vec<(i32, usize)> {
    let mut out = Vec::new();
    for grp in frame_groups(story, facts.volume, ctx.parody) {
        let w = story.event_word(grp);
        if w >> COMPLETE & 1 != 0 || w >> FINISHED & 1 != 0 {
            continue;
        }
        let Some(script) = events.scripts.get(&(grp as usize)) else { continue };
        if !check_open(story, ctx, facts, &CurrentOpen::default(), grp, -1, &script.header) {
            continue;
        }
        let mut open = CurrentOpen::default();
        for (ev, step) in script.steps.iter().enumerate() {
            for c in &step.contexts {
                open.set(c, facts);
            }
            if !story.event_bit(grp, step_bit(ev)) && check_open(story, ctx, facts, &open, grp, ev as i32, &step.conditions) {
                out.push((grp, ev));
            }
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use imoq_data::events::{layout, Kind};
    use imoq_data::story::{Story, SLOT_SIZE};
    use std::path::PathBuf;

    fn cmd(tag: i16, args: &[i16]) -> Command {
        assert_eq!(layout(Kind::Action, tag).map(imoq_data::events::layout_len), Some(args.len()), "opcode {tag:#x}");
        Command { kind: Kind::Action, tag, args: args.to_vec() }
    }

    #[test]
    fn story_precedes_its_sidequests() {
        let story = Story::from_file(&vec![0; SLOT_SIZE]).unwrap();
        for volume in 1..=4 {
            let groups = frame_groups(&story, volume, false);
            let mut banks = vec![50, 150, 250, 350, 400, 450];
            banks.insert(volume as usize - 1, (volume - 1) * 100);
            assert_eq!(groups, banks.into_iter().flat_map(|start| start..start + 50).collect::<Vec<_>>());
        }
    }

    #[test]
    fn steps_set_flags_and_mail_arrives_by_level() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: false };
        let mut blank = vec![0u8; SLOT_SIZE];
        blank[field::MAIL_ORDER.0..field::MAIL_ORDER.0 + 1024].fill(0xFF); // (a new game's: no mail yet)
        let mut s = Story::from_file(&blank).unwrap();
        // step 3 of group 10: a status, a mail, the group complete
        let fx = execute(&mut s, &ctx, 10, 3, &[cmd(0x8a, &[5, 7]), cmd(0x6b, &[40]), cmd(0x1, &[-2]), cmd(0x60, &[0, 100])], Level::Flags);
        assert_eq!(fx, vec![Effect::Gold { code: 0, num: 100 }]);
        assert_eq!(s.event_status(5), 7);
        assert_eq!(s.mail_status(40), 4, "flags only: read");
        assert_eq!(s.mail_order(0), 40);
        assert!(s.event_bit(10, 3) && s.event_bit(10, 62) && s.event_bit(10, 63));
        // played, a new one arrives new; a step that repeats sets no flag
        execute(&mut s, &ctx, 11, 70, &[cmd(0x6b, &[41]), cmd(0x4, &[])], Level::Play);
        assert_eq!(s.mail_status(41), 1);
        assert_eq!(s.mail_order(1), 41);
        assert!(!s.event_bit(11, step_bit(70)));
        execute(&mut s, &ctx, 11, 70, &[], Level::Play);
        assert!(s.event_bit(11, 72), "step 70 is bit 72, in the extension");
        // key items stay within 0 and 99
        execute(&mut s, &ctx, 12, 0, &[cmd(0x5d, &[0, 15, 4, 120]), cmd(0x5f, &[0, 15, 4, 30])], Level::Flags);
        // what Kite's bag gains: not key items, not a party member's
        assert_eq!(gains(&[cmd(0x5d, &[0, 15, 4, 120]), cmd(0x5d, &[0, 10, 3, 2]), cmd(0x5d, &[2, 10, 3, 1])], 12, &Held::default()), vec![(15, 4, 1), (10, 3, 2)]);
        assert_eq!(s.key_item(4), 69);
    }

    /// A protected gate's step (0x7c): the game's own flags only takes the cores and opens the gate;
    /// played, or taken to keep up with a party, the cores stay and the gate is still locked.
    #[test]
    fn catching_up_keeps_the_cores_and_the_gate_locked() {
        let area = imoq_data::world::EventArea { code: 45, protect: [1, 2, 4, 3, 0, 0, 0, 0], ..Default::default() };
        let world = WorldTables { event_areas: vec![area], ..Default::default() };
        let ctx = Ctx { world: &world, parody: false };
        for (level, cores, open) in [(Level::Flags, (8, 7), true), (Level::CatchUp, (10, 10), false), (Level::Play, (10, 10), false)] {
            let mut s = Story::from_file(&vec![0u8; SLOT_SIZE]).unwrap();
            s.set_key_item(1, 10);
            s.set_key_item(4, 10);
            execute(&mut s, &ctx, 105, 1, &[cmd(0x7c, &[45])], level);
            assert_eq!((s.key_item(1), s.key_item(4)), cores, "{level:?}");
            assert_eq!(s.i32_at(field::PROTECT + 45 / 32 * 4) >> (45 % 32) & 1 != 0, open, "{level:?}");
            assert!(s.event_bit(105, 1), "{level:?}: the step is done");
        }
    }

    /// Conditions 28/29 on an event's enemy (the Gob Kings' tag: 0xb type 5 code 131, then "131
    /// gone"): the server's enemy counts while the game hasn't shown it yet.
    #[test]
    fn an_event_enemy_the_server_runs_is_not_gone() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: false };
        let s = Story::from_file(&vec![0u8; SLOT_SIZE]).unwrap();
        let c = |tag: i16| {
            let l = layout(Kind::Condition, tag).map(imoq_data::events::layout_len).unwrap();
            let mut args = vec![0i16; l];
            args[0] = 5;
            args[1] = 131;
            Command { kind: Kind::Condition, tag, args }
        };
        let (present, gone) = (c(28), c(29));
        assert_eq!(arg(&gone, "type"), 5);
        assert_eq!(arg(&gone, "code"), 131);
        let mut f = Facts::default();
        assert!(condition(&s, &ctx, &f, 50, &gone) && !condition(&s, &ctx, &f, 50, &present), "none anywhere: gone");
        f.served_enemies = vec![(0x20, 131)];
        assert!(!condition(&s, &ctx, &f, 50, &gone) && condition(&s, &ctx, &f, 50, &present), "the server's: there, though the game hasn't shown it");
        f.served_enemies.clear();
        f.enemies = vec![(0x20, 131)];
        assert!(!condition(&s, &ctx, &f, 50, &gone), "the game's: there");
        f.enemies = vec![(0x20, 130)];
        assert!(condition(&s, &ctx, &f, 50, &gone), "another kind: gone");
    }

    /// The game's own `ccEventFlagSet` (IMOQ_STORY_FLAGSET=DIR writes base.save and <group>.save
    /// for every group that changed it): IMOQ_STORY_FLAGSETS=<a folder of such folders> with
    /// IMOQ_MMO_BASE checks that each group makes the same story here.
    #[test]
    fn flag_set_matches_the_games() {
        let (Some(dumps), Some(base)) = (std::env::var_os("IMOQ_STORY_FLAGSETS"), std::env::var_os("IMOQ_MMO_BASE")) else {
            eprintln!("IMOQ_STORY_FLAGSETS or IMOQ_MMO_BASE not set: skipped");
            return;
        };
        let dirs = [PathBuf::from(base)];
        let world = WorldTables::load(&dirs).unwrap();
        let (events, problems) = Events::load(&dirs).unwrap();
        assert!(problems.0.is_empty());
        let mut checked = 0;
        let mut bad = Vec::new();
        for d in std::fs::read_dir(dumps).unwrap() {
            let d = d.unwrap().path();
            let Ok(before) = std::fs::read(d.join("base.save")) else { continue };
            let parody = before[0x842B] != 0;
            let ctx = Ctx { world: &world, parody };
            let start = Story::from_file(&before).unwrap();
            for grp in 0..500 {
                let mut s = start.clone();
                let fx = flag_set(&mut s, &ctx, &events, grp);
                let game = match std::fs::read(d.join(format!("{grp}.save"))) {
                    Ok(after) => {
                        // what changed outside the story must be an effect we report
                        let outside = (0..before.len().min(after.len())).any(|i| before[i] != after[i] && !imoq_data::story::REGIONS.iter().any(|&(at, n)| (at..at + n).contains(&i)) && i < SLOT_SIZE);
                        if outside && fx.is_empty() {
                            bad.push(format!("{}: group {grp} changed the save outside the story, and we report no effect", d.display()));
                        }
                        Story::from_file(&after).unwrap()
                    }
                    Err(_) => start.clone(),
                };
                if s != game {
                    let (a, b) = (s.capture(), game.capture());
                    let k = (0..a.len().min(b.len())).find(|&k| a[k] != b[k]);
                    bad.push(format!("{}: group {grp}: ours differs from the game's (capture byte {k:?}; lists ours {:?} / game {:?})", d.display(), (s.event_words.len(), s.event_steps.len(), s.table_values.len(), s.key_items.len()), (game.event_words.len(), game.event_steps.len(), game.table_values.len(), game.key_items.len())));
                }
                checked += 1;
            }
        }
        assert!(bad.is_empty(), "{}", bad.join("\n"));
        assert!(checked > 0);
        eprintln!("{checked} groups checked against the game's ccEventFlagSet");
    }

    #[derive(serde::Deserialize)]
    struct Record {
        frame: i64,
        open: Option<(i32, usize)>,
        facts: Facts,
        story: Option<String>,
    }

    /// Steps that take Kite off the target list as they begin: by the commands' order, and the
    /// tutorial's lesson (3.5) among the base's.
    #[test]
    fn a_lesson_begins_off_the_target_list() {
        let c = |tag| imoq_data::events::Command { kind: imoq_data::events::Kind::Action, tag, args: vec![] };
        assert!(begins_banned(&[c(1), c(0x12), c(0x42), c(0x13)]));
        assert!(!begins_banned(&[c(0x42), c(0x12)]) && !begins_banned(&[c(0x13), c(0x12)]) && !begins_banned(&[c(1)]));
        let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else { return };
        let (events, _) = Events::load(&[PathBuf::from(base)]).unwrap();
        assert!(begins_banned(&events.scripts[&3].steps[5].actions));
    }

    /// Level 2's story changes (7d1) on the same recordings: where the game opened two steps in
    /// one frame, the second's story is the first's changes (nothing the player does comes between).
    #[test]
    fn plays_change_the_story_as_the_games() {
        let (Some(logs), Some(base)) = (std::env::var("IMOQ_EVENT_LOGS").ok(), std::env::var_os("IMOQ_MMO_BASE")) else {
            eprintln!("IMOQ_EVENT_LOGS or IMOQ_MMO_BASE not set: skipped");
            return;
        };
        let dirs = [PathBuf::from(base)];
        let world = WorldTables::load(&dirs).unwrap();
        let (events, _) = Events::load(&dirs).unwrap();
        let hex = |s: &str| (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap()).collect::<Vec<u8>>();
        let (mut checked, mut changed, mut during, mut bad) = (0, 0, 0, Vec::new());
        for log in logs.split(';') {
            let text = std::fs::read_to_string(log).unwrap();
            let records: Vec<Record> = text.lines().filter_map(|l| serde_json::from_str(l).ok()).collect();
            let mut story: Option<Story> = None;
            for (n, pair) in records.windows(2).enumerate() {
                if let Some(h) = &pair[0].story {
                    story = Some(Story::from_capture(&hex(h)).unwrap());
                }
                let (Some(s), Some((grp, ev))) = (&story, pair[0].open) else { continue };
                if pair[1].frame != pair[0].frame {
                    continue;
                }
                let want = match &pair[1].story {
                    Some(h) => Story::from_capture(&hex(h)).unwrap(),
                    None => s.clone(),
                };
                let mut ours = s.clone();
                let ctx = Ctx { world: &world, parody: pair[0].facts.parody };
                execute(&mut ours, &ctx, grp, ev, &events.scripts[&(grp as usize)].steps[ev].actions, Level::Play);
                checked += 1;
                if want.capture() != s.capture() {
                    changed += 1;
                }
                // A step that waits holds the game's event thread across real frames (the
                // recorder's frame stands still) while the player may do things of their own:
                // there only the bits this step changed must be the game's.
                let waits = crate::story_runner::waits(&events.scripts[&(grp as usize)].steps[ev].actions);
                let (a, b, before) = (ours.capture(), want.capture(), s.capture());
                let differs = |i: usize| if waits { (a[i] ^ b[i]) & (a[i] ^ before[i]) != 0 } else { a[i] != b[i] };
                if waits && a != b && !(0..a.len()).any(differs) {
                    during += 1;
                }
                if (0..a.len()).any(differs) {
                    let at: Vec<String> = (0..a.len()).filter(|&i| differs(i)).take(6).map(|i| format!("{i:#x}: ours {:#04x} the game's {:#04x}", a[i], b[i])).collect();
                    let ops: Vec<String> = events.scripts[&(grp as usize)].steps[ev].actions.iter().map(|c| format!("{:#x}", c.tag)).collect();
                    bad.push(format!("{log}:{}: step ({grp}, {ev}) [{}]: {}", n + 1, ops.join(" "), at.join(", ")));
                }
            }
        }
        eprintln!("{checked} steps' level-2 changes checked ({changed} changed the story, {during} more during their scenes); {} differ", bad.len());
        assert!(bad.is_empty(), "{}", bad[..bad.len().min(40)].join("\n"));
    }

    /// The game's recorder (IMOQ_LOG_EVENTS=FILE): IMOQ_EVENT_LOGS=<files, ';' between> with
    /// IMOQ_MMO_BASE replays each record. Where the game opened a step, it's the first to open here
    /// (steps the game opened earlier in the same pass aside); where it opened none, none opens.
    #[test]
    fn conditions_open_what_the_game_opened() {
        let (Some(logs), Some(base)) = (std::env::var("IMOQ_EVENT_LOGS").ok(), std::env::var_os("IMOQ_MMO_BASE")) else {
            eprintln!("IMOQ_EVENT_LOGS or IMOQ_MMO_BASE not set: skipped");
            return;
        };
        let dirs = [PathBuf::from(base)];
        let world = WorldTables::load(&dirs).unwrap();
        let (events, _) = Events::load(&dirs).unwrap();
        let hex = |s: &str| (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap()).collect::<Vec<u8>>();
        let (mut opened, mut quiet, mut bad) = (0, 0, Vec::new());
        for log in logs.split(';') {
            let text = std::fs::read_to_string(log).unwrap();
            let mut story: Option<Story> = None;
            let mut frame = -1;
            let mut this_frame: Vec<(i32, usize)> = Vec::new();
            let mut last_status = -1;
            for (n, line) in text.lines().enumerate() {
                let Ok(r) = serde_json::from_str::<Record>(line) else {
                    bad.push(format!("{log}:{}: doesn't read", n + 1));
                    continue;
                };
                if let Some(h) = &r.story {
                    story = Some(Story::from_capture(&hex(h)).unwrap());
                }
                let Some(s) = &story else { continue };
                if r.frame != frame {
                    frame = r.frame;
                    this_frame.clear();
                }
                let ctx = Ctx { world: &world, parody: r.facts.parody };
                let ours: Vec<(i32, usize)> = would_open(s, &ctx, &r.facts, &events).into_iter().filter(|o| !this_frame.contains(o)).collect();
                // The game's event thread can yield inside a step (a notice, a wait) while the
                // main loop starts a new scene, whose ccStartThEvent clears the current-open
                // context: the pass then goes on checking the group's later steps with none.
                let mid_pass_scene = |o: (i32, usize)| {
                    r.facts.status != last_status
                        && this_frame.iter().any(|&(g, ev)| g == o.0 && ev < o.1)
                        && events.scripts.get(&(o.0 as usize)).is_some_and(|sc| {
                            !s.event_bit(o.0, step_bit(o.1)) && check_open(s, &ctx, &r.facts, &CurrentOpen::default(), o.0, o.1 as i32, &sc.steps[o.1].conditions)
                        })
                };
                match r.open {
                    Some(o) => {
                        opened += 1;
                        if ours.first() != Some(&o) && !mid_pass_scene(o) {
                            bad.push(format!("{log}:{}: frame {}: the game opened {o:?}, ours {:?} (place {} {} {} {} {} {}, phase {})", n + 1, r.frame, &ours[..ours.len().min(4)], r.facts.area, r.facts.town, r.facts.field, r.facts.dungeon, r.facts.floor, r.facts.block, r.facts.phase));
                        }
                        this_frame.push(o);
                    }
                    None => {
                        quiet += 1;
                        if !ours.is_empty() {
                            bad.push(format!("{log}:{}: frame {}: the game opened nothing, ours {:?}", n + 1, r.frame, &ours[..ours.len().min(4)]));
                        }
                    }
                }
                last_status = r.facts.status;
            }
        }
        eprintln!("{opened} steps opened and {quiet} quiet frames replayed; {} differ", bad.len());
        assert!(bad.is_empty(), "{}", bad[..bad.len().min(40)].join("\n"));
    }

    #[test]
    fn what_a_room_holds_is_found_not_given() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: false };
        let held = Held::new([10_315_016, 10_316_044, 10_117_003, 30_000_610, 32_000_010], true, 116);
        assert_eq!(held.len(), 3);
        let blank = || Story::from_file(&vec![0u8; imoq_data::story::SLOT_SIZE]).unwrap();
        // the gift, its keyword and an address: finds, and nothing in the story but the step's flag
        let step = [cmd(0x5d, &[0, 15, 15, 1]), cmd(0x5a, &[43])];
        let mut s = blank();
        assert_eq!(execute_held(&mut s, &ctx, 103, 5, &step, Level::Play, &held), [Effect::Found(10_315_016), Effect::Found(10_316_044)]);
        assert_eq!(gains(&step, 103, &held), []);
        let mut flag = blank();
        execute(&mut flag, &ctx, 103, 5, &[], Level::Play);
        assert_eq!(s, flag);
        // held back wherever it's given, a find only at its location
        assert_eq!(execute_held(&mut s, &ctx, 104, 1, &[cmd(0x59, &[43]), cmd(0x5a, &[43]), cmd(0x50, &[2]), cmd(0x7e, &[])], Level::Flags, &held), []);
        assert_eq!(execute_held(&mut s, &ctx, 101, 1, &[cmd(0x50, &[2])], Level::Flags, &held), [Effect::Found(10_117_003)]);
        // the room's address itself, whatever is held back of events
        let mut r = crate::story_runner::Runner::new(blank());
        r.held = std::sync::Arc::new(held.clone());
        r.room_gives(&ctx, 0x50, 2);
        assert_eq!((r.story.i32_at(field::MEMBER_FLAG), r.story.i32_at(field::MEMBER_EXP)), (4, 4));
        // another event's gift of the same item is the event's own; a party member's gift too
        execute_held(&mut s, &ctx, 104, 2, &[cmd(0x5d, &[0, 15, 15, 1])], Level::Play, &held);
        assert_eq!(s.key_item(15), 1);
        assert!(!execute_held(&mut s, &ctx, 103, 6, &[cmd(0x5d, &[2, 10, 15, 1])], Level::Play, &Held::new([10_310_016], false, 0)).contains(&Effect::Found(10_310_016)));
        assert_eq!(execute_held(&mut s, &ctx, 116, 9, &[cmd(0x94, &[])], Level::Play, &held), [Effect::Goal]);
        assert_eq!(execute_held(&mut s, &ctx, 31, 9, &[cmd(0x94, &[])], Level::Play, &held), []);
    }

    /// Vol. 4's event locations are past the statues', chests' and milestones' ids.
    #[test]
    fn vol_4s_events_are_a_rooms_locations_too() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: false };
        // (Epitaph 04 at 304, area 100's keyword at 301; its statue, chest and a milestone; 300's own number)
        let held = Held::new([40_415_047, 40_116_101, 30_001_000, 31_100_000, 32_000_005, 30_015_047], false, 314);
        assert_eq!(held.len(), 2);
        let mut s = Story::from_file(&vec![0u8; imoq_data::story::SLOT_SIZE]).unwrap();
        assert_eq!(execute_held(&mut s, &ctx, 304, 13, &[cmd(0x5d, &[0, 15, 46, 1])], Level::Play, &held), [Effect::Found(40_415_047)]);
        assert_eq!(execute_held(&mut s, &ctx, 301, 4, &[cmd(0x5a, &[100])], Level::Play, &held), [Effect::Found(40_116_101)]);
        assert_eq!(s.key_item(46), 0);
        // a gift that is no location is the event's own
        execute_held(&mut s, &ctx, 306, 4, &[cmd(0x5d, &[0, 15, 12, 1])], Level::Play, &held);
        assert_eq!(s.key_item(12), 1);
        assert_eq!(execute_held(&mut s, &ctx, 314, 5, &[cmd(0x94, &[])], Level::Play, &held), [Effect::Goal]);
    }
}
