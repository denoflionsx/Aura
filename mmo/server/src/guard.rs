//! Gap 5: one bug, one casualty. A panic in one place's step, one player's message or story frame,
//! or the scripts' host ends only that (the place starts again, the player is sent away to
//! rejoin, the scripts stop), not every player's session. Script callbacks catch their own
//! (imoq_script's `guarded`).

use super::*;

/// A place that failed this many times isn't run again until the server restarts (its players'
/// games run it, as a place nobody serves).
pub(super) const PLACE_FAILURES: u32 = 3;
/// Frames in a row whose backstop caught a panic before the server stops (cleanly, saving).
const FRAME_FAILURES: u32 = 10 * FRAMES_PER_SECOND as u32;
/// Frames in a row the scripts' host panicked before the scripts stop.
const SCRIPT_FAILURES: u32 = 3;

/// What isolation keeps.
#[derive(Default)]
pub(super) struct Guard {
    /// Places that failed, and how often
    pub(super) failed: BTreeMap<Key, u32>,
    frames_failing: u32,
    scripts_failing: u32,
    /// Tests: a bug in this zone's step, or in handling this message type
    #[cfg(test)]
    pub(super) bug_zone: Option<i32>,
    #[cfg(test)]
    pub(super) bug_message: Option<u8>,
}

/// Runs `f`, a panic in it caught: its message (where it was is logged by the panic hook).
pub(super) fn caught<T>(f: impl FnOnce() -> T) -> Result<T, String> {
    std::panic::catch_unwind(std::panic::AssertUnwindSafe(f)).map_err(|p| {
        p.downcast_ref::<&str>().map(|m| m.to_string()).or_else(|| p.downcast_ref::<String>().cloned()).unwrap_or_else(|| "(no message)".into())
    })
}

/// Panics go to the log (and its file) with where they happened, not only to standard error.
pub(super) fn log_panics() {
    std::panic::set_hook(Box::new(|info| {
        let thread = std::thread::current();
        log(&format!("panic ({} thread): {info}", thread.name().unwrap_or("a")));
    }));
}

impl Server {
    /// One frame, its panics caught (the backstop under the finer catches); false when failing
    /// frames went on too long and the server should stop.
    pub(super) fn guarded_frame(&mut self) -> bool {
        let at = self.frame;
        match caught(|| {
            self.frame();
            self.ops_frame();
            self.panel_frame();
            self.randomizer_frame();
        }) {
            Ok(()) => {
                self.guard.frames_failing = 0;
                true
            }
            Err(why) => {
                self.frame = at + 1; // (the frame counts, or what's keyed to it would repeat)
                self.guard.frames_failing += 1;
                if self.guard.frames_failing == 1 || self.guard.frames_failing % FRAMES_PER_SECOND as u32 == 0 {
                    log(&format!("a frame failed (a server bug: {why}); {} in a row", self.guard.frames_failing));
                }
                if self.guard.frames_failing >= FRAME_FAILURES {
                    log("frames kept failing for 10 seconds: stopping (saving first)");
                    self.hooks.notice("The server keeps failing and stops (its log says more)");
                    return false;
                }
                true
            }
        }
    }

    /// An event from the network, its panic caught: the player it came from is sent away.
    pub(super) fn guarded_event(&mut self, ev: Event) {
        let peer = match &ev {
            Event::Joined { peer, .. } | Event::Left { peer, .. } | Event::Message { peer, .. } | Event::Relayed { peer, .. } | Event::Undelivered { peer, .. } => Some(*peer),
            Event::Failed { .. } => None,
        };
        if let Err(why) = caught(|| {
            #[cfg(test)]
            if let Event::Message { data, .. } = &ev {
                assert!(self.guard.bug_message.is_none() || self.guard.bug_message != data.first().copied(), "a test's bug in a message");
            }
            self.on_event(ev)
        }) {
            match peer {
                Some(p) if self.conns.contains_key(&p) => self.send_away(p, &format!("handling their message failed (a server bug: {why})")),
                _ => log(&format!("handling an event failed (a server bug: {why})")),
            }
        }
    }

    /// One place's frame, its panic caught: the place is closed, its players told, and their next
    /// state opens it anew (until it has failed `PLACE_FAILURES` times).
    pub(super) fn guarded_field_step(&mut self, key: Key) {
        if let Err(why) = caught(|| {
            #[cfg(test)]
            assert!(self.guard.bug_zone != Some(key.place().zone), "a test's bug in a place");
            self.step_field(key)
        }) {
            self.fail_place(key, &why);
        }
    }

    pub(super) fn fail_place(&mut self, key: Key, why: &str) {
        let n = {
            let n = self.guard.failed.entry(key).or_insert(0);
            *n += 1;
            *n
        };
        let Some(f) = self.fields.remove(&key) else {
            log(&format!("a place failed (a server bug: {why})"));
            return;
        };
        let again = if n >= PLACE_FAILURES { "it won't run here again until the server restarts" } else { "it starts again" };
        log(&format!("{} failed (a server bug: {why}); {} player(s) there; {again} ({n} failure(s))", f.name(), f.players.len()));
        self.hooks.notice(&format!("{} failed, a server bug (its log says more); {again}", webhook::plain(&f.name())));
        let place = key.place();
        if f.party.is_none() {
            super::send_serve(&mut self.host, f.peer, BROADCAST, false, &place, &key);
        } else {
            for (&p, &block) in &f.rooms {
                super::send_serve(&mut self.host, f.peer, p, false, &Place { block, ..place }, &key);
            }
            if f.used != FloorState::default() {
                self.floors_used.insert(key, f.used.clone());
            }
        }
        self.host.remove_virtual(f.peer);
        for &p in &f.players {
            if let Some(c) = self.conns.get_mut(&p) {
                c.field = None;
            }
            self.tell(p, "The server had a problem with this place (logged); it starts again.");
        }
    }

    /// Whether the server runs this place (one that failed too often it doesn't).
    pub(super) fn place_ok(&self, key: &Key) -> bool {
        self.guard.failed.get(key).is_none_or(|&n| n < PLACE_FAILURES)
    }

    /// The scripts' frame, its panic caught; the scripts stop after `SCRIPT_FAILURES` in a row.
    pub(super) fn guarded_scripts_frame(&mut self) {
        match caught(|| self.scripts_frame()) {
            Ok(()) => self.guard.scripts_failing = 0,
            Err(why) => {
                self.guard.scripts_failing += 1;
                log(&format!("scripts: their frame failed (a server bug: {why})"));
                if self.guard.scripts_failing >= SCRIPT_FAILURES && self.scripts.is_some() {
                    if let Some(h) = &mut self.scripts {
                        let _ = caught(|| h.save_data());
                    }
                    self.scripts = None;
                    log("scripts: stopped after failing frames in a row; restart the server to run them again");
                    self.hooks.notice("The scripts stopped after failing again and again (the log says more); they run again after a restart");
                }
            }
        }
    }

    /// A player sent away after a bug in what the server does for them: told, then disconnected,
    /// as a kick (what the server keeps for them stays as it last was).
    pub(super) fn send_away(&mut self, peer: Peer, why: &str) {
        log(&format!("{} (player {peer}): {why}; sending them away to rejoin", self.conns.get(&peer).map_or("?", |c| c.name.as_str())));
        self.kick_peer(peer, "a server problem (logged); join again"); // (70 characters in all)
    }
}
