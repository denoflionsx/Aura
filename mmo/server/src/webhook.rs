//! The server's messages to Discord (docs/mmo-admins.md, "Messages to Discord"): `webhook`, a channel
//! for everyone (open and closed; who comes and goes with `webhook-joins`), `progress-webhook`, one for
//! the players' milestones in the story (in everyone's when there's none), and `staff-webhook`, one for the staff (what they did, sign-ins to the panel, faults).
//!
//! Whoever has a webhook's address can post there, so it's a secret: no log line, error or command
//! line of another program has it (curl reads it from its standard input). Addresses of players and
//! admins, codes and private chat are never posted: each line is written for its channel here or
//! where it happens, none is copied from the log.

use std::collections::{BTreeMap, VecDeque};
use std::io::Write;
use std::process::{Command, Stdio};
use std::sync::mpsc::{Receiver, RecvTimeoutError, SyncSender};
use std::time::{Duration, Instant};

use super::roles::By;
use super::{log, update, Peer, Server};

/// Discord takes 2000 characters a message; what happens close together goes in one.
const MOST: usize = 1900;
/// A line at most, what waits at most, and the least time between two messages (a channel's
/// webhooks may post 30 a minute).
const LINE: usize = 400;
const WAITING: usize = 100;
const PAUSE: Duration = Duration::from_millis(2500);
/// How long a line waits for others to join it.
const GATHER: Duration = Duration::from_secs(1);
/// How long the server's stop waits for the last messages.
pub(super) const LAST: Duration = Duration::from_secs(8);
/// An unasked staff line that's the same as one before isn't posted again this soon.
const AGAIN: Duration = Duration::from_secs(600);

/// A webhook's address, as Discord gives it.
#[derive(Clone)]
pub struct Address(String);

impl Address {
    /// None: not one. (Whoever says so mustn't repeat it: it may be one with a slip in it.)
    pub fn parse(s: &str) -> Option<Address> {
        let s = s.trim();
        // (a debug build's tests: a stand-in on this machine)
        let test = cfg!(debug_assertions).then(|| s.strip_prefix("http://127.0.0.1:")).flatten().and_then(|r| r.split_once('/')).map(|(_, r)| r);
        let path = test.or_else(|| {
            let (host, path) = s.strip_prefix("https://")?.split_once('/')?;
            ["discord.com", "discordapp.com", "ptb.discord.com", "canary.discord.com"].contains(&host.to_ascii_lowercase().as_str()).then_some(path)
        })?;
        let (path, query) = path.split_once('?').map_or((path, None), |(p, q)| (p, Some(q)));
        let digits = |t: &str| !t.is_empty() && t.bytes().all(|b| b.is_ascii_digit());
        // (a thread of the channel's may be named)
        if query.is_some_and(|q| !q.strip_prefix("thread_id=").is_some_and(digits)) {
            return None;
        }
        let parts: Vec<&str> = path.trim_end_matches('/').split('/').collect();
        let (id, token) = match parts[..] {
            ["api", "webhooks", id, token] => (id, token),
            ["api", v, "webhooks", id, token] if v.strip_prefix('v').is_some_and(digits) => (id, token),
            _ => return None,
        };
        (digits(id) && !token.is_empty() && token.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_')).then(|| Address(s.to_string()))
    }
}

impl std::fmt::Debug for Address {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("(a webhook)")
    }
}

/// Text someone else wrote, as it's shown: no formatting, no mention, no link, on one line.
pub(super) fn plain(s: &str) -> String {
    let mut out = String::new();
    for c in s.chars() {
        match c {
            // (and what hides or turns text around: zero widths, direction marks)
            c if c.is_control() || matches!(c, '\u{200b}'..='\u{200f}' | '\u{2028}'..='\u{202e}' | '\u{2060}'..='\u{206f}' | '\u{feff}') => out.push(' '),
            '\\' | '*' | '_' | '~' | '`' | '|' | '<' | '>' | '[' | ']' | '(' | ')' | '#' | '-' | ':' | '@' => {
                out.push('\\');
                out.push(c);
            }
            c => out.push(c),
        }
    }
    out.replace("://", ":/\u{200b}/").trim().to_string()
}

pub(super) fn bold(name: &str) -> String {
    format!("**{}**", plain(name))
}

/// The name a message goes under: Discord refuses some.
fn sender(name: &str) -> Option<String> {
    let n: String = name.chars().filter(|c| !c.is_control()).take(80).collect::<String>().trim().to_string();
    let low = n.to_lowercase();
    (!n.is_empty() && !["discord", "clyde", "everyone", "here"].iter().any(|w| low == *w || (*w == "discord" || *w == "clyde") && low.contains(w))).then_some(n)
}

/// A message's body, in ASCII (curl reads it as a line of its options).
pub(super) fn body(name: Option<&str>, text: &str) -> String {
    let mut v = serde_json::json!({ "content": text, "allowed_mentions": { "parse": [] }, "flags": 4 }); // (4: no previews)
    if let Some(n) = name {
        v["username"] = n.into();
    }
    let mut out = String::new();
    for c in v.to_string().chars() {
        if c.is_ascii() {
            out.push(c);
        } else {
            for u in c.encode_utf16(&mut [0; 2]) {
                out += &format!("\\u{u:04x}");
            }
        }
    }
    out
}

/// What became of a message.
#[derive(Debug, PartialEq)]
pub(super) enum Sent {
    Yes,
    /// Discord asks for a pause this long.
    Wait(Duration),
    /// No use trying this message again.
    Refused(u32),
    /// No use trying this webhook again.
    Gone,
    Failed(String),
}

pub(super) fn verdict(status: u32, answer: &str) -> Sent {
    match status {
        200..=299 => Sent::Yes,
        429 => {
            let s = serde_json::from_str::<serde_json::Value>(answer).ok().and_then(|v| v["retry_after"].as_f64()).unwrap_or(30.0);
            Sent::Wait(Duration::from_secs_f64(s.clamp(1.0, 3600.0)))
        }
        401 | 403 | 404 => Sent::Gone,
        400..=499 => Sent::Refused(status),
        _ => Sent::Failed(format!("it answered {status}")),
    }
}

fn post(to: &Address, body: &str) -> Sent {
    match curl(&to.0, None, Some(body)) {
        Ok((status, answer)) => verdict(status, &answer),
        Err(why) => Sent::Failed(why),
    }
}

/// Asks Discord through curl, with a header of ours and something to post, if any: its status and
/// answer, or why there's none. (Neither the address nor the header is ever in that, or in curl's
/// command line.)
pub(super) fn curl(url: &str, header: Option<&str>, body: Option<&str>) -> Result<(u32, String), String> {
    curl_as("", url, header, body)
}

/// As `curl`, with a method of its own (`PUT`, `DELETE`), if any.
pub(super) fn curl_as(method: &str, url: &str, header: Option<&str>, body: Option<&str>) -> Result<(u32, String), String> {
    let quoted = |s: &str| format!("\"{}\"", s.replace('\\', "\\\\").replace('"', "\\\""));
    let mut options = format!("url = {}\n", quoted(url));
    if matches!(method, "PUT" | "DELETE") {
        options += &format!("request = {method}\ndata-raw = \"\"\n"); // (an empty body, its length said)
    }
    if let Some(h) = header {
        options += &format!("header = {}\n", quoted(h));
    }
    if let Some(b) = body {
        options += &format!("header = \"Content-Type: application/json\"\ndata-raw = {}\n", quoted(b));
    }
    let mut cmd = Command::new(update::system_tool("curl"));
    cmd.args(["-q", "--silent", "--show-error", "--globoff", "--connect-timeout", "10", "--max-time", "20", "--user-agent", if header.is_some() { "DiscordBot (https://dothack.online, 1)" } else { "Aura-server" }]);
    cmd.args(["--proto", if url.starts_with("https:") { "=https" } else { "=http" }, "--write-out", "\n%{http_code}", "--config", "-"]);
    cmd.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped());
    let mut child = match update::quiet(&mut cmd).spawn() {
        Ok(c) => c,
        Err(e) => return Err(format!("couldn't run curl: {e}")),
    };
    if let Some(mut stdin) = child.stdin.take() {
        let _ = stdin.write_all(options.as_bytes());
    }
    let out = match child.wait_with_output() {
        Ok(o) => o,
        Err(e) => return Err(e.to_string()),
    };
    if !out.status.success() {
        // (curl's own words, unless they hold any of the address)
        let err = String::from_utf8_lossy(&out.stderr).lines().next().unwrap_or("").trim().to_string();
        return Err(if err.is_empty() || err.contains("/api/") || err.contains("webhooks") { format!("curl failed ({})", out.status) } else { err });
    }
    let text = String::from_utf8_lossy(&out.stdout);
    let (answer, status) = text.rsplit_once('\n').unwrap_or(("", &text));
    Ok((status.trim().parse().unwrap_or(0), answer.to_string()))
}

/// One webhook's thread: its lines, gathered into messages, until `lines` is closed.
fn run(what: &str, lines: Receiver<String>, mut send: impl FnMut(&str) -> Sent, pause: Duration, gather: Duration) {
    let mut waiting: VecDeque<String> = VecDeque::new();
    let (mut next, mut fails, mut open) = (Instant::now(), 0u32, true);
    loop {
        if waiting.is_empty() {
            let Ok(l) = lines.recv() else { return };
            waiting.push_back(l);
            next = next.max(Instant::now() + gather);
        }
        while open {
            match lines.recv_timeout(next.saturating_duration_since(Instant::now())) {
                Ok(l) => {
                    waiting.push_back(l);
                    if waiting.len() > WAITING {
                        waiting.pop_front(); // (Discord hasn't been there for long: the newest matter)
                    }
                }
                Err(RecvTimeoutError::Timeout) => break,
                Err(RecvTimeoutError::Disconnected) => open = false,
            }
        }
        let (mut text, mut n) = (String::new(), 0);
        for l in &waiting {
            if n > 0 && text.chars().count() + 1 + l.chars().count() > MOST {
                break;
            }
            if n > 0 {
                text.push('\n');
            }
            text += l;
            n += 1;
        }
        let sent = send(&text);
        if !matches!(sent, Sent::Yes | Sent::Refused(_)) && !open {
            return; // (stopping: no time for another try)
        }
        next = Instant::now() + pause;
        match sent {
            Sent::Yes => {
                if fails > 0 {
                    log(&format!("discord: the {what} gets its messages again"));
                }
                fails = 0;
                waiting.drain(..n);
            }
            Sent::Refused(status) => {
                log(&format!("discord: a message to the {what} was refused ({status})"));
                waiting.drain(..n);
            }
            Sent::Wait(t) => next = Instant::now() + t,
            Sent::Gone => {
                log(&format!("discord: the {what} takes no messages any more: nothing is sent to it until the server starts with another"));
                return;
            }
            Sent::Failed(why) => {
                if fails == 0 {
                    log(&format!("discord: the {what} can't be reached: {why}; trying again"));
                }
                fails += 1;
                next = Instant::now() + Duration::from_secs((5u64 << fails.min(6)).min(300));
            }
        }
    }
}

pub(super) struct Channel {
    lines: SyncSender<String>,
    /// Closed when its thread is done.
    done: Receiver<()>,
}

impl Channel {
    fn open(what: &'static str, to: &Address, name: &str) -> Channel {
        let (to, name) = (to.clone(), sender(name));
        Channel::with(what, move |text| post(&to, &body(name.as_deref(), text)))
    }

    /// One whose messages `send` sends, on a thread of its own.
    pub(super) fn with(what: &'static str, send: impl FnMut(&str) -> Sent + Send + 'static) -> Channel {
        let (tx, rx) = std::sync::mpsc::sync_channel(WAITING);
        let (end, done) = std::sync::mpsc::sync_channel::<()>(0);
        std::thread::spawn(move || {
            let _end = end;
            run(what, rx, send, PAUSE, GATHER);
        });
        Channel { lines: tx, done }
    }

    pub(super) fn say(&self, text: &str) {
        let line = if text.chars().count() > LINE { text.chars().take(LINE).chain(['…']).collect() } else { text.to_string() };
        let _ = self.lines.try_send(line); // (full or closed: the game doesn't wait for Discord)
    }

    /// No more lines; those waiting go, by `until`.
    pub(super) fn close(self, until: Instant) {
        drop(self.lines);
        let _ = self.done.recv_timeout(until.saturating_duration_since(Instant::now()));
    }
}

/// The server's webhooks, those its options name.
#[derive(Default)]
pub struct Hooks {
    all: Option<Channel>,
    progress: Option<Channel>,
    staff: Option<Channel>,
    joins: bool,
    said: BTreeMap<String, Instant>,
    #[cfg(test)]
    pub heard: Option<Vec<(bool, String)>>,
}

impl Hooks {
    pub fn open(args: &super::Args) -> Hooks {
        let all = args.webhook.as_ref().map(|a| Channel::open("webhook", a, &args.name));
        let staff = args.staff_webhook.as_ref().map(|a| Channel::open("staff webhook", a, &args.name));
        let progress = args.progress_webhook.as_ref().map(|a| Channel::open("progress webhook", a, &args.name));
        let on: Vec<&str> = [(&all, "the webhook"), (&progress, "the progress webhook"), (&staff, "the staff webhook")].into_iter().filter(|c| c.0.is_some()).map(|c| c.1).collect();
        if !on.is_empty() {
            log(&format!("discord: messages go to {}", on.join(" and ")));
        }
        Hooks { all, progress, staff, joins: args.webhook_joins, ..Default::default() }
    }

    /// A test's: none sent, all kept.
    #[cfg(test)]
    pub fn listening(joins: bool) -> Hooks {
        Hooks { joins, heard: Some(Vec::new()), ..Default::default() }
    }

    /// To everyone's channel.
    pub fn tell(&mut self, text: &str) {
        #[cfg(test)]
        if let Some(h) = &mut self.heard {
            h.push((false, text.to_string()));
        }
        if let Some(c) = &self.all {
            c.say(text);
        }
    }

    /// What players got done: to its own channel, or everyone's when it has none.
    fn progress(&mut self, text: &str) {
        let Some(c) = &self.progress else { return self.tell(text) };
        c.say(text);
    }

    /// To the staff's.
    pub fn staff(&mut self, text: &str) {
        #[cfg(test)]
        if let Some(h) = &mut self.heard {
            h.push((true, text.to_string()));
        }
        if let Some(c) = &self.staff {
            c.say(text);
        }
    }

    /// To the staff's, something nobody did, which may come again and again.
    pub fn notice(&mut self, text: &str) {
        self.said.retain(|_, t| t.elapsed() < AGAIN);
        if self.said.insert(text.to_string(), Instant::now()).is_none() {
            self.staff(text);
        }
    }

    /// The server stops: the last messages go, within a few seconds.
    pub fn close(&mut self) {
        let until = Instant::now() + LAST;
        let ends: Vec<Receiver<()>> = [self.all.take(), self.progress.take(), self.staff.take()].into_iter().flatten().map(|c| c.done).collect(); // (their lines closed)
        for e in ends {
            let _ = e.recv_timeout(until.saturating_duration_since(Instant::now()));
        }
    }
}

/// The commands the staff's channel hears of: those that do something, none whose words are private
/// (`code` names an account only; its code is in a file, never in the log).
const TOLD: [&str; 27] = [
    "warn", "kick", "mute", "unmute", "say", "ban", "unban", "give", "chest", "teleport", "summon", "role", "backup", "stop", "restart", "update", "cancel",
    "delete", "delete-account", "rename", "restore", "rollback", "code", "forget", "panel-invite", "panel-remove", "unlink",
];

impl Server {
    /// A command the staff gave, in the game's chat or at the console, and the server's answer.
    pub(super) fn staff_did(&mut self, by: &By, line: &str, answer: Option<&String>) {
        let cmd = line.trim_start_matches('/').split(' ').next().unwrap_or("").to_ascii_lowercase();
        if !TOLD.contains(&cmd.as_str()) {
            return;
        }
        let role = if by.name == By::console().name { String::new() } else { format!(" ({})", by.role.title()) };
        let answer = answer.map(|a| format!(" → {}", plain(a.strip_prefix("console: ").unwrap_or(a)))).unwrap_or_default();
        self.hooks.staff(&format!("{}{role}: {}{answer}", bold(&by.name), plain(line)));
    }

    /// Something the panel did for `by`, kept in the staff's record and told.
    pub(super) fn panel_did(&mut self, by: &By, line: &str) {
        self.store.record(by, line);
        self.hooks.staff(&format!("{}: {}", bold(&by.name), plain(line)));
    }

    /// Who came in since the last look, by the name they go by here, once a second.
    pub(super) fn hooks_frame(&mut self) {
        if !self.frame.is_multiple_of(imoq_world::FRAMES_PER_SECOND as u64) || !self.hooks.joins {
            return;
        }
        // (a character chosen, where the server keeps them: the sign-in isn't The World yet)
        let keep = self.args.keep;
        let new: Vec<String> = self
            .conns
            .values_mut()
            .filter(|c| c.told_discord.is_none() && (c.key.is_some() || !keep))
            .filter_map(|c| {
                c.told_discord = c.info.as_ref().map(|i| i.name.clone());
                c.told_discord.clone()
            })
            .collect();
        for n in new {
            let text = format!("{} entered The World{}", bold(&n), self.on_now());
            self.hooks.tell(&text);
        }
    }

    fn on_now(&self) -> String {
        format!(" ({} on now)", self.conns.values().filter(|c| c.told_discord.is_some()).count())
    }

    /// A player's connection is gone (and they with it).
    pub(super) fn told_left(&mut self, name: Option<String>) {
        if let Some(n) = name {
            let text = format!("{} left{}", bold(&n), self.on_now());
            self.hooks.tell(&text);
        }
    }

    /// A story's boss fell to the players on its stage. (Its name is covered until it's clicked:
    /// others may not have come that far.)
    pub(super) fn told_boss(&mut self, code: i32, players: &[Peer]) {
        let mut who: Vec<String> = players.iter().filter_map(|p| self.conns.get(p)).map(|c| bold(Self::shown(c))).collect();
        let Some(last) = who.pop() else { return };
        let who = if who.is_empty() { last } else { format!("{} and {last}", who.join(", ")) };
        let boss = self.tables.bosses.get(code as usize).and_then(|p| p.base.name.clone()).map_or("a story boss".into(), |n| format!("||{}||", plain(&n)));
        self.hooks.progress(&format!("{who} defeated {boss}"));
    }

    pub(super) fn told_volume(&mut self, peer: Peer, volume: i32) {
        if let Some(c) = self.conns.get(&peer) {
            let text = format!("{} finished Vol. {volume}", bold(Self::shown(c)));
            self.hooks.progress(&text);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_discords_webhooks_are_taken() {
        for good in ["https://discord.com/api/webhooks/123/a-B_c", " https://discordapp.com/api/webhooks/1/x ", "https://ptb.discord.com/api/v10/webhooks/1/x", "https://discord.com/api/webhooks/1/x?thread_id=42"] {
            assert!(Address::parse(good).is_some(), "{good}");
        }
        for bad in ["", "discord.com/api/webhooks/1/x", "http://discord.com/api/webhooks/1/x", "https://example.org/api/webhooks/1/x", "https://discord.com.example.org/api/webhooks/1/x", "https://discord.com@example.org/api/webhooks/1/x", "https://discord.com/api/webhooks/1", "https://discord.com/api/webhooks/1/x\"y", "https://discord.com/api/webhooks/1/x?wait=true", "https://discord.com/channels/1/2"] {
            assert!(Address::parse(bad).is_none(), "{bad}");
        }
        assert!(!format!("{:?}", Address::parse("https://discord.com/api/webhooks/1/secret")).contains("secret"));
    }

    #[test]
    fn a_players_name_is_only_text() {
        assert_eq!(plain("*Elk*\n@everyone"), "\\*Elk\\* \\@everyone");
        assert_eq!(plain("<@123>"), "\\<\\@123\\>");
        assert!(!plain("https://example.org").contains("://"));
        let b = body(Some("Aura"), "Δ \"q\" \\");
        assert!(b.is_ascii());
        let v: serde_json::Value = serde_json::from_str(&b).unwrap();
        assert_eq!((v["content"].as_str(), v["username"].as_str()), (Some("Δ \"q\" \\"), Some("Aura")));
        assert_eq!(v["allowed_mentions"]["parse"], serde_json::json!([]));
        assert!(sender("My Discord server").is_none() && sender("Aura").as_deref() == Some("Aura"));
    }

    #[test]
    fn lines_are_gathered_kept_through_a_pause_and_sent_at_the_end() {
        let (tx, rx) = std::sync::mpsc::sync_channel(10);
        let (out, got) = std::sync::mpsc::channel();
        let mut n = 0;
        let ms = Duration::from_millis;
        let t = std::thread::spawn(move || {
            run("test", rx, |text| {
                n += 1;
                out.send(text.to_string()).unwrap();
                match n {
                    1 => Sent::Wait(ms(60)),
                    3 => Sent::Refused(400),
                    _ => Sent::Yes,
                }
            }, ms(30), ms(30))
        });
        tx.send("a".into()).unwrap();
        tx.send("b".into()).unwrap();
        let next = || got.recv_timeout(Duration::from_secs(10)).unwrap();
        assert_eq!(next(), "a\nb"); // (told to wait)
        tx.send("c".into()).unwrap();
        assert_eq!(next(), "a\nb\nc");
        tx.send("bad".into()).unwrap();
        assert_eq!(next(), "bad");
        tx.send("x".repeat(LINE)).unwrap();
        tx.send("the end".into()).unwrap();
        drop(tx);
        assert!(next().ends_with("the end"));
        t.join().unwrap();
    }

    #[test]
    fn milestones_go_to_their_own_channel_or_everyones() {
        for own in [true, false] {
            let heard = std::sync::Arc::new(std::sync::Mutex::new(Vec::new()));
            let to = |what: &'static str| {
                let h = heard.clone();
                Some(Channel::with(what, move |t| {
                    h.lock().unwrap().push((what, t.to_string()));
                    Sent::Yes
                }))
            };
            let mut h = Hooks { all: to("all"), progress: if own { to("progress") } else { None }, staff: to("staff"), ..Default::default() };
            h.tell("open");
            h.progress("Skeith");
            h.close();
            let mut l = heard.lock().unwrap().clone();
            l.sort();
            let want: &[(&str, &str)] = if own { &[("all", "open"), ("progress", "Skeith")] } else { &[("all", "open\nSkeith")] };
            assert_eq!(l.iter().map(|x| (x.0, x.1.as_str())).collect::<Vec<_>>(), want);
        }
    }

    #[test]
    fn discords_answers_are_understood() {
        assert_eq!(verdict(204, ""), Sent::Yes);
        assert_eq!(verdict(429, r#"{"retry_after":2.5}"#), Sent::Wait(Duration::from_millis(2500)));
        assert_eq!(verdict(404, ""), Sent::Gone);
        assert_eq!(verdict(400, ""), Sent::Refused(400));
        assert!(matches!(verdict(502, ""), Sent::Failed(_)));
    }
}
