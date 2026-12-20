//! The server's chat and a Discord channel, joined (docs/mmo-admins.md, "Chat with Discord"): what
//! players say to everyone goes to the channel, and what's said there to every player's game. The
//! host's own bot does it, through Discord's web API (curl, as webhook.rs): asked every few
//! seconds, so no connection is kept and nothing listens here.
//!
//! The bot's token is a secret: no log line, error or command line of another program has it. Party
//! lines, tells, mail, commands and what a muted player types never come here (`Server::said` has
//! none of them). A line from Discord is only ever shown: it's never read as a command.

use std::collections::BTreeMap;
use std::sync::mpsc::{Receiver, RecvTimeoutError, SyncSender};
use std::time::{Duration, Instant};

use serde_json::Value;

use super::webhook::{body, bold, curl, plain, verdict, Channel, Sent};
use super::{log, Peer, Server};

/// Between two looks at the channel.
const LOOK: Duration = Duration::from_secs(3);
/// The messages taken at each (the newest), and how many of them one person's.
const MOST: usize = 6;
const EACH: usize = 3;
/// A line as the game's chat holds it, and how many a message may fill.
const WIDE: usize = 70;
const LINES: usize = 2;
/// Who said it, in the game: this, then their name (24 characters at most in all). No player's name
/// starts so (proto::untagged).
pub(super) const TAG: &str = "[Discord] ";
pub(super) const NAME: usize = 24;

/// A bot's token.
#[derive(Clone)]
pub struct Token(String);

impl Token {
    /// None: not one. (Whoever says so mustn't repeat it.)
    pub fn parse(s: &str) -> Option<Token> {
        let s = s.trim();
        let s = s.strip_prefix("Bot ").unwrap_or(s).trim();
        (s.len() >= 20 && s.bytes().all(|b| b.is_ascii_alphanumeric() || b"._-".contains(&b))).then(|| Token(s.to_string()))
    }
}

impl Token {
    /// Its header, for curl's standard input only.
    pub(super) fn header(&self) -> String {
        format!("Authorization: Bot {}", self.0)
    }
}

impl std::fmt::Debug for Token {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("(a token)")
    }
}

/// Which way the chat goes.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Way {
    Both,
    ToDiscord,
    ToGame,
}

impl Way {
    pub fn parse(s: &str) -> Option<Way> {
        Some(match s.trim().to_ascii_lowercase().as_str() {
            "" | "both" => Way::Both,
            "to-discord" => Way::ToDiscord,
            "to-game" => Way::ToGame,
            _ => return None,
        })
    }
}

fn api() -> String {
    // (a debug build's tests: a stand-in on this machine)
    let test = cfg!(debug_assertions).then(|| std::env::var("IMOQ_MMO_TEST_DISCORD").ok()).flatten().filter(|t| t.starts_with("http://127.0.0.1:"));
    test.unwrap_or_else(|| "https://discord.com".into()) + "/api/v10"
}

fn why_not(status: u32) -> &'static str {
    match status {
        401 => "doesn't know the bot: is discord-bot-token right?",
        403 => "doesn't let the bot in: it needs View Channel, Read Message History and Send Messages there",
        _ => "can't be found: is discord-channel its ID, and the bot in that server?",
    }
}

/// Text as the game's chat can show it: printable ASCII, letters with accents without them.
pub(super) fn ascii(s: &str) -> String {
    let mut out = String::new();
    for c in s.chars() {
        match c {
            ' '..='~' => out.push(c),
            c if c.is_whitespace() => out.push(' '),
            '‘' | '’' | '´' => out.push('\''),
            '“' | '”' | '«' | '»' => out.push('"'),
            '–' | '—' => out.push('-'),
            '…' => out += "...",
            'À'..='Å' => out.push('A'),
            'à'..='å' => out.push('a'),
            'Ç' => out.push('C'),
            'ç' => out.push('c'),
            'È'..='Ë' => out.push('E'),
            'è'..='ë' => out.push('e'),
            'Ì'..='Ï' => out.push('I'),
            'ì'..='ï' => out.push('i'),
            'Ñ' => out.push('N'),
            'ñ' => out.push('n'),
            'Ò'..='Ö' | 'Ø' => out.push('O'),
            'ò'..='ö' | 'ø' => out.push('o'),
            'Ù'..='Ü' => out.push('U'),
            'ù'..='ü' => out.push('u'),
            'ý' | 'ÿ' => out.push('y'),
            'ß' => out += "ss",
            'Æ' => out += "AE",
            'æ' => out += "ae",
            'Œ' => out += "OE",
            'œ' => out += "oe",
            _ => {}
        }
    }
    out.split_whitespace().collect::<Vec<_>>().join(" ")
}

/// Someone's name as they show it.
fn called(user: &Value) -> String {
    let name = user["global_name"].as_str().map(ascii).filter(|n| !n.is_empty()).or_else(|| user["username"].as_str().map(ascii)).unwrap_or_default();
    if name.is_empty() { "someone".into() } else { name }
}

/// Discord's marks (`<@id>`, `<#id>`, `<:name:id>`) as words, and links left out.
fn words(text: &str, mentions: &Value) -> String {
    let mut out = String::new();
    let mut rest = text;
    while let Some(at) = rest.find('<') {
        out += &rest[..at];
        rest = &rest[at..];
        let mark = rest.find('>').map(|end| &rest[1..end]);
        let said = mark.and_then(|m| {
            let digits = |s: &str| !s.is_empty() && s.bytes().all(|b| b.is_ascii_digit());
            if let Some(id) = m.strip_prefix("@&") {
                return digits(id).then(|| "@role".to_string());
            }
            if let Some(id) = m.strip_prefix('@') {
                let id = id.strip_prefix('!').unwrap_or(id);
                let who = mentions.as_array().and_then(|a| a.iter().find(|u| u["id"] == id));
                return digits(id).then(|| format!("@{}", who.map_or("someone".into(), called)));
            }
            if let Some(id) = m.strip_prefix('#') {
                return digits(id).then(|| "#channel".to_string());
            }
            if m.starts_with("t:") {
                return Some("(a time)".into());
            }
            let parts: Vec<&str> = m.split(':').collect(); // (an emoji: `:name:id`, `a:name:id`)
            matches!(parts[..], ["" | "a", _, id] if digits(id)).then(|| format!(":{}:", parts[1]))
        });
        match (said, mark) {
            (Some(s), Some(m)) => {
                out += &s;
                rest = &rest[m.len() + 2..];
            }
            _ => {
                out.push('<');
                rest = &rest[1..];
            }
        }
    }
    out += rest;
    out.split_whitespace()
        .map(|w| if w.contains("://") || w.to_ascii_lowercase().starts_with("www.") { "(link)" } else { w })
        .collect::<Vec<_>>()
        .join(" ")
}

/// Cut into the game's lines, the last ending in ... when there was more.
fn wrapped(text: &str) -> Vec<String> {
    let mut lines: Vec<String> = Vec::new();
    let mut left = text.trim(); // (ASCII)
    while !left.is_empty() {
        if lines.len() == LINES {
            let l = lines.last_mut().unwrap();
            l.truncate(WIDE - 3);
            *l += "...";
            break;
        }
        let end = if left.len() <= WIDE { left.len() } else { left[..=WIDE].rfind(' ').filter(|&e| e > WIDE / 2).unwrap_or(WIDE) };
        lines.push(left[..end].trim_end().to_string());
        left = left[end..].trim_start();
    }
    lines
}

/// What someone said there.
#[derive(Clone, Default, Debug, PartialEq)]
pub struct Line {
    pub user: u64,
    /// Their name on Discord, as the game can show it.
    pub name: String,
    /// A code that links them to an account (links.rs), instead of something to show.
    pub code: Option<String>,
    pub lines: Vec<String>,
}

/// What one look at the channel found.
#[derive(Default, Debug, PartialEq)]
struct Found {
    /// The newest message's id.
    last: u64,
    /// Who said what, oldest first.
    said: Vec<Line>,
    /// A message came without its text: the bot may not read them.
    blind: bool,
}

/// Discord's answer (its messages, newest first). None: not one.
fn read(answer: &str, after: u64) -> Option<Found> {
    let v: Value = serde_json::from_str(answer).ok()?;
    let mut all: Vec<(u64, &Value)> = v.as_array()?.iter().filter_map(|m| Some((m["id"].as_str()?.parse().ok()?, m))).filter(|m| m.0 > after).collect();
    all.sort_by_key(|m| m.0);
    let mut f = Found { last: all.last().map_or(after, |m| m.0), ..Default::default() };
    let some = |m: &Value, k: &str| m[k].as_array().is_some_and(|a| !a.is_empty());
    let mut lines: Vec<Line> = Vec::new();
    let mut codes = 0;
    for (_, m) in all {
        let author = &m["author"];
        // (bots and webhooks: this one's own lines among them; and no joins, pins and the like)
        if author["bot"] == true || m.get("webhook_id").is_some_and(|w| !w.is_null()) || !matches!(m["type"].as_i64(), Some(0 | 19)) {
            continue;
        }
        let raw = m["content"].as_str().unwrap_or("");
        let Some(user) = author["id"].as_str().and_then(|i| i.parse().ok()) else { continue };
        if let Some(code) = super::links::code_in(raw) {
            codes += 1;
            if codes <= MOST {
                f.said.push(Line { user, name: called(author), code: Some(code), ..Default::default() });
            }
            continue;
        }
        let file = some(m, "attachments") || some(m, "sticker_items");
        if raw.is_empty() && !file {
            f.blind |= !some(m, "embeds") && !some(m, "message_snapshots") && m.get("poll").is_none_or(Value::is_null);
            continue;
        }
        let mut text = ascii(&words(raw, &m["mentions"]));
        if text.is_empty() && !raw.is_empty() {
            text = "(letters the game can't show)".into();
        }
        if file {
            text = format!("{text} (a picture or file)").trim().to_string();
        }
        lines.push(Line { user, name: called(author), code: None, lines: wrapped(&text) });
    }
    // the newest, and nobody's flood
    let mut by: BTreeMap<u64, usize> = BTreeMap::new();
    let mut kept: Vec<_> = lines
        .into_iter()
        .rev()
        .filter(|l| {
            let n = by.entry(l.user).or_default();
            *n += 1;
            *n <= EACH
        })
        .take(MOST)
        .collect();
    kept.reverse();
    f.said.extend(kept); // (after the codes: a line right after one has its name)
    Some(f)
}

/// The thread that looks at the channel, until `stop` is closed.
fn watch(url: &str, token: &Token, to: SyncSender<Line>, stop: Receiver<()>) {
    let head = token.header();
    let (mut last, mut fails, mut blind): (Option<u64>, u32, bool) = (None, 0, false);
    loop {
        // (the first look only finds where the channel is now: nothing from before is said)
        let at = last.map_or_else(|| format!("{url}?limit=1"), |l| format!("{url}?after={l}&limit=50"));
        let mut wait = LOOK;
        let failed = match curl(&at, Some(&head), None) {
            Ok((status, answer)) => match verdict(status, &answer) {
                Sent::Yes => match read(&answer, last.unwrap_or(0)) {
                    Some(f) => {
                        if last.is_some() {
                            for s in f.said {
                                let _ = to.try_send(s); // (full: the game doesn't wait for Discord)
                            }
                            if f.blind && !blind {
                                blind = true;
                                log("discord: the bot can't read what's said in the chat channel: turn on Message Content Intent for it (discord.com/developers, Bot)");
                            }
                        }
                        last = Some(f.last);
                        None
                    }
                    None => Some("its answer can't be read".to_string()),
                },
                Sent::Wait(t) => {
                    wait = t;
                    None
                }
                Sent::Gone | Sent::Refused(_) => {
                    log(&format!("discord: the chat channel {}; nothing comes from it until the server starts again", why_not(status)));
                    return;
                }
                Sent::Failed(why) => Some(why),
            },
            Err(why) => Some(why),
        };
        match failed {
            Some(why) => {
                if fails == 0 {
                    log(&format!("discord: the chat channel can't be read: {why}; trying again"));
                }
                fails += 1;
                wait = Duration::from_secs((5u64 << fails.min(6)).min(300));
            }
            None if fails > 0 => {
                fails = 0;
                log("discord: the chat channel can be read again");
            }
            None => {}
        }
        if stop.recv_timeout(wait) != Err(RecvTimeoutError::Timeout) {
            return;
        }
    }
}

/// The server's chat and the channel its options name.
#[derive(Default)]
pub struct Bridge {
    out: Option<Channel>,
    from: Option<(Receiver<Line>, SyncSender<()>)>,
    pub(super) roles: Option<super::links::Roles>,
    #[cfg(test)]
    pub heard: Option<Vec<String>>,
    #[cfg(test)]
    pub gave: Vec<(u64, bool)>,
}

impl Bridge {
    pub fn open(args: &super::Args) -> Bridge {
        let (token, channel) = match (&args.discord_token, args.discord_channel) {
            (Some(t), Some(c)) => (t.clone(), c),
            (None, None) => return Bridge::default(),
            (t, _) => {
                log(&format!("discord: no chat with Discord: {} isn't set", if t.is_none() { "discord-bot-token" } else { "discord-channel" }));
                return Bridge::default();
            }
        };
        let url = format!("{}/channels/{channel}/messages", api());
        let mut b = Bridge::default();
        if args.discord_chat != Way::ToGame {
            let (url, head) = (url.clone(), token.header());
            b.out = Some(Channel::with("chat channel", move |text| {
                let sent = curl(&url, Some(&head), Some(&body(None, text)));
                match sent {
                    Ok((status, answer)) => {
                        let v = verdict(status, &answer);
                        if v == Sent::Gone {
                            log(&format!("discord: the chat channel {}", why_not(status)));
                        }
                        v
                    }
                    Err(why) => Sent::Failed(why),
                }
            }));
        }
        if args.discord_chat != Way::ToDiscord {
            let (to, from) = std::sync::mpsc::sync_channel(50);
            let (stop, stopped) = std::sync::mpsc::sync_channel(0);
            if let Some(r) = args.discord_role {
                b.roles = Some(super::links::Roles::open(api(), channel, r, token.clone()));
            }
            std::thread::spawn(move || watch(&url, &token, to, stopped));
            b.from = Some((from, stop));
        }
        log(&format!("discord: the chat and the channel are joined{}", match args.discord_chat {
            Way::Both => "",
            Way::ToDiscord => " (to Discord only)",
            Way::ToGame => " (to the game only)",
        }));
        b
    }

    /// A test's: what goes to Discord is kept, and what it sends is said to come from there.
    #[cfg(test)]
    pub fn listening() -> (Bridge, SyncSender<Line>) {
        let (to, from) = std::sync::mpsc::sync_channel(50);
        (Bridge { from: Some((from, std::sync::mpsc::sync_channel(0).0)), heard: Some(Vec::new()), ..Default::default() }, to)
    }

    fn shows(&self) -> bool {
        #[cfg(test)]
        if self.heard.is_some() {
            return true;
        }
        self.out.is_some()
    }

    /// Whether what's said on Discord is read here (so accounts can be linked).
    pub fn listens(&self) -> bool {
        self.from.is_some()
    }

    /// The server's own word in the channel.
    pub(super) fn answer(&mut self, text: &str) {
        #[cfg(test)]
        if let Some(h) = &mut self.heard {
            h.push(text.to_string());
        }
        if let Some(c) = &self.out {
            c.say(text);
        }
    }

    /// What a player said to everyone.
    pub fn said(&mut self, name: &str, text: &str) {
        if !self.shows() {
            return;
        }
        let line = format!("{}: {}", bold(name), plain(text));
        #[cfg(test)]
        if let Some(h) = &mut self.heard {
            h.push(line.clone());
        }
        if let Some(c) = &self.out {
            c.say(&line);
        }
    }

    /// The server stops: the last lines go, by `until`.
    pub fn close(&mut self, until: Instant) {
        self.from = None;
        if let Some(r) = self.roles.take() {
            r.close(until);
        }
        if let Some(c) = self.out.take() {
            c.close(until);
        }
    }
}

impl Server {
    /// Each frame: what came from Discord goes to every player's game, and who came in hears that
    /// the chat is shown there.
    pub(super) fn bridge_frame(&mut self) {
        while let Some(l) = self.bridge.from.as_ref().and_then(|f| f.0.try_recv().ok()) {
            self.from_discord(l);
        }
        if !(self.bridge.shows() || self.bridge.listens()) || !self.frame.is_multiple_of(imoq_world::FRAMES_PER_SECOND as u64) {
            return;
        }
        let keep = self.args.keep;
        let new: Vec<Peer> = self.conns.iter().filter(|(_, c)| !c.told_bridge && c.state.is_some() && (c.key.is_some() || !keep)).map(|(&p, _)| p).collect();
        for p in new {
            self.conns.get_mut(&p).unwrap().told_bridge = true;
            self.discord_plays(p);
            if self.bridge.shows() {
                self.tell(p, "Chat here is also shown on this server's Discord. Party chat and private messages aren't.");
            }
            if self.bridge.listens() && keep && self.conns.get(&p).and_then(|c| c.account.as_deref()).is_some_and(|a| self.store.discord_of(a).is_none()) {
                self.tell(p, "Type /discord to link your Discord account.");
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    fn message(id: u64, who: &str, text: &str) -> Value {
        json!({ "id": id.to_string(), "type": 0, "content": text, "author": { "id": who.bytes().map(u64::from).sum::<u64>().to_string(), "username": who }, "mentions": [], "attachments": [] })
    }

    #[test]
    fn a_token_is_kept_to_itself() {
        let t = Token::parse(" Bot abc.DEF-ghi_0123456789 ").unwrap();
        assert!(t.0 == "abc.DEF-ghi_0123456789" && !format!("{t:?}").contains("abc"));
        for bad in ["", "short", "abc def ghi jkl mno pqr", "abcdefghijklmnopqrstu\"v", "abcdefghijklmnopqrst\nurl"] {
            assert!(Token::parse(bad).is_none(), "{bad}");
        }
        assert!(Way::parse("both") == Some(Way::Both) && Way::parse("To-Game") == Some(Way::ToGame) && Way::parse("yes").is_none());
    }

    #[test]
    fn what_discord_says_is_text_for_the_game() {
        let ids = json!([{ "id": "5", "username": "x", "global_name": "Élk" }]);
        assert_eq!(words("hi <@5>, <@!7> in <#12> <:smile:99><a:wave:98> 1 < 2 <b>", &ids), "hi @Elk, @someone in #channel :smile::wave: 1 < 2 <b>");
        assert_eq!(words("see https://example.org/a b www.example.org", &ids), "see (link) b (link)");
        assert_eq!(ascii("“Café”\n— naïve… 😀 日本"), "\"Cafe\" - naive...");
        let long = wrapped(&"word ".repeat(60));
        assert!(long.len() == LINES && long.iter().all(|l| l.len() <= WIDE) && long[1].ends_with("..."));
        assert_eq!(wrapped(&"x".repeat(80)), ["x".repeat(70), "x".repeat(10)]);
        assert_eq!(wrapped("hi"), ["hi"]);
    }

    #[test]
    fn a_look_takes_whats_new_from_people() {
        let mut bot = message(14, "Aura", "**Kite**: hello");
        bot["author"]["bot"] = true.into();
        let mut hook = message(15, "hook", "open");
        hook["webhook_id"] = "3".into();
        let mut joined = message(16, "new", "");
        joined["type"] = 7.into();
        let mut picture = message(17, "Mia", "");
        picture["attachments"] = json!([{ "id": "1" }]);
        // (newest first, as Discord has them; 11 was there before)
        let all = json!([message(18, "Orca", "/ban Kite"), picture, joined, hook, bot, message(12, "Piros the Mighty Warrior", "hi"), message(11, "old", "old")]);
        let f = read(&all.to_string(), 11).unwrap();
        assert_eq!(f.last, 18);
        let of = |f: &Found| f.said.iter().map(|s| (s.name.clone(), s.code.clone().unwrap_or_else(|| s.lines.join("|")))).collect::<Vec<_>>();
        let is = |n: &str, t: &str| (n.to_string(), t.to_string());
        assert_eq!(of(&f), [is("Piros the Mighty Warrior", "hi"), is("Mia", "(a picture or file)"), is("Orca", "/ban Kite")]);
        assert!(!f.blind && f.said.iter().all(|s| s.code.is_none()));
        // a code is one, however it's dressed, and comes before what's said after it
        let f = read(&json!([message(53, "a", "I'm in"), message(52, "a", " `link-abcd-efgh` "), message(51, "b", "LINK-what is this thing here?")]).to_string(), 50).unwrap();
        assert_eq!(of(&f), [is("a", "abcd-efgh"), is("b", "LINK-what is this thing here?"), is("a", "I'm in")]);
        // nobody floods the game; the newest are kept
        let flood: Vec<Value> = (20..40).rev().map(|i| message(i, if i % 2 == 0 { "a" } else { "b" }, &i.to_string())).collect();
        let f = read(&json!(flood).to_string(), 18).unwrap();
        assert_eq!(f.said.iter().map(|s| s.lines[0].as_str()).collect::<Vec<_>>(), ["34", "35", "36", "37", "38", "39"]);
        // without the Message Content Intent the texts are empty
        assert!(read(&json!([message(50, "a", "")]).to_string(), 40).unwrap().blind);
        assert_eq!(read("[]", 40), Some(Found { last: 40, ..Default::default() }));
        assert!(read("<html>", 0).is_none());
    }
}
