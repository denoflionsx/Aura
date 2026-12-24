//! Players' Discord accounts (docs/mmo-admins.md, "Linked accounts"): `/discord` in the game gives a
//! code, its player posts it in the channel the chat is joined with (bridge.rs), and from then on
//! what they say there carries their character's name, and a mute or ban holds there too. A host may
//! have the bot give them a Discord role.
//!
//! A link says who is who and opens nothing: no account is entered with it. Discord's id and name
//! are kept in the database only, never in the log (it may be public), and go with the account.

use std::sync::mpsc::{Receiver, SyncSender};
use std::time::{Duration, Instant};

use rusqlite::{params, OptionalExtension};
use serde_json::Value;

use super::accounts::{short, slot_key, SLOTS};
use super::bridge::{Line, Token, NAME, TAG};
use super::roles::{By, Target};
use super::store::{err, now, Store};
use super::webhook::{bold, curl_as, plain, verdict, Sent};
use super::{log, proto, Peer, Server};

pub(super) const SCHEMA: &str = "
    CREATE TABLE IF NOT EXISTS discord_links (
        account TEXT PRIMARY KEY, user TEXT NOT NULL UNIQUE, name TEXT NOT NULL, key TEXT NOT NULL, since INTEGER NOT NULL
    ) WITHOUT ROWID;
";

/// How long a code is good, and how one starts (a device's link code has no such start: the one
/// can't be taken for the other).
const CODE_MINUTES: u64 = 10;
const CODE: &str = "LINK-";

/// A message that is a code: what follows its start.
pub(super) fn code_in(text: &str) -> Option<String> {
    let t = text.trim().trim_matches(|c| c == '`' || c == '*').trim();
    let head = t.get(..CODE.len())?;
    (t.len() <= 20 && head.eq_ignore_ascii_case(CODE)).then(|| t[CODE.len()..].to_string())
}

/// An account's Discord account.
pub struct Link {
    pub account: String,
    pub user: u64,
    pub name: String,
    /// The character they last played.
    key: String,
    pub since: i64,
}

impl Store {
    fn link_where(&self, column: &str, is: &str) -> Option<Link> {
        self.db
            .query_row(&format!("SELECT account, user, name, key, since FROM discord_links WHERE {column} = ?1"), [is], |r| {
                Ok(Link { account: r.get(0)?, user: r.get::<_, String>(1)?.parse().unwrap_or(0), name: r.get(2)?, key: r.get(3)?, since: r.get(4)? })
            })
            .optional()
            .unwrap_or(None)
    }

    pub fn discord_of(&self, account: &str) -> Option<Link> {
        self.link_where("account", account)
    }

    fn discord_user(&self, user: u64) -> Option<Link> {
        self.link_where("user", &user.to_string())
    }

    /// Links them: each to the other alone.
    fn link_discord(&self, account: &str, user: u64, name: &str, key: &str) -> std::io::Result<()> {
        let done = || -> rusqlite::Result<()> {
            let tx = self.db.unchecked_transaction()?;
            tx.execute("DELETE FROM discord_links WHERE account = ?1 OR user = ?2", params![account, user.to_string()])?;
            tx.execute("INSERT INTO discord_links VALUES (?1, ?2, ?3, ?4, ?5)", params![account, user.to_string(), name, key, now()])?;
            tx.commit()
        };
        done().map_err(err)
    }

    fn unlink_discord(&self, account: &str) -> std::io::Result<bool> {
        self.db.execute("DELETE FROM discord_links WHERE account = ?1", [account]).map(|n| n > 0).map_err(err)
    }

    fn held(&self, account: &str) -> bool {
        self.mute(account).is_some() || self.ban(account).is_some()
    }
}

/// The role linked players get: given and taken on a thread of its own.
pub(super) struct Roles {
    jobs: SyncSender<(u64, bool)>,
    done: Receiver<()>,
}

impl Roles {
    /// `api`: Discord's; the channel tells which Discord server it is.
    pub(super) fn open(api: String, channel: u64, role: u64, token: Token) -> Roles {
        let (jobs, todo) = std::sync::mpsc::sync_channel::<(u64, bool)>(200);
        let (end, done) = std::sync::mpsc::sync_channel::<()>(0);
        std::thread::spawn(move || {
            let _end = end;
            let head = token.header();
            let mut guild: Option<u64> = None;
            for (user, give) in todo {
                // (a few tries: Discord may ask for a pause or be away a moment)
                for again in 0..4u32 {
                    let asked = match guild {
                        None => curl_as("GET", &format!("{api}/channels/{channel}"), Some(&head), None),
                        Some(g) => curl_as(if give { "PUT" } else { "DELETE" }, &format!("{api}/guilds/{g}/members/{user}/roles/{role}"), Some(&head), None),
                    };
                    let wait = match asked.map(|(status, answer)| (verdict(status, &answer), answer)) {
                        Ok((Sent::Yes, answer)) if guild.is_none() => {
                            guild = serde_json::from_str::<Value>(&answer).ok().and_then(|v| v["guild_id"].as_str()?.parse().ok());
                            if guild.is_none() {
                                log("discord: no role for linked players: the channel isn't in a Discord server");
                                return;
                            }
                            continue;
                        }
                        Ok((Sent::Yes, _)) => break,
                        Ok((Sent::Wait(t), _)) => t.min(Duration::from_secs(30)),
                        Ok((Sent::Gone | Sent::Refused(_), _)) => {
                            // (404 when taking it: they've left that Discord server)
                            if give {
                                log("discord: a linked player didn't get the role: the bot needs Manage Roles, its own role above discord-role's, and discord-role the role's ID");
                            }
                            break;
                        }
                        Ok((Sent::Failed(_), _)) | Err(_) => Duration::from_secs(5 << again),
                    };
                    if again == 3 {
                        log("discord: a linked player's role couldn't be changed: Discord can't be reached");
                        break;
                    }
                    std::thread::sleep(wait);
                }
            }
        });
        Roles { jobs, done }
    }

    fn set(&self, user: u64, give: bool) {
        let _ = self.jobs.try_send((user, give));
    }

    pub(super) fn close(self, until: Instant) {
        drop(self.jobs);
        let _ = self.done.recv_timeout(until.saturating_duration_since(Instant::now()));
    }
}

impl Server {
    /// `/discord` and `/discord off`, anyone's.
    pub(super) fn discord_command(&mut self, peer: Peer, rest: &str) {
        let Some(account) = self.conns.get(&peer).filter(|c| c.key.is_some()).and_then(|c| c.account.clone()) else {
            return self.tell(peer, "Only a character kept on this server can be linked.");
        };
        let linked = self.store.discord_of(&account);
        match rest.to_ascii_lowercase().as_str() {
            "" | "link" => {
                if self.store.held(&account) {
                    return self.tell(peer, "Not while you are muted.");
                }
                let code = self.discord_codes.make(&account, CODE_MINUTES);
                let now = linked.map_or(String::new(), |l| format!(" You are linked to {} now.", super::bridge::ascii(&l.name)));
                self.tell(peer, &format!("Post {CODE}{code} in this server's Discord channel."));
                self.tell(peer, &format!("It's good for {CODE_MINUTES} minutes. Give it to nobody else.{now}"));
            }
            "off" | "unlink" => {
                if linked.is_none() {
                    return self.tell(peer, "You aren't linked to a Discord account.");
                }
                if self.store.held(&account) {
                    return self.tell(peer, "Not while you are muted.");
                }
                let said = if self.unlink(&account) { "You aren't linked to Discord any more." } else { "That didn't work: try again later." };
                self.tell(peer, said);
            }
            _ => self.tell(peer, "/discord gives a code that links your Discord account, /discord off removes the link."),
        }
    }

    /// The account's link gone, its role with it.
    fn unlink(&mut self, account: &str) -> bool {
        let Some(l) = self.store.discord_of(account) else { return false };
        if !matches!(self.store.unlink_discord(account), Ok(true)) {
            return false;
        }
        self.discord_role(l.user, false);
        log(&format!("discord: account {} is no longer linked", short(account)));
        true
    }

    fn discord_role(&mut self, user: u64, give: bool) {
        if let Some(r) = &self.bridge.roles {
            r.set(user, give);
        }
        #[cfg(test)]
        if self.bridge.heard.is_some() {
            self.bridge.gave.push((user, give));
        }
    }

    /// A link that goes with its account (deleted for good), or one that ended as another took its place.
    pub(super) fn discord_gone(&mut self, link: Option<Link>) {
        if let Some(l) = link.filter(|l| self.store.discord_user(l.user).is_none()) {
            self.discord_role(l.user, false);
        }
    }

    /// The staff's `unlink WHO`.
    pub(super) fn unlink_target(&mut self, t: &Target, by: &By) -> Result<(), String> {
        if let Some(no) = self.shielded(t, by) {
            return Err(no);
        }
        let account = t.account.clone().ok_or(format!("{} has no account here", t.name))?;
        if !self.unlink(&account) {
            return Err(format!("{} isn't linked to Discord", t.name));
        }
        for p in self.peers_of(&account) {
            self.tell(p, "The staff removed your link to Discord.");
        }
        log(&format!("{} is no longer linked to Discord", t.name));
        Ok(())
    }

    /// The character they play now is the one whose name their link shows.
    pub(super) fn discord_plays(&self, peer: Peer) {
        if let Some((a, k)) = self.conns.get(&peer).and_then(|c| c.account.as_ref().zip(c.key.as_ref())) {
            let _ = self.store.db.execute("UPDATE discord_links SET key = ?2 WHERE account = ?1", [a, k]);
        }
    }

    /// A code posted in the channel: whose it is.
    fn discord_code(&mut self, l: &Line, code: &str) {
        let Some(account) = self.discord_codes.account(code) else {
            return self.bridge.answer("That code isn't good (any more). Type /discord in the game for a new one.");
        };
        self.discord_codes.spend(code);
        let before = self.store.discord_user(l.user).filter(|b| b.account != account);
        if self.store.held(&account) || before.as_ref().is_some_and(|b| self.store.held(&b.account)) {
            return self.bridge.answer("Not linked: not while muted.");
        }
        let on = self.peers_of(&account).into_iter().find_map(|p| self.conns[&p].key.clone());
        let Some(key) = on.or_else(|| (1..=SLOTS).map(|n| slot_key(&account, n)).find(|k| self.store.name_of(k).is_some())) else { return };
        let mine = self.store.discord_of(&account).filter(|m| m.user != l.user);
        if let Err(e) = self.store.link_discord(&account, l.user, &l.name, &key) {
            log(&format!("discord: a link couldn't be kept: {e}"));
            return;
        }
        self.discord_gone(mine); // (the Discord account they had before)
        self.discord_role(l.user, true);
        log(&format!("discord: account {} is linked", short(&account)));
        let name = self.store.name_of(&key).unwrap_or_default();
        self.bridge.answer(&format!("{} is linked to {}.", bold(&name), plain(&l.name)));
        for p in self.peers_of(&account) {
            self.tell(p, &format!("You are linked to {} on Discord. /discord off removes it.", super::bridge::ascii(&l.name)));
        }
    }

    /// What was said on Discord: to every game, under its player's name if they're linked; or a code.
    pub(super) fn from_discord(&mut self, l: Line) {
        if let Some(code) = &l.code {
            return self.discord_code(&l, code);
        }
        let link = self.store.discord_user(l.user);
        if link.as_ref().is_some_and(|k| self.store.held(&k.account)) {
            return;
        }
        let id = link.as_ref().map_or(format!("discord-{}", l.user), |k| k.account.clone());
        let name = match link.and_then(|k| self.store.name_of(&k.key)) {
            Some(n) => n,
            // (someone else's: a character has that name)
            None if self.store.name_taken(&l.name) => format!("{}?", l.name.chars().take(NAME - TAG.len() - 1).collect::<String>()),
            None => l.name.clone(),
        };
        let name: String = format!("{TAG}{name}").chars().take(NAME).collect();
        for t in &l.lines {
            self.said_to(&proto::said(proto::K_SAID, 0, name.trim_end(), t), |s, p| !s.blocks.hides(p, &id));
            self.heard_on_discord(&id, name.trim_end(), t);
        }
    }
}
