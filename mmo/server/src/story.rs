//! The story on the server (milestone 7d): a story runner (imoq_world::story_runner) per story
//! owner, the steps it opens sent to the players following it, and what their games tell it.
//!
//! - **Owners.** In a field or dungeon a party's story is its leader's (the members follow it, as
//!   on the online branch); anywhere else (towns, the desktop) each player owns their own.
//! - **Facts.** Each player's game reports what the conditions read that only it sees
//!   (kStoryFacts sections); an owner's run its story. Actions (kOperate) count for one pass.
//! - **Steps** go to the owner's followers as party notes from the server (kMember: a step to play
//!   where it opened, the load phases passed, the owner's answers), and their games play them.
//!   A step that waits holds the owner's runner until their game says it has played it
//!   (kStoryDone).
//! - **Story changes outside events** a player's game makes (kStoryInput: a BBS post, mail or
//!   news read) count when the story has that post or mail to read.
use crate::proto;
use imoq_data::events::Events;
use imoq_data::story::Story;
use imoq_world::story::{execute, step_bit, Ctx, Effect, Facts, Level};
use imoq_world::story_runner::{Note, Runner};
use std::collections::VecDeque;

/// How long the Chaos Gate's words wait for the story to look (it doesn't while a step plays).
const WORDS_FRAMES: u32 = imoq_world::FRAMES_PER_SECOND;

/// One player's story as the server runs it.
pub struct Owner {
    pub runner: Runner,
    /// What their game last reported (all sections; `core` once the first core came).
    pub facts: Facts,
    pub core: bool,
    /// Actions their game tried, each for one pass: (num, target type bits, target story id).
    pub operates: VecDeque<(i32, i32, i32)>,
    /// The Chaos Gate's words they last entered: kept apart from the facts (the next report, often
    /// here before a frame has looked, has none). Until a step that asks for them opens, they go
    /// elsewhere, or `WORDS_FRAMES` have gone: the words, their area and server, the frames left.
    pub words: Option<([i32; 3], (i32, i32), u32)>,
    /// Whose story they follow while it isn't their own (a party's leader in a field or dungeon),
    /// and whether they share it: at the leader's progress when they began following, the
    /// leader's steps go into their own story as their game plays them; not, they borrow it
    /// (their game plays the steps, their story here stays as it was).
    pub follows: Option<(imoq_net::Peer, bool)>,
    /// The party's leader whose chapter (the main story's group) they were in as both were in the
    /// party: the leader's progress is theirs too from then on.
    pub agreed: Option<imoq_net::Peer>,
    /// The event positions their steps set (0x75: floor, block, number, dirc, pos) at the place
    /// `ev_place` (the game's are cleared with the scene).
    pub ev_pos: Vec<(i32, i32, i32, i32, [i32; 3])>,
    pub ev_place: [i32; 4],
    /// An event's portals and enemies made before the field they belong in opened here (a load's
    /// phase-0 steps come before the game says it's in the field): (step, the effect), made when
    /// the owner enters the field, dropped at another place.
    pub held_entries: Vec<(i32, usize, Effect)>,
    /// The story's boss whose event came before they reached its stage (7f: the step runs on the
    /// floor the warp takes them from), until they're there; a change of place keeps it.
    pub held_boss: Option<(i32, usize, Effect)>,
    /// The steps here that brought an enemy or a boss in: (group, step, type, code). One whose
    /// enemy still lives when the player drops out plays again next time (`fights_left`).
    pub fights: Vec<(i32, usize, i32, i32)>,
    /// The frame the story began waiting for their party at a step that brings a boss in (their
    /// members on the way to its stage), until all are in their field or `PARTY_BOSS_WAIT` has gone.
    pub boss_party_since: Option<u64>,
    /// A boss their game runs (not ported yet) whose event came before they reached its stage: its
    /// Data Drain item is credited there.
    pub game_boss: Option<i32>,
    /// A step sent to them that takes them off the target list as it begins (MenuBan), until their
    /// game says so itself or has played it: the word comes a moment later, and a portal beside
    /// them opened first (the tutorial's lesson).
    pub banned: Option<(i32, usize)>,
    /// The frame they came into a field run here, until their story has looked at the place
    /// (`settled`): the event that meets them there comes first, as in the game's load, not the
    /// portal beside them.
    pub settling: Option<u64>,
    /// Steps sent to them (their own runner's or a leader's) and not yet played: only those count
    /// (a shared story, the gains a step gives). With the area and field each was for.
    pub expected: VecDeque<(i32, usize, [i32; 2])>,
    /// Of those, the ones for the place they were at when they stopped following a leader whose
    /// story they shared: theirs too once their game says so. The leader may be out first at a
    /// chapter's last step, their own scene still on.
    pub late: VecDeque<(i32, usize)>,
    /// Borrowing their leader's story: the group whose scene, sent to them, goes on in a town
    /// (`goes_on_in_town`). Its steps there are theirs too, until one lets Kite go: nothing of
    /// their own opens there, and he stayed held.
    pub carried: Option<i32>,
    /// The notes their runner sent since they came to `ev_place` (a step's (grp, ev), the
    /// message): a party member who starts following them there gets these first. Members trail
    /// their leader through gates, stairs and event points; before, the steps that open as the
    /// leader arrives (a field's arrival scene) went to the leader alone.
    pub place_notes: Vec<(Option<(i32, usize)>, Vec<u8>)>,
}

impl Owner {
    pub fn new(story: Story) -> Owner {
        Owner { runner: Runner::new(story), facts: Facts::default(), core: false, operates: VecDeque::new(), words: None, follows: None, agreed: None, expected: VecDeque::new(), late: VecDeque::new(), banned: None, settling: None, carried: None, ev_pos: Vec::new(), ev_place: [i32::MIN; 4], held_entries: Vec::new(), held_boss: None, fights: Vec::new(), boss_party_since: None, game_boss: None, place_notes: Vec::new() }
    }

    /// Following `leader` (whose story is `theirs`) from now, or no one: shares when in its chapter,
    /// or the next if they were together in one before (`agreed`).
    pub fn follow(&mut self, leader: Option<(imoq_net::Peer, &Story)>) -> Option<bool> {
        let now = leader.map(|(l, theirs)| {
            let (to, own) = (theirs.progress().0, self.runner.story.progress().0);
            (l, !self.runner.quiet && (to == own || (to == own + 1 && self.agreed == Some(l))))
        });
        if now.map(|n| n.0) == self.follows.map(|f| f.0) {
            return None;
        }
        if self.shares() {
            // (not what their leader's story went on to elsewhere: they come to that themselves)
            let here = note_place(&self.facts);
            self.late.extend(self.expected.iter().filter(|e| e.2 == here[..2]).map(|e| (e.0, e.1)));
            self.late.drain(..self.late.len().saturating_sub(64));
        }
        self.follows = now;
        self.expected.clear();
        now.map(|n| n.1)
    }

    /// The steps of the main story their leader has played and they haven't, from their own chapter
    /// to the leader's: taken as done (flags, and what they give), with the ends of the chapters.
    /// Each step and its changes outside the story.
    pub fn fill(&mut self, theirs: &Story, ctx: &Ctx, events: &Events) -> Vec<(i32, usize, Vec<Effect>)> {
        let mut out = Vec::new();
        for grp in self.runner.story.progress().0 % 1000..=theirs.progress().0 % 1000 {
            if let Some(script) = events.scripts.get(&(grp as usize)) {
                for (ev, step) in script.steps.iter().enumerate() {
                    if theirs.event_bit(grp, step_bit(ev)) && !self.runner.story.event_bit(grp, step_bit(ev)) {
                        out.push((grp, ev, execute(&mut self.runner.story, ctx, grp, ev, &step.actions, Level::CatchUp)));
                    }
                }
            }
            for end in [62, 63] {
                if theirs.event_bit(grp, end) {
                    self.runner.story.set_event_bit(grp, end, true);
                }
            }
        }
        out
    }

    /// Their game borrows its party's leader's story from now, or has its own back (kStoryInput's
    /// INPUT_BORROW). Meanwhile nothing of theirs opens, and the leader's steps aren't theirs.
    /// Whether that's news.
    pub fn borrows(&mut self, on: bool) -> bool {
        if self.runner.quiet == on {
            return false;
        }
        self.runner.quiet = on;
        self.late.clear();
        self.carried = None;
        if let (true, Some(f)) = (on, &mut self.follows) {
            f.1 = false;
        }
        true
    }

    /// A step sent to them (`carried`).
    pub fn carry(&mut self, grp: i32, actions: &[imoq_data::events::Command]) {
        if self.runner.quiet && imoq_world::story::goes_on_in_town(actions) {
            self.carried = Some(grp);
        } else if self.carried.is_some_and(|c| c != grp || imoq_world::story::leaves_held(actions) == Some(false)) {
            self.carried = None;
        }
    }

    /// A step sent to them, for `place` (`note_place`).
    pub fn sent(&mut self, grp: i32, ev: usize, place: [i32; 4]) {
        if self.expected.len() >= 64 {
            self.expected.pop_front();
        }
        self.expected.push_back((grp, ev, [place[0], place[1]]));
    }

    /// Whether enemies and portals leave them alone: an event holds their scene.
    pub fn unlisted(&self) -> bool {
        self.facts.unlisted || self.banned.is_some() || self.settling.is_some()
    }

    /// Whether a player who came into a field `frames` ago is past the arrival: a second, and the
    /// story they follow running there (`looked`); five seconds at most.
    pub fn settled(frames: u64, looked: bool) -> bool {
        let second = super::FRAMES_PER_SECOND as u64;
        frames >= 5 * second || frames >= second && looked
    }

    /// Their game played a step: whether it goes into their own story, being one sent to them (then
    /// no longer expected) while they share their leader's, or shared it (`late`).
    pub fn take_sent(&mut self, grp: i32, ev: usize) -> bool {
        let now = self.expected.iter().position(|e| (e.0, e.1) == (grp, ev)).and_then(|i| self.expected.remove(i));
        let late = self.late.iter().position(|&e| e == (grp, ev)).and_then(|i| self.late.remove(i));
        now.is_some() && self.shares() || late.is_some()
    }

    /// What a save of theirs says of their own things (`Story::take_players`). The key items of a
    /// step their game is playing stay as they are here: the save may have them already (it's sent
    /// two seconds after a change, the scene still on), and the step gives them here once played.
    /// Taken from both, RACHEL-1's traded item counted twice, and the next trade wants exactly one.
    pub fn take_players(&mut self, theirs: &Story, events: Option<&Events>) {
        let story = &self.runner.story;
        let sent = self.expected.iter().filter(|_| self.shares()).map(|e| (e.0, e.1)).chain(self.late.iter().copied());
        let shared = sent.filter(|&(grp, ev)| !story.event_bit(grp, step_bit(ev)));
        let held: Vec<(i32, i32)> = self
            .runner
            .waiting
            .iter()
            .copied()
            .chain(shared)
            .filter_map(|(grp, ev)| events?.scripts.get(&(grp as usize))?.steps.get(ev))
            .flat_map(|s| imoq_world::story::key_items(&s.actions))
            .map(|id| (id, story.key_item(id)))
            .collect();
        let story = &mut self.runner.story;
        story.take_players(theirs);
        for (id, n) in held {
            story.set_key_item(id, n);
        }
    }

    /// Following a leader whose story they share.
    pub fn shares(&self) -> bool {
        self.follows.is_some_and(|f| f.1)
    }

    /// An entry's event position (`ccEntryEventMng`): the first set with that number, from
    /// `player` when its floor and block are 9999 or more; and its direction (degrees). None: no
    /// such position (the game puts it at the origin).
    pub fn entry_pos(&self, marker: i32, player: [f32; 3]) -> Option<([f32; 3], i32)> {
        let &(floor, block, _, dirc, p) = self.ev_pos.iter().find(|e| e.2 == marker)?;
        let mut pos = [p[0] as f32, p[1] as f32, p[2] as f32];
        if floor >= 9999 && block >= 9999 {
            pos = [pos[0] + player[0], pos[1] + player[1], pos[2] + player[2]];
        }
        Some((pos, dirc))
    }

    /// A report of the core facts came: the gate's words in it are kept for the story to see.
    pub fn core_came(&mut self) {
        self.core = true;
        if self.facts.words.iter().all(|&w| w >= 0) {
            self.words = Some((self.facts.words, (self.facts.area, self.facts.server), WORDS_FRAMES));
        }
        self.facts.words = [-1; 3];
    }

    /// The facts for this frame's pass: the last reported, with the next action tried (while a
    /// step plays the actions wait: the game's thread is inside it).
    pub fn frame_facts(&mut self) -> Facts {
        let mut f = self.facts.clone();
        // (kept until a frame tries the story: one popped where none runs, as a scene's load sits
        // at its last phase, was lost: G115's first talk)
        if self.runner.tries(&f) {
            if let Some((num, t, code)) = self.operates.pop_front() {
                f.operate_set = num;
                f.target = (num == 9 && code >= 0).then_some((t, code));
            }
        }
        self.words = self.words.filter(|w| w.1 == (f.area, f.server) && w.2 > 0).map(|w| (w.0, w.1, w.2 - 1));
        if let Some((words, ..)) = self.words {
            f.words = words;
        }
        f
    }
}

/// An event dungeon's event positions (`SetEventData`, area 2): its edit gimmicks of type 2, in
/// the table's order, as `ev_pos` keeps them (floor, block, number, facing in degrees, place).
/// (`GetEditDungeonPtr`: the area's first, whichever of its dungeons this is.)
pub fn edit_event_positions(ev: i32) -> Vec<(i32, i32, i32, i32, [i32; 3])> {
    let Some(e) = imoq_world::edit_dungeons::EDIT_DUNGEONS.iter().find(|e| e.ev == ev) else { return Vec::new() };
    e.gims.iter().filter(|g| g.ty == 2).map(|g| (g.floor, g.index, g.kind, [0, 180, 90, -90].get(g.direc as usize).copied().unwrap_or(0), [g.x, g.y, 0])).collect()
}

/// Where a note says it was (net_story.cpp's StoryNote and PhaseNote): area, field (an event
/// area's number, 0 none), dungeon (-1 outside one), part (a dungeon's room as floor * 256 + block,
/// a field's block, 0 outside).
pub fn note_place(f: &Facts) -> [i32; 4] {
    let part = if f.area == 2 { f.floor * 256 + (f.block & 0xFF) } else if f.block > 0 { f.block } else { 0 };
    [f.area, f.field, if f.area == 2 { f.dungeon } else { -1 }, part]
}

/// A runner's note as the message its followers get.
pub fn note_message(n: &Note, f: &Facts) -> Vec<u8> {
    let [area, field, dungeon, part] = note_place(f);
    match n {
        Note::Step { grp, ev, .. } => proto::member_note(proto::NOTE_STEP, &[*grp, *ev as i32, area, field, dungeon, part]),
        Note::Phase(p) => proto::member_note(proto::NOTE_PHASE, &[area, field, dungeon, part, *p]),
    }
}

/// A story change a player's game made outside events (kStoryInput), if the story allows it: a
/// post, mail or news item there to read (its state not 0) set to a read state. What it changed.
pub fn apply_input(story: &mut Story, kind: u8, a: i32, b: i32, value: i32) -> Option<String> {
    match kind {
        proto::INPUT_BBS => {
            let was = story.bbs(a, b);
            (was != 0 && value == 3 && was != 3).then(|| {
                story.set_bbs(a, b, 3);
                format!("read BBS post {a}.{b}")
            })
        }
        proto::INPUT_MAIL => {
            let was = story.mail_status(a);
            ((1..=6).contains(&was) && (2..=6).contains(&value) && value != was).then(|| {
                story.set_mail_status(a, value);
                format!("mail {a} {was} -> {value}")
            })
        }
        proto::INPUT_NEWS => {
            let was = story.web_news(a);
            (was != 0 && (2..=3).contains(&value) && value != was).then(|| {
                story.set_web_news(a, value);
                format!("news {a} {was} -> {value}")
            })
        }
        proto::INPUT_NEXT_VOLUME => (value == story.clears() && story.go_on()).then(|| format!("goes on to Vol. {}", story.volume())),
        _ => None,
    }
}

/// An effect for the log (7e applies them).
pub fn effect_text(e: &Effect) -> String {
    format!("{e:?}")
}

#[cfg(test)]
mod tests {
    use super::*;
    use imoq_data::story::{field, SLOT_SIZE};

    #[test]
    fn an_arrival_waits_for_the_story() {
        let mut o = Owner::new(Story::from_file(&vec![0u8; SLOT_SIZE]).unwrap());
        assert!(!o.unlisted());
        o.settling = Some(10);
        assert!(o.unlisted());
        assert!(!Owner::settled(59, true) && Owner::settled(60, true));
        assert!(!Owner::settled(299, false) && Owner::settled(300, false), "a story that never looks doesn't hold them for ever");
        // a lesson sent meanwhile goes on holding
        o.banned = Some((3, 5));
        o.settling = None;
        assert!(o.unlisted());
    }

    #[test]
    fn gate_words_outlast_the_next_report() {
        let mut o = Owner::new(Story::from_file(&vec![0u8; SLOT_SIZE]).unwrap());
        let report = |o: &mut Owner, area, words| {
            (o.facts.area, o.facts.words) = (area, words);
            o.core_came();
        };
        report(&mut o, 0, [8, 21, 34]);
        report(&mut o, 0, [-1; 3]); // (before a frame looked)
        assert_eq!(o.frame_facts().words, [8, 21, 34]);
        for _ in 1..WORDS_FRAMES {
            o.frame_facts();
        }
        assert_eq!(o.frame_facts().words, [-1; 3], "not for ever");
        report(&mut o, 0, [8, 21, 34]);
        report(&mut o, 1, [-1; 3]);
        assert_eq!(o.frame_facts().words, [-1; 3], "not in the field they lead to");
    }

    #[test]
    fn inputs_only_read_what_the_story_has() {
        let mut b = vec![0u8; SLOT_SIZE];
        b[field::MAIL_ORDER.0..field::MAIL_ORDER.0 + 1024].fill(0xFF);
        let mut s = Story::from_file(&b).unwrap();
        assert_eq!(apply_input(&mut s, proto::INPUT_BBS, 3, 0, 3), None, "no such post yet");
        s.set_bbs(3, 0, 1);
        assert!(apply_input(&mut s, proto::INPUT_BBS, 3, 0, 3).is_some());
        assert_eq!(s.bbs(3, 0), 3);
        assert_eq!(apply_input(&mut s, proto::INPUT_BBS, 3, 0, 1), None, "only read");
        s.set_mail_status(6, 1);
        assert!(apply_input(&mut s, proto::INPUT_MAIL, 6, 0, 4).is_some());
        assert_eq!(s.mail_status(6), 4);
        assert_eq!(apply_input(&mut s, proto::INPUT_MAIL, 7, 0, 4), None, "mail that never came");
        assert_eq!(apply_input(&mut s, proto::INPUT_NEWS, 20, 0, 3), None);
    }

    #[test]
    fn members_share_the_leaders_story_only_at_its_progress() {
        let mut b = vec![0u8; SLOT_SIZE];
        b[field::MAIL_ORDER.0..field::MAIL_ORDER.0 + 1024].fill(0xFF);
        let base = Story::from_file(&b).unwrap();
        let mut ahead = base.clone();
        ahead.set_event_bit(1, 62, true); // group 1 complete
        let mut m = Owner::new(base.clone());
        assert_eq!(m.follow(Some((1, &base))), Some(true));
        assert_eq!(m.follow(Some((1, &ahead))), None, "decided when following began");
        assert!(m.shares());
        m.sent(2, 0, [2, 5, 0, 0]);
        assert!(!m.take_sent(2, 1), "not sent");
        assert!(m.take_sent(2, 0));
        assert!(!m.take_sent(2, 0), "once");
        assert_eq!(m.follow(None), None);
        assert_eq!(m.follow(Some((3, &ahead))), Some(false));
        assert!(!m.shares(), "borrowed: their story stays");
        // their game says it holds the leader's: not shared even at the same progress
        assert_eq!(m.follow(Some((1, &base))), Some(true));
        assert!(m.borrows(true) && !m.borrows(true) && !m.shares());
        m.follow(None);
        assert_eq!(m.follow(Some((1, &base))), Some(false));
        assert!(m.borrows(false));
        m.follow(None);
        assert_eq!(m.follow(Some((1, &base))), Some(true));
    }

    #[test]
    fn a_shared_step_counts_after_the_leader_left() {
        let mut b = vec![0u8; SLOT_SIZE];
        b[field::MAIL_ORDER.0..field::MAIL_ORDER.0 + 1024].fill(0xFF);
        let base = Story::from_file(&b).unwrap();
        let mut m = Owner::new(base.clone());
        (m.facts.area, m.facts.field) = (2, 51);
        m.follow(Some((1, &base)));
        m.sent(114, 21, [2, 51, 0, 515]);
        m.sent(115, 0, [0, -1, -1, 0]); // the leader in town already, their story going on there
        m.follow(None);
        assert!(!m.take_sent(115, 0), "theirs to play in town");
        assert!(!m.take_sent(114, 20), "never sent");
        assert!(m.take_sent(114, 21));
        assert!(!m.take_sent(114, 21), "once");
        // borrowed: never theirs, not even one sent before
        m.follow(Some((1, &base)));
        m.sent(114, 21, [2, 51, 0, 515]);
        m.follow(None);
        assert!(m.borrows(true) && !m.take_sent(114, 21));
        m.follow(Some((1, &base)));
        m.sent(114, 21, [2, 51, 0, 515]);
        m.follow(None);
        assert!(!m.take_sent(114, 21));
    }

    #[test]
    fn a_member_in_the_leaders_chapter_takes_what_it_has_played() {
        let mut b = vec![0u8; SLOT_SIZE];
        b[field::MAIL_ORDER.0..field::MAIL_ORDER.0 + 1024].fill(0xFF);
        let mut mine = Story::from_file(&b).unwrap();
        mine.set_event_bit(1, 2, true); // a step their leader hasn't played
        let mut leader = Story::from_file(&b).unwrap();
        leader.set_event_bit(1, 0, true);
        leader.set_event_bit(1, 1, true);
        let step = || imoq_data::events::Step { actions: Vec::new(), ..Default::default() };
        let mut events = Events::default();
        for g in [1, 2] {
            events.scripts.insert(g, imoq_data::events::Script { group: g, label: String::new(), table: String::new(), header: Vec::new(), steps: (0..4).map(|_| step()).collect(), len: 0 });
        }
        let world = Default::default();
        let ctx = Ctx { world: &world, parody: false };
        let mut m = Owner::new(mine);
        assert_eq!(m.follow(Some((1, &leader))), Some(true), "the same chapter, at other steps");
        let took: Vec<_> = m.fill(&leader, &ctx, &events).iter().map(|f| (f.0, f.1)).collect();
        assert_eq!(took, [(1, 0), (1, 1)]);
        assert!((0..3).all(|e| m.runner.story.event_bit(1, e)) && !m.runner.story.event_bit(1, 3), "their own step stays");
        assert!(m.fill(&leader, &ctx, &events).is_empty(), "once");
        // the leader ended the chapter on the way: theirs too, if they were together in it
        m.follow(None);
        leader.set_event_bit(1, 63, true);
        leader.set_event_bit(2, 0, true);
        assert_eq!(m.follow(Some((1, &leader))), Some(false), "not together");
        m.follow(None);
        m.agreed = Some(1);
        assert_eq!(m.follow(Some((1, &leader))), Some(true));
        assert_eq!(m.fill(&leader, &ctx, &events).len(), 1);
        assert_eq!(m.runner.story.progress(), leader.progress());
        // two chapters on: too far
        m.follow(None);
        leader.set_event_bit(3, 63, true);
        assert_eq!(m.follow(Some((1, &leader))), Some(false));
    }

    #[test]
    fn entries_stand_at_their_event_positions() {
        let mut b = vec![0u8; SLOT_SIZE];
        b[field::MAIL_ORDER.0..field::MAIL_ORDER.0 + 1024].fill(0xFF);
        let mut o = Owner::new(Story::from_file(&b).unwrap());
        o.ev_pos.push((9999, 9999, 0, 90, [0, 4000, 0]));
        o.ev_pos.push((0, 3, 100, 0, [24000, 12000, 250]));
        o.ev_pos.push((0, 3, 100, 0, [1, 1, 1]));
        assert_eq!(o.entry_pos(0, [100.0, 200.0, 5.0]), Some(([100.0, 4200.0, 5.0], 90)), "from the player");
        assert_eq!(o.entry_pos(100, [100.0, 200.0, 5.0]), Some(([24000.0, 12000.0, 250.0], 0)), "the first with that number");
        assert_eq!(o.entry_pos(7, [0.0; 3]), None);
    }

    #[test]
    fn notes_say_where_the_step_opened() {
        let f = Facts { area: 2, field: 17, dungeon: 0, floor: 1, block: 3, ..Default::default() };
        assert_eq!(note_place(&f), [2, 17, 0, 259]);
        let f = Facts { area: 1, field: 0, dungeon: 5, block: 2, ..Default::default() };
        assert_eq!(note_place(&f), [1, 0, -1, 2]);
        let m = note_message(&Note::Step { grp: 14, ev: 3, waits: true, effects: vec![] }, &f);
        assert_eq!(m.len(), 2 + 12, "StoryNote: six shorts");
        assert_eq!(note_message(&Note::Phase(1), &f).len(), 2 + 10, "PhaseNote: five shorts");
    }

    /// 11.25 ends in the cathedral with Kite held and takes him to Mac Anu, where 11.27 lets him go: a
    /// member borrowing the story gets the steps between ("unable to move on return", 2026-12-31).
    #[test]
    fn a_scene_that_goes_on_in_town_goes_on_for_a_borrower() {
        use imoq_data::events::{Command, Kind};
        let c = |tag: u16, args: &[i16]| Command { kind: Kind::Action, tag: tag as _, args: args.to_vec() };
        let cathedral = [c(0x12, &[]), c(0x64, &[0, 0, -1, -1, -1, -1])];
        let (enter, thanks) = ([c(0xb, &[2, 15, 6, 4])], [c(0x12, &[]), c(0x13, &[])]);
        let mut m = Owner::new(Story::default());
        m.carry(11, &cathedral);
        assert_eq!(m.carried, None, "their own story plays it");
        m.borrows(true);
        m.carry(11, &thanks);
        assert_eq!(m.carried, None, "it let him go");
        m.carry(11, &[c(0x12, &[]), c(0x64, &[1, 0, 14, -1, -1, -1])]);
        assert_eq!(m.carried, None, "on to a field: its steps are theirs there");
        m.carry(11, &cathedral);
        assert_eq!(m.carried, Some(11));
        m.carry(11, &enter);
        assert_eq!(m.carried, Some(11), "still held");
        m.carry(11, &thanks);
        assert_eq!(m.carried, None);
        m.carry(11, &cathedral);
        m.borrows(false);
        assert_eq!(m.carried, None, "their own story again");
    }
}
