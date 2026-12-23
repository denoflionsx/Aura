//! The server's story runner (milestone 7d1): the game's event thread (evmng.cpp's loop) over a
//! story owner's story, a party's leader in a field or dungeon or a player alone elsewhere. The
//! interpreter is `story` (7c); this is its timing.
//!
//! - **Passes at the load phases.** A scene's load stops at phases 0, 2 and 4 until the event
//!   thread has run a pass over every group at that phase (`ccEnableThEvent`, the thread's
//!   `switch`). The owner's game reports the phase its load has reached; the runner runs that
//!   phase's pass once per place and then says the phase after it (`Note::Phase`), which lets the
//!   players' loads go on (their games hold at each phase until the server's has passed it). Once
//!   the scene is up (phase 5) a pass runs every frame.
//! - **Steps that wait.** The game's thread stays inside `Execute` while a step's scene, message,
//!   wait or notice plays, and the pass goes on after it, at the same group. A step whose actions
//!   are all story changes plays at once here; any other holds the pass until the owner's game
//!   says it has played it (`done`).
//! - **The steps that open** come out as `Note::Step`, with their story changes made here and
//!   their changes outside the story (`Effect`) for the server to apply.
//!
//! Left as the game has it, not copied: a scene that starts while a step waits clears the game's
//! current-open context, so the rest of that pass checks the group's later steps with none (7c);
//! the runner keeps the context.
use crate::story::{check_open, execute_held, frame_groups, step_bit, CurrentOpen, Ctx, Effect, Facts, Level};
use imoq_data::events::{Command, Events, BANK, BANKS};
use imoq_data::story::{field, Story};
use std::collections::BTreeSet;

const COMPLETE: usize = 62;
const FINISHED: usize = 63;

/// What the runner tells the players following its owner.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Note {
    /// A step opened and plays: `waits` when the pass holds for the owner's game to play it.
    Step { grp: i32, ev: usize, waits: bool, effects: Vec<Effect> },
    /// The pass at a load phase is over: the players' loads may go on past it (the phase after).
    Phase(i32),
}

/// The opcodes a step may have and still play at once: the story changes `execute` makes (level
/// 1's), less the two that show something (0x5a's notice, 0x5e's GetItem menu).
fn instant(c: &Command) -> bool {
    matches!(
        c.tag,
        0x1..=0x4
            | 0x4f..=0x57
            | 0x59
            | 0x5b
            | 0x5c
            | 0x5d
            | 0x5f
            | 0x60
            | 0x66..=0x70
            | 0x73
            | 0x7d
            | 0x7e
            | 0x80
            | 0x81
            | 0x8a..=0x8e
            | 0x95
            | 0x9b
            | 0xa7
    )
}

/// Whether a step's actions hold the game's event thread (anything but story changes).
pub fn waits(actions: &[Command]) -> bool {
    !actions.iter().all(instant)
}

/// A step that sets no flag of its own (0x4): it opens on every pass while its conditions hold.
fn repeats(actions: &[Command]) -> bool {
    actions.iter().any(|c| c.tag == 0x4)
}

/// A pass suspended inside a group: the step it waits on played, it goes on from the next.
#[derive(Clone, Debug)]
struct Pass {
    /// The groups 0-399 of this pass (the main banks), then 400-499 decided on reaching them.
    groups: Vec<i32>,
    tail_added: bool,
    at: usize,
    /// Inside the group at `at`: the next step and the contexts so far (`None`: not started).
    step: Option<(usize, CurrentOpen)>,
    /// The load phase the pass runs at (0, 2, 4 say their next when done; 5 says nothing).
    phase: i32,
    /// Where it started: a step's scene can take the owner elsewhere mid-pass (Orca's 2.2 ends in
    /// the tutorial field), and the rest of the pass then says nothing of the new place's load.
    place: Place,
}

/// Where the owner is, as the conditions see it: status and the place (`game->Get*`).
type Place = [i32; 9];

fn place_of(f: &Facts) -> Place {
    [f.status, f.area, f.town, f.field, f.dungeon, f.floor, f.block, f.server, f.scene]
}

#[derive(Clone)]
pub struct Runner {
    pub story: Story,
    place: Place,
    /// The highest load phase whose pass has run at this place (-1 none yet).
    phase_done: i32,
    pass: Option<Pass>,
    /// The step the pass waits on, until the owner's game has played it (its story changes then).
    pub waiting: Option<(i32, usize)>,
    /// Steps that set up this load (opened at phases 0-4, flagged): a scene of their event left
    /// unplayed needs them again at the next load (`abandon`).
    setups: Vec<(i32, usize)>,
    /// Repeating steps sent at this place (once is enough: the players' games play each once,
    /// as a member plays its leader's), until a pass where they don't open.
    sent: BTreeSet<(i32, usize)>,
    /// ... and those that opened in the pass under way.
    opened: BTreeSet<(i32, usize)>,
    /// The owner's game holds another player's story (a party's leader's, borrowed): no step of
    /// theirs opens; their loads' phases still pass.
    pub quiet: bool,
    /// What the owner's Archipelago room holds back (nothing without one).
    pub held: std::sync::Arc<crate::story::Held>,
}

impl Runner {
    pub fn new(story: Story) -> Runner {
        Runner { story, place: [i32::MIN; 9], phase_done: -1, pass: None, waiting: None, setups: Vec::new(), sent: BTreeSet::new(), opened: BTreeSet::new(), quiet: false, held: Default::default() }
    }

    /// The owner's game has played the step the pass waits on, or couldn't (its moment had gone:
    /// it took it flags only). Its story changes are made now, as the game makes them while the
    /// step's scene plays (level 2), or as its catch-up does (level 1): a player gone in the middle
    /// of a scene has the step again. Its changes outside the story, if it was the one waited on.
    pub fn done(&mut self, ctx: &Ctx, events: &Events, grp: i32, ev: usize, played: bool) -> Option<Vec<Effect>> {
        if self.waiting != Some((grp, ev)) {
            return None;
        }
        self.waiting = None;
        let step = events.scripts.get(&(grp as usize))?.steps.get(ev)?;
        let effects = execute_held(&mut self.story, ctx, grp, ev, &step.actions, if played { Level::Play } else { Level::CatchUp }, &self.held);
        if self.pass.as_ref().is_some_and(|p| p.phase < 5 && p.place == self.place) && self.story.event_bit(grp, step_bit(ev)) {
            self.setups.push((grp, ev));
        }
        Some(effects)
    }

    /// What an item of the owner's Archipelago room does to their story, as their game does it: an
    /// area's keyword (the area listed, its words known) or a member's address (invitable).
    pub fn room_gives(&mut self, ctx: &Ctx, tag: i16, code: i16) {
        let step = [Command { kind: imoq_data::events::Kind::Action, tag, args: vec![code] }];
        crate::story::execute(&mut self.story, ctx, 0, 0, &step, Level::Flags);
    }

    /// The owner gone with a step still playing: the steps of its event that set up this load are
    /// taken back (their flags; their story changes stand), so the next load sets the scene up
    /// again, as the game always plays such a chain in one load (it can't save mid-scene).
    pub fn abandon(&mut self) -> Vec<(i32, usize)> {
        let Some((grp, _)) = self.waiting.take() else { return Vec::new() };
        self.pass = None;
        let back: Vec<(i32, usize)> = self.setups.iter().copied().filter(|&(g, _)| g == grp).collect();
        for &(g, e) in &back {
            self.story.set_event_bit(g, step_bit(e), false);
        }
        back
    }

    /// One frame of the event thread, over what the owner's game last reported.
    /// Whether `frame` would try the story with these facts (no step played, and a pass going on
    /// or due): an action tried (`Facts::operate_set`) is only seen in such a frame.
    pub fn tries(&self, facts: &Facts) -> bool {
        if self.waiting.is_some() {
            return false;
        }
        if self.pass.is_some() || place_of(facts) != self.place {
            return true;
        }
        match facts.phase {
            0 | 2 | 4 => facts.phase > self.phase_done,
            5 => true,
            _ => false,
        }
    }

    pub fn frame(&mut self, ctx: &Ctx, facts: &Facts, events: &Events) -> Vec<Note> {
        let place = place_of(facts);
        if place != self.place {
            // a new scene: its load starts at phase 0 (a pass waiting inside a step goes on: the
            // step's scene took the owner there)
            self.place = place;
            self.phase_done = -1;
            self.sent.clear();
            self.setups.clear();
            // ccStartThEvent: an event finished (0x1 with -1) is complete from the next scene
            for grp in 0..(BANKS.len() * BANK) as i32 {
                if self.story.event_bit(grp, FINISHED) {
                    self.story.set_event_bit(grp, COMPLETE, true);
                }
            }
        }
        if self.waiting.is_some() {
            return Vec::new();
        }
        if self.pass.is_none() {
            let phase = facts.phase;
            let due = match phase {
                0 | 2 | 4 => phase > self.phase_done,
                5 => true,
                _ => false, // (loading between phases, or the manager disabled)
            };
            if !due {
                return Vec::new();
            }
            let groups = if self.quiet { Vec::new() } else { frame_groups(&self.story, facts.volume, true) }; // (400-499 decided on reaching them)
            self.pass = Some(Pass { groups, tail_added: self.quiet, at: 0, step: None, phase, place });
            self.opened.clear();
        }
        let mut out = Vec::new();
        self.run(ctx, facts, events, &mut out);
        out
    }

    /// The pass, from where it is, until it ends or a step waits.
    fn run(&mut self, ctx: &Ctx, facts: &Facts, events: &Events, out: &mut Vec<Note>) {
        let Some(mut pass) = self.pass.take() else { return };
        loop {
            if pass.at >= pass.groups.len() {
                if !pass.tail_added {
                    // 400-499, unless in parody mode (and not between some chapters): decided
                    // with the story as the main banks left it
                    pass.tail_added = true;
                    if !ctx.parody {
                        let all = frame_groups(&self.story, facts.volume, false);
                        pass.groups.extend(all.into_iter().filter(|&g| g >= 400));
                    }
                    continue;
                }
                break;
            }
            let grp = pass.groups[pass.at];
            let (first, mut open) = match pass.step.take() {
                Some(s) => s,
                None if facts.phase < 0 => break,
                None => {
                    let w = self.story.event_word(grp);
                    let done = |g| self.story.event_word(g) >> COMPLETE & 1 != 0;
                    // (evmng.cpp eventSub: SIGN-02 to SIGN-05 wait for Vol. 3's M304, in the same cathedral)
                    let waits = (165..=168).contains(&grp) && done(203) && !done(204);
                    let skip = waits || w >> COMPLETE & 1 != 0 || w >> FINISHED & 1 != 0;
                    let script = events.scripts.get(&(grp as usize));
                    match script {
                        Some(sc) if !skip && check_open(&self.story, ctx, facts, &CurrentOpen::default(), grp, -1, &sc.header) => (0, CurrentOpen::default()),
                        _ => {
                            pass.at += 1;
                            continue;
                        }
                    }
                }
            };
            let script = &events.scripts[&(grp as usize)];
            let mut held = false;
            for (ev, step) in script.steps.iter().enumerate().skip(first) {
                for c in &step.contexts {
                    open.set(c, facts);
                }
                if self.story.event_bit(grp, step_bit(ev)) || !check_open(&self.story, ctx, facts, &open, grp, ev as i32, &step.conditions) {
                    continue;
                }
                let w = waits(&step.actions);
                // a step that waits changes the story once it has played (`done`)
                let effects = if w { Vec::new() } else { execute_held(&mut self.story, ctx, grp, ev, &step.actions, Level::Play, &self.held) };
                if step.actions.iter().any(|c| c.tag == 0x58) {
                    // level 2: the party's members now (their cast ids; other players' slots aside)
                    let mut bits = 1; // (Kite)
                    for &(id, cast) in &facts.slots {
                        if id >= 0 && id == cast && id < 32 {
                            bits |= 1 << id;
                        }
                    }
                    self.story.set_i32(field::MEMBER_SAVE, bits);
                }
                if repeats(&step.actions) {
                    self.opened.insert((grp, ev));
                    if !self.sent.insert((grp, ev)) {
                        continue; // (sent already: the players' games have it)
                    }
                }
                if !w && pass.phase < 5 && self.story.event_bit(grp, step_bit(ev)) {
                    self.setups.push((grp, ev));
                }
                out.push(Note::Step { grp, ev, waits: w, effects });
                if w {
                    self.waiting = Some((grp, ev));
                    pass.step = Some((ev + 1, open));
                    held = true;
                    break;
                }
            }
            if held {
                self.pass = Some(pass);
                return;
            }
            pass.at += 1;
        }
        // repeating steps that didn't open this time go again when they next do
        let opened = std::mem::take(&mut self.opened);
        if pass.place != self.place {
            return; // (moved mid-pass: this place's load has its own passes)
        }
        self.sent.retain(|k| opened.contains(k));
        if matches!(pass.phase, 0 | 2 | 4) {
            self.phase_done = self.phase_done.max(pass.phase);
            out.push(Note::Phase(pass.phase + 1));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use imoq_data::events::{layout, layout_len, Kind, Script, Step};
    use imoq_data::story::{field, SLOT_SIZE};
    use imoq_data::world::WorldTables;

    fn cmd(kind: Kind, tag: i16, args: &[i16]) -> Command {
        let n = layout(kind, tag).map(layout_len);
        assert_eq!(n, Some(args.len()), "{kind:?} {tag:#x}");
        Command { kind, tag, args: args.to_vec() }
    }

    fn blank() -> Story {
        let mut b = vec![0u8; SLOT_SIZE];
        b[field::MAIL_ORDER.0..field::MAIL_ORDER.0 + 1024].fill(0xFF);
        Story::from_file(&b).unwrap()
    }

    fn args(kind: Kind, tag: i16) -> Vec<i16> {
        vec![0; layout(kind, tag).map(layout_len).unwrap()]
    }

    /// Group 50: step 0 at phase 0 (a story change), step 1 at phase 5 a message (waits), step 2
    /// a story change after it.
    fn events() -> Events {
        let phase = |p: i16, comp: i16| {
            let mut a = args(Kind::Context, 3);
            a[0] = p;
            a[1] = comp;
            cmd(Kind::Context, 3, &a)
        };
        let flag = |num: i16| cmd(Kind::Action, 0x2, &[num]);
        let message = cmd(Kind::Action, 0x6, &args(Kind::Action, 0x6));
        let mut e = Events::default();
        e.scripts.insert(
            50,
            Script {
                group: 50,
                label: "test".into(),
                table: "test".into(),
                header: Vec::new(),
                steps: vec![
                    Step { contexts: vec![phase(0, 0)], conditions: Vec::new(), actions: vec![flag(0)] },
                    Step { contexts: vec![phase(5, 0)], conditions: Vec::new(), actions: vec![message.clone()] },
                    Step { contexts: Vec::new(), conditions: Vec::new(), actions: vec![flag(2)] },
                ],
                len: 0,
            },
        );
        e
    }

    #[test]
    fn passes_follow_the_load_and_wait_for_scenes() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: true };
        let events = events();
        let mut r = Runner::new(blank());
        let mut f = Facts { status: 5, area: 1, town: -1, field: 3, dungeon: -1, floor: -1, block: -1, phase: 0, volume: 1, ..Default::default() };
        // phase 0: step 0 plays at once, then the phase after it goes out
        let n = r.frame(&ctx, &f, &events);
        assert_eq!(n, vec![Note::Step { grp: 50, ev: 0, waits: false, effects: vec![] }, Note::Phase(1)]);
        assert!(r.story.event_bit(50, 0));
        // the load holds (still 0): no second pass; between phases nothing (and an action tried
        // then waits: `tries`)
        assert!(!r.tries(&f));
        assert!(r.frame(&ctx, &f, &events).is_empty());
        f.phase = 1;
        assert!(!r.tries(&f));
        assert!(r.frame(&ctx, &f, &events).is_empty());
        f.phase = 2;
        assert_eq!(r.frame(&ctx, &f, &events), vec![Note::Phase(3)]);
        f.phase = 4;
        assert_eq!(r.frame(&ctx, &f, &events), vec![Note::Phase(5)]);
        assert!(!r.tries(&f), "phase 4 done: a load's last phase");
        // up: step 1's message holds the pass; step 2 waits behind it
        f.phase = 5;
        assert!(r.tries(&f));
        assert_eq!(r.frame(&ctx, &f, &events), vec![Note::Step { grp: 50, ev: 1, waits: true, effects: vec![] }]);
        assert_eq!(r.waiting, Some((50, 1)));
        assert!(!r.tries(&f), "a step plays");
        assert!(r.frame(&ctx, &f, &events).is_empty());
        assert!(!r.story.event_bit(50, 1), "its story changes once it has played");
        assert!(r.done(&ctx, &events, 50, 0, true).is_none());
        assert_eq!(r.done(&ctx, &events, 50, 1, true), Some(vec![]));
        assert!(r.story.event_bit(50, 1));
        assert_eq!(r.frame(&ctx, &f, &events), vec![Note::Step { grp: 50, ev: 2, waits: false, effects: vec![] }]);
        assert!(r.frame(&ctx, &f, &events).is_empty());
        // gone during step 1 of a reload: step 0 (set at phase 0) comes back for the next load
        let mut r2 = Runner::new(blank());
        f.phase = 0;
        r2.frame(&ctx, &f, &events);
        f.phase = 5;
        r2.frame(&ctx, &f, &events);
        assert_eq!(r2.waiting, Some((50, 1)));
        assert_eq!(r2.abandon(), vec![(50, 0)]);
        assert!(!r2.story.event_bit(50, 0) && !r2.story.event_bit(50, 1));
        // ... and a set-up step that waits (a spawn: Orca at the gate) counts as one once played
        let mut ev2 = events.clone();
        let s0 = &mut ev2.scripts.get_mut(&50).unwrap().steps[0];
        s0.actions.insert(0, cmd(Kind::Action, 0x6, &args(Kind::Action, 0x6)));
        let mut r3 = Runner::new(blank());
        f.phase = 0;
        assert_eq!(r3.frame(&ctx, &f, &ev2), vec![Note::Step { grp: 50, ev: 0, waits: true, effects: vec![] }]);
        r3.done(&ctx, &ev2, 50, 0, true);
        r3.frame(&ctx, &f, &ev2);
        f.phase = 5;
        r3.frame(&ctx, &f, &ev2);
        assert_eq!(r3.waiting, Some((50, 1)));
        assert_eq!(r3.abandon(), vec![(50, 0)]);
        // a new place loads from phase 0 again
        f.field = 4;
        f.phase = 0;
        assert_eq!(r.frame(&ctx, &f, &events), vec![Note::Phase(1)]);
        // a borrowed story in their game: their own steps wait, their loads' phases pass
        let mut q = Runner::new(blank());
        q.quiet = true;
        let mut at = f.clone();
        at.field = 3;
        for (p, next) in [(0, 1), (2, 3), (4, 5)] {
            at.phase = p;
            assert_eq!(q.frame(&ctx, &at, &events), vec![Note::Phase(next)]);
        }
        at.phase = 5;
        assert!(q.frame(&ctx, &at, &events).is_empty() && q.waiting.is_none());
        q.quiet = false;
        assert!(!q.frame(&ctx, &at, &events).is_empty() || q.waiting.is_some(), "theirs again: they open");
        // a scene step that takes the owner to another place: the old pass, done there, says
        // nothing of the new place's load, which then has its own phase-0 pass
        let mut r4 = Runner::new(blank());
        f.field = 3;
        for p in [0, 2, 4] {
            f.phase = p;
            r4.frame(&ctx, &f, &events);
        }
        f.phase = 5;
        r4.frame(&ctx, &f, &events);
        assert_eq!(r4.waiting, Some((50, 1)));
        r4.story.set_event_bit(50, 0, false); // (step 0 again at the new place)
        f.field = 4;
        f.phase = 0;
        assert!(r4.frame(&ctx, &f, &events).is_empty(), "moved while the step plays");
        r4.done(&ctx, &events, 50, 1, true);
        let n = r4.frame(&ctx, &f, &events);
        assert!(!n.contains(&Note::Phase(5)), "{n:?}");
        assert_eq!(r4.frame(&ctx, &f, &events), vec![Note::Step { grp: 50, ev: 0, waits: false, effects: vec![] }, Note::Phase(1)]);
    }

    #[test]
    fn disabling_events_mid_pass_stops_mail() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: false };
        let mut events = events();
        let mail = imoq_data::events::parse(450, "mail", "test", &[0, 0, 4, 0, -1]).unwrap();
        events.scripts.insert(450, mail);
        let mut runner = Runner::new(blank());
        let mut facts = Facts { phase: 5, volume: 1, ..Default::default() };
        runner.frame(&ctx, &facts, &events);
        runner.done(&ctx, &events, 50, 1, true).unwrap();
        facts.phase = -1;
        assert!(runner.frame(&ctx, &facts, &events).is_empty());
        facts.phase = 5;
        assert!(runner.frame(&ctx, &facts, &events).iter().any(|note| matches!(note, Note::Step { grp: 450, .. })));
    }

    #[test]
    fn repeating_steps_go_once_and_finished_events_complete_at_a_scene_change() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: true };
        let mut a = args(Kind::Context, 3);
        a[0] = 5;
        let mut e = Events::default();
        e.scripts.insert(
            52,
            Script {
                group: 52,
                label: "test".into(),
                table: "test".into(),
                header: Vec::new(),
                steps: vec![Step { contexts: vec![cmd(Kind::Context, 3, &a)], conditions: Vec::new(), actions: vec![cmd(Kind::Action, 0x4, &[])] }],
                len: 0,
            },
        );
        let mut r = Runner::new(blank());
        r.story.set_event_bit(7, FINISHED, true);
        let mut f = Facts { status: 5, area: 0, town: 1, field: 0, dungeon: -1, floor: -1, block: -1, phase: 5, volume: 1, ..Default::default() };
        let step = Note::Step { grp: 52, ev: 0, waits: false, effects: vec![] };
        assert_eq!(r.frame(&ctx, &f, &e), vec![step.clone()]);
        assert!(r.story.event_bit(7, COMPLETE), "finished: complete at the scene's start");
        assert!(!r.story.event_bit(52, 0), "a repeating step sets no flag");
        assert!(r.frame(&ctx, &f, &e).is_empty(), "sent once");
        // a pass where it doesn't open (phase 4 of a reload), then it does again: sent again
        f.phase = 4;
        r.frame(&ctx, &f, &e);
        f.phase = 5;
        assert_eq!(r.frame(&ctx, &f, &e), vec![step]);
        // a new scene at the same place (the top page, then the desktop: one place to the story)
        // is a new load: an event finished in the last one completes, and its phases run again
        r.story.set_event_bit(8, FINISHED, true);
        r.story.set_event_bit(499, FINISHED, true);
        f.phase = 5;
        r.frame(&ctx, &f, &e);
        assert!(!r.story.event_bit(8, COMPLETE), "the same scene");
        f.scene += 1;
        f.phase = 0;
        assert_eq!(r.frame(&ctx, &f, &e), vec![Note::Phase(1)], "phase 0 again");
        assert!(r.story.event_bit(8, COMPLETE), "complete from the new scene");
        assert!(r.story.event_bit(499, COMPLETE), "late mail also completes");
    }

    /// SIGN-02 to SIGN-05 share Vol. 3's cathedral with M304 (204): none of their steps while it is open.
    #[test]
    fn sign_side_quests_wait_for_m304() {
        let world = WorldTables::default();
        let ctx = Ctx { world: &world, parody: true };
        let mut e = Events::default();
        for grp in [165, 168, 169] {
            let steps = vec![Step { contexts: Vec::new(), conditions: Vec::new(), actions: vec![cmd(Kind::Action, 0x2, &[0])] }];
            e.scripts.insert(grp, Script { group: grp, label: "test".into(), table: "test".into(), header: Vec::new(), steps, len: 0 });
        }
        let f = Facts { status: 5, area: 1, town: 0, field: 15, dungeon: -1, floor: -1, block: 1, phase: 5, volume: 3, ..Default::default() };
        let played = |m303: bool, m304: bool| {
            let mut r = Runner::new(blank());
            r.story.set_event_bit(203, COMPLETE, m303);
            r.story.set_event_bit(204, COMPLETE, m304);
            r.frame(&ctx, &f, &e);
            [165, 168, 169].map(|g| r.story.event_bit(g, 0))
        };
        assert_eq!(played(false, false), [true, true, true], "Vol. 2, and Vol. 3 before it");
        assert_eq!(played(true, false), [false, false, true], "M304 open");
        assert_eq!(played(true, true), [true, true, true], "M304 done");
    }

    /// 7g: the volume's end (the ending's 0x94 then 0x93, at level 2): the clear counted, the story
    /// still in the volume until the player goes on; parody mode counts none.
    #[test]
    fn a_volumes_end_counts_its_clear() {
        let w = WorldTables::default();
        let acts = vec![cmd(Kind::Action, 0x94, &args(Kind::Action, 0x94)), cmd(Kind::Action, 0x93, &args(Kind::Action, 0x93))];
        let mut s = blank();
        assert_eq!(s.volume(), 1);
        assert!(!s.go_on(), "nothing cleared");
        let ctx = crate::story::Ctx { world: &w, parody: false };
        crate::story::execute(&mut s, &ctx, 31, 1, &acts, crate::story::Level::Flags);
        assert_eq!((s.clears(), s.volume()), (0, 1), "(level 1: nothing)");
        crate::story::execute(&mut s, &ctx, 31, 1, &acts, crate::story::Level::Play);
        assert_eq!((s.clears(), s.volume()), (1, 1), "cleared, not gone on");
        assert!(!s.completed().contains(&100));
        assert!(s.go_on() && !s.go_on(), "once");
        assert_eq!(s.volume(), 2);
        assert!(s.completed().contains(&100), "LoadGame marks Vol. 2's first event complete");
        let parody = crate::story::Ctx { world: &w, parody: true };
        crate::story::execute(&mut s, &parody, 31, 1, &acts, crate::story::Level::Play);
        assert_eq!((s.clears(), s.volume()), (1, 2), "parody mode counts no clear");
        // Vol. 2's, 3's and 4's ends: a Vol. 4 cleared stays in Vol. 4
        for _ in 0..3 {
            crate::story::execute(&mut s, &ctx, 31, 1, &acts, crate::story::Level::Play);
            s.go_on();
        }
        assert_eq!((s.clears(), s.volume()), (4, 4));
        assert!(s.completed().contains(&200) && s.completed().contains(&300) && !s.completed().contains(&400));
    }
}
