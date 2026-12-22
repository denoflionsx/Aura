//! The host's mods, for players who haven't them (docs/online.md: mods sent by a server). Asked for
//! before joining, from the address a CONNECT was refused at, so it takes no player's place:
//!
//!   MODS_ASK   cookie (8 bytes; zeros: what is there?), count u8, block u32 each; padded to 400 bytes
//!   MODS_INFO  cookie, size u32 (0: nothing to send), SHA-256 (32 bytes), fingerprint, mods (strings)
//!   MODS_PART  block u32, up to 1024 bytes
//!
//! The player asks for each block (again when it's lost), as many at once as arrive. Nothing larger
//! than what was asked with goes to an address that hasn't shown it hears us (the cookie).

use crate::{sha1, Reader, Writer};
use std::collections::BTreeMap;
use std::net::SocketAddr;

pub const ASK: u8 = 7;
pub const INFO: u8 = 8;
pub const PART: u8 = 9;
pub const BLOCK: usize = 1024;
/// An ASK without a cookie is at least this long: no shorter than its answer.
pub const ASK_BYTES: usize = 400;

/// What the host sends: an archive, and what a player shows of it before asking for it.
pub struct Share {
    pub archive: Vec<u8>,
    pub sha256: [u8; 32],
    /// The content fingerprint a game has with these mods.
    pub fingerprint: String,
    /// Their names, `, ` between.
    pub mods: String,
    /// Bytes a second, for everyone together.
    pub speed: u64,
}

struct Asker {
    last_ms: i64,
    /// Bytes it may still be sent now.
    room: f64,
    done: bool,
}

pub(crate) struct Sharing {
    share: Option<Share>,
    secret: [u8; 16],
    askers: BTreeMap<SocketAddr, Asker>,
    /// Bytes sent, and addresses that got the last block, since last asked (`take`).
    sent: u64,
    whole: u32,
}

impl Sharing {
    pub fn new(share: Option<Share>, secret: [u8; 16]) -> Sharing {
        Sharing { share, secret, askers: BTreeMap::new(), sent: 0, whole: 0 }
    }

    pub fn take(&mut self) -> (u64, u32) {
        (std::mem::take(&mut self.sent), std::mem::take(&mut self.whole))
    }

    fn cookie(&self, a: &SocketAddr) -> [u8; 8] {
        sha1(&[&self.secret[..], a.to_string().as_bytes(), &self.secret[..]].concat())[..8].try_into().unwrap()
    }

    /// An ASK's answers.
    pub(crate) fn on_ask(&mut self, from: SocketAddr, r: &mut Reader, len: usize, t: i64) -> Vec<Vec<u8>> {
        let cookie = r.take(8).to_vec();
        if !r.ok {
            return Vec::new();
        }
        let ours = self.cookie(&from);
        if cookie != ours {
            if len < ASK_BYTES {
                return Vec::new();
            }
            let mut w = Writer::packet(INFO);
            w.0.extend_from_slice(&ours);
            match &self.share {
                Some(s) => {
                    w.u32(s.archive.len() as u32);
                    w.0.extend_from_slice(&s.sha256);
                    w.str(&s.fingerprint);
                    w.str(&s.mods);
                }
                None => {
                    w.u32(0);
                    w.0.extend_from_slice(&[0; 32]);
                    w.str("");
                    w.str("");
                }
            }
            return vec![w.0];
        }
        let count = r.u8();
        let Some(s) = self.share.as_ref().filter(|_| count > 0) else { return Vec::new() };
        // everyone asking gets an equal part of the speed; a quarter of a second's at once at most
        self.askers.retain(|_, a| t - a.last_ms < 3000);
        let speed = s.speed as f64 / (self.askers.len() + usize::from(!self.askers.contains_key(&from))).max(1) as f64;
        let most = (speed / 4.0).max(4.0 * BLOCK as f64);
        let a = self.askers.entry(from).or_insert(Asker { last_ms: t, room: most, done: false });
        a.room = (a.room + (t - a.last_ms).max(0) as f64 * speed / 1000.0).min(most);
        a.last_ms = t;
        let blocks = s.archive.len().div_ceil(BLOCK);
        let mut out = Vec::new();
        for _ in 0..count {
            let i = r.u32() as usize;
            if !r.ok || a.room < BLOCK as f64 {
                break;
            }
            if i >= blocks {
                continue;
            }
            let part = &s.archive[i * BLOCK..s.archive.len().min((i + 1) * BLOCK)];
            let mut w = Writer::packet(PART);
            w.u32(i as u32);
            w.0.extend_from_slice(part);
            a.room -= BLOCK as f64;
            self.sent += part.len() as u64;
            if i + 1 == blocks && !a.done {
                a.done = true;
                self.whole += 1;
            }
            out.push(w.0);
        }
        out
    }
}
