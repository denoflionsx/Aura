//! Aura's dedicated server. See docs/mmo-server.md and docs/wire-protocol.md.

mod accounts;
mod admin;
mod archipelago;
mod build_base;
mod content;
mod field;
mod guard;
mod logins;
mod looks;
mod moves;
mod panel;
mod proto;
mod qr;
mod randomizer;
mod roles;
mod safety;
mod saves;
mod share;
mod slots;
mod store;
mod story;
mod update;
mod updates;
mod webhook;
mod bridge;
mod links;

use field::{Field, FloorState, Out};
use imoq_data::stats::Gear;
use imoq_data::events::Events;
use imoq_data::story::Story;
use imoq_data::{Attribute, BattleAbility, Element, Tables, Tolerance};
use imoq_net::{Event, Host, HostConfig, Listing, Peer, BROADCAST, HOST};
use imoq_world::{Player, PlayerId};
use proto::{Affect, Info, Place, State, APP_CHANNEL};
use std::collections::BTreeMap;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};
use store::{Account, Store};

/// The game's online build (port/net/online_build.h): clients of another build are refused.
const ONLINE_BUILD: u32 = 8;
/// The server's loop: messages are taken and sent on 60 times a second.
const FRAMES_PER_SECOND: u32 = 60;
/// Server frames to one of the game's: the places step at the game's own pace
/// (`imoq_world::FRAMES_PER_SECOND`, 30 a second). At every frame their enemies ran, attacked and
/// recovered twice as fast as the game's.
const FRAMES_PER_STEP: u64 = (FRAMES_PER_SECOND / imoq_world::FRAMES_PER_SECOND) as u64;
/// Snapshots every other step (15 a second, as a hosting game's: net_enemies.cpp), kServe every 2 s
/// (both whole numbers of steps: places are only looked at then).
const SNAPSHOT_FRAMES: u64 = 2 * FRAMES_PER_STEP;
const SERVE_FRAMES: u64 = 2 * FRAMES_PER_SECOND as u64;
/// A game that sends no state for this long in a field the server runs is quiet (`Conn::heard`):
/// enemies don't choose its player (`Player::quiet`) until it's heard again. (Its player's place
/// here is stale: enemies downed a still copy of a player whose game, unheard, fought on.)
const QUIET_FRAMES: u64 = 5 * FRAMES_PER_SECOND as u64;
/// A field nobody has been in for a minute closes (its enemies with it).
const FIELD_CLOSE_FRAMES: u32 = 60 * imoq_world::FRAMES_PER_SECOND; // (its own steps)
/// How long the story waits at a step that brings a boss in for the owner's party to reach the
/// owner's field (`story_step`): 30 s. Their games hold their loads meanwhile (`NOTE_WAIT`).
const PARTY_BOSS_WAIT: u64 = 30 * FRAMES_PER_SECOND as u64;
const BBS_KEEP: usize = 1000;
/// A zone's key: the party whose copy it is (a dungeon floor's leader, or `SHARED` for a field
/// everyone shares), and where: area, zone, a dungeon's floor (-1 in a field) and which of the
/// field's dungeons (a field type 4 has two; 0 in a field). Milestone 7d3: the story byte of the
/// games' place no longer carries the dungeon.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
struct Key {
    party: Peer,
    area: i8,
    zone: i32,
    floor: i8,
    dungeon: u8,
}

impl Key {
    /// A player's zone: a field's (shared), a dungeon floor's (the party's copy), or an event
    /// area's field (the copy of whose story the games follow there: the place's story byte).
    #[cfg(test)]
    fn new(p: Place, dungeon: u8, party: Peer) -> Key {
        Key::with_owner(p, dungeon, party, (p.story >= 0).then_some(p.story as Peer))
    }

    /// As `new`, with the story owner the place's story byte names already resolved (the byte is
    /// the sender's own id for them: `Host::conn_id`).
    fn with_owner(p: Place, dungeon: u8, party: Peer, owner: Option<Peer>) -> Key {
        match owner {
            // an event dungeon's floor: the copy of whose story the games follow there
            Some(o) if p.area == 2 && p.zone < 0 => Key { party: o, area: 2, zone: p.zone, floor: p.floor, dungeon },
            _ if p.area == 2 => Key { party, area: 2, zone: p.zone, floor: p.floor, dungeon },
            Some(o) if p.zone < 0 => Key { party: o, area: p.area, zone: p.zone, floor: -1, dungeon: 0 },
            _ => Key { party: SHARED, area: p.area, zone: p.zone, floor: -1, dungeon: 0 },
        }
    }

    /// Whose story an event place follows (written into kServe per receiver: `send_serve`).
    fn owner(&self) -> Option<Peer> {
        self.event().then_some(self.party)
    }

    /// An event area's field (a story's copy: run as a shared field, announced with its story).
    fn event_field(&self) -> bool {
        self.area == 1 && self.zone < 0
    }

    /// An event area's place (a field or a dungeon floor), a story's copy.
    fn event(&self) -> bool {
        self.zone < 0 && self.party != SHARED
    }

    /// The place as the games have it (a floor's with block -1; an event area's with the story
    /// it follows).
    fn place(&self) -> Place {
        // (an event place's owner is written per receiver when sent: `send_serve`; 0 marks one)
        let story = if self.event() { 0 } else { -1 };
        Place { area: self.area, zone: self.zone, floor: self.floor, block: -1, story }
    }

    /// The same floor in another party's copy.
    fn of(self, party: Peer) -> Key {
        Key { party, ..self }
    }
}
const SHARED: Peer = 0xFFFF;

/// Whether two players' games are in the same place (a town, a field, a dungeon floor).
fn same_place(a: &State, b: &State) -> bool {
    a.area == b.area && a.zone == b.zone && a.floor == b.floor && (a.area != 0 || a.town == b.town)
}

fn dist(a: [f32; 3], b: [f32; 3]) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2) + (a[2] - b[2]).powi(2)).sqrt()
}

/// kServe for `key`'s place (`place`: its block may differ), its story byte the owner's id in
/// each receiver's game.
fn send_serve(host: &mut Host, from: Peer, to: Peer, on: bool, place: &Place, key: &Key) {
    let ids: Vec<(usize, Peer)> = key.owner().map(|o| (9, o)).into_iter().collect();
    host.send_from_naming(from, to, APP_CHANNEL, &proto::serve(on, place), true, &ids);
}
const BBS_SEND: usize = 100;
/// Mail kept for each account that isn't here (kMailTo).
const MAIL_KEEP: usize = 50;
/// A player in view ranks as if this much nearer (divided, then less these units) against those
/// who'd take their slot.
const STICKY_FACTOR: f32 = 1.5;
const STICKY_UNITS: f32 = 300.0;
/// How often each player is sent kChannels (frames): the counts change.
const CHANNELS_FRAMES: u64 = 150;
/// How often players' views are brought up to date (frames).
const VIEW_FRAMES: u64 = 10;
/// Within this distance in the same place, a player's presence comes at the full rate.
const NEAR: f32 = 3000.0;

struct Args {
    bind: std::net::Ipv4Addr,
    port: u16,
    name: String,
    base: PathBuf,
    mods: Vec<PathBuf>,
    data: PathBuf,
    frames: u64,
    population: usize,
    respawn_s: u32,
    keep: bool,
    /// A new character must be a New Game's (`--fresh-characters`), not brought from a save.
    fresh: bool,
    /// The scripts' folder (7h: `--content`; else server-content beside the server or here).
    content: Option<PathBuf>,
    /// Backups of the data folder (8a): every so many hours (0: none), the newest kept.
    backup_hours: f64,
    backups: usize,
    /// The metrics file's period, seconds (0: none).
    metrics_s: u64,
    /// Players whose game data differs from the server's let in anyway (8b: `--any-content`).
    any_content: bool,
    /// Whether players without the server's mods can get them from it, and how fast (KB a second,
    /// for all together).
    mod_sharing: bool,
    mod_sharing_speed: u64,
    /// `--content-id`, `--content-mods`: the game data a hosting game plays with, in its own words.
    content_id: Option<String>,
    content_mods: String,
    /// A player's game runs this one while it hosts: it stops when standard input closes, and the
    /// lobby lists it as a player's game.
    hosted: bool,
    /// A log file besides standard output (8b), rotated at so many MB, so many old ones kept.
    log: Option<PathBuf>,
    log_mb: u64,
    logs: usize,
    /// WebSocket defaults to the game's address and port.
    ws_bind: Option<std::net::Ipv4Addr>,
    ws_port: Option<u16>,
    websocket: bool,
    /// A lobby server to list the session on (`ADDR` or `ADDR:PORT`).
    lobby: Option<String>,
    /// The address browsers join at, for the lobby's listing (`wss://SITE/imoq`; behind a proxy
    /// the server can't know it). None: the listing says browsers can't join.
    public_ws: Option<String>,
    /// The most players at once (each game sees its party and those nearest: `view_of`).
    max_players: usize,
    /// How many players a town channel takes before newcomers are put in another (a party joins
    /// its members' channel whatever its size).
    channel_size: usize,
    /// Updates (updates.rs): where from, a certificate to trust for it, whether it looks for them
    /// by itself (`--no-update-check`) and installs them by itself once nobody is on.
    update_url: Option<String>,
    update_ca: Option<PathBuf>,
    update_check: bool,
    update_auto: bool,
    /// Only says whether it could start with these options (`--check-start`: an update's trial).
    check_start: bool,
    /// The staff's commands by role (`--moderator-commands` and its kin).
    permits: roles::Permits,
    /// The admin panel's TCP port (None: no panel) and address (panel.rs).
    panel_port: Option<u16>,
    panel_bind: std::net::Ipv4Addr,
    /// The randomizer API's TCP port (None: off) and address (randomizer.rs).
    randomizer_api: Option<u16>,
    randomizer_bind: std::net::Ipv4Addr,
    /// Messages to Discord (webhook.rs): everyone's channel, the staff's, and whether the first
    /// hears who comes and goes.
    webhook: Option<webhook::Address>,
    /// The players' milestones, if not in everyone's.
    progress_webhook: Option<webhook::Address>,
    staff_webhook: Option<webhook::Address>,
    webhook_joins: bool,
    /// The owner's Archipelago room (archipelago.rs), and its password.
    archipelago: Option<archipelago::Address>,
    archipelago_password: archipelago::Password,
    /// Certificates to trust for it besides the computer's (a room of one's own on wss://).
    archipelago_ca: Option<PathBuf>,
    /// The chat joined with a Discord channel (bridge.rs): the host's bot, the channel, and which way.
    discord_token: Option<bridge::Token>,
    discord_channel: Option<u64>,
    discord_chat: bridge::Way,
    /// The role linked players get there (links.rs).
    discord_role: Option<u64>,
}

fn usage() -> ! {
    eprintln!(
        "usage: imoq_mmo --build-base <disc.iso or its folder> [base.zip]\n\
         \x20      imoq_mmo [--base base.zip] [--mods <dir>]... [--data <dir>] [--bind IPv4] [--port N] [--name S]\n\
         \x20               [--enemies N] [--respawn SECONDS] [--no-keep] [--fresh-characters] [--frames N] [--content <dir>]\n\
         \x20               [--backup-hours H] [--backups N] [--metrics SECONDS] [--any-content] [--log-rolls] [--no-mod-sharing] [--mod-sharing-speed KB]\n\
         \x20               [--log FILE] [--log-mb N] [--logs N] [--ws-bind IPv4] [--ws-port N] [--no-websocket]\n\
         \x20               [--lobby ADDR[:PORT]] [--public-ws URL] [--max-players N] [--channel-size N] [--config FILE]\n\
         \x20               [--no-update-check] [--update-auto] [--update-url URL] [--update-ca FILE]\n\
         \x20               [--moderator-commands LIST] [--gm-commands LIST] [--admin-commands LIST]\n\
         \x20               [--panel-port N] [--panel-bind IPv4] [--randomizer-api PORT] [--randomizer-bind IPv4]\n\
         \x20               [--webhook URL] [--progress-webhook URL] [--staff-webhook URL] [--webhook-joins]\n\
         \x20               [--archipelago ROOM] [--archipelago-password PASSWORD] [--archipelago-ca FILE]\n\
         \x20               [--discord-bot-token TOKEN] [--discord-channel ID] [--discord-chat both|to-discord|to-game] [--discord-role ID]\n\
         --build-base makes the base, the server's game data, from your own disc image (US Quarantine,\n\
         Vol. 4), once. A folder `imoq --unpack` wrote serves as a base too."
    );
    std::process::exit(2)
}

/// The options file read when `--config` doesn't name one (in the folder the server starts in).
const CONFIG_FILE: &str = "imoq_mmo.ini";

/// The options that take a value, and those that are switches, as an options file names them.
const CONFIG_VALUES: &[&str] = &[
    "bind", "port", "name", "base", "mods", "data", "frames", "enemies", "respawn", "content", "backup-hours", "backups", "metrics",
    "ws-bind", "ws-port", "lobby", "public-ws", "max-players", "channel-size", "log", "log-mb", "logs", "update-url", "update-ca",
    "moderator-commands", "gm-commands", "admin-commands", "panel-port", "panel-bind", "randomizer-api", "randomizer-bind", "webhook", "progress-webhook", "staff-webhook",
    "discord-bot-token", "discord-channel", "discord-chat", "discord-role", "archipelago", "archipelago-password", "archipelago-ca", "mod-sharing-speed",
];
const CONFIG_SWITCHES: &[&str] = &["no-keep", "fresh-characters", "any-content", "no-mod-sharing", "no-websocket", "no-update-check", "update-auto", "log-rolls", "webhook-joins", "hosted"];

/// An options file as command-line words: `key = value` per line, the options' names without
/// `--` (`mods` may repeat); switches take true or false (yes/no, on/off, 1/0). `#` and `;` start
/// comment lines; `[sections]` are ignored. Quotes around a value are dropped.
fn config_args(text: &str) -> Result<Vec<String>, String> {
    let mut out = Vec::new();
    for (n, line) in text.lines().enumerate() {
        let line = line.trim();
        if line.is_empty() || line.starts_with('#') || line.starts_with(';') || line.starts_with('[') {
            continue;
        }
        let Some((k, v)) = line.split_once('=') else { return Err(format!("line {}: not `key = value`{}", n + 1, if ["webhook", "token", "discord", "password"].iter().any(|w| line.to_ascii_lowercase().contains(w)) { String::new() } else { format!(": {line}") })) };
        let k = k.trim().trim_start_matches("--").to_ascii_lowercase();
        let v = v.trim();
        let v = v.strip_prefix('"').and_then(|x| x.strip_suffix('"')).unwrap_or(v);
        if CONFIG_VALUES.contains(&k.as_str()) {
            out.push(format!("--{k}"));
            out.push(v.to_string());
        } else if CONFIG_SWITCHES.contains(&k.as_str()) {
            match v.to_ascii_lowercase().as_str() {
                "true" | "yes" | "on" | "1" => out.push(format!("--{k}")),
                "false" | "no" | "off" | "0" => {}
                _ if k.contains("webhook") => return Err(format!("line {}: {k} takes true or false (a webhook's address goes in webhook, progress-webhook or staff-webhook)", n + 1)),
                _ => return Err(format!("line {}: {k} takes true or false, not {v}", n + 1)),
            }
        } else {
            return Err(format!("line {}: no option {k}", n + 1));
        }
    }
    Ok(out)
}

impl Default for Args {
    fn default() -> Self {
        Self {
            bind: std::net::Ipv4Addr::UNSPECIFIED,
            port: 47267,
            name: "Aura".into(),
            base: PathBuf::new(),
            mods: Vec::new(),
            data: PathBuf::from("mmo-data"),
            frames: 0,
            population: 6,
            respawn_s: 300,
            keep: true,
            fresh: false,
            content: None,
            backup_hours: 6.0,
            backups: 8,
            metrics_s: 60,
            any_content: false,
            mod_sharing: true,
            mod_sharing_speed: 2000,
            content_id: None,
            content_mods: String::new(),
            hosted: false,
            log: None,
            log_mb: 10,
            logs: 5,
            ws_bind: None,
            ws_port: None,
            websocket: true,
            lobby: None,
            public_ws: None,
            max_players: 15,
            channel_size: 50,
            update_url: None,
            update_ca: None,
            update_check: true,
            update_auto: false,
            check_start: false,
            permits: roles::Permits::default(),
            panel_port: None,
            panel_bind: std::net::Ipv4Addr::LOCALHOST,
            randomizer_api: None,
            randomizer_bind: std::net::Ipv4Addr::LOCALHOST,
            archipelago: None,
            archipelago_password: archipelago::Password(std::env::var("IMOQ_MMO_ARCHIPELAGO_PASSWORD").unwrap_or_default()), // (a hosting game's way)
            archipelago_ca: None,
            webhook: None,
            progress_webhook: None,
            staff_webhook: None,
            webhook_joins: false,
            discord_token: None,
            discord_channel: None,
            discord_chat: bridge::Way::Both,
            discord_role: None,
        }
    }
}

/// A webhook's address, or none for nothing. One that isn't isn't repeated: the log may be public.
fn webhook_option(name: &str, value: &str) -> Option<webhook::Address> {
    if value.trim().is_empty() {
        return None;
    }
    Some(webhook::Address::parse(value).unwrap_or_else(|| {
        eprintln!("imoq_mmo: {name} isn't a Discord webhook's address (https://discord.com/api/webhooks/...: the channel's settings, Integrations, Webhooks, Copy Webhook URL)");
        std::process::exit(2)
    }))
}

/// An option of the Discord chat's, or none for nothing. What isn't one isn't repeated: it may be the token.
fn discord_option<T>(value: &str, parse: impl Fn(&str) -> Option<T>, wrong: &str) -> Option<T> {
    if value.trim().is_empty() {
        return None;
    }
    Some(parse(value).unwrap_or_else(|| {
        eprintln!("imoq_mmo: {wrong}");
        std::process::exit(2)
    }))
}

fn args() -> Args {
    let mut a = Args::default();
    let mut permits = Vec::new();
    // Command line options override the config file.
    let cli: Vec<String> = std::env::args().skip(1).collect();
    let named = cli.windows(2).find(|w| w[0] == "--config").map(|w| PathBuf::from(&w[1]));
    let path = named.clone().unwrap_or_else(|| PathBuf::from(CONFIG_FILE));
    let mut tokens = match std::fs::read_to_string(&path) {
        Ok(text) => config_args(&text).unwrap_or_else(|e| {
            eprintln!("imoq_mmo: {}: {e}", path.display());
            std::process::exit(2)
        }),
        Err(e) if named.is_some() => {
            eprintln!("imoq_mmo: can't read the options file {}: {e}", path.display());
            std::process::exit(2)
        }
        Err(_) => Vec::new(),
    };
    tokens.extend(cli);
    let mut it = tokens.into_iter();
    while let Some(k) = it.next() {
        let mut v = || it.next().unwrap_or_else(|| usage());
        match k.as_str() {
            "--bind" => a.bind = v().parse().unwrap_or_else(|_| usage()),
            "--port" => a.port = v().parse().unwrap_or_else(|_| usage()),
            "--name" => a.name = v(),
            "--base" => a.base = v().into(),
            "--mods" => a.mods.push(v().into()),
            "--data" => a.data = v().into(),
            "--frames" => a.frames = v().parse().unwrap_or_else(|_| usage()),
            "--enemies" => a.population = v().parse().unwrap_or_else(|_| usage()),
            "--respawn" => a.respawn_s = v().parse().unwrap_or_else(|_| usage()),
            "--no-keep" => a.keep = false,
            "--fresh-characters" => a.fresh = true,
            "--content" => a.content = Some(v().into()),
            "--backup-hours" => a.backup_hours = v().parse().unwrap_or_else(|_| usage()),
            "--backups" => a.backups = v().parse().unwrap_or_else(|_| usage()),
            "--metrics" => a.metrics_s = v().parse().unwrap_or_else(|_| usage()),
            "--any-content" => a.any_content = true,
            "--no-mod-sharing" => a.mod_sharing = false,
            "--mod-sharing-speed" => a.mod_sharing_speed = v().parse().ok().filter(|n| (50..=100_000).contains(n)).unwrap_or_else(|| usage()),
            "--content-id" => a.content_id = Some(v()),
            "--content-mods" => a.content_mods = v(),
            "--log-rolls" => field::LOG_ROLLS.store(true, std::sync::atomic::Ordering::Relaxed),
            "--ws-bind" => a.ws_bind = Some(v().parse().unwrap_or_else(|_| usage())),
            "--ws-port" => a.ws_port = Some(v().parse().unwrap_or_else(|_| usage())),
            "--no-websocket" => a.websocket = false,
            "--lobby" => a.lobby = Some(v()),
            "--public-ws" => a.public_ws = Some(v()),
            "--max-players" => a.max_players = v().parse().ok().filter(|&n| (1..=4000).contains(&n)).unwrap_or_else(|| usage()),
            "--channel-size" => a.channel_size = v().parse().ok().filter(|&n| (1..=4000).contains(&n)).unwrap_or_else(|| usage()),
            "--update-url" => a.update_url = Some(v()).filter(|u| !u.is_empty()),
            "--update-ca" => a.update_ca = Some(v()).filter(|u| !u.is_empty()).map(PathBuf::from),
            "--no-update-check" => a.update_check = false,
            "--update-auto" => a.update_auto = true,
            "--moderator-commands" => permits.push((roles::Role::Moderator, v())),
            "--gm-commands" => permits.push((roles::Role::GameMaster, v())),
            "--admin-commands" => permits.push((roles::Role::Admin, v())),
            "--panel-port" => a.panel_port = Some(v().parse().unwrap_or_else(|_| usage())).filter(|&p| p != 0),
            "--panel-bind" => a.panel_bind = v().parse().unwrap_or_else(|_| usage()),
            "--randomizer-api" => a.randomizer_api = Some(v().parse().unwrap_or_else(|_| usage())).filter(|&p| p != 0),
            "--randomizer-bind" => a.randomizer_bind = v().parse().unwrap_or_else(|_| usage()),
            "--webhook" => a.webhook = webhook_option("webhook", &v()),
            "--progress-webhook" => a.progress_webhook = webhook_option("progress-webhook", &v()),
            "--staff-webhook" => a.staff_webhook = webhook_option("staff-webhook", &v()),
            "--webhook-joins" => a.webhook_joins = true,
            "--discord-bot-token" => a.discord_token = discord_option(&v(), bridge::Token::parse, "discord-bot-token isn't a bot's token (discord.com/developers: your application, Bot, Reset Token)"),
            "--discord-channel" => a.discord_channel = discord_option(&v(), |s| s.trim().parse().ok(), "discord-channel isn't a channel's ID, a long number (Discord's settings, Advanced, Developer Mode; then right-click the channel, Copy Channel ID)"),
            "--discord-role" => a.discord_role = discord_option(&v(), |s| s.trim().parse().ok(), "discord-role isn't a role's ID, a long number (Developer Mode on; the Discord server's settings, Roles, Copy Role ID)"),
            "--discord-chat" => a.discord_chat = discord_option(&v(), bridge::Way::parse, "discord-chat is both, to-discord or to-game").unwrap_or(bridge::Way::Both),
            "--archipelago" => {
                let room = v();
                a.archipelago = (!room.trim().is_empty()).then(|| {
                    archipelago::Address::parse(&room).unwrap_or_else(|| {
                        eprintln!("imoq_mmo: archipelago isn't a room's address (archipelago.gg:12345, or ws://host:port)");
                        std::process::exit(2)
                    })
                });
            }
            "--archipelago-ca" => a.archipelago_ca = Some(v().into()),
            "--archipelago-password" => a.archipelago_password = archipelago::Password(v()),
            "--check-start" => a.check_start = true,
            "--hosted" => a.hosted = true,
            "--log" => a.log = Some(v().into()),
            "--log-mb" => a.log_mb = v().parse().unwrap_or_else(|_| usage()),
            "--config" => {
                v(); // (read above)
            }
            "--logs" => a.logs = v().parse().unwrap_or_else(|_| usage()),
            _ => usage(),
        }
    }
    a.permits = roles::Permits::with(&permits).unwrap_or_else(|e| {
        eprintln!("imoq_mmo: {e}");
        std::process::exit(2)
    });
    if a.base.as_os_str().is_empty() {
        a.base = PathBuf::from(build_base::DEFAULT);
    }
    a
}

fn log(text: &str) {
    let t = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
    roles::log_copy(text);
    println!("[{t}] {text}");
    let _ = std::io::stdout().flush();
    admin::log_to_file(&format!("[{t}] {text}\n"));
}

fn hex(bytes: &[u8]) -> String {
    use std::fmt::Write;

    let mut text = String::with_capacity(bytes.len() * 2);
    for byte in bytes {
        write!(text, "{byte:02x}").unwrap();
    }
    text
}

fn unhex(s: &str) -> Option<Vec<u8>> {
    let s = s.trim();
    (s.len() % 2 == 0).then_some(())?;
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(s.get(i..i + 2)?, 16).ok()).collect()
}

/// 16 bytes no other server will have: the clock and the process, hashed with the standard
/// library's randomly keyed hasher.
fn random_id() -> [u8; 16] {
    use std::hash::{BuildHasher, Hasher};
    let mut out = [0u8; 16];
    for (k, chunk) in out.chunks_mut(8).enumerate() {
        let mut h = std::collections::hash_map::RandomState::new().build_hasher();
        h.write_u128(Instant::now().elapsed().as_nanos() ^ std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0));
        h.write_u32(std::process::id());
        h.write_usize(k);
        chunk.copy_from_slice(&h.finish().to_le_bytes());
    }
    out
}

/// The server's id, made once and kept: players' games key their characters by it.
fn server_id(data: &Path) -> [u8; 16] {
    let path = data.join("server_id");
    if let Some(b) = std::fs::read_to_string(&path).ok().and_then(|s| unhex(&s)).filter(|b| b.len() == 16) {
        return b.try_into().unwrap();
    }
    let id = random_id();
    let _ = std::fs::write(&path, hex(&id) + "\n");
    id
}

/// A trade offered and not answered yet (kTrade): the offering player's character by its key, as
/// they may leave before the answer.
struct Offer {
    from: Peer,
    to: Peer,
    from_key: String,
    want: saves::Item,
    give: Vec<saves::Item>,
}

/// A save being received in parts.
#[derive(Default)]
struct Upload {
    what: u8,
    next: u8,
    parts: u8,
    data: Vec<u8>,
    on: bool,
}

#[derive(Default)]
struct Conn {
    name: String,
    info: Option<Info>,
    /// Their character's own name (kInfo's; `info.name` is the one they go by here).
    wanted_name: String,
    /// The tagged name they were last told they go by.
    told_name: Option<String>,
    /// The name last sent them in kNamed.
    named: Option<String>,
    /// The name Discord's channel was told came in (webhook.rs).
    told_discord: Option<String>,
    /// They know the chat is shown on Discord (bridge.rs).
    told_bridge: bool,
    /// Their channel of the town they're in (1 and up; 0 outside towns): a copy of the town.
    channel: u8,
    /// The channel they asked for (kChannels; 0 any), for the town they're in or enter next.
    want_channel: u8,
    /// The town that wish is for (None: whichever they enter next).
    want_town: Option<i8>,
    /// Their latest kInfo as sent (what a game they come into view of is told first).
    info_msg: Option<Vec<u8>>,
    /// The shared looks their game last offered (port/net/looks.cpp's kOffer): told with them to a
    /// game they come into view of, as theirs offers once, when it may not see them yet.
    looks_offer: Option<Vec<u8>>,
    /// Their lasting player id (the account's; a stand-in above 0x8000_0000 until it's known).
    player: u32,
    /// Their stand-in id (games that saw them before their account was known still use it).
    stand_in: u32,
    /// What they're owed from the place they left, and story gifts sent while on their way (each with the server's frame it runs
    /// out at): credited in the next place the server runs for them.
    gifts: Vec<(field::Credit, u64)>,
    /// The place the server last put them in (its field's key), whether or not it runs it.
    place_key: Option<Key>,
    state: Option<State>,
    /// The frame their last state was taken (`QUIET_FRAMES`), and since when they've been quiet.
    heard: u64,
    quiet_since: Option<u64>,
    /// Quiet spells and states arriving out of order, logged so far.
    quiet_logged: u32,
    stale_states: u32,
    /// The field or dungeon floor they are in, if this server owns it.
    field: Option<Key>,
    /// Their character's key in the store, once they chose one.
    key: Option<String>,
    /// The account their device opens, and the device's key (accounts.rs).
    account: Option<String>,
    device: String,
    /// Wrong link codes typed.
    code_tries: u8,
    upload: Upload,
    /// Which of the field's dungeons their game last said it is in (kFieldKinds; a field type 4
    /// has two, and kState doesn't say which).
    dungeon: u8,
    /// The server's frame when they last left a town (their game's `gameCnt[2]` starts then).
    left_town: Option<u64>,
    /// Their Zeit Statue best times, once needed (the account's, else the game's starting list).
    time_ranks: Option<store::TimeRanks>,
    /// Their character's used Springs of Myst (`Account::springs`), read when it's chosen.
    springs: Vec<[i32; 2]>,
    /// Their character's story as the server keeps it (milestone 7b), once their account is known.
    story: Option<Story>,
    /// Their account's role, as the other games show it (roles.rs).
    role: roles::Role,
    /// What their game reports for the randomizer API, while a program follows them.
    randomizer: randomizer::Player,
    /// Whose copy of which dungeon staff moved them to (moves.rs).
    visit: Option<(Peer, i32)>,
}

struct Server {
    /// Its messages to Discord.
    hooks: webhook::Hooks,
    /// The owner's Archipelago room, and the question whether it's there (at the start).
    room: Option<archipelago::Room>,
    room_probe: Option<archipelago::Link>,
    slots: slots::Slots,
    bridge: bridge::Bridge,
    /// kAccounts held back (IMOQ_MMO_TEST_ACCOUNT_AFTER, a test aid): (frame due, peer, key).
    held_accounts: Vec<(u64, Peer, Vec<u8>)>,
    /// Trades offered (kTrade), the newest last.
    offers: Vec<Offer>,
    /// Players staff are moving (moves.rs).
    moves: Vec<moves::Move>,
    /// Characters chosen while another device plays them: (frame to look again, peer, slot).
    held_picks: Vec<(u64, Peer, u8)>,
    /// Codes that link a device to an account.
    codes: accounts::Codes,
    /// Those that link a Discord account (links.rs).
    discord_codes: accounts::Codes,
    host: Host,
    tables: Arc<Tables>,
    args: Args,
    store: Store,
    id: [u8; 16],
    conns: BTreeMap<Peer, Conn>,
    fields: BTreeMap<Key, Field>,
    /// Party floors closed while their dungeon still has a floor open: what was used of them
    /// (6d), for when the party comes back to them.
    floors_used: BTreeMap<Key, FloorState>,
    /// Parties as their leaders last told the members (kParty): leader, members.
    parties: BTreeMap<Peer, Vec<Peer>>,
    /// Board posts: id and the message as sent.
    bbs: Vec<(String, Vec<u8>)>,
    /// The event scripts, when the base has them (7a): without, the players' games run their own
    /// story.
    events: Option<Arc<Events>>,
    /// The items the event scripts want, and which events do (`wanted_items`).
    wanted: BTreeMap<i32, Vec<i32>>,
    /// Each player's story as it runs here (7d), by player.
    stories: BTreeMap<Peer, story::Owner>,
    /// Effects of steps that played at once this frame, applied after the owners' passes.
    pending_effects: Vec<(Peer, i32, usize, Vec<imoq_world::story::Effect>)>,
    frame: u64,
    seq: u32,
    seed: u64,
    /// The scripts (7h), when there's a content folder.
    scripts: Option<imoq_script::Host>,
    /// The last number a place was given for the scripts (7h5).
    next_script_place: u32,
    /// Lines typed at the server's console (standard input).
    console: Option<std::sync::mpsc::Receiver<String>>,
    /// Running it (8a): frame times, stops, kicks, metrics, backups.
    ops: admin::Ops,
    /// The lobby listing's id, once the lobby has said it (logged once).
    lobby_id: Option<u32>,

    /// Gap 5: what failed (places, frames, the scripts)
    guard: guard::Guard,
    /// Gap 7: the scripts' NPC looks, offered as a shared-looks peer
    looks: looks::Looks,
    /// Its own updates.
    updates: updates::Updates,
    /// The admin panel, when there is one.
    panel: Option<panel::Panel>,
    randomizer: Option<randomizer::Api>,
    /// Which role each staff command needs, and who is muted (roles.rs).
    permits: roles::Permits,
    muted: roles::Muted,
    /// Whom players blocked, and what was said lately, for reports (safety.rs).
    blocks: safety::Blocks,
    lately: safety::Lately,
}

fn element(elm: &[i32; 16]) -> Element {
    Element {
        battle_ability: BattleAbility { p_atk: elm[0], p_def: elm[1], p_hit: elm[2], p_eva: elm[3], m_atk: elm[4], m_def: elm[5], m_hit: elm[6], m_eva: elm[7] },
        attribute: Attribute { soil: elm[8], water: elm[9], fire: elm[10], wind: elm[11], thunder: elm[12], dark: elm[13] },
        tolerance: Tolerance { spirit: elm[14], body: elm[15] },
    }
}

/// A field place this server runs: an ordinary field (not an event area, not a story's).
/// A field, or a keyword dungeon's floor (not an event area's: their zone is negative).
/// Whether an item is in the game's tables: categories 0-5 weapons, 6-9 head, body, arm, leg;
/// 10-15 items. Within players' games' bounds too (net_valid.cpp PC_NetItemValid: they take
/// nothing past them), which are a row short of the base's tables in categories 0, 3 and 5.
fn item_in_tables(t: &Tables, c: u8, id: u16) -> bool {
    const GAME: [usize; 16] = [82, 77, 97, 75, 74, 76, 69, 68, 67, 68, 24, 72, 34, 3, 22, 291];
    let e = &t.equipment;
    if e.added.weapons.contains_key(&(c as i32, id as i32)) {
        return true; // (a mod's, which the players' games have too: the content fingerprint)
    }
    let n = match c {
        0..=5 => e.weapons[c as usize].len(),
        6 => e.head.len(),
        7 => e.body.len(),
        8 => e.arm.len(),
        9 => e.leg.len(),
        10..=15 => t.items[c as usize - 10].len(),
        _ => 0,
    };
    (id as usize) < n.min(GAME.get(c as usize).copied().unwrap_or(0))
}

/// An item's name in the game's tables.
fn item_name(t: &Tables, c: u8, id: u16) -> Option<&str> {
    let e = &t.equipment;
    let i = id as usize;
    let name = match c {
        0..=5 => &e.weapon(c as i32, id as i32)?.name,
        6 => &e.head.get(i)?.name,
        7 => &e.body.get(i)?.name,
        8 => &e.arm.get(i)?.name,
        9 => &e.leg.get(i)?.name,
        10..=15 => &t.items[c as usize - 10].get(i)?.name,
        _ => return None,
    };
    name.as_deref().filter(|n| !n.is_empty())
}

/// The items with that name (any case).
fn items_called(t: &Tables, name: &str) -> Vec<(u8, u16)> {
    let name = name.trim();
    (0..16u8)
        .flat_map(|c| (0..=u16::MAX).take_while(move |&id| item_in_tables(t, c, id)).map(move |id| (c, id)))
        .chain(t.equipment.added.weapons.keys().map(|&(c, id)| (c as u8, id as u16)))
        .filter(|&(c, id)| item_name(t, c, id).is_some_and(|n| n.trim().eq_ignore_ascii_case(name)))
        .collect()
}

/// A story in a few words, for the log.
fn story_summary(s: &Story) -> String {
    let done = s.completed();
    format!("volume {}, {} events complete{}", s.volume(), done.len(), done.last().map_or(String::new(), |g| format!(", the last {g}")))
}

/// A place this server runs: a keyword field, a keyword dungeon's floor, or a generated event
/// area's field (milestone 7e2; its hand-made maps and dungeons not yet).
fn ownable(p: &Place, world: &imoq_data::world::WorldTables) -> bool {
    // (a generated event field, or 7e2b a hand-made map)
    let event_field = p.area == 1 && p.zone < 0 && (imoq_world::fieldgen::FieldCode::of_event_area(world, -p.zone).is_some() || p.story >= 0 && imoq_world::handmade::map_models(-p.zone, 0).is_some());
    // (7e2c: an event area's dungeon, hand-made or its keywords')
    let event_dungeon = p.area == 2 && p.zone < 0 && p.floor >= 0 && p.story >= 0 && imoq_world::fieldgen::FieldCode::of_event_words(world, -p.zone).is_some();
    // (7f: a boss stage, each story's own)
    let stage = p.area == 1 && p.zone < 0 && p.story >= 0 && imoq_world::boss::stage_archive(-p.zone).is_some();
    event_field || event_dungeon || stage || (p.area == 1 && p.zone >= 0 || p.area == 2 && p.zone > 0 && p.floor >= 0) && p.story == -1
}

/// Whether two floor keys are of one dungeon copy: the party, the field and which of its dungeons.
fn same_dungeon(a: &Key, b: &Key) -> bool {
    a.party == b.party && a.area == b.area && a.zone == b.zone && a.dungeon == b.dungeon
}

impl Server {
    fn load_bbs(&mut self) {
        self.bbs = self.store.posts();
        log(&format!("board: {} posts kept", self.bbs.len()));
    }

    fn send(&mut self, to: Peer, data: &[u8], reliable: bool) {
        self.host.send(to, APP_CHANNEL, data, reliable);
    }

    /// One game frame: what has arrived, then the world.
    fn frame(&mut self) {
        for ev in self.host.poll() {
            self.guarded_event(ev);
        }
        match self.host.take_shared() {
            (_, 0) => {}
            (_, n) => log(&format!("mods: sent to {n} player{} without them", if n == 1 { "" } else { "s" })),
        }
        if let Some(id) = self.host.lobby_id().filter(|&id| self.lobby_id != Some(id)) {
            log(&format!("lobby: listed (session {id})"));
            self.lobby_id = Some(id);
        }
        self.step();
        if !self.held_accounts.is_empty() {
            let now = self.frame as u64;
            let due: Vec<(u64, Peer, Vec<u8>)> = self.held_accounts.iter().filter(|h| h.0 <= now).cloned().collect();
            self.held_accounts.retain(|h| h.0 > now);
            for (_, p, key) in due {
                if self.conns.contains_key(&p) {
                    self.account(p, &key);
                }
            }
        }
        if !self.held_picks.is_empty() {
            self.held_picks_due();
        }
        self.update_views();
        if self.frame % CHANNELS_FRAMES == 0 {
            let peers: Vec<Peer> = self.conns.iter().filter(|(_, c)| c.state.is_some()).map(|(&p, _)| p).collect();
            for p in peers {
                self.send_channels(p, proto::CH_OK);
            }
        }
        self.guarded_scripts_frame();
        self.frame += 1;
    }

    /// The scripts' frame (7h): the console's lines, the timers due, their log.
    fn scripts_frame(&mut self) {
        let lines: Vec<String> = self.console.as_ref().map(|c| c.try_iter().collect()).unwrap_or_default();
        let mut evals = Vec::new();
        for line in lines {
            let line = line.trim().to_string();
            if line.is_empty() {
                continue;
            }
            roles::copy_log(true);
            let known = self.console_line(&line);
            let answer = roles::copy_log(false);
            if known {
                self.staff_did(&roles::By::console(), &line, answer.first());
                continue;
            }
            match (line.as_str(), self.scripts.is_some()) {
                ("reload", true) => evals.push(None),
                (l, true) if l.starts_with("lua ") => evals.push(Some(l[4..].to_string())),
                (l, false) if l == "reload" || l.starts_with("lua ") => log("console: no scripts (no content folder)"),
                (l, _) => log(&format!("console: {l}? (help)")),
            }
        }
        if self.scripts.is_none() {
            return;
        }
        // the places this server runs (7h5): numbered for the scripts as they first see them
        let mut views = Vec::new();
        let mut kills = Vec::new();
        for f in self.fields.values_mut() {
            if f.script_id == 0 {
                self.next_script_place += 1;
                f.script_id = self.next_script_place;
            }
            let p = f.place;
            views.push(imoq_script::PlaceView {
                id: f.script_id,
                place: [p.area as i32, -1, p.zone, p.floor as i32, p.block as i32],
                server: f.server as i32,
                kinds: f.kinds.iter().map(|&(k, _)| k).collect(),
            });
            kills.extend(f.kills.drain(..).map(|(kind, by, at)| (f.script_id, kind, by, at)));
        }
        let fields: Vec<(Peer, Option<u32>)> = self.conns.iter().map(|(&p, c)| (p, c.field.and_then(|k| self.fields.get(&k)).map(|f| f.script_id))).collect();
        let h = self.scripts.as_mut().unwrap();
        h.sync_places(views);
        for (p, id) in fields {
            h.player_field(p, id);
        }
        for (&p, c) in &self.conns {
            if let Some(i) = &c.info {
                h.player_class(p, i.job, i.level);
            }
        }
        for (id, kind, by, at) in kills {
            h.kill(id, kind, by, at);
        }
        // their stories as this server keeps them, readable (never changed) by the scripts (7h6)
        let stories: Vec<(Peer, &imoq_data::story::Story)> = self
            .conns
            .iter()
            .filter_map(|(&p, c)| self.stories.get(&p).map(|o| &o.runner.story).or(c.story.as_ref()).map(|st| (p, st)))
            .collect();
        h.with_stories(&stories, |h| {
            for e in evals {
                match e {
                    Some(code) => h.eval(&code),
                    None => h.reload(),
                }
            }
            h.frame(Instant::now());
        });
        for l in h.take_log() {
            log(&format!("scripts: {l}"));
        }
        let peers: Vec<Peer> = self.conns.keys().copied().collect();
        if let Some(l) = h.take_looks() {
            self.looks.set(l);
            let m = self.looks.offer();
            for &p in &peers {
                self.host.send(p, looks::CHANNEL, &m, true);
            }
        }
        let h = self.scripts.as_mut().unwrap();
        let mut gifts = Vec::new();
        for o in h.take_out() {
            match o {
                imoq_script::Out::All(m) => {
                    for &p in &peers {
                        self.host.send(p, APP_CHANNEL, &m, true);
                    }
                }
                imoq_script::Out::To(p, m) => {
                    self.host.send(p, APP_CHANNEL, &m, true);
                }
                imoq_script::Out::Spawn { place, kind, pos } => {
                    if let Some(f) = self.fields.values_mut().find(|f| f.script_id == place) {
                        match f.spawn_script(kind, pos) {
                            Ok(true) => log(&format!("{}: a script's enemy, kind {kind}, at {:.0},{:.0}", f.name(), pos[0], pos[1])),
                            Ok(false) => {}
                            Err(e) => log(&format!("scripts: spawn_enemy: {e}")),
                        }
                    }
                }
                // a script's gift in a field this server runs: a source for its bag check
                imoq_script::Out::Gift { peer, item, n } => gifts.push((peer, item, n)),
            }
        }
        for (peer, item, n) in gifts {
            self.credit_gift(peer, item, n, "a script's gift");
        }
    }

    /// An item given to a player: in a field this server runs, its bag check is told the source.
    fn credit_gift(&mut self, peer: Peer, item: (u8, u16), n: u8, what: &'static str) {
        if item.0 == 15 {
            self.key_item_gained(peer, item.1, n as i32);
        }
        if let Some(f) = self.conns.get(&peer).and_then(|c| c.field).and_then(|k| self.fields.get_mut(&k)) {
            for _ in 0..n {
                f.credit_for(peer, vec![item], what, field::CREDIT_FRAMES);
            }
        }
    }

    /// What a script's exchange, or a class change's cost, took and gave, once their game has
    /// made it (before its next report of what they carry).
    fn credit_changes(&mut self, peer: Peer, changes: Vec<imoq_script::Change>) {
        for (item, n) in changes {
            if n > 0 {
                self.credit_gift(peer, item, n as u8, "a script's exchange");
            } else if item.0 == 15 {
                self.key_item_gained(peer, item.1, n as i32);
            }
        }
    }

    /// The scripts from the content folder, and the console.
    fn start_scripts(&mut self) {
        let dir = match &self.args.content {
            Some(d) => Some(d.clone()),
            None => {
                let beside = std::env::current_exe().ok().and_then(|e| e.parent().map(|p| p.join("server-content")));
                beside.filter(|d| d.is_dir()).or_else(|| Some(PathBuf::from("server-content")).filter(|d| d.is_dir()))
            }
        };
        match dir {
            Some(d) => match imoq_script::Host::new(&d, "own") {
                Some(mut h) => {
                    let t = self.tables.clone();
                    h.set_item_check(move |c, id| item_in_tables(&t, c, id));
                    let (t, t2) = (self.tables.clone(), self.tables.clone());
                    h.set_item_names(move |name| items_called(&t, name), move |c, id| item_name(&t2, c, id).map(str::to_string));
                    // (players' data in the database, milestone 9; its files if it can't be opened)
                    match self.store.script_data() {
                        Ok(d) => h.set_data_store(Box::new(d)),
                        Err(e) => {
                            log(&format!("scripts: players' data in files: the database's connection failed ({e})"));
                            h.set_data_dir(&self.args.data);
                        }
                    }
                    h.load();
                    self.scripts = Some(h);
                }
                None => log("scripts: the scripts' state couldn't be made"),
            },
            None => log("scripts: no content folder (--content, or server-content beside the server): no scripts run"),
        }
        let (tx, rx) = std::sync::mpsc::channel();
        let stop_with = self.args.hosted;
        std::thread::spawn(move || {
            let mut line = String::new();
            while std::io::stdin().read_line(&mut line).is_ok_and(|n| n > 0) {
                if tx.send(std::mem::take(&mut line)).is_err() {
                    return;
                }
            }
            if stop_with {
                let _ = tx.send("stop\n".into()); // (the game that started this one is gone, however it went)
            }
        });
        self.console = Some(rx);
        self.scripts_frame();
    }

    fn run(&mut self) {
        let tick = Duration::from_nanos(1_000_000_000 / FRAMES_PER_SECOND as u64);
        let mut next = Instant::now();
        loop {
            let start = Instant::now();
            if !self.guarded_frame() {
                break;
            }
            if self.ops.stopping || self.args.frames > 0 && self.frame >= self.args.frames {
                break;
            }
            let took = start.elapsed();
            next += tick;
            let now = Instant::now();
            let mut behind = false;
            if next > now {
                std::thread::sleep(next - now);
            } else if now - next > Duration::from_millis(250) {
                next = now; // (fell behind: don't race to catch up)
                behind = true;
            }
            self.ops.frame_took(took, behind);
        }
        self.shut_down();
        log("stopping");
        self.host.close();
    }

    fn on_event(&mut self, ev: Event) {
        match ev {
            Event::Joined { peer, name, .. } => self.joined(peer, name),
            Event::Left { peer, why } => {
                log(&format!("{} left ({why})", self.conns.get(&peer).map_or("?", |c| c.name.as_str())));
                if let Some(h) = &mut self.scripts {
                    h.player_left(peer);
                }
                self.randomizer_left(peer);
                self.fights_left(peer);
                self.leave_field(peer);
                self.offers.retain(|o| o.to != peer);
                if let Some(o) = self.stories.get_mut(&peer) {
                    let waiting = o.runner.waiting;
                    let back = o.runner.abandon();
                    if let Some((g, e)) = waiting {
                        log(&format!("story: player {peer} left during {g}.{e}: it plays again next time, with {back:?} setting it up"));
                    }
                }
                self.keep_story(peer);
                self.stories.remove(&peer);
                self.slot_left(peer);
                let told = self.conns.remove(&peer).and_then(|c| c.told_discord);
                self.told_left(told);
                self.muted.forget(peer);
                self.safety_left(peer);
                let before: BTreeMap<Peer, Peer> = self.conns.keys().map(|&p| (p, self.leader_of(p))).collect();
                let moved = self.drop_from_parties(peer);
                for p in moved {
                    if let Some(&from) = before.get(&p) {
                        let to = self.leader_of(p);
                        self.carry_dungeon(p, from, to);
                    }
                    self.update_place(p);
                }
            }
            Event::Relayed { peer, to, channel, data } if channel == APP_CHANNEL && !data.is_empty() => self.relayed(peer, to, &data),
            Event::Undelivered { peer, channel: APP_CHANNEL, data } => self.undelivered(peer, &data),
            Event::Message { peer, to, channel, data } if channel == APP_CHANNEL && !data.is_empty() => self.message(peer, to, data),
            Event::Message { peer, channel: looks::CHANNEL, data, .. } | Event::Relayed { peer, channel: looks::CHANNEL, data, .. } if looks::is_offer(&data) => self.looks_offered(peer, data),
            // a player's game asking for an NPC look's bytes (gap 7): sent unreliably, as the
            // engine's (a lost chunk is asked for again)
            Event::Message { peer, to: HOST, channel: looks::CHANNEL, data } => {
                for m in self.looks.answer(&data) {
                    self.host.send(peer, looks::CHANNEL, &m, false);
                }
            }
            _ => {}
        }
    }

    fn joined(&mut self, peer: Peer, name: String) {
        match self.host.websocket_origin(peer) {
            Some(from) => log(&format!("{name} joined as player {peer} (WebSocket, from {from})")),
            None => log(&format!("{name} joined as player {peer}")),
        }
        let player = self.host.player(peer); // (a stand-in until their account is known)
        self.conns.insert(peer, Conn { name, player, stand_in: player, ..Default::default() });
        self.randomizer_joined(peer);
        self.update_view(peer); // (its view at once: the party and the place's peers, none yet)
        let flags = if self.args.keep { proto::SERVER_KEEPS | proto::SERVER_SLOTS } else if self.events.is_some() { proto::SERVER_SHOW } else { 0 }
            | if self.args.keep && self.args.fresh { proto::SERVER_FRESH } else { 0 }
            | if self.events.is_some() { proto::SERVER_STORY } else { 0 };
        let m = proto::server(flags, &self.id);
        self.send(peer, &m, true);
        self.slot_joined(peer);
        // every field's peer is a server too, and says where it runs
        let fields: Vec<(Peer, Place, Key)> = self.fields.iter().filter(|(_, f)| f.party.is_none()).map(|(k, f)| (f.peer, f.place, *k)).collect();
        for (vid, place, key) in fields {
            self.host.send_from(vid, peer, APP_CHANNEL, &proto::server(0, &[0; 16]), true);
            send_serve(&mut self.host, vid, peer, true, &place, &key);
        }
        // the scripts' NPCs (7h2), and on("join") (when the server keeps characters, once their
        // account is known: their data is the account's)
        if let (Some(h), false) = (&mut self.scripts, self.args.keep) {
            h.player_coming(peer); // (named by their game's kInfo: script_name)
        }
        for m in self.scripts.as_ref().map(|h| h.greeting()).unwrap_or_default() {
            self.send(peer, &m, true);
        }
        if !self.looks.is_empty() {
            self.host.send(peer, looks::CHANNEL, &self.looks.offer(), true);
        }
        // the board's newest posts
        let start = self.bbs.len().saturating_sub(BBS_SEND);
        let posts: Vec<Vec<u8>> = self.bbs[start..].iter().map(|(_, m)| m.clone()).collect();
        for m in posts {
            self.send(peer, &m, true);
        }
    }

    fn message(&mut self, peer: Peer, to: Peer, data: Vec<u8>) {
        // a dungeon's kinds name which of the field's dungeons it is: a player in the other's
        // copy moves (their game takes the new copy's peer as the owner and sends them again)
        if data[0] == proto::K_FIELD_KINDS {
            if let (Some(k), Some(c)) = (proto::parse_field_kinds(&data), self.conns.get_mut(&peer)) {
                if let Some(d) = k.dungeon.filter(|&d| d != c.dungeon && d < 3) {
                    log(&format!("{} is in dungeon {d} of field {}", c.name, k.zone));
                    c.dungeon = d;
                    self.update_place(peer);
                    return;
                }
            }
        }
        // to one of the fields
        if let Some(key) = self.fields.iter().find(|(_, f)| f.peer == to).map(|(k, _)| *k) {
            let place = key.place();
            let party = if data[0] == proto::K_LOOT { self.party_in(peer) } else { Vec::new() }; // (who rolls with them)
            let f = self.fields.get_mut(&key).unwrap();
            let outs = match data[0] {
                proto::K_AFFECT => Affect::parse(&data).map(|a| f.take_affect(peer, &a)).unwrap_or_default(),
                proto::K_SP_DELTA => proto::parse_sp_delta(&data).map(|(n, k, sk)| f.take_sp_delta(peer, n, k, sk)).unwrap_or_default(),
                proto::K_HP_DELTA => proto::parse_hp_delta(&data).map(|(n, k)| f.take_hp_delta(peer, n, k)).unwrap_or_default(),
                proto::K_LOOT => match proto::parse_loot(&data) {
                    Some(proto::Loot::Time { frames, pos, items }) => {
                        let c = self.conns.get_mut(&peer).unwrap();
                        let since = c.left_town.map(|t| self.frame.saturating_sub(t));
                        let ranks = c.time_ranks.get_or_insert_with(|| {
                            let kept = c.key.as_ref().and_then(|k| self.store.load(k)).and_then(|a| a.time_ranks);
                            kept.unwrap_or_else(|| store::TimeRanks::new(&self.tables.world.time_ranks))
                        });
                        let before = ranks.clone();
                        let outs = f.use_time_statue(peer, pos, frames, &items, ranks, &c.name, since);
                        if *ranks != before && self.args.keep {
                            if let Some(key) = c.key.clone() {
                                let mut account = self.store.load(&key).unwrap_or(store::Account { key: key.clone(), ..Default::default() });
                                account.time_ranks = Some(ranks.clone());
                                if self.store.save(&account).is_err() {
                                    log(&format!("characters: {}'s Zeit Statue times couldn't be written", c.name));
                                }
                            }
                        }
                        outs
                    }
                    Some(l @ proto::Loot::Spring { .. }) => {
                        // A spring the character used on an earlier visit gives nothing: the server's
                        // own record of it, as the game's save keeps one (`SetFountain`, `CheckFountain`).
                        let c = self.conns.get_mut(&peer).unwrap();
                        let spring = [key.zone, c.state.map_or(0, |s| s.server as i32)];
                        if c.springs.contains(&spring) {
                            f.spring_spent.insert(peer);
                        }
                        else {
                            f.spring_spent.remove(&peer);
                        }
                        let outs = f.take_loot(peer, &party, l);
                        if f.spring_gave(peer) && store::add_spring(&mut c.springs, spring) && self.args.keep {
                            if let Some(k) = c.key.clone() {
                                let mut account = self.store.load(&k).unwrap_or(store::Account { key: k.clone(), ..Default::default() });
                                account.springs = c.springs.clone();
                                if self.store.save(&account).is_err() {
                                    log(&format!("characters: {}'s used springs couldn't be written", c.name));
                                }
                            }
                        }
                        outs
                    }
                    Some(l) => f.take_loot(peer, &party, l),
                    None => Vec::new(),
                },
                proto::K_COND_UP => proto::parse_cond_up(&data).map(|(c, n)| f.take_cond_up(peer, c, &n)).unwrap_or_default(),
                proto::K_AI => proto::parse_ai(&data).map(|m| f.take_ai(peer, &m)).unwrap_or_default(),
                proto::K_INVENTORY => proto::parse_inventory(&data).map(|l| f.take_inventory(peer, &l)).unwrap_or_default(),
                proto::K_FIELD_KINDS => match proto::parse_field_kinds(&data) {
                    Some(k) if f.is_floor() && k.zone == place.zone && k.floor == place.floor => f.take_floor_kinds(peer, &k.kinds, k.volume, k.dungeon),
                    Some(k) if !f.is_floor() && k.zone == place.zone && k.floor == place.floor && k.block == place.block => {
                        if f.zone.wrap == [0.0; 2] && f.map.is_none() {
                            f.zone.wrap = k.size;
                        }
                        f.take_kinds(peer, &k.kinds, imoq_world::layout::Story { crisis: k.crisis, hacked: k.hacked, numbered: false })
                    }
                    _ => Vec::new(),
                },
                _ => Vec::new(),
            };
            self.deliver(outs);
            return;
        }
        if to != HOST && to != BROADCAST {
            return;
        }
        match data[0] {
            proto::K_INFO => {
                if let (Some(mut info), true) = (Info::parse(&data), self.conns.contains_key(&peer)) {
                    info.name = proto::untagged(&info.name);
                    let shown = self.shown_name(peer, &info.name);
                    let c = self.conns.get_mut(&peer).unwrap();
                    c.wanted_name = info.name.clone();
                    info.name = shown;
                    if c.info.as_ref() != Some(&info) {
                        log(&format!("player {peer} is {} (level {}, class {})", info.name, info.level, info.job));
                    }
                    let changed = c.info.as_ref() != Some(&info);
                    c.info_msg = Some(data.clone());
                    c.info = Some(info);
                    if changed {
                        self.send_info(peer);
                    }
                    self.script_name(peer);
                    // a new record: their stats in the field change with it
                    if self.conns[&peer].field.is_some() {
                        self.leave_field(peer);
                        self.update_place(peer);
                    }
                }
            }
            proto::K_STATE => {
                if let (Some(s), Some(c)) = (State::parse(&data), self.conns.get_mut(&peer)) {
                    if let Some(old) = c.state.filter(|old| (s.time_ms.wrapping_sub(old.time_ms) as i32) <= 0) {
                        // (an older one, arriving late)
                        c.stale_states += 1;
                        if c.stale_states <= 20 || c.stale_states % 500 == 0 {
                            log(&format!("player {peer}'s state dropped: older than the last ({} ms, was {} ms; {} so far)", s.time_ms, old.time_ms, c.stale_states));
                        }
                        return;
                    }
                    c.heard = self.frame;
                    if c.state.map_or(true, |old| old.area == 0) && s.area != 0 {
                        c.left_town = Some(self.frame); // (mother.cpp: gameCnt[2] from a town)
                    }
                    let entered_town = s.area == 0 && c.state.map_or(true, |old| old.area != 0 || old.town != s.town);
                    let left_town = s.area != 0 && c.channel != 0;
                    c.state = Some(s);
                    if left_town {
                        c.channel = 0;
                    }
                    let mut arrived = None;
                    if entered_town {
                        let c = &self.conns[&peer];
                        let want = if c.want_town.is_none_or(|t| t == s.town) { c.want_channel } else { 0 };
                        let (ch, why) = self.move_channel(peer, s.town).map_or_else(|| self.pick_channel(peer, s.town, want), |ch| (ch, proto::CH_OK));
                        self.conns.get_mut(&peer).unwrap().channel = ch;
                        arrived = Some(why);
                    }
                    if let Some(h) = &mut self.scripts {
                        let place = [s.area as i32, s.town as i32, s.zone, s.floor as i32, s.block as i32];
                        h.player_at(peer, place, s.server as i32, s.pos);
                    }
                    self.update_place(peer);
                    // (after the place's views: the newcomers' SYS_JOINs go first)
                    if let Some(why) = arrived {
                        self.update_view(peer);
                        // (those in another channel who had them in view from afar lose them now)
                        let me = &self.conns[&peer];
                        let ghosts: Vec<Peer> = self.conns.iter().filter(|(&o, oc)| o != peer && Self::other_channel(me, oc) && self.host.local_id(o, peer).is_some()).map(|(&o, _)| o).collect();
                        for o in ghosts {
                            self.update_view(o);
                        }
                        self.send_channels(peer, why);
                    } else if left_town {
                        self.send_channels(peer, proto::CH_OK);
                    }
                    self.check_move(peer);
                }
            }
            proto::K_CHAT => match proto::chat_text(&data).filter(|t| t.starts_with('/')) {
                Some(line) => self.chat_command(peer, &line),
                None if self.muted.stops(peer, true) => {}
                None => self.said(peer, &data),
            },
            proto::K_TELL_TO | proto::K_MAIL_TO if self.muted.stops(peer, true) => {}
            proto::K_BBS if self.muted.stops(peer, false) => {}
            proto::K_CHANNELS if to == HOST && data.len() == 2 => self.want_channel(peer, data[1]),
            // the gate: another town's channels listed, or a wish for the town about to be entered
            proto::K_CHANNELS if to == HOST && data.len() == 3 && data[1] == 0xFF => self.list_channels(peer, data[2] as i8),
            proto::K_CHANNELS if to == HOST && data.len() == 3 => {
                if let Some(c) = self.conns.get_mut(&peer) {
                    c.want_channel = data[1];
                    c.want_town = Some(data[2] as i8);
                }
                self.send_channels(peer, proto::CH_KEPT);
            }
            proto::K_TELL_TO if to == HOST => self.tell_to(peer, &data),
            proto::K_MAIL_TO if to == HOST => self.mail_to(peer, &data),
            proto::K_BBS => {
                if let Some(id) = proto::bbs_id(&data) {
                    if !self.bbs.iter().any(|(i, _)| *i == id) {
                        if self.store.add_post(&id, &data, BBS_KEEP).is_err() {
                            log("board: a post couldn't be kept");
                        }
                        self.bbs.push((id, data.clone()));
                        self.heard_post(peer, &data);
                        if self.bbs.len() > BBS_KEEP {
                            self.bbs.remove(0);
                        }
                        {
                            // a post to the server (a newcomer's catch-up, or a server-run session's every
                            // post): everyone else; a broadcast: those who don't see the poster
                            let others: Vec<Peer> = self.conns.keys().copied().filter(|&p| p != peer && (to == HOST || self.host.local_id(p, peer).is_none()) && !self.blocks.stops(peer, p)).collect();
                            for o in others {
                                self.send(o, &data, true);
                            }
                        }
                    }
                }
            }
            proto::K_STORY_FACTS => {
                if let Some(o) = self.stories.get_mut(&peer) {
                    if proto::parse_story_facts(&data, &mut o.facts) == Some(proto::FACTS_CORE) {
                        o.core_came();
                        if o.facts.unlisted {
                            o.banned = None; // (what their game says counts from here)
                        }
                        self.target_list(peer);
                    }
                }
            }
            proto::K_STORY_DONE => {
                if let (Some((grp, ev, played)), Some(o), Some(events)) = (proto::parse_story_done(&data), self.stories.get_mut(&peer), self.events.clone()) {
                    let ctx = imoq_world::story::Ctx { world: &self.tables.world, parody: o.facts.parody };
                    let theirs = o.take_sent(grp, ev);
                    let unbanned = o.banned == Some((grp, ev));
                    if unbanned {
                        o.banned = None;
                    }
                    let step = events.scripts.get(&(grp as usize)).and_then(|s| s.steps.get(ev));
                    let clears = o.runner.story.clears();
                    if let Some(effects) = o.runner.done(&ctx, &events, grp, ev, played) {
                        log(&format!("story: player {peer} {} {grp}.{ev}", if played { "played" } else { "couldn't play (flags only)" }));
                        if o.runner.story.clears() != clears {
                            log(&format!("story: player {peer} cleared Vol. {}", clears + 1));
                        }
                        let finished = (o.runner.story.clears() != clears).then_some(clears + 1);
                        self.apply_effects(peer, grp, ev, &effects);
                        self.keep_story(peer);
                        if let Some(v) = finished {
                            self.told_volume(peer, v);
                        }
                    } else if theirs {
                        // a member sharing the leader's story (or who did as it was sent): the step goes into theirs as played
                        let had = o.runner.story.event_bit(grp, imoq_world::story::step_bit(ev));
                        if let Some(step) = step.filter(|_| !had) {
                            let level = if played { imoq_world::story::Level::Play } else { imoq_world::story::Level::CatchUp };
                            let held = o.runner.held.clone();
                            let effects = imoq_world::story::execute_held(&mut o.runner.story, &ctx, grp, ev, &step.actions, level, &held);
                            log(&format!("story: player {peer} played their leader's {grp}.{ev}: theirs too"));
                            for e in effects {
                                match e {
                                    imoq_world::story::Effect::Found(l) => self.slot_found(peer, l, &format!("event {grp}.{ev}")),
                                    imoq_world::story::Effect::Goal => self.slot_goal(peer),
                                    _ => {}
                                }
                            }
                            self.keep_story(peer);
                        }
                    }
                    if unbanned {
                        self.target_list(peer);
                    }
                }
            }
            proto::K_RANDOMIZER => self.randomizer_told(peer, &data),
            proto::K_ROOM => self.slot_message(peer, &data),
            proto::K_STORY_INPUT => {
                if let (Some((kind, a, b, v)), Some(o)) = (proto::parse_story_input(&data), self.stories.get_mut(&peer)) {
                    if kind == proto::INPUT_BORROW {
                        if o.borrows(v != 0) {
                            log(&format!("story: player {peer} {}", if v != 0 { "plays their party's leader's story: their own waits" } else { "has their own story back" }));
                        }
                        return;
                    }
                    if o.runner.quiet {
                        return; // (what they read is the leader's)
                    }
                    match story::apply_input(&mut o.runner.story, kind, a, b, v) {
                        Some(what) => {
                            log(&format!("story: player {peer} {what}"));
                            self.keep_story(peer);
                        }
                        None => log(&format!("story: player {peer}'s change {kind} {a}.{b} = {v} refused (not in their story)")),
                    }
                }
            }
            proto::K_OPERATE => {
                if let (Some(op), Some(o)) = (proto::parse_operate(&data), self.stories.get_mut(&peer)) {
                    if o.operates.len() < 16 {
                        o.operates.push_back(op);
                    }
                }
            }
            proto::K_MEMBER if data.len() == 2 + 6 && data[1] == proto::NOTE_ANSWER => {
                // the story owner's answer to a question: to the others following them
                let to: Vec<Peer> = self.followers(peer).into_iter().filter(|&p| p != peer).collect();
                for p in to {
                    self.send(p, &data, true);
                }
            }
            proto::K_ACCOUNT if data.len() == 17 && self.args.keep => {
                // (a test aid: others hear of the player under a stand-in id first)
                match std::env::var("IMOQ_MMO_TEST_ACCOUNT_AFTER").ok().and_then(|v| v.parse::<u64>().ok()) {
                    Some(n) if self.conns.get(&peer).is_some_and(|c| c.account.is_none()) => {
                        if !self.held_accounts.iter().any(|h| h.1 == peer) {
                            self.held_accounts.push((self.frame as u64 + n, peer, data[1..17].to_vec()));
                        }
                    }
                    _ => self.account(peer, &data[1..17]),
                }
            }
            proto::K_SLOT_DO if data.len() >= 3 && data.len() <= 80 && self.args.keep => {
                let text = String::from_utf8_lossy(&data[3..]).into_owned();
                self.slot_do(peer, data[1], data[2], &text);
            }
            // the scripts' (7h3-7h4)
            proto::K_TALK if data.len() == 3 => {
                if let Some(h) = &mut self.scripts {
                    h.talk(peer, u16::from_le_bytes([data[1], data[2]]));
                }
            }
            proto::K_DIALOG_ANSWER if data.len() == 4 => {
                if let Some(h) = &mut self.scripts {
                    h.answer(peer, u16::from_le_bytes([data[1], data[2]]), data[3]);
                }
            }
            proto::K_CLASS if data.len() == 5 => {
                if let Some(h) = &mut self.scripts {
                    let changes = h.class_answer(peer, u16::from_le_bytes([data[1], data[2]]), data[3], data[4]);
                    self.credit_changes(peer, changes);
                }
            }
            proto::K_EXCHANGE if data.len() == 5 => {
                if let Some(h) = &mut self.scripts {
                    let changes = h.exchange_answer(peer, u16::from_le_bytes([data[1], data[2]]), data[3], data[4]);
                    self.credit_changes(peer, changes);
                }
            }
            proto::K_INVENTORY => {
                if let (Some(h), Some(l)) = (&mut self.scripts, proto::parse_inventory(&data)) {
                    h.inventory(peer, &l);
                }
            }
            proto::K_CHARACTER_UP if data.len() >= 4 => self.character_up(peer, &data),
            _ => {}
        }
    }

    /// Whether two players are in different copies of the same town (then never in each
    /// other's view: they'd stand on each other's ground).
    fn other_channel(a: &Conn, b: &Conn) -> bool {
        matches!((a.state, b.state), (Some(x), Some(y)) if x.area == 0 && y.area == 0 && x.town == y.town && a.channel != b.channel)
    }

    /// How many are in each channel of a town (index 0: channel 1).
    fn channel_counts(&self, town: i8) -> Vec<usize> {
        let mut n: Vec<usize> = Vec::new();
        for c in self.conns.values() {
            if c.channel > 0 && c.state.is_some_and(|s| s.area == 0 && s.town == town) {
                let k = c.channel as usize;
                if n.len() < k {
                    n.resize(k, 0);
                }
                n[k - 1] += 1;
            }
        }
        n
    }

    /// The channel a player entering `town` goes to: a party member's there; else the one they
    /// asked for, if it has room (or is the next new one); else the first with room; else a new one.
    /// Also why, for kChannels: CH_PARTY when the party decided it, CH_FULL when the one asked
    /// for had no room.
    fn pick_channel(&self, peer: Peer, town: i8, want: u8) -> (u8, u8) {
        if let Some(ch) = self.party_in(peer).iter().filter_map(|p| self.conns.get(p)).find(|o| o.channel > 0 && o.state.is_some_and(|s| s.area == 0 && s.town == town)).map(|o| o.channel) {
            return (ch, if want > 0 && want != ch { proto::CH_PARTY } else { proto::CH_OK });
        }
        let counts = self.channel_counts(town);
        let room = |k: usize| counts.get(k - 1).map_or(true, |&n| n < self.args.channel_size);
        if want > 0 && (want as usize) <= counts.len() + 1 && room(want as usize) {
            return (want, proto::CH_OK);
        }
        let k = (1..=counts.len() + 1).find(|&k| room(k)).unwrap_or(counts.len() + 1);
        (k.min(255) as u8, if want > 0 { proto::CH_FULL } else { proto::CH_OK })
    }

    /// The others in a player's party (the leader too), if any.
    fn party_in(&self, peer: Peer) -> Vec<Peer> {
        let leader = self.leader_of(peer);
        self.parties.get(&leader).cloned().unwrap_or_default().into_iter().chain([leader]).filter(|&p| p != peer).collect::<std::collections::BTreeSet<Peer>>().into_iter().collect()
    }

    /// kChannels (52) to a player: their town's channels and the server's total, and why.
    fn send_channels(&mut self, peer: Peer, why: u8) {
        let Some(c) = self.conns.get(&peer) else { return };
        let town = match c.state {
            Some(s) if s.area == 0 && c.channel > 0 => Some(s.town),
            _ => None,
        };
        let counts = town.map(|t| self.channel_counts(t)).unwrap_or_default();
        let m = proto::channels(town.unwrap_or(-1), if town.is_some() { c.channel } else { 0 }, &counts, self.conns.len(), self.args.channel_size, why);
        self.send(peer, &m, true);
    }

    /// kChannels for another town (the gate's list): its channels, channel 0, why CH_LISTING.
    fn list_channels(&mut self, peer: Peer, town: i8) {
        let counts = self.channel_counts(town);
        let m = proto::channels(town, 0, &counts, self.conns.len(), self.args.channel_size, proto::CH_LISTING);
        self.send(peer, &m, true);
    }

    /// kChannels from a player: a channel of their town wanted (0 any; one past the last: a new
    /// one), kept as their wish for the next town too. In a town: a player alone moves when it
    /// has room; a party's leader moves the party (those in this town) when it has room for all;
    /// a member's own request is refused (the party keeps together).
    fn want_channel(&mut self, peer: Peer, want: u8) {
        let Some(c) = self.conns.get_mut(&peer) else { return };
        c.want_channel = want;
        c.want_town = None;
        let (Some(s), true) = (c.state, c.channel > 0) else { return self.send_channels(peer, proto::CH_KEPT) };
        let (old, town) = (c.channel, s.town);
        let party = self.party_in(peer);
        let leader = self.leader_of(peer);
        if !party.is_empty() && leader != peer {
            return self.send_channels(peer, proto::CH_PARTY);
        }
        // who moves: the player and their party members in this town and channel
        let movers: Vec<Peer> = std::iter::once(peer)
            .chain(party.into_iter().filter(|p| self.conns.get(p).is_some_and(|o| o.channel == old && o.state.is_some_and(|x| x.area == 0 && x.town == town))))
            .collect();
        let counts = self.channel_counts(town);
        let target = if want == 0 { (1..=counts.len() + 1).find(|&k| k != old as usize && counts.get(k - 1).map_or(true, |&n| n + movers.len() <= self.args.channel_size)).unwrap_or(counts.len() + 1) } else { want as usize };
        let fits = target != old as usize && target <= counts.len() + 1 && target <= 255 && counts.get(target - 1).map_or(true, |&n| n + movers.len() <= self.args.channel_size);
        if !fits {
            return self.send_channels(peer, if target == old as usize { proto::CH_OK } else { proto::CH_FULL });
        }
        log(&format!("player {peer} moves to channel {target} of town {town}{}", if movers.len() > 1 { format!(" with their party ({})", movers.len()) } else { String::new() }));
        self.to_channel(town, &movers, target as u8);
    }

    /// Players of a town, to another of its channels.
    fn to_channel(&mut self, town: i8, movers: &[Peer], target: u8) {
        for &p in movers {
            self.conns.get_mut(&p).unwrap().channel = target;
        }
        // everyone in the town: the old channel loses them and the new one gains them now
        let here: Vec<Peer> = self.conns.iter().filter(|(_, o)| o.state.is_some_and(|x| x.area == 0 && x.town == town)).map(|(&p, _)| p).collect();
        for p in here {
            self.update_view(p);
        }
        // (after the views: the newcomers' SYS_JOINs go first)
        for &p in movers {
            self.send_channels(p, proto::CH_OK);
        }
    }

    /// The name a player goes by here for a character named `wanted` (unique on the server):
    /// with an account, the name it holds in the store (the first account keeps a name, later
    /// ones get `#2`, ...); without one, unique among those here.
    fn shown_name(&self, peer: Peer, wanted: &str) -> String {
        let key = self.conns.get(&peer).and_then(|c| c.key.clone());
        if let Some(name) = key.and_then(|k| self.store.claim_name(&k, wanted)) {
            return name;
        }
        let taken = |n: &str| self.conns.iter().any(|(&p, o)| p != peer && o.info.as_ref().is_some_and(|i| i.name.eq_ignore_ascii_case(n)));
        (1..).map(|n| proto::tagged_name(wanted, n)).find(|n| !taken(n)).unwrap()
    }

    /// The scripts' name for a player: their character's, as the others see it (on("join") at the first).
    fn script_name(&mut self, peer: Peer) {
        if let (Some(h), Some(i)) = (&mut self.scripts, self.conns.get(&peer).and_then(|c| c.info.as_ref())) {
            h.player_named(peer, &i.name);
        }
    }

    /// What a game hears first of a player who comes into its view: their latest kInfo, and the
    /// looks they share.
    fn set_intro(&mut self, peer: Peer) {
        let Some(c) = self.conns.get(&peer) else { return };
        let info = c.info.as_ref().zip(c.info_msg.as_ref()).map(|(i, raw)| (APP_CHANNEL, proto::info_named(raw, &i.name)));
        let offer = c.looks_offer.as_ref().map(|d| (looks::CHANNEL, d.clone()));
        let role = (c.role > roles::Role::Player).then(|| (APP_CHANNEL, vec![proto::K_STAFF, c.role.wire()]));
        let msgs = info.into_iter().chain(role).chain(offer).map(|(channel, data)| imoq_net::Intro { channel, data, ids: Vec::new() }).collect();
        self.host.set_intro(peer, msgs);
    }

    /// A player's game offered its looks (to us, to one player, or to all: the same offer).
    fn looks_offered(&mut self, peer: Peer, data: Vec<u8>) {
        let Some(c) = self.conns.get_mut(&peer) else { return };
        if c.looks_offer.as_ref() != Some(&data) {
            c.looks_offer = Some(data);
            self.set_intro(peer);
        }
    }

    /// Sends a player's kInfo, with the name they go by here, to those who see them (and keeps
    /// it for those who come to); tells them once if it isn't their character's own name.
    fn send_info(&mut self, peer: Peer) {
        let Some(c) = self.conns.get_mut(&peer) else { return };
        let (Some(info), Some(raw)) = (&c.info, &c.info_msg) else { return };
        let m = proto::info_named(raw, &info.name);
        let note = (info.name != c.wanted_name && c.told_name.as_deref() != Some(info.name.as_str())).then(|| info.name.clone());
        if let Some(n) = &note {
            c.told_name = Some(n.clone());
        }
        let wanted = c.wanted_name.clone();
        let named = (c.named.as_deref() != Some(info.name.as_str())).then(|| info.name.clone());
        if let Some(n) = &named {
            c.named = Some(n.clone());
        }
        if let Some(n) = named {
            let mut m = vec![proto::K_NAMED, n.len() as u8];
            m.extend_from_slice(n.as_bytes());
            self.send(peer, &m, true);
        }
        self.set_intro(peer);
        self.host.send_from(peer, BROADCAST, APP_CHANNEL, &m, true);
        if let Some(n) = note {
            log(&format!("player {peer}: {wanted} is taken here: shown as {n}"));
            // (short: a game's chat line holds 70 characters)
            let text = format!("Name taken here: others see you as {n}.");
            self.send(peer, &proto::said(proto::K_SAID, 0, "The World", &text), true);
        }
    }

    /// The character chosen (the key of its slot): theirs from now on, sent to their game.
    fn character(&mut self, peer: Peer, key: &str) {
        let key = key.to_string();
        self.offers.retain(|o| o.from_key != key); // (back since: they play the character as it was kept)
        let mut account = self.store.load(&key);
        let story = account.as_mut().and_then(|a| self.kept_story(a));
        let springs = account.as_ref().map(|a| a.springs.clone()).unwrap_or_default();
        let Some(c) = self.conns.get_mut(&peer) else { return };
        c.springs = springs;
        if let (Some(h), None) = (&mut self.scripts, &c.key) {
            h.player_coming(peer);
            h.player_account(peer, &key);
        }
        c.key = Some(key.clone());
        c.story = story.clone();
        // the name: the account's claim from now on
        if let Some(wanted) = c.info.as_ref().map(|_| c.wanted_name.clone()) {
            let shown = self.shown_name(peer, &wanted);
            let c = self.conns.get_mut(&peer).unwrap();
            if c.info.as_ref().is_some_and(|i| i.name != shown) {
                c.info.as_mut().unwrap().name = shown;
                self.send_info(peer);
            }
            self.script_name(peer);
        }
        let Some(c) = self.conns.get_mut(&peer) else { return };
        if let Some(id) = self.store.player_id(&key) {
            c.player = id;
            self.host.set_player(peer, id);
        }
        for m in self.store.take_mail(&key) {
            self.host.send(peer, APP_CHANNEL, &m, true);
        }
        if let (Some(s), true) = (story.clone(), self.events.is_some()) {
            self.stories.insert(peer, story::Owner::new(s));
            self.send(peer, &[proto::K_STORY_ON, 1], true);
        }
        self.greet_staff(peer);
        let Some(c) = self.conns.get_mut(&peer) else { return };
        let name = c.name.clone();
        match account.and_then(|a| unhex(&a.save)).filter(|s| !s.is_empty()) {
            Some(mut save) => {
                // the story in it is the server's (7d3): what the game uploaded last may be behind
                if let Some(s) = &story {
                    match s.write_into(&save) {
                        Ok(f) => save = f,
                        Err(e) => log(&format!("characters: {name}'s story couldn't be written into the save: {e}")),
                    }
                }
                log(&format!("characters: sending {name} the character kept here"));
                for m in proto::character_parts(&save) {
                    self.send(peer, &m, true);
                }
            }
            None => {
                log(&format!("characters: none kept for {name} yet (theirs comes when they enter The World)"));
                self.send(peer, &proto::character_reply(proto::CHAR_NEW, ""), true);
            }
        }
    }

    fn character_up(&mut self, peer: Peer, d: &[u8]) {
        let Some(c) = self.conns.get_mut(&peer) else { return };
        let key = c.key.clone();
        if key.is_none() && self.args.keep {
            return;
        }
        let (what, part, parts) = (d[1], d[2], d[3]);
        let u = &mut c.upload;
        if part == 0 {
            *u = Upload { what, next: 0, parts, data: Vec::new(), on: true };
        }
        if !u.on || what != u.what || part != u.next || parts != u.parts || u.data.len() + d.len() - 4 > proto::CHAR_FILE_MAX {
            u.on = false; // (out of order or too long: dropped; their game sees no reply)
            return;
        }
        u.data.extend_from_slice(&d[4..]);
        u.next += 1;
        if u.next < u.parts {
            return;
        }
        u.on = false;
        let file = std::mem::take(&mut u.data);
        let name = c.name.clone();
        let Some(key) = key.filter(|_| self.args.keep) else { return self.save_shown(peer, what, &file) };
        let mut account = self.store.load(&key).unwrap_or(Account { key: key.clone(), ..Default::default() });
        let had = !account.save.is_empty();
        // (gap 4) judged as the engine server's PC_CharacterCheck: the game's ranges, and the same
        // character as the one kept
        let before = had.then(|| unhex(&account.save)).flatten();
        let judged = saves::check(&self.tables.equipment.added, &file, before.as_deref());
        let why = if !(proto::CHAR_FILE_MIN..=proto::CHAR_FILE_MAX).contains(&file.len()) {
            Some("the save isn't whole")
        } else if what == proto::UP_FIRST && had {
            Some("this server already keeps a character of yours")
        } else if what == proto::UP_SAVE && !had {
            Some("this server keeps no character of yours to save")
        } else if let Err(w) = &judged {
            Some(w.as_str())
        } else {
            match Story::from_file(&file) {
                Err(e) => {
                    log(&format!("characters: {name}'s save: {e}"));
                    Some("the save's story doesn't read")
                }
                Ok(theirs) if what == proto::UP_FIRST && self.args.fresh && !saves::fresh(&file, &theirs) => {
                    Some("new characters start fresh here: choose New Game at the title, then join again")
                }
                Ok(theirs) => {
                    account.save = hex(&file);
                    // (the story running here first: it may be ahead of the account's)
                    let events = self.events.clone();
                    let kept = match self.stories.get_mut(&peer) {
                        _ if what == proto::UP_FIRST => None,
                        // what their own game changes in it: key items, protects broken...
                        Some(o) => {
                            o.take_players(&theirs, events.as_deref());
                            Some(o.runner.story.clone())
                        }
                        None => self.kept_story(&mut account).map(|mut kept| {
                            kept.take_players(&theirs);
                            kept
                        }),
                    };
                    let story = match kept {
                        Some(kept) => {
                            account.story = hex(&kept.capture());
                            if kept != theirs && what != proto::UP_AUTO {
                                log(&format!("characters: {name}'s save has a story of its own ({}): the server keeps its own ({})", story_summary(&theirs), story_summary(&kept)));
                            }
                            kept
                        }
                        None => {
                            log(&format!("characters: {name}'s story is now the server's: {}", story_summary(&theirs)));
                            account.story = hex(&theirs.capture());
                            theirs
                        }
                    };
                    account.own_taken = true;
                    if self.events.is_some() && !self.stories.contains_key(&peer) {
                        self.stories.insert(peer, story::Owner::new(story.clone()));
                        self.send(peer, &[proto::K_STORY_ON, 1], true);
                    }
                    if let Some(c) = self.conns.get_mut(&peer) {
                        c.story = Some(story);
                    }
                    let failed = self.store.save(&account).is_err();
                    if what == proto::UP_FIRST && !failed {
                        self.store.claim_own_name(&key); // (the console finds it by name from now on)
                    }
                    failed.then_some("the server couldn't write it")
                }
            }
        };
        match why {
            Some(why) => {
                log(&format!("characters: {name}'s save refused: {why}"));
                self.send(peer, &proto::character_reply(proto::CHAR_REFUSED, why), true);
            }
            None => {
                if what != proto::UP_AUTO {
                    log(&format!("characters: {name}'s {} kept", if what == proto::UP_FIRST { "character (first time here)" } else { "save" }));
                }
                self.send(peer, &proto::character_reply(proto::CHAR_SAVED, ""), true);
            }
        }
    }

    /// `--no-keep`: a player's own save, shown as they enter The World (`UP_SHOW`) and as what they
    /// have changes (`UP_AUTO`). Their story runs here from it, in memory: the save stays theirs,
    /// and their game writes what the story does into it as it plays it.
    fn save_shown(&mut self, peer: Peer, what: u8, file: &[u8]) {
        if self.events.is_none() {
            return;
        }
        let name = self.conns.get(&peer).map_or(String::new(), |c| c.name.clone());
        let theirs = if (proto::CHAR_FILE_MIN..=proto::CHAR_FILE_MAX).contains(&file.len()) { Story::from_file(file).map_err(|e| e.to_string()) } else { Err("it isn't whole".into()) };
        let story = match theirs {
            Ok(t) if what == proto::UP_SHOW => {
                // (the story running here already, when nothing in it differs: what it waits for goes on)
                if self.stories.get(&peer).is_none_or(|o| o.runner.story != t) {
                    log(&format!("story: {name}'s own save: {}", story_summary(&t)));
                    self.stories.insert(peer, story::Owner::new(t.clone()));
                }
                t
            }
            Ok(t) => {
                let Some(o) = self.stories.get_mut(&peer) else { return };
                o.take_players(&t, self.events.as_deref());
                o.runner.story.clone()
            }
            Err(e) => {
                log(&format!("story: {name}'s own save doesn't read ({e}): their game runs their story"));
                if what == proto::UP_SHOW {
                    self.stories.remove(&peer);
                    self.send(peer, &[proto::K_STORY_ON, 0], true);
                }
                return;
            }
        };
        if let Some(c) = self.conns.get_mut(&peer) {
            c.story = Some(story);
        }
        if what == proto::UP_SHOW {
            self.send(peer, &[proto::K_STORY_ON, 1], true);
        }
    }

    /// The story an account's character has here: the kept one, or, for a character kept before
    /// milestone 7b, its save's (then kept from now on).
    fn kept_story(&self, account: &mut Account) -> Option<Story> {
        if let Some(mut s) = unhex(&account.story).and_then(|b| Story::from_capture(&b).ok()) {
            if !account.own_taken {
                // kept before saves gave the player's own things to it: from the last save, once. A
                // key item an event gave since that save isn't in it: the higher count of those.
                account.own_taken = true;
                if let Some(theirs) = unhex(&account.save).and_then(|f| Story::from_file(&f).ok()) {
                    let was = s.clone();
                    if s.take_players(&theirs) {
                        let found = |id: i32| (0..=11).contains(&id) || (26..=41).contains(&id) || (273..=280).contains(&id);
                        (0..320).filter(|&id| !found(id) && s.key_item(id) < was.key_item(id)).collect::<Vec<_>>().into_iter().for_each(|id| s.set_key_item(id, was.key_item(id)));
                        let back: Vec<String> = (0..320).filter(|&id| s.key_item(id) != was.key_item(id)).map(|id| format!("{id}: {} -> {}", was.key_item(id), s.key_item(id))).collect();
                        log(&format!("characters: account {}..'s own things put back from its last save (key items {})", &account.key[..8.min(account.key.len())], if back.is_empty() { "as they were".into() } else { back.join(", ") }));
                        account.story = hex(&s.capture());
                    }
                }
                if self.store.save(account).is_err() {
                    log("characters: couldn't write the account");
                }
            }
            return Some(s);
        }
        let s = Story::from_file(&unhex(&account.save)?).ok()?;
        log(&format!("characters: account {}..'s story taken from the save it keeps: {}", &account.key[..8.min(account.key.len())], story_summary(&s)));
        account.own_taken = true;
        account.story = hex(&s.capture());
        if self.store.save(account).is_err() {
            log("characters: couldn't write the account");
        }
        Some(s)
    }

    /// A player's state moved: into a field this server runs, out of one, or within one.
    fn update_place(&mut self, peer: Peer) {
        let Some(c) = self.conns.get(&peer) else { return };
        let Some(s) = c.state else { return };
        if !ownable(&s.place(), &self.tables.world) {
            if c.field.is_some() {
                self.leave_field(peer);
            }
            if let Some(c) = self.conns.get_mut(&peer) {
                c.place_key = None;
            }
            return;
        }
        let owner = (s.story >= 0).then(|| self.host.conn_id(peer, s.story as u8).filter(|&o| self.conns.contains_key(&o)).unwrap_or(peer));
        let key = Key::with_owner(s.place(), c.dungeon, if s.area == 2 { self.copy_of(peer, s.zone) } else { SHARED }, owner);
        let place = key.place();
        if c.field.is_some_and(|f| f != key) {
            self.leave_field(peer);
        }
        if let Some(c) = self.conns.get_mut(&peer) {
            c.place_key = Some(key);
        }
        if !self.place_ok(&key) {
            return; // (gap 5: it failed too often; their games run it)
        }
        if !self.fields.contains_key(&key) && !self.open_field(key, s.server) {
            return;
        }
        self.update_view(peer); // (the place's peer, before it speaks to them)
        let c = self.conns.get_mut(&peer).unwrap();
        let f = self.fields.get_mut(&key).unwrap();
        if !f.has(peer) {
            let Some(info) = c.info.clone() else { return }; // (their record first)
            let gear = Gear { head: info.equip[0], body: info.equip[1], arm: info.equip[2], leg: info.equip[3], weapon: info.weapon, job: info.job };
            let pos = f.unwrap_pos(peer, s.pos);
            let mut p = Player::new(&self.tables, peer as PlayerId, pos, info.level, info.max_hp, s.sp, element(&info.elm), gear);
            p.hp = s.hp;
            p.max_sp = info.max_sp.max(s.sp);
            p.yaw = s.yaw;
            let frame = self.frame as u64;
            p.unlisted = self.stories.get_mut(&peer).is_some_and(|o| {
                o.settling = Some(frame);
                o.unlisted()
            });
            let refreshed = f.enter(p);
            if refreshed > 0 {
                log(&format!("{}: {refreshed} cleared spot(s) ready again: nobody was here", f.name()));
            }
            f.reported.insert(peer, s.pos);
            c.field = Some(key);
            for (g, until) in c.gifts.drain(..).filter(|g| g.1 > self.frame) {
                f.credit_for(peer, g.any_of, g.why, (until - self.frame).div_ceil(FRAMES_PER_STEP));
            }
            log(&format!("{} is in {} ({} there)", c.name, f.name(), f.players.len()));
            // what their story's steps made here before the field opened
            let held = self.stories.get_mut(&peer).map(|o| std::mem::take(&mut o.held_entries)).unwrap_or_default();
            for (grp, ev, e) in held {
                self.make_entry(peer, grp, ev, &e);
            }
            // (7f: the story's boss, once they're on its stage)
            if self.fields.get(&key).is_some_and(|f| f.stage.is_some()) {
                if let Some((grp, ev, e)) = self.stories.get_mut(&peer).and_then(|o| o.held_boss.take()) {
                    self.make_entry(peer, grp, ev, &e);
                }
                if let Some(code) = self.stories.get_mut(&peer).and_then(|o| o.game_boss.take()) {
                    if let Some(f) = self.fields.get_mut(&key) {
                        f.credit_game_boss(peer, code);
                    }
                }
            }
            self.update_place_rest(peer, key, s, place);
            return;
        }
        self.update_place_rest(peer, key, s, place);
    }

    /// `update_place` once the player is in the field: their room on a dungeon floor, then where
    /// the server has them.
    fn update_place_rest(&mut self, peer: Peer, key: Key, s: State, place: Place) {
        let Some(c) = self.conns.get(&peer) else { return };
        let Some(f) = self.fields.get_mut(&key) else { return };
        // a dungeon floor: their game is told the floor's peer runs the room they're in
        if f.is_floor() && f.rooms.get(&peer) != Some(&s.block) {
            f.room_changed(peer);
            f.rooms.insert(peer, s.block);
            let vid = f.peer;
            let at = match f.room_at(s.pos) {
                Some(r) => format!("room {r}"),
                None if f.dungeon.is_none() => "nothing yet (not laid out)".to_string(),
                None => "no room".to_string(),
            };
            let model = f.dungeon.as_ref().and_then(|d| d.floors.get(place.floor as usize)?.rooms.get(s.block as usize)?.as_ref().map(|r| r.model.clone()));
            log(&format!("{} is in room {} ({}) of {}; the layout has {at} at {:.0},{:.0}", c.name, s.block, model.as_deref().unwrap_or("?"), f.name(), s.pos[0], s.pos[1]));
            send_serve(&mut self.host, vid, peer, true, &Place { block: s.block, ..place }, &key);
        }
        // a hand-made map's block: their game says it in its story's facts (its state's block
        // is a dungeon's room, -1 elsewhere)
        if f.map.is_some() {
            if let Some(block) = self.stories.get(&peer).filter(|o| o.core).map(|o| o.facts.block) {
                if let Some(Out::Log(t)) = f.map_block(block) {
                    log(&t);
                }
            }
        }
        self.track(peer, key, s);
    }

    /// A player in a zone: where the server has them.
    fn track(&mut self, peer: Peer, key: Key, s: State) {
        let Some(f) = self.fields.get_mut(&key) else { return };
        let pos = f.unwrap_pos(peer, s.pos);
        f.reported.insert(peer, s.pos);
        f.zone.move_player(peer as PlayerId, pos, s.yaw);
        let arriving = f.arriving(peer);
        if let Some(p) = f.zone.player_mut(peer as PlayerId) {
            if arriving {
                // (just arrived: their game's HP and SP count; after, the server's: kHp, kSp)
                p.hp = s.hp.min(p.max_hp);
                p.sp = s.sp.min(p.max_sp);
            }
        }
    }

    fn leave_field(&mut self, peer: Peer) {
        // (a story fight left behind, its enemy alive: a wipe's gate out to town, a warp away)
        self.fights_left(peer);
        let Some(c) = self.conns.get_mut(&peer) else { return };
        if let Some(key) = c.field.take() {
            if let Some(f) = self.fields.get_mut(&key) {
                let room = f.rooms.get(&peer).copied();
                // (G22.29's Resurrect, sent as a member went from floor 3 to the leader's 0, was taken back)
                c.gifts.extend(f.gifts_left(peer).into_iter().map(|(g, left)| (g, self.frame + left * FRAMES_PER_STEP)));
                f.leave(peer);
                log(&format!("{} left {} ({} there)", c.name, f.name(), f.players.len()));
                // a dungeon floor's peer runs nothing for them now (the room may be another copy's)
                if let Some(block) = room {
                    let vid = f.peer;
                    send_serve(&mut self.host, vid, peer, false, &Place { block, ..key.place() }, &key);
                }
            }
        }
    }

    /// The leader of a player's party (themselves when in none).
    fn leader_of(&self, peer: Peer) -> Peer {
        self.parties.iter().find(|(_, m)| m.contains(&peer)).map_or(peer, |(l, _)| *l)
    }

    /// A guest's message to another, relayed: a party's leader's list (kParty) or a player
    /// leaving one (kLeave). The players whose party changed move to their party's floors.
    /// Who a player sees, most wanted first: their party, the peers of the places
    /// they're in, the players in the same place (nearest first), then the rest (nearest first).
    fn view_of(&self, peer: Peer) -> Vec<Peer> {
        let Some(c) = self.conns.get(&peer) else { return Vec::new() };
        let leader = self.leader_of(peer);
        let mut view: Vec<Peer> = self.parties.get(&leader).cloned().unwrap_or_default();
        if leader != peer && !view.contains(&leader) {
            view.insert(0, leader);
        }
        view.retain(|&p| p != peer && self.conns.contains_key(&p));
        for k in [c.field, c.place_key].into_iter().flatten() {
            if let Some(f) = self.fields.get(&k) {
                if !view.contains(&f.peer) {
                    view.push(f.peer);
                }
            }
        }
        let me = c.state;
        let mut rest: Vec<(bool, f32, Peer)> = self
            .conns
            .iter()
            .filter(|(&p, o)| p != peer && !view.contains(&p) && !Self::other_channel(c, o))
            .map(|(&p, o)| {
                let (same, d) = match (me, o.state) {
                    (Some(a), Some(b)) => (same_place(&a, &b), dist(a.pos, b.pos)),
                    _ => (false, f32::MAX),
                };
                // (sticky: someone already in view keeps their slot until another is clearly
                // nearer, so walking crowds don't swap slots every update: found by the bot)
                let d = if d < f32::MAX && self.host.local_id(peer, p).is_some() { (d / STICKY_FACTOR - STICKY_UNITS).max(0.0) } else { d };
                (!same, d, p)
            })
            .collect();
        // (only as many as the game holds matter: pick those, then order them; a full sort of
        // every player for every player was the load test's frame spike at 500)
        let need = self.host.slots(peer).saturating_sub(view.len()).max(1);
        let cmp = |a: &(bool, f32, Peer), b: &(bool, f32, Peer)| a.partial_cmp(b).unwrap_or(std::cmp::Ordering::Equal);
        if rest.len() > need {
            rest.select_nth_unstable_by(need, cmp);
            rest.truncate(need);
        }
        rest.sort_by(cmp);
        // (a test aid: at most N players besides the party, for live tests of what's out of view)
        static CAP: std::sync::OnceLock<Option<usize>> = std::sync::OnceLock::new();
        let cap = *CAP.get_or_init(|| std::env::var("IMOQ_MMO_TEST_VIEW").ok().and_then(|v| v.parse().ok()));
        view.extend(rest.into_iter().map(|r| r.2).take(cap.unwrap_or(usize::MAX)));
        view
    }

    /// Brings one player's view up to date, and how often they hear each other
    /// player's presence (all of it near in the same place; less farther away).
    fn update_view(&mut self, peer: Peer) {
        if self.host.protocol(peer).is_none() {
            return;
        }
        let view = self.view_of(peer);
        let me = self.conns.get(&peer).and_then(|c| c.state);
        for &p in &view {
            let Some(o) = self.conns.get(&p) else { continue };
            let every = match (me, o.state) {
                (Some(a), Some(b)) if same_place(&a, &b) && dist(a.pos, b.pos) <= NEAR => 1,
                (Some(a), Some(b)) if same_place(&a, &b) => 2,
                _ => 4,
            };
            let every = if self.leader_of(p) == self.leader_of(peer) { 1 } else { every };
            self.host.set_pace(peer, p, every);
        }
        self.host.set_view(peer, view);
    }

    /// A tenth of the players each frame (by connection id), so every view is brought up to date
    /// every VIEW_FRAMES frames without all of them falling in one frame.
    fn update_views(&mut self) {
        let slice = self.frame % VIEW_FRAMES;
        let peers: Vec<Peer> = self.conns.keys().copied().filter(|&p| p as u64 % VIEW_FRAMES == slice).collect();
        for p in peers {
            self.update_view(p);
        }
    }

    /// A chat line (kChat, relayed to those who see the speaker, wherever they are): everyone else
    /// here gets it from the server (kSaid), so it's the whole server's chat however many play, in
    /// any channel of a town or still on the desktop; and so does the Discord channel joined with
    /// it (bridge.rs).
    fn said(&mut self, peer: Peer, data: &[u8]) {
        let (Some(text), Some(c)) = (proto::chat_text(data), self.conns.get(&peer)) else { return };
        let name = c.info.as_ref().map_or(c.name.clone(), |i| i.name.clone());
        let m = proto::said_by(proto::K_SAID, c.player, &name, &text, c.role.wire());
        self.said_to(&m, |s, p| p != peer && s.host.local_id(p, peer).is_none() && !s.blocks.stops(peer, p));
        self.heard_from(peer, "all", None, &text);
        self.bridge.said(&name, &text);
    }

    /// A chat line from the server to those `who` takes.
    fn said_to(&mut self, m: &[u8], who: impl Fn(&Server, Peer) -> bool) {
        let to: Vec<Peer> = self.conns.keys().copied().filter(|&p| who(self, p)).collect();
        for p in to {
            self.send(p, m, true);
        }
    }

    fn by_player(&self, player: u32) -> Option<Peer> {
        (player != 0).then(|| self.conns.iter().find(|(_, c)| c.player == player || c.stand_in == player).map(|(&p, _)| p)).flatten()
    }

    /// A tell by lasting player id (kTellTo): to them wherever they are, or "not here".
    fn tell_to(&mut self, peer: Peer, data: &[u8]) {
        let (Some((player, text)), Some(c)) = (proto::parse_tell_to(data), self.conns.get(&peer)) else { return };
        let name = c.info.as_ref().map_or(c.name.clone(), |i| i.name.clone());
        let (from, role) = (c.player, c.role.wire());
        match self.by_player(player) {
            Some(p) => {
                if !self.blocks.stops(peer, p) { // (blocked: they aren't told)
                    self.send(p, &proto::said_by(proto::K_TELL_TO, from, &name, &text, role), true);
                    let mut d = vec![proto::K_TELL];
                    d.extend_from_slice(text.as_bytes());
                    self.heard_between(peer, p, &d);
                }
            }
            None => self.send(peer, &proto::said(proto::K_TELL_TO, 0, "", "not here"), true),
        }
    }

    /// A mail by lasting player id (kMailTo): delivered as kMail now, or kept for their next
    /// login.
    fn mail_to(&mut self, peer: Peer, data: &[u8]) {
        let Some(c) = self.conns.get(&peer) else { return };
        let name = c.info.as_ref().map_or(c.name.clone(), |i| i.name.clone());
        let Some((player, m)) = proto::mail_to_mail(data, &name) else { return };
        if let Some(p) = self.by_player(player) {
            if !self.blocks.stops(peer, p) {
                self.send(p, &m, true);
                self.heard_between(peer, p, &m);
            }
        } else if let Some(key) = (player < 0x8000_0000).then(|| self.store.player_key(player)).flatten() {
            if self.blocked_off(&key, peer) {
                return;
            }
            if self.store.add_mail(&key, &m, MAIL_KEEP).is_err() {
                log("mail: one couldn't be kept");
            }
            self.heard_mail(peer, accounts::split_key(&key).0.to_string(), &m);
        } else {
            self.send(peer, &proto::said(proto::K_TELL_TO, 0, "", "no such player"), true);
        }
    }

    fn relayed(&mut self, peer: Peer, to: Peer, data: &[u8]) {
        self.heard_between(peer, to, data);
        let before: BTreeMap<Peer, Peer> = self.conns.keys().map(|&p| (p, self.leader_of(p))).collect();
        match data[0] {
            proto::K_PARTY => {
                // (ids in the leader's own numbering)
                let Some((leader, members)) = proto::parse_party(data) else { return };
                let Some(leader) = self.host.conn_id(peer, leader) else { return };
                let mut members: Vec<Peer> = members.iter().filter_map(|&m| self.host.conn_id(peer, m)).filter(|m| self.conns.contains_key(m)).collect();
                if leader != peer {
                    return; // (only a leader speaks for its party)
                }
                if !members.contains(&leader) {
                    members.push(leader);
                }
                for m in self.parties.values_mut() {
                    m.retain(|p| !members.contains(p));
                }
                self.parties.insert(leader, members);
            }
            proto::K_LEAVE => {
                // the leader dropping a member, or a member leaving the leader's party
                let (leader, gone) = if self.parties.contains_key(&peer) { (peer, to) } else { (to, peer) };
                if let Some(m) = self.parties.get_mut(&leader) {
                    m.retain(|&p| p != gone);
                }
            }
            proto::K_TRADE => {
                self.traded(peer, to, data);
                return;
            }
            _ => return,
        }
        self.parties.retain(|_, m| m.len() > 1);
        let moved: Vec<Peer> = before.iter().filter(|&(&p, &l)| self.leader_of(p) != l).map(|(&p, _)| p).collect();
        for p in moved {
            let (from, to) = (before[&p], self.leader_of(p));
            log(&format!("player {p}'s party is now player {to}'s"));
            self.carry_dungeon(p, from, to);
            self.update_place(p);
        }
    }

    /// A trade between two players: their games make it, each its own half, and the server makes both
    /// on the characters it keeps as the offer is accepted. A player who leaves before their game
    /// has sent its half (or whose offer is accepted after they left) comes back with it made.
    fn traded(&mut self, peer: Peer, to: Peer, d: &[u8]) {
        match d.get(1) {
            Some(&proto::TRADE_OFFER) => {
                let key = |p: Peer| self.conns.get(&p).and_then(|c| c.key.clone());
                self.offers.retain(|o| (o.from, o.to) != (peer, to));
                if let (Some((want, give)), Some(from_key)) = (saves::parse_offer(&self.tables.equipment.added, d), key(peer)) {
                    self.offers.push(Offer { from: peer, to, from_key, want, give });
                }
            }
            Some(&proto::TRADE_ANSWER) => {
                let Some(at) = self.offers.iter().position(|o| (o.from, o.to) == (to, peer)) else { return };
                let o = self.offers.remove(at);
                if d.get(2) == Some(&proto::TRADE_DONE) {
                    self.make_trade(peer, o);
                }
            }
            _ => {}
        }
    }

    fn make_trade(&mut self, taker: Peer, o: Offer) {
        let Some(taker_key) = self.conns.get(&taker).and_then(|c| c.key.clone()) else { return };
        for (key, out, into) in [(&o.from_key, &o.give[..], std::slice::from_ref(&o.want)), (&taker_key, std::slice::from_ref(&o.want), &o.give[..])] {
            let Some(mut account) = self.store.load(key) else { continue };
            let made = unhex(&account.save).ok_or("no save kept".to_string()).and_then(|f| saves::trade(&f, out, into)).and_then(|f| {
                account.save = hex(&f);
                self.store.save(&account).map_err(|e| e.to_string())
            });
            if let Err(why) = made {
                log(&format!("characters: a trade between players {} and {taker} isn't in {}'s kept save: {why} (their game's next save has it)", o.from, &key[..key.len().min(8)]));
            }
        }
        log(&format!("characters: players {} and {taker} traded", o.from));
    }

    /// A message to a player who left before it came: their offer accepted all the same.
    fn undelivered(&mut self, peer: Peer, d: &[u8]) {
        if d.first() != Some(&proto::K_TRADE) || d.get(1) != Some(&proto::TRADE_ANSWER) {
            return;
        }
        // (a player has one offer before them at a time: theirs is the one from someone gone)
        if let Some(from) = self.offers.iter().find(|o| o.to == peer && self.conns.get(&o.from).and_then(|c| c.key.as_ref()) != Some(&o.from_key)).map(|o| o.from) {
            self.traded(peer, from, d);
        }
    }

    /// A player whose party changed in a dungeon: unless their new party is playing its own copy
    /// of it, that copy takes what the old one had opened and used (each floor's `FloorState`,
    /// added to any it had), so a party change doesn't shut its boxes again. (Its enemies and
    /// drops start anew.)
    fn carry_dungeon(&mut self, peer: Peer, from: Peer, to: Peer) {
        let Some(key) = self.conns.get(&peer).and_then(|c| c.field) else { return };
        if key.party != from || key.area != 2 || from == to {
            return;
        }
        let dungeon = |k: &Key, l: Peer| same_dungeon(k, &key.of(l));
        if self.fields.iter().any(|(k, f)| dungeon(k, to) && !f.players.is_empty()) {
            return; // (their new party's own copy)
        }
        let mut states: Vec<(Key, FloorState)> = self.floors_used.iter().filter(|(k, _)| dungeon(k, from)).map(|(k, s)| (*k, s.clone())).collect();
        states.extend(self.fields.iter().filter(|(k, f)| dungeon(k, from) && f.used != FloorState::default()).map(|(k, f)| (*k, f.used.clone())));
        if states.is_empty() {
            return;
        }
        log(&format!("player {peer}'s copy of dungeon {} keeps {} floor(s)' opened boxes, portals and statue", key.zone, states.len()));
        for (k, st) in states {
            let into = match self.fields.get_mut(&k.of(to)) {
                Some(f) => &mut f.used,
                None => self.floors_used.entry(k.of(to)).or_default(),
            };
            into.boxes.extend(st.boxes);
            into.statue |= st.statue;
            into.portals.extend(st.portals);
            into.copies.extend(st.copies);
        }
    }

    /// A player gone: out of every party (a leader's party ends). Who moved.
    fn drop_from_parties(&mut self, peer: Peer) -> Vec<Peer> {
        let mut moved = self.parties.remove(&peer).unwrap_or_default();
        for m in self.parties.values_mut() {
            m.retain(|&p| p != peer);
        }
        self.parties.retain(|_, m| m.len() > 1);
        moved.retain(|&p| p != peer);
        moved
    }

    fn open_field(&mut self, key: Key, server: i8) -> bool {
        let place = key.place();
        let Some(vid) = self.host.free_virtual() else {
            log(&format!("field {}: no peer id free to run it", place.zone));
            return false;
        };
        self.seed = self.seed.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
        // an event area as its story has it (FindEventAreaInfo's stand-ins)
        let stand = match self.stories.get(&key.party).filter(|_| key.event()) {
            Some(o) => imoq_world::fieldgen::StandIns { alt71: o.runner.story.event_word(217) & (1 << 62) != 0, vol: o.runner.story.volume() },
            None => imoq_world::fieldgen::StandIns::default(),
        };
        let mut f = Field::new_in(self.tables.clone(), place, server, vid, self.args.population, self.args.respawn_s, self.seed | 1, stand);
        if key.party != SHARED && !key.event_field() {
            // a party's dungeon floor: only its players hear of it (kServe per player's room)
            f.party = Some(key.party);
            f.dungeon_no = key.dungeon;
            if key.event() {
                f.unhacked = self.stories.get(&key.party).is_some_and(|o| o.runner.story.event_word(314) & (1 << 62) != 0);
            }
            f.used = self.floors_used.remove(&key).unwrap_or_default();
            self.host.add_virtual(vid, &format!("Floor {} of {}", place.floor, place.zone));
            self.host.set_intro(vid, vec![imoq_net::Intro { channel: APP_CHANNEL, data: proto::server(0, &[0; 16]), ids: Vec::new() }]);
            self.host.send_from(vid, BROADCAST, APP_CHANNEL, &proto::server(0, &[0; 16]), true);
            log(&format!("{} (server {server}): opened as peer {vid}", f.name()));
            self.fields.insert(key, f);
            return true;
        }
        self.host.add_virtual(vid, &format!("Field {}", place.zone));
        self.host.set_intro(
            vid,
            vec![
                imoq_net::Intro { channel: APP_CHANNEL, data: proto::server(0, &[0; 16]), ids: Vec::new() },
                imoq_net::Intro { channel: APP_CHANNEL, data: proto::serve(true, &place), ids: key.owner().map(|o| (9, o)).into_iter().collect() },
            ],
        );
        self.host.send_from(vid, BROADCAST, APP_CHANNEL, &proto::server(0, &[0; 16]), true);
        send_serve(&mut self.host, vid, BROADCAST, true, &place, &key);
        self.fields.insert(key, f);
        let f = &self.fields[&key];
        match &f.code {
            Some(c) => {
                let names: Vec<String> = f.own_kinds.iter().map(|&k| format!("{k} {}", self.tables.enemy(k).and_then(|e| e.param.base.name.clone()).unwrap_or_default())).collect();
                log(&format!(
                    "field {} (server {server}): opened as peer {vid}; type {} weather {} level {} attribute {} rank {:?}, kinds {}",
                    place.zone,
                    c.field_type,
                    c.weather,
                    c.area_level,
                    c.attribute(),
                    c.enemy_rank(),
                    names.join(", ")
                ))
            }
            None if f.map.is_some() => {
                let meshes = f.zone.terrain.as_ref().map_or(0, |t| t.models.len());
                log(&format!("field {} (server {server}): opened as peer {vid}; a hand-made map ({meshes} wall and floor meshes)", place.zone))
            }
            None => log(&format!("field {} (server {server}): opened as peer {vid}; keywords not in the tables, its players' kinds", place.zone)),
        }
        true
    }

    /// Whether a player's own story is on an event that wants `item` (a quest's sword).
    fn wants_item(&self, peer: Peer, item: i32) -> bool {
        let (Some(events), Some(o)) = (&self.events, self.stories.get(&peer)) else { return false };
        let ctx = imoq_world::story::Ctx { world: &self.tables.world, parody: o.facts.parody };
        self.wanted.get(&item).is_some_and(|g| g.iter().any(|&grp| imoq_world::story::on_event(&o.runner.story, &ctx, &o.facts, events, grp)))
    }

    fn deliver(&mut self, outs: Vec<Out>) {
        for o in outs {
            match o {
                Out::To { peer, data, reliable } => {
                    // from the field's own peer
                    let vid = self.conns.get(&peer).and_then(|c| c.field).and_then(|k| self.fields.get(&k)).map(|f| f.peer);
                    if let Some(vid) = vid {
                        self.host.send_from(vid, peer, APP_CHANNEL, &data, reliable);
                    }
                }
                Out::Naming { peer, data, mut ids } => {
                    // test aid: a roll's other players as if out of view (their bytes stay 0xFE)
                    static UNSEEN: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
                    if *UNSEEN.get_or_init(|| std::env::var_os("IMOQ_MMO_TEST_LOOT_UNSEEN").is_some()) && data.len() > 1 && data[0] == proto::K_LOOT && (data[1] == proto::LOOT_RESULT || data[1] == proto::LOOT_PICKS) {
                        ids.retain(|&(_, p)| p == peer);
                    }
                    let vid = self.conns.get(&peer).and_then(|c| c.field).and_then(|k| self.fields.get(&k)).map(|f| f.peer);
                    if let Some(vid) = vid {
                        self.host.send_from_naming(vid, peer, APP_CHANNEL, &data, true, &ids);
                    }
                }
                Out::Log(t) => log(&t),
                Out::BossBeaten { code, players } => self.told_boss(code, &players),
                Out::StatueItem { item, name, players, used } => {
                    let field = players.first().copied().or(used.as_ref().map(|u| u.by)).and_then(|p| self.conns.get(&p)).and_then(|c| c.field);
                    let find = field.and_then(|k| self.fields.get(&k)).and_then(|f| f.statue_location());
                    let wanting: Vec<Peer> = players.iter().copied().filter(|&p| self.wants_item(p, item) && !self.slot_has(p, find)).collect();
                    let used = used.and_then(|u| u.without(|p| self.slot_has(p, find)));
                    let key = used.as_ref().map(|u| u.by).or(players.first().copied()).and_then(|p| self.conns.get(&p)).and_then(|c| c.field);
                    if let Some(f) = key.and_then(|k| self.fields.get_mut(&k)) {
                        let outs = f.give_statue_item(item, &name, &wanting, used);
                        self.deliver(outs);
                    }
                }
                Out::KeyItem { peer, id } => self.key_item_gained(peer, id, 1),
            }
        }
    }

    /// A key item a player got (or a script took: below 0) outside the events: in their story here at once (its steps ask for
    /// them), not only with their next save.
    fn key_item_gained(&mut self, peer: Peer, id: u16, more: i32) {
        let story = match self.stories.get_mut(&peer) {
            Some(o) => Some(&mut o.runner.story),
            None => self.conns.get_mut(&peer).and_then(|c| c.story.as_mut()),
        };
        if let Some(st) = story {
            let n = (st.key_item(id as i32) + more).clamp(0, 99);
            st.set_key_item(id as i32, n);
            log(&format!("story: player {peer}'s key item {id} now {n}"));
        }
    }

    /// The owner's Archipelago room, if there's one: asked whether it's there, and said.
    fn open_room(&mut self) {
        let Some(at) = self.args.archipelago.clone() else { return };
        log(&format!("archipelago: this server's room is {at}"));
        let room = archipelago::Room::new(at, self.args.archipelago_password.clone(), self.args.archipelago_ca.clone());
        self.room_probe = Some(room.probe());
        self.room = Some(room);
    }

    fn room_step(&mut self) {
        while let Some(n) = self.room_probe.as_ref().and_then(|l| l.next()) {
            match n {
                archipelago::News::Room { seed, password, aura } => {
                    log(&format!("archipelago: the room is there (seed {seed})"));
                    if !aura {
                        log("archipelago: nobody plays Aura in that room");
                    }
                    if password && self.args.archipelago_password.0.is_empty() {
                        log("archipelago: the room asks for a password: set archipelago-password");
                    }
                    self.room_probe = None;
                }
                archipelago::News::Lost(why) => log(&format!("archipelago: {why}: trying again every 10 seconds")),
                _ => {}
            }
        }
    }

    fn step(&mut self) {
        self.room_step();
        self.slots_step();
        self.story_step();
        if self.frame % FRAMES_PER_STEP != 0 {
            return;
        }
        self.quiet_check();
        let keys: Vec<Key> = self.fields.keys().copied().collect();
        for key in keys {
            self.guarded_field_step(key);
        }
    }

    /// Players whose games went quiet in a field the server runs (`QUIET_FRAMES`): off its
    /// enemies' target list until heard again; both logged.
    fn quiet_check(&mut self) {
        let frame = self.frame;
        for (&peer, c) in self.conns.iter_mut() {
            let Some(f) = c.field.and_then(|k| self.fields.get_mut(&k)) else {
                c.quiet_since = None;
                continue;
            };
            let name = f.name();
            let Some(p) = f.zone.players.iter_mut().find(|p| p.id == peer as PlayerId) else { continue };
            let quiet = frame >= c.heard + QUIET_FRAMES;
            if quiet == p.quiet {
                continue;
            }
            p.quiet = quiet;
            if quiet {
                c.quiet_since = Some(c.heard);
                c.quiet_logged += 1;
                if c.quiet_logged <= 20 || c.quiet_logged % 100 == 0 {
                    log(&format!("{}: player {peer}'s game went quiet (no state for {} s, last at {:.0},{:.0} hp {}): off the target list", name, (frame - c.heard) / FRAMES_PER_SECOND as u64, p.pos[0], p.pos[1], p.hp));
                }
            } else if let Some(since) = c.quiet_since.take() {
                if c.quiet_logged <= 20 || c.quiet_logged % 100 == 0 {
                    log(&format!("{}: player {peer}'s game heard again after {:.1} s: back on the target list", name, (frame - since) as f32 / FRAMES_PER_SECOND as f32));
                }
            }
        }
    }

    /// One place's frame: the world, its closing when empty, what its players are sent.
    fn step_field(&mut self, key: Key) {
        {
            let place = key.place();
            let Some(f) = self.fields.get_mut(&key) else { return };
            let outs = f.step();
            self.deliver(outs);
            let Some(f) = self.fields.get(&key) else { return };
            if f.players.is_empty() && f.empty_frames >= FIELD_CLOSE_FRAMES {
                let vid = f.peer;
                if f.party.is_none() {
                    send_serve(&mut self.host, vid, BROADCAST, false, &place, &key);
                }
                log(&format!("{}: closed (nobody there for a minute)", f.name()));
                if f.party.is_some() && f.used != FloorState::default() {
                    self.floors_used.insert(key, f.used.clone());
                }
                self.host.remove_virtual(vid);
                self.fields.remove(&key);
                // a dungeon with no floor open is left: its next visit is a new one
                if !self.fields.keys().any(|k| same_dungeon(k, &key)) {
                    self.floors_used.retain(|k, _| !same_dungeon(k, &key));
                }
                return;
            }
            if self.frame % SERVE_FRAMES == 0 {
                if f.party.is_none() {
                    send_serve(&mut self.host, f.peer, BROADCAST, true, &place, &key);
                } else {
                    for (&p, &block) in &f.rooms {
                        send_serve(&mut self.host, f.peer, p, true, &Place { block, ..place }, &key);
                    }
                }
            }
            if self.frame % SNAPSHOT_FRAMES == 0 {
                let mut snaps = Vec::new();
                for &p in &f.players {
                    self.seq = self.seq.wrapping_add(1);
                    if let Some(m) = f.snapshot(p, self.seq) {
                        snaps.push((p, m));
                    }
                }
                let vid = f.peer;
                for (p, m) in snaps {
                    self.host.send_from(vid, p, APP_CHANNEL, &m, false);
                }
            }
        }
    }
}

impl Server {
    /// Whose story a player follows: their party's leader's in a field or dungeon (both there),
    /// else their own.
    fn story_owner(&self, peer: Peer) -> Peer {
        // (where they stand, told only once a place is up and no scene plays; or where their game's story
        // says it is, from the first moment of the load: G313.14 takes the party from a town to the boss,
        // and the member's load went through without the leader's scenes)
        let in_field = |p: Peer| {
            self.conns.get(&p).and_then(|c| c.state).is_some_and(|s| s.area == 1 || s.area == 2)
                || self.stories.get(&p).is_some_and(|o| o.core && (o.facts.area == 1 || o.facts.area == 2))
        };
        // (their game already loading a town: where they stand is told only once it's up, and their
        // load would wait there for phases of the leader's, who isn't coming: 30 s)
        let to_town = self.stories.get(&peer).is_some_and(|o| o.core && o.facts.area == 0);
        let leader = self.leader_of(peer);
        if leader != peer && in_field(peer) && !to_town && in_field(leader) && self.stories.contains_key(&leader) {
            leader
        } else {
            peer
        }
    }

    /// The owner's story followers (their party's members) not on the owner's boss stage.
    fn party_missing(&self, owner: Peer) -> Vec<Peer> {
        // (the owner's game holds its load at the stage meanwhile, and may not have said it's there:
        // then a member on a boss stage counts as there)
        let stage = |k: &Key| self.fields.get(k).is_some_and(|f| f.stage.is_some());
        let key = self.conns.get(&owner).and_then(|c| c.field).filter(|k| stage(k));
        // (or their game's story facts say they're at the owner's place: a member's load waits for
        // the leader's phases, and says where it is only once it goes on)
        let owner_at = self.stories.get(&owner).map(|o| (o.facts.area, o.facts.field));
        let there = |q: &Peer| {
            let theirs = self.conns.get(q).and_then(|c| c.field);
            let facts = self.stories.get(q).map(|o| (o.facts.area, o.facts.field));
            let same_place = owner_at.is_some_and(|(a, f)| a == 1 && f > 0 && facts == Some((a, f)));
            same_place
                || match key {
                    Some(k) => theirs == Some(k),
                    None => theirs.is_some_and(|k| stage(&k)),
                }
        };
        self.followers(owner).into_iter().filter(|&q| q != owner).filter(|q| !there(q)).collect()
    }

    /// The players following an owner's story (the owner too).
    fn followers(&self, owner: Peer) -> Vec<Peer> {
        self.stories.keys().copied().filter(|&p| self.story_owner(p) == owner).collect()
    }

    /// The steps of their leader's chapter a member sharing the story hasn't played go into theirs.
    fn story_fill(&mut self, peer: Peer, leader: Peer, theirs: &Story, events: &imoq_data::events::Events) {
        let Some(o) = self.stories.get_mut(&peer) else { return };
        let ctx = imoq_world::story::Ctx { world: &self.tables.world, parody: o.facts.parody };
        let filled = o.fill(theirs, &ctx, events);
        if !filled.is_empty() {
            let steps: Vec<String> = filled.iter().map(|(g, e, _)| format!("{g}.{e}")).collect();
            log(&format!("story: player {peer} takes what player {leader} has played of it: {}", steps.join(" ")));
            for (grp, ev, effects) in &filled {
                self.apply_effects(peer, *grp, *ev, effects);
            }
        }
        self.keep_story(peer);
    }

    /// Each owner's runner, one frame: the steps that open go to their followers.
    fn story_step(&mut self) {
        let Some(events) = self.events.clone() else { return };
        // a member in their leader's chapter as the party forms: at the same point, so they share
        // (their games decide the same: net_story.cpp, borrow_frame)
        for p in self.stories.keys().copied().collect::<Vec<_>>() {
            let l = self.leader_of(p);
            let theirs = self.stories.get(&l).filter(|o| l != p && o.core).map(|o| o.runner.story.clone());
            let o = self.stories.get_mut(&p).unwrap();
            let Some(theirs) = theirs else {
                o.agreed = None;
                continue;
            };
            if o.agreed != Some(l) {
                o.agreed = None;
                if o.core && !o.runner.quiet && o.runner.waiting.is_none() && theirs.progress().0 == o.runner.story.progress().0 {
                    o.agreed = Some(l);
                    log(&format!("story: player {p} is in the same chapter as player {l}, their party's leader: the story is shared"));
                    self.story_fill(p, l, &theirs, &events);
                }
            }
        }
        let owners: Vec<Peer> = self.stories.keys().copied().filter(|&p| self.story_owner(p) == p).collect();
        let leaders: BTreeMap<Peer, (Peer, Story)> = self
            .stories
            .keys()
            .filter(|&&p| !owners.contains(&p))
            .filter_map(|&p| {
                let l = self.story_owner(p);
                self.stories.get(&l).map(|o| (p, (l, o.runner.story.clone())))
            })
            .collect();
        let mut joined = Vec::new();
        for (p, o) in self.stories.iter_mut() {
            if !owners.contains(p) {
                o.operates.clear(); // (a member's actions: their leader's story is the one running)
            }
            let leader = leaders.get(p).map(|(l, s)| (*l, s));
            if let Some(shares) = o.follow(leader) {
                let l = leader.unwrap().0;
                log(&format!("story: player {p} follows player {l}'s story{}", if shares { ", sharing it (the same chapter)" } else { ", borrowing it" }));
                joined.push((*p, l));
            }
        }
        for &(q, l) in &joined { // (what the leader's story played on the way)
            if let Some(theirs) = leaders.get(&q).map(|(_, s)| s).filter(|_| self.stories.get(&q).is_some_and(|o| o.shares())) {
                self.story_fill(q, l, theirs, &events);
            }
        }
        // a member following from now: the notes its leader's runner sent at the place the leader
        // is (the member is on its way there, or there behind it), so its game plays them too
        for (q, l) in joined {
            let (place, notes) = self.stories.get(&l).map(|o| (o.ev_place, o.place_notes.clone())).unwrap_or_default();
            let steps = notes.iter().filter(|n| n.0.is_some()).count();
            if steps > 0 {
                log(&format!("story: player {q} gets the {steps} step(s) player {l}'s story played where they are"));
            }
            for (step, m) in notes {
                if let (Some((grp, ev)), Some(f)) = (step, self.stories.get_mut(&q)) {
                    f.sent(grp, ev, place);
                    if let Some(st) = events.scripts.get(&(grp as usize)).and_then(|s| s.steps.get(ev)) {
                        let gains = imoq_world::story::gains(&st.actions, grp, &f.runner.held);
                        self.credit_gains(q, grp, ev, &gains);
                    }
                }
                self.send(q, &m, true);
            }
        }
        for p in owners {
            let o = self.stories.get_mut(&p).unwrap();
            if !o.core {
                continue; // (nothing from their game yet)
            }
            let facts = o.frame_facts();
            let here = story::note_place(&facts);
            if o.ev_place != here {
                log(&format!("story: player {p}'s game is at area {} field {} dungeon {} part {} (phase {})", here[0], here[1], here[2], here[3], facts.phase));
                o.ev_place = here;
                o.place_notes.clear();
                // (o.fights stays: `leave_field` settles them, the field's enemies still there)
                o.ev_pos.clear(); // (a new scene's event positions)
                o.held_entries.clear();
                // an event dungeon's own (`SetEventData`: its edit gimmicks of type 2), first
                if facts.area == 2 && facts.field > 0 {
                    o.ev_pos.extend(story::edit_event_positions(facts.field));
                }
            }
            // 7f: the boss the server runs for them is the story's (its "target gone")
            let mut facts = facts;
            let served = self.conns.get(&p).and_then(|c| c.field).and_then(|k| self.fields.get(&k));
            if let Some(b) = served.and_then(|f| f.zone.boss.as_ref()) {
                facts.boss = Some((b.code, b.down()));
            }
            // its events' enemies: the server's, and those held for the field opening (the game
            // shows them a moment after the step that makes them: not gone before they came)
            facts.served_enemies = served.map(|f| f.story_enemies()).unwrap_or_default();
            if let Some(o) = self.stories.get(&p) {
                for (_, _, e) in &o.held_entries {
                    if let imoq_world::story::Effect::Entry { ty: ty @ (5 | 6), code, .. } = *e {
                        facts.served_enemies.push((1 << ty, code));
                    }
                }
            }
            let o = self.stories.get_mut(&p).unwrap();
            let ctx = imoq_world::story::Ctx { world: &self.tables.world, parody: facts.parody };
            let before = o.runner.story.clone();
            // The frame on a copy first: a step that brings a boss in waits for the owner's party to
            // be in the owner's field (their games follow its event point seconds behind; the boss
            // the owner's game starts at the step would fight it alone), up to PARTY_BOSS_WAIT.
            let mut trial = o.runner.clone();
            // (gap 5: a bug in it sends only this player away; their kept story is the one before)
            let notes = match guard::caught(|| trial.frame(&ctx, &facts, &events)) {
                Ok(n) => n,
                Err(why) => {
                    self.send_away(p, &format!("their story's frame failed (a server bug: {why})"));
                    continue;
                }
            };
            let boss = notes.iter().any(|n| match n {
                imoq_world::story_runner::Note::Step { grp, ev, .. } => {
                    events.scripts.get(&(*grp as usize)).and_then(|s| s.steps.get(*ev)).is_some_and(|st| imoq_world::story::brings_boss(&st.actions))
                }
                _ => false,
            });
            let missing = if boss { self.party_missing(p) } else { Vec::new() };
            let frame = self.frame;
            let o = self.stories.get_mut(&p).unwrap();
            if !missing.is_empty() {
                let since = *o.boss_party_since.get_or_insert_with(|| {
                    log(&format!("story: player {p}'s boss waits for {} of their party ({missing:?}) to reach their field", missing.len()));
                    frame
                });
                if frame - since < PARTY_BOSS_WAIT {
                    if (frame - since) % (2 * FRAMES_PER_SECOND as u64) == 0 {
                        let m = proto::member_note(proto::NOTE_WAIT, &[missing.len() as i32]);
                        for q in self.followers(p) {
                            self.send(q, &m, true);
                        }
                    }
                    continue;
                }
                log(&format!("story: player {p}'s boss: {} of their party still not there; it comes", missing.len()));
            } else if boss && o.boss_party_since.is_some() {
                log(&format!("story: player {p}'s party is there: the boss comes"));
            }
            o.boss_party_since = None;
            o.runner = trial;
            if notes.is_empty() {
                continue;
            }
            let changed = o.runner.story != before;
            if o.runner.story.clears() != before.clears() {
                log(&format!("story: player {p} cleared Vol. {}", before.clears() + 1));
                self.told_volume(p, before.clears() + 1);
            }
            let to = self.followers(p);
            for n in &notes {
                if let imoq_world::story_runner::Note::Phase(ph) = n {
                    log(&format!("story: player {p}'s load passes phase {}", ph - 1));
                }
                if let imoq_world::story_runner::Note::Step { grp, ev, waits, effects } = n {
                    let label = events.scripts.get(&(*grp as usize)).map_or("", |s| s.label.as_str());
                    log(&format!("story: player {p}'s {grp}.{ev} ({label}) plays{} for {to:?}", if *waits { ", waiting for it" } else { "" }));
                    self.pending_effects.push((p, *grp, *ev, effects.clone()));
                    // (the gate's words: seen once, as in the game: 23.9 may open any number of times)
                    let asks = events.scripts.get(&(*grp as usize)).and_then(|s| s.steps.get(*ev)).is_some_and(|st| st.conditions.iter().any(|c| c.tag == 0xC));
                    if let Some(o) = self.stories.get_mut(&p).filter(|_| asks) {
                        o.words = None;
                    }
                }
                let m = story::note_message(n, &facts);
                if let Some(o) = self.stories.get_mut(&p) {
                    let step = if let imoq_world::story_runner::Note::Step { grp, ev, .. } = n { Some((*grp as i32, *ev)) } else { None };
                    if o.place_notes.len() < 256 {
                        o.place_notes.push((step, m.clone()));
                    }
                }
                for &q in &to {
                    if let (imoq_world::story_runner::Note::Step { grp, ev, .. }, Some(f)) = (n, self.stories.get_mut(&q)) {
                        f.sent(*grp, *ev, story::note_place(&facts));
                        if events.scripts.get(&(*grp as usize)).and_then(|s| s.steps.get(*ev)).is_some_and(|st| imoq_world::story::begins_banned(&st.actions)) {
                            f.banned = Some((*grp, *ev));
                        }
                        // its gifts come while its scene plays: credited now, not once it has played
                        if let Some(step) = events.scripts.get(&(*grp as usize)).and_then(|s| s.steps.get(*ev)) {
                            let gains = imoq_world::story::gains(&step.actions, *grp, &f.runner.held);
                            self.credit_gains(q, *grp, *ev, &gains);
                        }
                    }
                    self.target_list(q);
                    self.send(q, &m, true);
                }
            }
            if changed {
                self.keep_story(p);
            }
        }
        // arrivals their story has met by now
        let arriving: Vec<(Peer, u64)> = self.stories.iter().filter_map(|(&p, o)| o.settling.map(|s| (p, self.frame as u64 - s))).collect();
        for (p, frames) in arriving {
            let looked = self.stories.get(&self.story_owner(p)).is_some_and(|l| l.runner.waiting.is_some() || l.runner.tries(&l.facts));
            if story::Owner::settled(frames, looked) {
                self.stories.get_mut(&p).unwrap().settling = None;
                self.target_list(p);
            }
        }
        for (p, grp, ev, effects) in std::mem::take(&mut self.pending_effects) {
            self.apply_effects(p, grp, ev, &effects);
        }
    }

    /// A player's Kite on the target list or off it, in the field the server runs for them.
    fn target_list(&mut self, peer: Peer) {
        let Some(unlisted) = self.stories.get(&peer).map(|o| o.unlisted()) else { return };
        let Some(f) = self.conns.get(&peer).and_then(|c| c.field).and_then(|k| self.fields.get_mut(&k)) else { return };
        if let Some(p) = f.zone.players.iter_mut().find(|p| p.id == peer as PlayerId) {
            if p.unlisted != unlisted {
                p.unlisted = unlisted;
                log(&format!("{}: player {peer} {} the target list", f.name(), if unlisted { "off" } else { "back on" }));
            }
        }
    }

    /// A story owner's step's effects outside the story (7e): event positions kept; an event's
    /// portals and enemies made in the field the server runs for them; the rest logged.
    fn apply_effects(&mut self, peer: Peer, grp: i32, ev: usize, effects: &[imoq_world::story::Effect]) {
        use imoq_world::story::Effect;
        for e in effects {
            match *e {
                Effect::Found(l) => self.slot_found(peer, l, &format!("event {grp}.{ev}")),
                Effect::Goal => self.slot_goal(peer),
                Effect::EventPos { floor, block, num, dirc, pos } => {
                    if let Some(o) = self.stories.get_mut(&peer) {
                        o.ev_pos.push((floor, block, num, dirc, pos));
                    }
                }
                Effect::Portal { .. } | Effect::Entry { ty: 5 | 6, .. } | Effect::Entry { ty: 7, .. } => {
                    if let Effect::Entry { ty: 7, code, .. } = *e {
                        if !imoq_world::boss::ported(code) {
                            log(&format!("story: player {peer}'s {grp}.{ev}: boss {code}, not ported yet: their game's"));
                            // its drain's item comes from their game: credited where the server keeps their bag
                            // (on its stage: the step may run on the floor the warp takes them from)
                            for q in self.followers(peer) {
                                match self.conns.get(&q).and_then(|c| c.field).and_then(|k| self.fields.get_mut(&k)) {
                                    Some(f) if f.stage.is_some() => {
                                        f.credit_game_boss(q, code);
                                    }
                                    _ => {
                                        if let Some(o) = self.stories.get_mut(&q) {
                                            o.game_boss = Some(code);
                                        }
                                    }
                                }
                            }
                            continue;
                        }
                    }
                    let in_field = self.conns.get(&peer).and_then(|c| c.field).is_some_and(|k| self.fields.contains_key(&k));
                    let ownable_here = self.conns.get(&peer).and_then(|c| c.state).is_some_and(|s| s.area != 0);
                    // (a boss has a wait of its own, `make_entry`)
                    let moved_on = !matches!(*e, Effect::Entry { ty: 7, .. }) && self.story_moved_on(peer);
                    if in_field && !moved_on {
                        self.make_entry(peer, grp, ev, e);
                    } else if moved_on || ownable_here || self.stories.get(&peer).is_some_and(|o| o.facts.area != 0) {
                        // (the field may open here in a moment: its load's first steps come first)
                        if let Some(o) = self.stories.get_mut(&peer) {
                            o.held_entries.push((grp, ev, e.clone()));
                        }
                    }
                }
                Effect::Entry { .. } => {} // (characters, NPCs: the players' games; bosses: 7f)
                _ => log(&format!("story: player {peer}'s {grp}.{ev} gives {} (not applied yet)", story::effect_text(e))),
            }
        }
    }

    /// Their game is already in another place than the field the server has them in (it says so
    /// before its first kState from there): a scene that warps, as G163's dungeon to its ghost town.
    /// What a step makes then is for the place they're going to.
    fn story_moved_on(&self, peer: Peer) -> bool {
        let Some(here) = self.conns.get(&peer).and_then(|c| c.field).and_then(|k| self.fields.get(&k)).map(|f| f.place) else { return false };
        let Some([area, event, ..]) = self.stories.get(&peer).map(|o| o.ev_place) else { return false };
        (area == 1 || area == 2) && (area != here.area as i32 || event > 0 && here.zone < 0 && event != -(here.zone as i32))
    }

    /// An event's portal or enemies, made in the field the server runs for the story's owner.
    /// A player who leaves that field mid-fight (dropped out: a crash, a closed window; or gone
    /// from it: the party's wipe gates them out to town, a warp) leaves each step here whose enemy
    /// or boss still lives unplayed, so it plays again next time. Their game would never have
    /// saved it (a PS2 saves only in town), and the step after it waits for that enemy gone: kept
    /// played, the fight counted as won when they came back (data bug, 14.9, 2026-12-15; after a
    /// wipe, 2026-12-18).
    fn fights_left(&mut self, peer: Peer) {
        let Some(key) = self.conns.get(&peer).and_then(|c| c.field) else { return };
        let (Some(f), Some(o)) = (self.fields.get(&key), self.stories.get_mut(&peer)) else { return };
        let alive = f.story_enemies();
        let boss = f.zone.boss.as_ref().filter(|b| !b.down()).map(|b| b.code);
        for &(grp, ev, ty, code) in &o.fights {
            let lives = if ty == 7 { boss == Some(code) } else { alive.iter().any(|&(t, id)| t & (1 << ty) != 0 && id == code) };
            if lives && o.runner.story.event_bit(grp, imoq_world::story::step_bit(ev)) {
                o.runner.story.set_event_bit(grp, imoq_world::story::step_bit(ev), false);
                log(&format!("story: player {peer} left with {grp}.{ev}'s enemy {code} alive: it plays again next time"));
            }
        }
        o.fights.clear();
    }

    fn make_entry(&mut self, peer: Peer, grp: i32, ev: usize, e: &imoq_world::story::Effect) {
        use imoq_world::story::Effect;
        if let (Effect::Entry { ty, code, .. }, Some(o)) = (e, self.stories.get_mut(&peer)) {
            if !o.fights.contains(&(grp, ev, *ty, *code)) {
                o.fights.push((grp, ev, *ty, *code));
            }
        }
        match *e {
            Effect::Portal { ty, code, marker, param } => self.event_entry(peer, grp, ev, marker, |f, pos, _| f.event_portal(pos, ty, code, param)),
            Effect::Entry { ty: 7, code, .. } => {
                // ccBossEntryStart: at the player's place, facing their way, on its stage. The
                // event's step can come while they're still where the warp took them from (a
                // dungeon floor): held until they're on a boss stage (which `update_place` replays).
                let key = self.conns.get(&peer).and_then(|c| c.field);
                if !key.and_then(|k| self.fields.get(&k)).is_some_and(|f| f.stage.is_some()) {
                    if let Some(o) = self.stories.get_mut(&peer) {
                        if o.held_boss.is_none() {
                            log(&format!("story: player {peer}'s {grp}.{ev}: boss {code} waits for them on its stage"));
                        }
                        o.held_boss = Some((grp, ev, e.clone()));
                    }
                    return;
                }
                let Some(f) = self.fields.get_mut(&key.unwrap()) else { return };
                let Some((at, yaw)) = f.zone.players.iter().find(|p| p.id == peer as PlayerId).map(|p| (p.pos, p.yaw)) else { return };
                // (Corbenik's thread starts at its last stage, boss08_c.cpp, once event status 55 is 1)
                let last = code == 7 && self.stories.get(&peer).is_some_and(|o| o.runner.story.event_status(55) == 1);
                let Some(f) = self.fields.get_mut(&key.unwrap()) else { return };
                let outs = f.spawn_boss_at(code, at, yaw, last);
                log(&format!("story: player {peer}'s {grp}.{ev} brings boss {code} in"));
                self.deliver(outs);
            }
            Effect::Entry { code, marker, param, .. } => self.event_entry(peer, grp, ev, marker, |f, pos, yaw| f.event_enemies(code, param, pos, yaw)),
            _ => {}
        }
    }

    /// An event's entry at event position `marker`, made in the field the server runs for the
    /// story's owner (elsewhere their games make it).
    fn event_entry(&mut self, peer: Peer, grp: i32, ev: usize, marker: i32, make: impl FnOnce(&mut Field, [f32; 3], f32) -> Vec<Out>) {
        let Some(key) = self.conns.get(&peer).and_then(|c| c.field) else { return };
        let (Some(o), Some(f)) = (self.stories.get(&peer), self.fields.get_mut(&key)) else { return };
        let player = f.zone.players.iter().find(|p| p.id == peer as PlayerId).map_or(o.facts.kite, |p| p.pos);
        let Some((pos, dirc)) = o.entry_pos(marker, player) else {
            log(&format!("story: player {peer}'s {grp}.{ev}: an entry at event position {marker}, which no step set"));
            return;
        };
        let yaw = (dirc as f32).to_radians() - std::f32::consts::FRAC_PI_2;
        let outs = make(f, pos, yaw);
        self.deliver(outs);
    }

    /// What a step their game played gave Kite (7e1): gains in the field the server runs for them,
    /// if any (elsewhere their bag isn't the server's to judge).
    fn credit_gains(&mut self, peer: Peer, grp: i32, ev: usize, gains: &[(i32, i32, i32)]) {
        if gains.is_empty() {
            return;
        }
        let Some(key) = self.conns.get(&peer).and_then(|c| c.field) else {
            log(&format!("story: player {peer}'s {grp}.{ev} gives {gains:?} outside a field run here: their game's"));
            // (between two floors, the gift comes in the next: a short while only, as in a town it's theirs already)
            let until = self.frame + field::CREDIT_FRAMES * FRAMES_PER_STEP;
            if let Some(c) = self.conns.get_mut(&peer) {
                for &(cat, id, num) in gains {
                    for _ in 0..num.clamp(0, 99) {
                        c.gifts.push((field::Credit { any_of: vec![(cat as u8, id as u16)], until: 0, why: field::EVENT_GIFT }, until));
                    }
                }
            }
            return;
        };
        let Some(f) = self.fields.get_mut(&key) else { return };
        for &(cat, id, num) in gains {
            for _ in 0..num.min(99) {
                f.credit_for(peer, vec![(cat as u8, id as u16)], field::EVENT_GIFT, field::STORY_CREDIT_FRAMES);
            }
        }
        log(&format!("story: player {peer}'s {grp}.{ev} gives {gains:?}: credited in {}", f.name()));
    }

    /// A player's story as it runs here, kept: their connection's copy and their account's.
    fn keep_story(&mut self, peer: Peer) {
        let Some(o) = self.stories.get(&peer) else { return };
        let story = o.runner.story.clone();
        let Some(c) = self.conns.get_mut(&peer) else { return };
        if c.story.as_ref() == Some(&story) {
            return;
        }
        c.story = Some(story.clone());
        let Some(key) = c.key.clone().filter(|_| self.args.keep) else { return };
        let mut account = self.store.load(&key).unwrap_or(Account { key, ..Default::default() });
        account.story = hex(&story.capture());
        if self.store.save(&account).is_err() {
            log(&format!("characters: {}'s story couldn't be written", c.name));
        }
    }
}

fn main() {
    let words: Vec<String> = std::env::args().skip(1).collect();
    if words.first().is_some_and(|w| w == "--build-base") {
        let (Some(disc), None) = (words.get(1), words.get(3)) else { usage() };
        let out = words.get(2).map_or(build_base::DEFAULT, |w| w.as_str());
        if let Err(e) = build_base::run(disc.as_ref(), out.as_ref()) {
            eprintln!("imoq_mmo: {e}");
            std::process::exit(1);
        }
        return;
    }
    let mut args = args();
    if let Some(p) = args.log.as_ref().filter(|_| !args.check_start) {
        admin::open_log(p, args.log_mb, args.logs);
    }
    guard::log_panics();
    admin::catch_stop_signals(); // (a stop asked while it loads is taken at its first frame)
    match build_base::usable(&args.base, &args.data) {
        Ok(b) => args.base = b,
        Err(e) => {
            eprintln!("imoq_mmo: {e}");
            std::process::exit(1);
        }
    }
    if let Err(e) = imoq_data::disc::check(&args.base) {
        eprintln!("imoq_mmo: can't use the base {}: {e}\nMake it from your Quarantine disc image: imoq_mmo --build-base DISC.iso {}", args.base.display(), build_base::DEFAULT);
        std::process::exit(1);
    }
    let tables = match Tables::load(&args.base, &args.mods) {
        Ok(t) => Arc::new(t),
        Err(e) => {
            eprintln!("imoq_mmo: {e}");
            std::process::exit(1);
        }
    };
    if args.check_start {
        return; // (it could start; the data folder and the port are the running server's)
    }
    log(&format!("tables: {} skills, {} enemies, {} bosses", tables.skills.len(), tables.enemies.len(), tables.bosses.len()));
    let added = &tables.equipment.added;
    if !added.weapons.is_empty() {
        let names: Vec<&str> = added.weapons.values().filter_map(|w| w.name.as_deref()).collect();
        log(&format!("weapons from mods: {}: {}", names.len(), names.join(", ")));
    }
    for n in &added.notes {
        log(&format!("weapons from mods: {n}"));
    }
    let store = match Store::open(&args.data) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("imoq_mmo: can't use the data folder {}: {e}", args.data.display());
            std::process::exit(1);
        }
    };
    let (bind, port) = (args.bind, args.port);
    let mut s = match Server::new(tables, args, store) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("imoq_mmo: can't listen on {bind}:{port}: {e}");
            std::process::exit(1);
        }
    };
    log(&format!("{} listening on port {} (characters {})", s.args.name, s.args.port, match (s.args.keep, s.args.fresh) {
        (true, false) => "kept here",
        (true, true) => "kept here, new ones from a New Game",
        (false, _) => "players' own",
    }));
    if std::env::var_os("IMOQ_MMO_TEST_MERCY").is_some_and(|v| v != "0") {
        log("IMOQ_MMO_TEST_MERCY: players take no damage and their hits kill (a debug build's test runs)");
    }
    let data = s.args.data.clone();
    s.updates.at_start(&data);
    s.hooks = webhook::Hooks::open(&s.args);
    s.open_room();
    s.bridge = bridge::Bridge::open(&s.args);
    s.hooks.tell("The server is open.");
    s.load_bbs();
    s.start_scripts();
    s.start_panel();
    s.start_randomizer();
    log("console: help lists its commands; Ctrl-C stops cleanly");
    s.run();
    if s.updates.restart {
        let (program, console) = (s.updates.program(), s.console.take());
        drop(s); // (its port and its database let go)
        updates::Updates::relaunch(&program, console);
    }
}

impl Server {
    /// The mods made ready to send, if they can be. A game that got them has its own fingerprint (they're
    /// folders there): taken from then on too.
    fn shared_mods(args: &Args, content: Option<&mut content::Content>) -> Option<imoq_net::share::Share> {
        let with = content::of(&args.base, &args.mods)?.fingerprints.swap_remove(0);
        let (share, notes) = match share::pack(&args.mods, &with, args.mod_sharing_speed * 1000) {
            Ok(s) => s,
            Err(why) => {
                log(&format!("mods can't be sent to players: {why}. Players put them in themselves"));
                return None;
            }
        };
        for n in notes {
            log(&format!("mods for players: {n}"));
        }
        let mut share = share?;
        let content = content?;
        if args.content_id.is_some() {
            // (a player hosting: the mods by the names they have there, if these are all of them)
            if share.mods.split(", ").count() != content.mods.len() {
                log("mods can't be sent to players: one is a zip of packed files. Players put them in themselves");
                return None;
            }
            share.mods = content.mods.join(", ");
        }
        if !content.fingerprints.contains(&with) {
            content.fingerprints.push(with);
        }
        log(&format!("mods for players without them: {} ({:.1} MB), at up to {} KB a second", share.mods, share.archive.len() as f64 / 1e6, args.mod_sharing_speed));
        Some(share)
    }

    fn new(tables: Arc<Tables>, args: Args, store: Store) -> std::io::Result<Server> {
        let id = server_id(&args.data);
        let cfg = HostConfig { name: args.name.clone(), build: ONLINE_BUILD, max_guests: args.max_players, ..Default::default() };
        let mut host = Host::bind((args.bind, args.port), cfg)?;
        if args.websocket {
            let bind = args.ws_bind.unwrap_or(args.bind);
            let port = args.ws_port.unwrap_or(host.local_addr()?.port());
            match host.listen_websocket(&format!("{bind}:{port}")) {
                Ok(at) => log(&format!("WebSocket clients: ws://<this host>:{}/imoq", at.port())),
                Err(e) => log(&format!("WebSocket clients: can't listen on TCP port {port}: {e} (none taken)")),
            }
        }
        // The same online build, and (8b) the same game data: the base and the mods' shared files
        // (a player's game reading other tables than the server's would show other numbers).
        let mut content = match &args.content_id {
            // (what it plays with may be nothing a server reads: packed archives, an --assets folder)
            Some(id) => Some(content::Content { fingerprints: vec![id.clone()], mods: args.content_mods.split(", ").filter(|m| !m.is_empty()).map(str::to_string).collect() }),
            None => content::of(&args.base, &args.mods),
        };
        match &content {
            Some(c) => log(&format!("content {:.12}: mods players must have: {}{}", c.fingerprints[0], if c.mods.is_empty() { "none".into() } else { c.mods.join(", ") }, if args.any_content { " (not checked: --any-content)" } else { "" })),
            None => log("content: the base has no SYSTEM.CNF: players' game data isn't checked"),
        }
        // Players without the mods can get them here (share.rs).
        let share = if args.mod_sharing && !args.mods.is_empty() { Self::shared_mods(&args, content.as_mut()) } else { None };
        host.set_share(share, random_id());
        // (gap 1) listed on a lobby server, as the engine server is: The World's sign-in lists it
        if let Some(lobby) = &args.lobby {
            let listing = Listing {
                name: args.name.clone(),
                content: content.as_ref().and_then(|c| u32::from_str_radix(c.fingerprints[0].get(..8)?, 16).ok()).unwrap_or(0),
                mods: content.as_ref().map(|c| c.mods.join(", ")).unwrap_or_default(),
                ws: if args.websocket { args.public_ws.clone().unwrap_or_default() } else { String::new() },
                hosted: args.hosted,
            };
            match host.set_lobby(lobby, listing) {
                Ok(at) => log(&format!("lobby: listing \"{}\" on {at}", args.name)),
                Err(e) => log(&format!("lobby: can't find {lobby}: {e} (not listed)")),
            }
        }
        let updates = updates::Updates::new(args.update_url.as_deref(), args.update_ca.as_deref(), args.update_check, args.update_auto);
        let check = content.filter(|_| !args.any_content);
        host.check = Box::new(move |h| {
            if h.build != ONLINE_BUILD {
                return Err(imoq_net::VERSION_REFUSED.into());
            }
            match &check {
                Some(c) if !c.fingerprints.iter().any(|f| f == h.content) => {
                    let named = |m: &str| if m.is_empty() { "none".to_string() } else { m.to_string() };
                    Err(format!("different game data: mods the server plays with: {}; yours: {}", named(&c.mods.join(", ")), named(h.content_mods)))
                }
                _ => Ok(()),
            }
        });
        // a guest never speaks as a server
        // (kInfo too: the server sends it on with the name the player goes by here)
        // (nor is a muted player heard, or a command typed in the chat)
        let muted = roles::Muted::default();
        let (hush, permits) = (muted.clone(), args.permits.clone());
        host.relay_filter = Box::new(move |from, _, ch, d| ch != APP_CHANNEL || !d.first().is_some_and(|&t| t == proto::K_SERVER || t == proto::K_SERVE || t == proto::K_INFO || t == proto::K_STAFF || t == proto::K_MOVE) && hush.lets_through(from, d));
        // (nor does anyone get a blocked player's words)
        let blocks = safety::Blocks::default();
        let unheard = blocks.clone();
        host.reaches = Box::new(move |from, to, ch, d| ch != APP_CHANNEL || unheard.lets_through(from, to, d));
        host.id_fields = Box::new(proto::peer_fields);
        host.views_set_only = true; // (the server picks every player's view: none before it has)
        host.thinnable = Box::new(|ch, d| ch == APP_CHANNEL && d.first() == Some(&proto::K_STATE));
        let seed = u64::from_le_bytes(random_id()[..8].try_into().unwrap());
        let mut dirs = vec![args.base.clone()];
        dirs.extend(args.mods.iter().cloned());
        let events = match Events::load(&dirs) {
            Ok((e, _)) if !e.scripts.is_empty() => {
                log(&format!("story: {} event scripts: the server runs every player's story", e.scripts.len()));
                Some(Arc::new(e))
            }
            Ok(_) => {
                log("story: the base has no event scripts (TEXT/evtbl.json without bodies): players' games run their own");
                None
            }
            Err(e) => {
                log(&format!("story: the event scripts don't read ({e}): players' games run their own"));
                None
            }
        };
        Ok(Server {
            hooks: webhook::Hooks::default(),
            room: None,
            room_probe: None,
            slots: Default::default(),
            bridge: bridge::Bridge::default(),
            host,
            tables,
            args,
            store,
            id,
            conns: BTreeMap::new(),
            fields: BTreeMap::new(),
            floors_used: BTreeMap::new(),
            parties: BTreeMap::new(),
            bbs: Vec::new(),
            wanted: events.as_ref().map_or(BTreeMap::new(), |e| imoq_world::story::wanted_items(e)),
            events,
            stories: BTreeMap::new(),
            held_accounts: Vec::new(),
            offers: Vec::new(),
            moves: Vec::new(),
            held_picks: Vec::new(),
            codes: accounts::Codes::default(),
            discord_codes: accounts::Codes::default(),
            pending_effects: Vec::new(),
            frame: 0,
            seq: 0x4000_0000,
            seed,
            scripts: None,
            next_script_place: 0,
            console: None,
            ops: admin::Ops::new(),
            lobby_id: None,

            guard: guard::Guard::default(),
            looks: looks::Looks::default(),
            updates,
            panel: None,
            randomizer: None,
            permits,
            muted,
            blocks,
            lately: safety::Lately::default(),
        })
    }
}

#[cfg(test)]
mod tests;
