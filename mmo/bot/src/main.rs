//! The load test for the mmo server (milestone 10, step 5): hundreds of players at the protocol
//! level, no game. Each bot joins as a game does (CONNECT with the online build, a kAccount, a
//! kInfo), stands in a town and walks about, sending kState 20 times a second, and now and then
//! says something. It reports what the bots see; the server's metrics.json says what it cost.
//!
//!   imoq_mmo_bot --server ADDR[:PORT] [--bots N] [--seconds S] [--town T] [--spread UNITS]
//!                [--speed UNITS/S] [--chat SECONDS] [--join-rate N] [--name PREFIX] [--no-accounts] [--metrics FILE]
use imoq_net::{Event, Guest, BROADCAST, HOST};
use std::net::{SocketAddr, ToSocketAddrs};
use std::time::{Duration, Instant};

const ONLINE_BUILD: u32 = 8;
const APP_CHANNEL: u8 = 1;
const K_INFO: u8 = 1;
const K_STATE: u8 = 2;
const K_CHAT: u8 = 3;
const K_ACCOUNT: u8 = 38;
const K_SLOT_DO: u8 = 56;
const K_SAID: u8 = 50;
const K_CHANNELS: u8 = 52;
const STATE_EVERY: Duration = Duration::from_millis(50);

struct Opts {
    server: SocketAddr,
    bots: usize,
    seconds: u64,
    town: u8,
    spread: f32,
    /// The game data's fingerprint, for a server that checks it ("" for --any-content).
    content: String,
    /// Walking speed, units a second.
    speed: f32,
    chat_s: f32,
    join_rate: usize,
    name: String,
    accounts: bool,
    metrics: Option<String>,
}

fn usage() -> ! {
    eprintln!(
        "usage: imoq_mmo_bot --server ADDR[:PORT] [--bots N] [--seconds S] [--town T] [--spread UNITS]\n\
         \x20                   [--speed UNITS/S] [--chat SECONDS] [--join-rate N] [--name PREFIX] [--no-accounts] [--metrics FILE]\n\
         \x20                   [--content FINGERPRINT]\n\
         The server needs --any-content (or --content with its fingerprint) and --max-players above\n\
         the bots plus any games (its default is 15)."
    );
    std::process::exit(2)
}

fn opts() -> Opts {
    let mut o = Opts { server: "127.0.0.1:47267".parse().unwrap(), bots: 50, seconds: 60, town: 1, spread: 2000.0, content: String::new(), speed: 300.0, chat_s: 0.0, join_rate: 20, name: "Bot".into(), accounts: true, metrics: None };
    let mut server = None;
    let mut a = std::env::args().skip(1);
    while let Some(k) = a.next() {
        let mut v = || a.next().unwrap_or_else(|| usage());
        match k.as_str() {
            "--server" => server = Some(v()),
            "--bots" => o.bots = v().parse().unwrap_or_else(|_| usage()),
            "--seconds" => o.seconds = v().parse().unwrap_or_else(|_| usage()),
            "--town" => o.town = v().parse().unwrap_or_else(|_| usage()),
            "--content" => o.content = v(),
            "--spread" => o.spread = v().parse().unwrap_or_else(|_| usage()),
            "--speed" => o.speed = v().parse().unwrap_or_else(|_| usage()),
            "--chat" => o.chat_s = v().parse().unwrap_or_else(|_| usage()),
            "--join-rate" => o.join_rate = v().parse::<usize>().unwrap_or_else(|_| usage()).max(1),
            "--name" => o.name = v(),
            "--no-accounts" => o.accounts = false,
            "--metrics" => o.metrics = Some(v()),
            _ => usage(),
        }
    }
    let s = server.unwrap_or_else(|| usage());
    let s = if s.contains(':') { s } else { format!("{s}:47267") };
    o.server = s.to_socket_addrs().ok().and_then(|mut i| i.next()).unwrap_or_else(|| {
        eprintln!("can't find {s}");
        std::process::exit(2)
    });
    o
}

/// A small fixed-seed random number source (xorshift), one per bot.
struct Rng(u64);
impl Rng {
    fn next(&mut self) -> u64 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        self.0
    }
    fn unit(&mut self) -> f32 {
        (self.next() >> 40) as f32 / (1u64 << 24) as f32
    }
}

/// kInfo (95 bytes): Kite's look and a level-5 record under `name`.
fn info(name: &str) -> Vec<u8> {
    let mut d = vec![0u8; 95];
    d[0] = K_INFO;
    // body 0 (Kite) and the neutral look: hue 0, saturation 100, brightness 100 per group (all
    // zeros would draw the body solid black)
    let look: [i16; 10] = [0, 100, 100, 0, 100, 100, 0, 100, 100, 0];
    for (k, v) in look.iter().enumerate() {
        d[2 + 2 * k..4 + 2 * k].copy_from_slice(&v.to_le_bytes());
    }
    d[25..27].copy_from_slice(&5i16.to_le_bytes()); // level
    d[27..29].copy_from_slice(&500i16.to_le_bytes()); // max HP
    let n = name.as_bytes();
    d[31..31 + n.len().min(23)].copy_from_slice(&n[..n.len().min(23)]);
    let elm: [i16; 16] = [80, 20, 200, 0, 20, 20, 100, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    for (k, v) in elm.iter().enumerate() {
        d[55 + 2 * k..57 + 2 * k].copy_from_slice(&v.to_le_bytes());
    }
    d
}

/// kState (44 bytes, online.cpp `StateMsg`): in town `town` at `pos`, facing `dir`.
fn state(town: u8, pos: [f32; 3], dir: f32, time_ms: u32, walking: bool) -> Vec<u8> {
    let mut d = vec![0u8; 44];
    d[0] = K_STATE;
    let _ = walking; // (act stays 0: the game's own act numbers aren't the bot's business)
    d[2] = 0; // area: a town
    d[3] = town;
    d[8] = 0xFF;
    d[9] = 0xFF;
    d[10..12].copy_from_slice(&500i16.to_le_bytes());
    d[14..18].copy_from_slice(&time_ms.to_le_bytes());
    for k in 0..3 {
        d[18 + 4 * k..22 + 4 * k].copy_from_slice(&pos[k].to_le_bytes());
    }
    d[38..42].copy_from_slice(&dir.to_le_bytes()); // (dir[2], the turn; dir[0..2] stay 0)
    d[43] = 0xFF;
    d
}

struct Bot {
    name: String,
    guest: Option<Guest>,
    failed: Option<String>,
    rng: Rng,
    pos: [f32; 3],
    goal: [f32; 3],
    introduced: bool,
    next_state: Instant,
    next_chat: Instant,
    seen: usize,
    /// The town's channel populations, as the last kChannels said (and the server's total).
    channels: Vec<u16>,
    total: u16,
}

#[derive(Default)]
struct Tally {
    messages: u64,
    bytes: u64,
    states: u64,
    said: u64,
    chats: u64,
    joins: u64,
    leaves: u64,
}

fn main() {
    let o = opts();
    println!("{} bots to {}, {} s, town {}, spread {} units{}", o.bots, o.server, o.seconds, o.town, o.spread, if o.chat_s > 0.0 { format!(", a line each {} s", o.chat_s) } else { String::new() });
    let start = Instant::now();
    let mut bots: Vec<Bot> = (0..o.bots)
        .map(|i| {
            let mut rng = Rng(0x9E37_79B9_7F4A_7C15 ^ (i as u64 + 1).wrapping_mul(0x2545_F491_4F6C_DD1D));
            let mut at = || [(rng.unit() - 0.5) * o.spread, (rng.unit() - 0.5) * o.spread, 0.0];
            let (pos, goal) = (at(), at());
            Bot { name: format!("{}{:04}", o.name, i + 1), guest: None, failed: None, rng, pos, goal, introduced: false, next_state: start, next_chat: start, seen: 0, channels: Vec::new(), total: 0 }
        })
        .collect();
    let mut tally = Tally::default();
    let mut since = Tally::default();
    let mut started = 0usize;
    let mut last_report = start;
    let end = start + Duration::from_secs(o.seconds);
    let join_gap = Duration::from_secs_f64(1.0 / o.join_rate as f64);
    let mut next_join = start;
    while Instant::now() < end {
        let now = Instant::now();
        // joins, at the join rate
        while started < bots.len() && now >= next_join {
            let b = &mut bots[started];
            match Guest::connect(o.server, &b.name, ONLINE_BUILD, &o.content) {
                Ok(g) => b.guest = Some(g),
                Err(e) => b.failed = Some(e.to_string()),
            }
            started += 1;
            next_join += join_gap;
        }
        for (i, b) in bots.iter_mut().enumerate() {
            let Some(g) = b.guest.as_mut() else { continue };
            for e in g.poll() {
                match e {
                    Event::Joined { peer, .. } if peer != HOST => {
                        b.seen += 1;
                        since.joins += 1;
                    }
                    Event::Left { peer, .. } if peer != HOST => {
                        b.seen = b.seen.saturating_sub(1);
                        since.leaves += 1;
                    }
                    Event::Message { data, .. } => {
                        since.messages += 1;
                        since.bytes += data.len() as u64;
                        match data.first() {
                            Some(&K_STATE) => since.states += 1,
                            Some(&K_SAID) => since.said += 1,
                            Some(&K_CHAT) => since.chats += 1,
                            Some(&K_CHANNELS) if data.len() >= 4 => {
                                let n = data[3] as usize;
                                if data.len() >= 4 + 2 * n + 4 {
                                    b.channels = (0..n).map(|k| u16::from_le_bytes([data[4 + 2 * k], data[5 + 2 * k]])).collect();
                                    b.total = u16::from_le_bytes([data[4 + 2 * n], data[5 + 2 * n]]);
                                }
                            }
                            _ => {}
                        }
                    }
                    Event::Failed { why } => {
                        b.failed = Some(why);
                    }
                    _ => {}
                }
            }
            if b.failed.is_some() {
                b.guest = None;
                continue;
            }
            if !g.connected() {
                continue;
            }
            if !b.introduced {
                b.introduced = true;
                if o.accounts {
                    // the account key: the name's, so a rerun is the same accounts
                    let mut key = [0u8; 16];
                    for (k, c) in format!("imoq-bot-{}", b.name).bytes().enumerate() {
                        key[k % 16] = key[k % 16].wrapping_mul(31).wrapping_add(c);
                    }
                    let mut m = vec![K_ACCOUNT];
                    m.extend_from_slice(&key);
                    g.send(HOST, APP_CHANNEL, &m, true);
                    g.send(HOST, APP_CHANNEL, &[K_SLOT_DO, 0, 1], true); // (its first character)
                }
                g.send(BROADCAST, APP_CHANNEL, &info(&b.name), true);
                b.next_chat = now + Duration::from_secs_f32(o.chat_s * (1.0 + b.rng.unit()));
            }
            if now >= b.next_state {
                b.next_state = now + STATE_EVERY;
                // walk toward the goal, and stand a while once there
                let step = o.speed * STATE_EVERY.as_secs_f32();
                let (dx, dy) = (b.goal[0] - b.pos[0], b.goal[1] - b.pos[1]);
                let d = (dx * dx + dy * dy).sqrt();
                let walking = d > 1.0;
                if d < step {
                    b.pos = b.goal;
                    if b.rng.unit() < 0.05 {
                        b.goal = [(b.rng.unit() - 0.5) * o.spread, (b.rng.unit() - 0.5) * o.spread, 0.0];
                    }
                } else {
                    b.pos[0] += dx / d * step;
                    b.pos[1] += dy / d * step;
                }
                let t = now.duration_since(start).as_millis() as u32 + 1;
                g.send(BROADCAST, APP_CHANNEL, &state(o.town, b.pos, dy.atan2(dx), t, walking), false);
            }
            if o.chat_s > 0.0 && now >= b.next_chat {
                b.next_chat = now + Duration::from_secs_f32(o.chat_s);
                let mut m = vec![K_CHAT];
                m.extend_from_slice(format!("{} says hello ({})", b.name, i).as_bytes());
                g.send(BROADCAST, APP_CHANNEL, &m, true);
            }
        }
        if now.duration_since(last_report) >= Duration::from_secs(5) {
            let s = now.duration_since(last_report).as_secs_f64();
            report(&o, &bots, &since, s, now.duration_since(start).as_secs());
            for (t, x) in [(&mut tally.messages, since.messages), (&mut tally.bytes, since.bytes), (&mut tally.states, since.states), (&mut tally.said, since.said), (&mut tally.chats, since.chats), (&mut tally.joins, since.joins), (&mut tally.leaves, since.leaves)] {
                *t += x;
            }
            since = Tally::default();
            last_report = now;
        }
        std::thread::sleep(Duration::from_millis(2));
    }
    let failed: Vec<&Bot> = bots.iter().filter(|b| b.failed.is_some()).collect();
    println!("done: {} of {} bots connected at the end, {} failed", bots.iter().filter(|b| b.guest.as_ref().is_some_and(|g| g.connected())).count(), bots.len(), failed.len());
    if let Some(b) = failed.first() {
        println!("  first failure: {}: {}", b.name, b.failed.as_deref().unwrap_or(""));
    }
    println!("  heard in all: {} messages ({} kState, {} kChat, {} kSaid), {:.1} MB; {} came into view, {} left it", tally.messages + since.messages, tally.states + since.states, tally.chats + since.chats, tally.said + since.said, (tally.bytes + since.bytes) as f64 / 1e6, tally.joins + since.joins, tally.leaves + since.leaves);
    for g in bots.iter_mut().filter_map(|b| b.guest.take()) {
        drop(g); // (the server times them out; a test run doesn't wait)
    }
}

fn report(o: &Opts, bots: &[Bot], t: &Tally, secs: f64, at: u64) {
    let on: Vec<&Bot> = bots.iter().filter(|b| b.guest.as_ref().is_some_and(|g| g.connected())).collect();
    let seen = if on.is_empty() { 0.0 } else { on.iter().map(|b| b.seen).sum::<usize>() as f64 / on.len() as f64 };
    let max_seen = on.iter().map(|b| b.seen).max().unwrap_or(0);
    let per = |x: u64| x as f64 / secs / on.len().max(1) as f64;
    let mut line = format!(
        "[{at:>4} s] {} in, {} failed; each sees {seen:.1} (most {max_seen}); each hears {:.0} msg/s ({:.0} kState), {:.1} KB/s",
        on.len(),
        bots.iter().filter(|b| b.failed.is_some()).count(),
        per(t.messages),
        per(t.states),
        per(t.bytes) / 1000.0
    );
    if let Some(b) = on.iter().filter(|b| !b.channels.is_empty()).max_by_key(|b| b.channels.len()) {
        line += &format!("; {} channels (largest {}), server total {}", b.channels.len(), b.channels.iter().max().unwrap_or(&0), b.total);
    }
    if o.chat_s > 0.0 {
        line += &format!("; chat heard {:.1}/s, as kSaid {:.1}/s", per(t.chats), per(t.said));
    }
    if let Some(m) = o.metrics.as_ref().and_then(|p| std::fs::read_to_string(p).ok()) {
        let num = |k: &str| {
            let v = m.split(&format!("\"{k}\": ")).nth(1).and_then(|r| r.split([',', '\n', '}']).next()).map(|v| v.trim().to_string()).unwrap_or_else(|| "?".into());
            v.parse::<f64>().map_or(v, |f| if f.fract() == 0.0 { format!("{f}") } else { format!("{f:.2}") })
        };
        line += &format!(" | server: {} players, frame {} ms avg, {} ms most, {} behind", num("players"), num("frame_ms_avg"), num("frame_ms_max"), num("behind"));
    }
    println!("{line}");
}
