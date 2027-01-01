// The server with bot players over loopback, on made-up tables (no game data in the repository).
use super::*;
use imoq_world::layout;
use imoq_data::{Enemy as EnemyRow, Equipment, MonsterParam, MonsterSkills, Skill, Think};
use imoq_net::Guest;
use field::HEAL_FRAMES;

fn skill(name: &str, ty: i32, trigger: f32) -> Skill {
    Skill { name: Some(name.into()), atk: 20, hit: 100, ty, trigger_range: trigger, target_range: 45.0, dmg_rate: 100, level: 1, ..Default::default() }
}

fn tables() -> Arc<Tables> {
    let mut t = Tables::default();
    t.skills = vec![skill("NOTHING", 0, 0.0), skill("ATTACK", 1, 500.0)];
    let mut param = MonsterParam { max_hp: 60, max_pp: 50, p_def_pp: 10, m_def_pp: 10, ..Default::default() };
    param.base.name = Some("Goblin".into());
    param.base.ty = 0x20;
    param.base.level = 3;
    param.base.width = 60.0;
    param.elm.battle_ability = BattleAbility { p_atk: 40, p_def: 10, p_hit: 200, p_eva: 0, m_atk: 0, m_def: 10, m_hit: 100, m_eva: 0 };
    let think = Think { area: 10000.0, territory: 6000.0, view_range: 3000.0, atk_range_a: 0.0, atk_range_b: 200.0, atk_range_c: 300.0, attack_delay: 30, max_spd: 20.0, anm_spd: 1.0, target_type: 0 };
    let none = Skill { ty: -1, ..Default::default() };
    let skills = MonsterSkills { atc0: skill("hit", 1, 400.0), atc1: none.clone(), mag0: 0, mag1: 0, ski0: none.clone(), ski1: none };
    t.enemies = vec![EnemyRow { param, entry: Default::default(), think, skill: skills }];
    t.equipment.arm = vec![Equipment { name: Some("Wrist Band".into()), code: Some("G000".into()), ..Default::default() }];
    t.equipment.head = vec![Equipment::default()];
    t.equipment.body = vec![Equipment::default()];
    t.equipment.leg = vec![Equipment::default()];
    t.equipment.weapons[0] = vec![Equipment::default()];
    Arc::new(t)
}

fn test_args(data: &std::path::Path) -> Args {
    Args {
        bind: std::net::Ipv4Addr::LOCALHOST,
        port: 0,
        name: "Test".into(),
        data: data.to_owned(),
        population: 3,
        respawn_s: 1,
        backup_hours: 0.0,
        backups: 2,
        update_check: false,
        ..Args::default()
    }
}

fn server(tag: &str) -> Server {
    let data = std::env::temp_dir().join(format!("imoq_mmo_test_{tag}_{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&data);
    std::fs::create_dir_all(&data).unwrap();
    let args = Args { any_content: true, ..test_args(&data) };
    let store = Store::open(&data).unwrap();
    Server::new(tables(), args, store).unwrap()
}

fn info(name: &str) -> Vec<u8> {
    let mut d = vec![0u8; 95];
    d[0] = proto::K_INFO;
    d[22] = 0; // job
    d[23..25].copy_from_slice(&0i16.to_le_bytes());
    d[25..27].copy_from_slice(&5i16.to_le_bytes());
    d[27..29].copy_from_slice(&500i16.to_le_bytes());
    d[31..31 + name.len()].copy_from_slice(name.as_bytes());
    let elm: [i16; 16] = [80, 20, 200, 0, 20, 20, 100, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    for (k, v) in elm.iter().enumerate() {
        d[55 + 2 * k..57 + 2 * k].copy_from_slice(&v.to_le_bytes());
    }
    d
}

fn state(area: i8, zone: i32, pos: [f32; 3], time: u32) -> Vec<u8> {
    let mut d = vec![0u8; 44];
    d[0] = proto::K_STATE;
    d[2] = area as u8;
    d[3] = 0xFF;
    d[4..8].copy_from_slice(&zone.to_le_bytes());
    d[8] = 0xFF;
    d[9] = 0xFF;
    d[10..12].copy_from_slice(&500i16.to_le_bytes());
    d[14..18].copy_from_slice(&time.to_le_bytes());
    for k in 0..3 {
        d[18 + 4 * k..22 + 4 * k].copy_from_slice(&pos[k].to_le_bytes());
    }
    d[43] = 0xFF;
    d
}

/// Runs the server and the bot for up to `frames` frames until `done` holds on what the bot heard.
fn run(s: &mut Server, g: &mut Guest, heard: &mut Vec<(Peer, Vec<u8>)>, frames: u32, mut each: impl FnMut(&mut Guest, u32), done: impl Fn(&[(Peer, Vec<u8>)]) -> bool) -> bool {
    for i in 0..frames {
        if !s.held_picks.is_empty() {
            s.ops_frame(); // (as the server's loop: a character's other player sent away)
        }
        s.frame();
        each(g, i);
        for e in g.poll() {
            if let Event::Message { peer, channel: APP_CHANNEL, data, .. } = e {
                heard.push((peer, data));
            }
        }
        if done(heard) {
            return true;
        }
        std::thread::sleep(Duration::from_millis(1));
    }
    false
}

const ZONE: i32 = 12_034_056;

/// kSlotDo: the first slot's character.
const PICK_FIRST: [u8; 3] = [proto::K_SLOT_DO, proto::SLOT_PICK, 1];

#[test]
fn a_player_gets_a_field_its_enemies_and_their_experience() {
    let mut s = server("field");
    let addr = s.host.local_addr().unwrap();
    // (someone joined before, so the server's id for the player isn't their own game's for
    // themselves, 1: what names a player in a message must be told as the latter)
    let mut first = Guest::connect(addr, "First", ONLINE_BUILD, "f").unwrap();
    run(&mut s, &mut first, &mut Vec::new(), 30, |_, _| {}, |h| !h.is_empty());
    let mut g = Guest::connect(addr, "Kite", ONLINE_BUILD, "c").unwrap();
    let mut heard = Vec::new();
    // joining: kServer from the host, keeping characters (its id follows)
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(p, d)| *p == HOST && d[0] == proto::K_SERVER && d.len() == 18)));
    assert!(g.connected());

    // into a field: the server opens it as a virtual peer and serves it
    g.send(BROADCAST, APP_CHANNEL, &info("Kite"), true);
    let mut t = 1u32;
    let here = [1000.0f32, 2000.0, 50.0];
    let serve = proto::serve(true, &Place { area: 1, zone: ZONE, floor: -1, block: -1, story: -1 });
    assert!(run(
        &mut s,
        &mut g,
        &mut heard,
        600,
        |g, i| {
            if i % 3 == 0 {
                t += 50;
                g.send(BROADCAST, APP_CHANNEL, &state(1, ZONE, here, t), false);
            }
        },
        |h| h.iter().any(|(p, d)| *p != HOST && *d == serve)
    ));
    assert!(s.host.peers().iter().any(|(p, n)| n == "Kite" && *p != g.id as Peer), "the server numbers the player otherwise");
    let owner = heard.iter().find(|(_, d)| *d == serve).unwrap().0;
    assert!(heard.iter().any(|(p, d)| *p == owner && d[0] == proto::K_SERVER), "the field's peer says it is a server");

    // the kinds its game loaded (one unknown to the tables, dropped): enemies stream in
    let mut kinds = vec![proto::K_FIELD_KINDS];
    kinds.extend_from_slice(&ZONE.to_le_bytes());
    kinds.extend_from_slice(&[0xFF, 0xFF]);
    kinds.extend_from_slice(&48000f32.to_le_bytes());
    kinds.extend_from_slice(&48000f32.to_le_bytes());
    kinds.extend_from_slice(&[2, 0, 0, 0xFF, 0x07, 77, 0, 0xFF, 0x07]);
    g.send(owner, APP_CHANNEL, &kinds, true);
    // spawners lie away from the arrival and fill as circles open: the player walks to one
    run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |_| false);
    let spawner = s.fields.values().next().unwrap().spawners[0].pos;
    assert!(imoq_world::dist2d(spawner, here) >= field::SPAWN_NEAR - 1.0, "not on the arrival");
    assert!(s.fields.values().next().unwrap().zone.enemies.is_empty(), "nothing before a player comes near: {:?}", s.fields.values().next().unwrap().spawners.iter().map(|x| (x.kind, x.pos)).collect::<Vec<_>>());
    let here = spawner;
    let snapshot = |h: &[(Peer, Vec<u8>)]| h.iter().rev().find(|(p, d)| *p == owner && d[0] == proto::K_ENEMIES && d[1] >= 1).map(|(_, d)| d.clone());
    assert!(run(
        &mut s,
        &mut g,
        &mut heard,
        600,
        |g, i| {
            if i % 3 == 0 {
                t += 50;
                g.send(BROADCAST, APP_CHANNEL, &state(1, ZONE, here, t), false);
            }
        },
        |h| snapshot(h).is_some()
    ));
    let snap = snapshot(&heard).unwrap();
    assert_eq!(snap.len(), 12 + 34 * snap[1] as usize);
    assert_eq!(i32::from_le_bytes(snap[4..8].try_into().unwrap()), ZONE);
    assert!(u32::from_le_bytes(snap[8..12].try_into().unwrap()) > 0x4000_0000, "the seq starts high");
    let id = u16::from_le_bytes([snap[12], snap[13]]);
    let kind = i16::from_le_bytes([snap[14], snap[15]]);
    assert_eq!(kind, 0);

    // the enemies come and hit the player (an enemy's kAffect t 1 from the field's peer; its first
    // hit can miss for a while: 1200 frames weren't enough once in 500 runs)
    assert!(run(
        &mut s,
        &mut g,
        &mut heard,
        6000,
        |g, i| {
            if i % 3 == 0 {
                t += 50;
                g.send(BROADCAST, APP_CHANNEL, &state(1, ZONE, here, t), false);
            }
        },
        |h| h.iter().any(|(p, d)| *p == owner && Affect::parse(d).is_some_and(|a| a.t == proto::T_HIT))
    ));

    // the player hits enemy `id` until it dies: experience (kKilled) while it is still listed
    let dead_listed = |h: &[(Peer, Vec<u8>)]| {
        h.iter().any(|(p, d)| {
            *p == owner && d[0] == proto::K_ENEMIES && (0..d[1] as usize).any(|k| u16::from_le_bytes([d[12 + 34 * k], d[13 + 34 * k]]) == id && d[12 + 34 * k + 5] == 2 && d[12 + 34 * k + 4] == 10)
        })
    };
    assert!(run(
        &mut s,
        &mut g,
        &mut heard,
        3000,
        |g, i| {
            if i % 3 == 0 {
                t += 50;
                // stand on the enemy (the snapshots say where it is)
                g.send(BROADCAST, APP_CHANNEL, &state(1, ZONE, here, t), false);
            }
            if i % 20 == 0 {
                g.send(owner, APP_CHANNEL, &Affect { id, t: proto::T_HIT, p: [10, 1, 0] }.encode(), true);
            }
        },
        |h| h.iter().any(|(p, d)| *p == owner && Affect::parse(d).is_some_and(|a| a.t == proto::T_KILLED && a.id == id))
    ));
    assert!(dead_listed(&heard), "the dying enemy was listed dead, playing its death");
    assert!(heard.iter().any(|(p, d)| *p == owner && Affect::parse(d).is_some_and(|a| a.t == proto::T_SHOW_ONLY + proto::T_HIT && a.id == id && a.p[0] != 0)), "the hitter is told the server's number");
    assert!(
        heard.iter().any(|(_, d)| Affect::parse(d).is_some_and(|a| a.t == proto::T_SHOW_ONLY + proto::T_HIT && a.id == id && a.p[1] == proto::SHOWN_BY | g.id as i32 && a.p[2] == 0)),
        "the shown number says who hit (their own id in their game; not an AI member)"
    );
    run(&mut s, &mut g, &mut heard, 20, |_, _| {}, |_| false); // (a few snapshots more)
    let killed_at = heard.iter().position(|(_, d)| Affect::parse(d).is_some_and(|a| a.t == proto::T_KILLED && a.id == id)).unwrap();
    assert!(heard[killed_at..].iter().any(|(_, d)| d[0] == proto::K_ENEMIES && (0..d[1] as usize).any(|k| u16::from_le_bytes([d[12 + 34 * k], d[13 + 34 * k]]) == id)), "still listed after its experience");
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn characters_and_posts_are_kept() {
    let mut s = server("keep");
    let addr = s.host.local_addr().unwrap();
    let mut g = Guest::connect(addr, "Kite", ONLINE_BUILD, "c").unwrap();
    let mut heard = Vec::new();
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
    // the account: nothing kept yet
    let mut acc = vec![proto::K_ACCOUNT];
    acc.extend_from_slice(&[7u8; 16]);
    g.send(HOST, APP_CHANNEL, &acc, true);
    g.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_CHARACTER, proto::CHAR_NEW])));
    // the first upload, in parts
    let mut file = saves::valid_save("Kite");
    file[0x3000..0x5000].iter_mut().enumerate().for_each(|(i, b)| *b = (i % 251) as u8); // (the story's regions: anything)
    let parts = file.len().div_ceil(proto::CHAR_PART);
    for (i, c) in file.chunks(proto::CHAR_PART).enumerate() {
        g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_FIRST, i as u8, parts as u8][..], c].concat(), true);
    }
    assert!(run(&mut s, &mut g, &mut heard, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_CHARACTER, proto::CHAR_SAVED])));
    // a board post
    let post = [&[proto::K_BBS, 5][..], b"a@123", &[1], b"t", &[1], b"x", &[4], b"Kite", &[2, 0], b"hi"].concat();
    g.send(BROADCAST, APP_CHANNEL, &post, true);
    for _ in 0..200 {
        s.frame();
        g.poll();
        std::thread::sleep(Duration::from_millis(1));
    }
    assert_eq!(s.bbs.len(), 1);

    // (the name they went by in The World)
    let played = s.conns.values().find_map(|c| c.key.clone()).unwrap();
    assert_eq!(s.store.claim_name(&played, "Kite").as_deref(), Some("Kite"));

    // coming back: the kept character in parts, and the post
    let mut g2 = Guest::connect(addr, "den", ONLINE_BUILD, "c").unwrap();
    let mut heard2 = Vec::new();
    assert!(run(&mut s, &mut g2, &mut heard2, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
    g2.send(HOST, APP_CHANNEL, &acc, true);
    g2.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
    assert!(run(&mut s, &mut g2, &mut heard2, 1200, |_, _| {}, |h| h.iter().filter(|(_, d)| d[0] == proto::K_CHARACTER && d[1] == proto::CHAR_KEPT).count() == parts));
    let back: Vec<u8> = heard2.iter().filter(|(_, d)| d[0] == proto::K_CHARACTER && d[1] == proto::CHAR_KEPT).flat_map(|(_, d)| d[4..].to_vec()).collect();
    assert_eq!(back, file);
    assert!(heard2.iter().any(|(_, d)| *d == post));
    // on the desktop still (no kInfo yet): told their character's name, and known by it
    assert!(heard2.iter().any(|(_, d)| *d == [&[proto::K_NAMED, 4][..], b"Kite"].concat()));
    assert!(s.conns.values().any(|c| c.info.is_none() && c.name == "den" && Server::shown(c) == "Kite"));
    // a second "first" upload is refused
    for (i, c) in file.chunks(proto::CHAR_PART).enumerate() {
        g2.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_FIRST, i as u8, parts as u8][..], c].concat(), true);
    }
    assert!(run(&mut s, &mut g2, &mut heard2, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER && d[1] == proto::CHAR_REFUSED)));
    // the story is the first save's (milestone 7b): a save whose story moved on is kept, its story isn't
    let key = hex(&[7u8; 16]);
    let first_story = imoq_data::story::Story::from_file(&file).unwrap();
    assert_eq!(unhex(&s.store.load(&key).unwrap().story), Some(first_story.capture()));
    let mut later = file.clone();
    later[0x54F8 + 12 * 8 + 7] ^= 0x40; // event 12's complete mark
    assert_ne!(imoq_data::story::Story::from_file(&later).unwrap(), first_story);
    heard2.clear();
    for (i, c) in later.chunks(proto::CHAR_PART).enumerate() {
        g2.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_SAVE, i as u8, parts as u8][..], c].concat(), true);
    }
    assert!(run(&mut s, &mut g2, &mut heard2, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_CHARACTER, proto::CHAR_SAVED])));
    // ... but what their own game changes in it is theirs: a virus core and a Ryu Book found, kept in
    // the story too, so the save handed back at the next join has them
    let mut found = later.clone();
    (found[0xCFC + 1], found[0xCFC + 274]) = (2, 1);
    heard2.clear();
    for (i, c) in found.chunks(proto::CHAR_PART).enumerate() {
        g2.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_AUTO, i as u8, parts as u8][..], c].concat(), true);
    }
    assert!(run(&mut s, &mut g2, &mut heard2, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_CHARACTER, proto::CHAR_SAVED])));
    let kept = |s: &Server| { let a = s.store.load(&key).unwrap(); imoq_data::story::Story::from_capture(&unhex(&a.story).unwrap()).unwrap() };
    let st = kept(&s);
    assert_eq!([st.key_item(1), st.key_item(274)], [2, 1]);
    assert_eq!(st.event_word(12), first_story.event_word(12), "the story itself stays");
    // an account from before that: what its last save had comes back once, at the join
    let mut old = s.store.load(&key).unwrap();
    (old.story, old.own_taken) = (hex(&first_story.capture()), false);
    let mut again = old.clone();
    assert_eq!(s.kept_story(&mut again).unwrap().key_item(274), 1);
    assert!(again.own_taken && kept(&s).key_item(1) == 2);
    old.own_taken = true;
    assert_eq!(s.kept_story(&mut old).unwrap().key_item(274), first_story.key_item(274), "only once");
    let later = found;
    // (gap 4) judged as the engine's PC_CharacterCheck: another character, or out of the game's
    // ranges, is refused, and the kept save stays
    let refused = |h: &[(Peer, Vec<u8>)], why: &str| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER && d[1] == proto::CHAR_REFUSED && d[2..] == *why.as_bytes());
    for (bad, why) in [
        ({ let mut f = later.clone(); f[..5].copy_from_slice(b"Orca\0"); f }, "a different character than the one this server keeps"),
        ({ let mut f = later.clone(); f[0x7488 + 0x14..0x7488 + 0x18].copy_from_slice(&10_000_000i32.to_le_bytes()); f }, "more GP than the game allows (10000000)"),
    ] {
        heard2.clear();
        for (i, c) in bad.chunks(proto::CHAR_PART).enumerate() {
            g2.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_SAVE, i as u8, parts as u8][..], c].concat(), true);
        }
        assert!(run(&mut s, &mut g2, &mut heard2, 1200, |_, _| {}, |h| refused(h, why)), "{why}");
        assert_eq!(unhex(&s.store.load(&key).unwrap().save), Some(later.clone()));
    }
    let a = s.store.load(&key).unwrap();
    assert_eq!(unhex(&a.save), Some(later.clone()));
    let mut expected = first_story.clone();
    expected.take_players(&imoq_data::story::Story::from_file(&later).unwrap());
    assert!(unhex(&a.story) == Some(expected.capture()), "the server's story stays the first save's, but for the player's own things");
    assert!(s.conns.values().any(|c| c.story.as_ref() == Some(&expected)));
    // coming back again: the later save, with the server's story written into it (7d3)
    let mut g3 = Guest::connect(addr, "Kite", ONLINE_BUILD, "c").unwrap();
    let mut heard3 = Vec::new();
    assert!(run(&mut s, &mut g3, &mut heard3, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
    g3.send(HOST, APP_CHANNEL, &acc, true);
    g3.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
    assert!(run(&mut s, &mut g3, &mut heard3, 1200, |_, _| {}, |h| h.iter().filter(|(_, d)| d[0] == proto::K_CHARACTER && d[1] == proto::CHAR_KEPT).count() == parts));
    let back: Vec<u8> = heard3.iter().filter(|(_, d)| d[0] == proto::K_CHARACTER && d[1] == proto::CHAR_KEPT).flat_map(|(_, d)| d[4..].to_vec()).collect();
    assert_eq!(imoq_data::story::Story::from_file(&back).unwrap(), expected);
    assert!(back == expected.write_into(&file).unwrap(), "(the later save differed from the first only in its story)");
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn positions_stay_continuous_across_the_seam() {
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.zone.wrap = [48000.0, 48000.0];
    let p = Player::new(&t, 1, [32000.0, 100.0, 0.0], 5, 500, 50, Element::default(), Gear::default());
    f.enter(p);
    // the game reports y -64 as 47936 (its copy nearest Kite, across the seam)
    let pos = f.unwrap_pos(1, [32000.0, 47936.0, 0.0]);
    assert!((pos[1] - -64.0).abs() < 0.01, "{pos:?}");
    assert_eq!(f.unwrap_pos(1, [32010.0, 120.0, 0.0]), [32010.0, 120.0, 0.0]);
    // unknown size: as reported
    f.zone.wrap = [0.0; 2];
    assert_eq!(f.unwrap_pos(1, [1.0, 47936.0, 0.0])[1], 47936.0);
}

#[test]
fn the_server_keeps_hp_and_judges_changes() {
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    let mut p = Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default());
    p.hp = 400;
    f.enter(p);
    // first frame: kHp to the player
    let out = f.step();
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::hp(400, 500))));
    let hp = |f: &Field| f.zone.players[0].hp;
    // arriving, their game's changes count whatever they are
    f.take_hp_delta(1, 60, 3);
    assert_eq!(hp(&f), 460);
    f.take_hp_delta(1, -60, 0);
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    assert!(!f.arriving(1));
    f.take_hp_delta(1, -50, 0); // poison, say
    assert_eq!(hp(&f), 350);
    f.take_hp_delta(1, 100, 1); // a heal
    assert_eq!(hp(&f), 450);
    f.take_hp_delta(1, 100, 1); // another close after: taken, to the most
    assert_eq!(hp(&f), 500);
    f.take_hp_delta(1, -400, 0);
    f.take_hp_delta(1, 500, 1); // the 45 frames' healing is the most HP: 200 used, 300 left
    assert_eq!(hp(&f), 400);
    for _ in 0..HEAL_FRAMES {
        f.step();
    }
    f.take_hp_delta(1, 100, 1);
    assert_eq!(hp(&f), 500, "up to the most");
    f.take_hp_delta(1, 30, 2); // a revival while up: no
    assert_eq!(hp(&f), 500);
    f.take_hp_delta(1, -600, 0);
    assert_eq!(hp(&f), 0);
    f.take_hp_delta(1, 250, 2);
    assert_eq!(hp(&f), 250, "revived when down");
    f.take_hp_delta(1, 100, 3); // other gains: 5% of 500 = 25 at most
    assert_eq!(hp(&f), 275);
    let out = f.step();
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::hp(275, 500))));
    // a boss's drain: the server cuts to half (500 most: 275 stays 250), their game cuts too and
    // reports it; that loss isn't taken again, a later one is
    f.zone.players[0].hp = 250;
    f.drain_cut(1, 25);
    f.take_hp_delta(1, -25, 0);
    assert_eq!(hp(&f), 250, "the drain's loss, reported, absorbed");
    f.take_hp_delta(1, -40, 0);
    assert_eq!(hp(&f), 210, "another loss taken");
    f.drain_cut(1, 100);
    for _ in 0..field::DRAIN_CREDIT_FRAMES {
        f.step();
    }
    f.take_hp_delta(1, -10, 0);
    assert_eq!(hp(&f), 200, "a report long after isn't the drain's");
}

#[test]
fn a_field_holds_its_own_kinds_not_its_games() {
    use imoq_data::world::WordParam;
    let mut t = (*tables()).clone();
    let goblin = t.enemies[0].clone();
    t.enemies = vec![goblin.clone(), goblin.clone(), goblin.clone(), goblin];
    // keywords 1, 2, 3: field type 7 (attribute 0), level 1 and enemyOfs -9: rank 1
    let w = |id: i32, pri: i32| WordParam { word: Some(format!("W{id}")), id, pri, field_type: 7, dungeon_size: 0, weather: 0, ground: 0xFF, object: 0xFF, area_level: 1, enemy_ofs: -9, item_ofs: 0xFF, circle_ofs: 0xFF };
    t.world.words = vec![(0, vec![w(1, 900)]), (1, vec![w(2, 900)]), (2, vec![w(3, 900)])];
    t.world.enemy_lists = vec![vec![vec![0, 1, 2, 3]]];
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1_002_003, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    assert_eq!(f.own_kinds, vec![1, 2, 3]);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    // the game loaded 0 (not the field's) and 1 and 2, not 3: the field holds 1 and 2
    let out = f.take_kinds(1, &[(0, 0x7FF), (1, 0x7FF), (2, 0x7FF)], Default::default());
    assert_eq!(f.kinds, vec![(1, 0x7FF), (2, 0x7FF)]);
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("didn't load the field's kinds [3]"))), "{out:?}");
}

#[test]
fn boxes_hold_what_the_server_rolls() {
    use imoq_data::world::{BoxItem, WordParam};
    let mut t = (*tables()).clone();
    // keywords 1, 2, 3: field type 7 (attribute 0), level 1, itemOfs 0: boxes roll 10-14
    let w = |id: i32| WordParam { word: Some(format!("W{id}")), id, pri: 900, field_type: 7, dungeon_size: 0, weather: 0, ground: 0xFF, object: 0xFF, area_level: 1, enemy_ofs: -10, item_ofs: 0, circle_ofs: 0xFF };
    t.world.words = vec![(0, vec![w(1)]), (1, vec![w(2)]), (2, vec![w(3)])];
    t.world.enemy_lists = vec![vec![vec![0, 0, 0]]];
    let list = |base: i32| (0..130).map(|i| BoxItem { code: base + i, name: format!("I{}", base + i) }).collect::<Vec<_>>();
    t.world.boxes.normal = vec![list(0)];
    t.world.boxes.danger = vec![list(1000)];
    t.world.boxes.suka = vec![list(2000)];
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1_002_003, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    f.take_kinds(1, &[(0, 0x7FF)], Default::default());
    let (mut normal, mut danger) = (0, 0);
    for k in 0..200 {
        f.drops.clear();
        f.zone.events.push(imoq_world::Event::Dropped { enemy: 0, gimmick: k % 2, pos: [500.0, 0.0, 0.0], dir: 0.0 });
        f.step();
        let d = f.drops.last().expect("a box");
        let (code, _) = d.item.clone().expect("rolled");
        if k % 2 == 1 {
            assert!((2010..2015).contains(&code) && (0..3).contains(&d.trap), "{code} {}", d.trap);
        } else if code >= 1000 {
            assert!((1010..1015).contains(&code) && d.trap == -1);
            danger += 1;
        } else {
            assert!((10..15).contains(&code));
            normal += 1;
        }
    }
    assert!(danger > 0 && normal > danger * 3, "{normal} {danger}");
    // sent in the box's params, and the server's goes whatever the opener's game put in it
    f.drops.clear();
    f.zone.events.push(imoq_world::Event::Dropped { enemy: 0, gimmick: 0, pos: [500.0, 0.0, 0.0], dir: 0.0 });
    let out = f.step();
    let (code, name) = f.drops[0].item.clone().unwrap();
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::drop(0, 1, f.drops[0].num, [-1, code, -1, -1], [500.0, 0.0, 0.0], 0.0))));
    f.zone.players[0].pos = [450.0, 0.0, 0.0];
    let out = f.take_loot(1, &[], proto::Loot::Opened { item: 60, pos: [505.0, 0.0, 0.0], name: "Herb".into() });
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("not the server's"))), "{out:?}");
    let m = proto::loot_result(1, code, Some(1), &[(1, 1, 0)], &name).0;
    let got = out.iter().find_map(|o| if let Out::Naming { peer: 1, data, .. } = o { (data[1] == proto::LOOT_RESULT).then(|| data.clone()) } else { None }).expect("a result");
    assert_eq!((&got[4..8], &got[got.len() - name.len()..]), (&m[4..8], name.as_bytes()));
}

#[test]
fn circle_spots_hold_groups_and_portals_open_near() {
    use imoq_data::world::{FieldObjects, WordParam};
    let mut t = (*tables()).clone();
    t.enemies[0].entry.esize = 3;
    // keywords 1, 2, 3: field type 7, level 1, enemyOfs -10 (rank 0), circleOfs 1 (8 portals)
    let w = |id: i32| WordParam { word: Some(format!("W{id}")), id, pri: 900, field_type: 7, dungeon_size: 0, weather: 0, ground: 0, object: 0xFF, area_level: 1, enemy_ofs: -10, item_ofs: 0xFF, circle_ofs: 1 };
    t.world.words = vec![(0, vec![w(1)]), (1, vec![w(2)]), (2, vec![w(3)])];
    t.world.enemy_lists = vec![vec![vec![0, 0, 0]]];
    t.world.objects = vec![FieldObjects { covers: 7, ..Default::default() }; 11];
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1_002_003, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    f.take_kinds(1, &[(0, 0x7FF)], Default::default());
    let l = f.layout.clone().expect("laid out");
    assert_eq!(l.circles.len(), 16);
    assert_eq!(f.spawners.iter().filter(|s| s.kind == field::SpotKind::Portal).count(), 8);
    // the player stands at the start point: the free groups fill at once, 1-3 each on a ring
    f.zone.move_player(1, l.start, 0.0);
    f.step();
    for s in f.spawners.iter().filter(|s| s.kind == field::SpotKind::Group) {
        assert!((1..=3).contains(&s.members.len()), "{:?}", s.members);
    }
    assert!(f.spawners.iter().filter(|s| s.kind == field::SpotKind::Portal).all(|s| s.members.is_empty() && s.opens_at.is_none()));
    // beside a portal: it opens (kCircle to the player), and 50 frames on holds something
    let p = f.spawners.iter().position(|s| s.kind == field::SpotKind::Portal).unwrap();
    let at = f.spawners[p].pos;
    f.zone.move_player(1, [at[0] + 500.0, at[1], at[2]], 0.0);
    let out = f.step();
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::circle(at))));
    for _ in 0..field::PORTAL_FRAMES {
        f.step();
    }
    let s = &f.spawners[p];
    assert!(s.opens_at.is_none() && (s.filled || !s.members.is_empty()));
    // across the field's seam: the player's copy one field-height away still stands beside
    // another portal (the field wraps), and snapshots send its enemies in the player's copy
    f.zone.wrap = [layout::SIZE, layout::SIZE];
    let q = f.spawners.iter().rposition(|s| s.kind == field::SpotKind::Portal).unwrap();
    assert_ne!(p, q);
    let at = f.spawners[q].pos;
    let beside = [at[0] + 500.0, at[1] - layout::SIZE, at[2]];
    f.zone.move_player(1, beside, 0.0);
    let out = f.step();
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::circle(at))));
    for _ in 0..field::PORTAL_FRAMES {
        f.step();
    }
    if let Some(&e) = f.spawners[q].members.first() {
        let pos = f.zone.enemies.iter().find(|x| x.id == e).unwrap().pos;
        let snap = f.snapshot(1, 0).unwrap();
        // entries of 34 bytes after the 12-byte header: the id first, the position at 14
        let sent = snap[12..].chunks(34).find(|c| u16::from_le_bytes([c[0], c[1]]) == field::wire_id(e)).expect("in the snapshot");
        let y = f32::from_le_bytes(sent[18..22].try_into().unwrap());
        assert!((y - (pos[1] - layout::SIZE)).abs() < 1.0, "{y} vs {:?}", pos);
    }
}

#[test]
fn the_server_keeps_conditions_and_judges_reports() {
    use imoq_world::cond::{Note, CLAIM_CURE, CLAIM_SKILL};
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    let sent = |out: &[Out]| out.iter().filter_map(|o| if let Out::To { peer: 1, data, .. } = o { (data[0] == proto::K_COND).then(|| Note::parse(&data[1..]).unwrap()) } else { None }).last();
    // no kCond before their first report
    assert!(sent(&f.step()).is_none());
    // their first, as they came: poisoned and hasted
    let mut n = Note::default();
    n.cond[13] = 3000;
    n.cond[15] = 900;
    n.speed_value = 1.75;
    f.take_cond_up(1, 0, &n);
    let back = sent(&f.step()).expect("kCond after their report");
    assert_eq!(back.sig(), n.sig());
    assert_eq!(f.zone.players[0].ct.poison, 2999); // (run down here too)
    // poison gone with no cure claimed: not taken
    let mut cured = n;
    cured.cond[13] = 0;
    f.take_cond_up(1, 0, &cured);
    assert!(f.zone.players[0].ct.poison > 0);
    // with a cure: taken
    f.take_cond_up(1, CLAIM_CURE, &cured);
    assert_eq!(f.zone.players[0].ct.poison, 0);
    // a raised attack with no skill claimed: not taken; with one: taken, and in their stats
    let attack = f.zone.players[0].real.battle_ability.p_atk;
    let mut buff = cured;
    buff.temp[0] = 50;
    buff.time[0] = 900;
    f.take_cond_up(1, 0, &buff);
    assert_eq!(f.zone.players[0].ct.temp.battle_ability.p_atk, 0);
    f.take_cond_up(1, CLAIM_SKILL, &buff);
    assert_eq!(f.zone.players[0].ct.temp.battle_ability.p_atk, 50);
    assert_eq!(f.zone.players[0].real.battle_ability.p_atk, attack + 50);
    // a new ailment is taken always; a down player's are cleared
    let mut sleep = buff;
    sleep.cond[9] = 400;
    f.take_cond_up(1, 0, &sleep);
    assert_eq!(f.zone.players[0].ct.sleep, 400);
    f.zone.players[0].hp = 0;
    f.step();
    assert_eq!(f.zone.players[0].ct, imoq_world::cond::State::default());
}

#[test]
fn data_drain_boxes_and_rolls() {
    let mut t = (*tables()).clone();
    // Data Drain is skill 2; kinds 0 and 1 are one race, 0 its first (what 1 drains into)
    t.skills.push(skill("Data Drain", 2, 2000.0));
    let goblin = t.enemies[0].clone();
    t.enemies = vec![goblin.clone(), goblin];
    t.races = vec![imoq_data::Race { func: None, race_num: 2 }];
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let id = f.zone.spawn(1, [300.0, 0.0, 0.0], 0.5).unwrap();
    let drain = |f: &mut Field, id| f.take_affect(1, &Affect { id: field::wire_id(id), t: proto::T_DRAIN, p: [0; 3] });
    // protection whole: refused
    let out = drain(&mut f, id);
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("protection not broken"))), "{out:?}");
    assert!(f.zone.enemies.iter().any(|e| e.id == id));
    // broken: the drained kind stands there, held at dead 1 for 60 frames (a race's first kind)
    f.zone.enemies.iter_mut().find(|e| e.id == id).unwrap().pp_count = 200;
    drain(&mut f, id);
    assert!(!f.zone.enemies.iter().any(|e| e.id == id));
    let e = f.zone.enemies.last().unwrap();
    assert_eq!((e.kind, e.dead, e.drain_cnt, e.pos), (0, 1, 60, [300.0, 0.0, 0.0]));
    assert!((e.yaw() - 0.5).abs() < 1e-5);
    assert!(e.drained_kind);
    let new = e.id;
    let snap = f.snapshot(1, 1).unwrap();
    assert_eq!(snap[12 + 5], 1, "shown held");
    let out = f.step();
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("Data Drained"))));
    for _ in 0..60 {
        f.step();
    }
    assert_eq!(f.zone.enemies.iter().find(|e| e.id == new).unwrap().dead, 0);

    // a dead enemy's box: sent to the player, kept until opened
    f.zone.events.push(imoq_world::Event::Dropped { enemy: new, gimmick: 1, pos: [500.0, 0.0, 0.0], dir: 0.0 });
    let out = f.step();
    let trap = f.drops.last().map_or(-9, |d| d.trap);
    assert!((0..3).contains(&trap), "a Risky Treasure's trap");
    let drop = proto::drop(1, 1, 1, [-1, -1, trap, -1], [500.0, 0.0, 0.0], 0.0);
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == drop)), "{out:?}");
    assert_eq!(f.drops.len(), 1);
    // opened where the server left none: refused
    let out = f.take_loot(1, &[], proto::Loot::Opened { item: 60, pos: [2000.0, 0.0, 0.0], name: "Herb".into() });
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("refused"))));
    // opened there (the player near): offered, chosen, won
    f.zone.players[0].pos = [450.0, 0.0, 0.0];
    let out = f.take_loot(1, &[], proto::Loot::Opened { item: 60, pos: [505.0, 0.0, 0.0], name: "Herb".into() });
    // (nobody to roll against: their box opens and it's theirs, with no offer)
    let loot: Vec<u8> = out.iter().filter_map(|o| if let Out::To { data, .. } = o { (data[0] == proto::K_LOOT).then(|| data[1]) } else { None }).collect();
    assert_eq!(loot, vec![proto::LOOT_GONE], "{out:?}");
    assert!(f.drops.is_empty());
    let (result, ids) = out.iter().find_map(|o| if let Out::Naming { peer: 1, data, ids } = o { (data[1] == proto::LOOT_RESULT).then(|| (data.clone(), ids.clone())) } else { None }).expect("a result");
    assert_eq!(i32::from_le_bytes([result[4], result[5], result[6], result[7]]), 60);
    assert_eq!(ids.first(), Some(&(8, 1)), "the player won (byte 8, written per receiver)");
    assert!(f.rolls.is_empty());
}

#[test]
fn a_field_box_is_rolled_for_by_the_openers_party_alone() {
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    // 1 and 2 are a party (with 9, who is elsewhere); 3 plays alone in the same field
    for id in 1..=3 {
        f.enter(Player::new(&t, id, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    }
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let to = |out: &[Out], peer: Peer, kind: u8| out.iter().filter(|o| matches!(o, Out::To { peer: p, data, .. } if *p == peer && data[0] == proto::K_LOOT && data[1] == kind)).count();
    let results = |out: &[Out], peer: Peer| out.iter().filter(|o| matches!(o, Out::Naming { peer: p, data, .. } if *p == peer && data[1] == proto::LOOT_RESULT)).count();
    let drop_box = |f: &mut Field| {
        f.zone.events.push(imoq_world::Event::Dropped { enemy: 1, gimmick: 0, pos: [300.0, 0.0, 0.0], dir: 0.0 });
        f.step();
        assert_eq!(f.drops.last().unwrap().told.len(), 3, "all three games have the box");
    };
    let open = || proto::Loot::Opened { item: 60, pos: [300.0, 0.0, 0.0], name: "Herb".into() };

    // a party member opens it: both members are offered it, the third only sees it open
    drop_box(&mut f);
    let out = f.take_loot(2, &[1, 9], open());
    assert_eq!([1, 2, 3, 9].map(|p| to(&out, p, proto::LOOT_OFFER)), [1, 1, 0, 0]);
    assert_eq!([1, 2, 3, 9].map(|p| to(&out, p, proto::LOOT_GONE)), [0, 0, 1, 0]);
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 3, data, .. } if data[1] == proto::LOOT_GONE && data[4] == 4)));
    let id = f.rolls[0].id;
    assert_eq!(f.rolls[0].players, vec![2, 1]);
    // the third's choice doesn't count, and the result is the party's
    f.take_loot(3, &[], proto::Loot::Choice { id, choice: 1 });
    f.take_loot(1, &[2, 9], proto::Loot::Choice { id, choice: 2 });
    let out = f.take_loot(2, &[1, 9], proto::Loot::Choice { id, choice: 1 });
    assert!(f.rolls.is_empty());
    assert_eq!([1, 2, 3].map(|p| results(&out, p)), [1, 1, 0]);

    // the one alone opens the next: theirs alone, the party sees it open
    drop_box(&mut f);
    let out = f.take_loot(3, &[], open());
    // (nobody to roll against: no offer, the item is theirs at once)
    assert_eq!([1, 2, 3].map(|p| to(&out, p, proto::LOOT_OFFER)), [0, 0, 0]);
    assert_eq!([1, 2, 3].map(|p| to(&out, p, proto::LOOT_GONE)), [1, 1, 1]);
    assert_eq!([1, 2, 3].map(|p| results(&out, p)), [0, 0, 1]);
    assert!(f.rolls.is_empty());

    // a party whose other member isn't in the field: the same
    drop_box(&mut f);
    let out = f.take_loot(3, &[9], open());
    assert_eq!((to(&out, 3, proto::LOOT_OFFER), results(&out, 3)), (0, 1));
}

#[test]
fn the_server_keeps_sp_and_wants_skills_paid_for() {
    let mut t = (*tables()).clone();
    let mut fire = skill("Rai Rom", 2, 600.0);
    fire.cost = 12;
    t.skills.push(fire); // skill 2
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    let mut p = Player::new(&t, 1, [0.0; 3], 5, 500, 60, Element::default(), Gear::default());
    p.max_sp = 100;
    f.enter(p);
    let out = f.step();
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::sp(60, 100))));
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let sp = |f: &Field| f.zone.players[0].sp;
    let id = f.zone.spawn(0, [200.0, 0.0, 0.0], 0.0).unwrap();
    let hit = |f: &mut Field, skill| f.take_affect(1, &Affect { id: field::wire_id(id), t: proto::T_HIT, p: [10, skill, 0] });
    // a skill not paid for: refused (shown a miss)
    let out = hit(&mut f, 2);
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("not paid for"))), "{out:?}");
    // an AI party member's (BlackRose's) skill: its SP is its own, so taken, up to AI_SKILL_HITS a window
    let ai = |f: &mut Field| f.take_affect(1, &Affect { id: field::wire_id(id), t: proto::T_HIT, p: [10, 2, field::AI_MEMBER] });
    for _ in 0..field::AI_SKILL_HITS {
        let out = ai(&mut f);
        assert!(!out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("not paid for"))), "{out:?}");
    }
    let out = ai(&mut f);
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("not paid for"))), "{out:?}");
    f.hp.get_mut(&1).unwrap().ai_hits.clear();
    // the attack costs nothing: taken
    let out = hit(&mut f, 1);
    assert!(!out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("not paid for"))));
    // the wrong cost: not taken; the right one: taken, and its hits with it
    f.take_sp_delta(1, -5, proto::SP_SPEND, 2);
    assert_eq!(sp(&f), 60);
    f.take_sp_delta(1, -12, proto::SP_SPEND, 2);
    assert_eq!(sp(&f), 48);
    let out = hit(&mut f, 2);
    assert!(!out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("not paid for"))), "{out:?}");
    // a loss is taken; a gain beyond what the server's copy regenerated isn't
    f.take_sp_delta(1, -8, proto::SP_LOSS, -1);
    assert_eq!(sp(&f), 40);
    f.zone.players[0].sp = 40;
    let credit = f.hp[&1].sp_credit;
    f.take_sp_delta(1, credit + 30, proto::SP_OTHER, -1);
    assert_eq!(sp(&f), 40 + credit);
    // an item's: up to the most SP in 45 frames
    f.take_sp_delta(1, 30, proto::SP_ITEM, -1);
    assert_eq!(sp(&f), (70 + credit).min(100));
    // and the server's word goes back
    let out = f.step();
    let now = sp(&f);
    assert!(out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::sp(now, 100))));
}

#[test]
fn item_claims_need_the_item_used() {
    let mut t = (*tables()).clone();
    // 10:0 casts skill 1 (a Health Drink's Repth); 10:18 gives SP (Mage's Soul)
    t.items[0] = (0..19).map(|i| imoq_data::Item { name: Some(format!("R{i}")), skill_id: if i == 0 { 1 } else { -1 }, price: 1, code: None }).collect();
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let (drink, soul) = ((10u8, 0u16), (10u8, 18u16));
    let logged = |out: &[Out], s: &str| out.iter().any(|o| matches!(o, Out::Log(l) if l.contains(s)));
    let paid = |f: &Field| f.hp[&1].paid.iter().any(|&(s, _)| s == 1);
    f.take_inventory(1, &[(drink, 3), (soul, 2)]);
    // a skill an item cast waits for the item's use, then is paid for
    f.take_sp_delta(1, 0, proto::SP_SCROLL, 1);
    assert!(!paid(&f));
    let out = f.take_inventory(1, &[(drink, 2), (soul, 2)]);
    assert!(logged(&out, "used item 10:0 for skill 1"), "{out:?}");
    assert!(paid(&f));
    // the use first, the claim after: paid at once
    f.hp.get_mut(&1).unwrap().paid.clear();
    f.take_inventory(1, &[(drink, 1), (soul, 2)]);
    let out = f.take_sp_delta(1, 0, proto::SP_SCROLL, 1);
    assert!(logged(&out, "used item 10:0 for skill 1") && paid(&f), "{out:?}");
    // an item's SP with no item used: not taken, refused once it has waited
    f.zone.players[0].sp = 10;
    f.take_sp_delta(1, 30, proto::SP_ITEM, -1);
    assert_eq!(f.zone.players[0].sp, 10);
    let mut refused = false;
    for _ in 0..=field::USE_FRAMES {
        refused |= logged(&f.step(), "30 SP from an item with no item used: refused");
    }
    assert!(refused);
    assert!(f.bags[&1].claims.is_empty());
    // a drink used doesn't give SP; a soul used does
    f.take_sp_delta(1, 20, proto::SP_ITEM, -1);
    f.take_inventory(1, &[(soul, 2)]);
    assert_eq!(f.zone.players[0].sp, 10);
    let out = f.take_inventory(1, &[(soul, 1)]);
    assert!(logged(&out, "used item 10:18 for 20 SP"), "{out:?}");
    assert_eq!(f.zone.players[0].sp, 30);
    // SP a skill or condition gave needs no item (up to the most in 45 frames)
    f.take_sp_delta(1, 5, proto::SP_GIVEN, -1);
    assert_eq!(f.zone.players[0].sp, 35);
}

#[test]
fn a_change_of_body_alone_reaches_the_others() {
    let mut s = server("body_alone");
    let addr = s.host.local_addr().unwrap();
    let mut gs: Vec<Guest> = ["Sabriel", "Razexic"].iter().map(|n| Guest::connect(addr, n, ONLINE_BUILD, "c").unwrap()).collect();
    let mut told: Vec<(u8, u8)> = Vec::new(); // the body and a colour Razexic's game was told of, each time
    let mut t = 1u32;
    let mut run = |s: &mut Server, gs: &mut Vec<Guest>, told: &mut Vec<(u8, u8)>| {
        for _ in 0..150 {
            s.frame();
            for (k, g) in gs.iter_mut().enumerate() {
                t += 50;
                if g.connected() {
                    g.send(BROADCAST, APP_CHANNEL, &state(0, 0, [0.0; 3], t), false);
                }
                for e in g.poll() {
                    if let Event::Message { channel: APP_CHANNEL, data, .. } = e {
                        if k == 1 && data[0] == proto::K_INFO && data[31..].starts_with(b"Sabriel") {
                            told.push((data[1], data[2]));
                        }
                    }
                }
            }
            std::thread::sleep(Duration::from_millis(1));
        }
    };
    run(&mut s, &mut gs, &mut told);
    gs[1].send(BROADCAST, APP_CHANNEL, &info("Razexic"), true);
    let mut look = info("Sabriel");
    let mut want = Vec::new();
    for (body, colour) in [(13, 0), (10, 0), (10, 30)] {
        (look[1], look[2]) = (body, colour);
        gs[0].send(BROADCAST, APP_CHANNEL, &look, true);
        run(&mut s, &mut gs, &mut told);
        want.push((body, colour));
        told.dedup();
        assert_eq!(told, want);
    }
    // the same again isn't news
    let before = told.len();
    gs[0].send(BROADCAST, APP_CHANNEL, &look, true);
    run(&mut s, &mut gs, &mut told);
    assert_eq!(told.len(), before);
}

#[test]
fn a_box_is_left_on_the_floor_under_it() {
    // a platform 100 high round 3000,3000, as in the dungeons' raised portal rooms
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    let top = |x: f32, y: f32| [3000.0 + x, 3000.0 + y, 100.0];
    let tris = [[top(-900.0, -900.0), top(900.0, -900.0), top(900.0, 900.0)], [top(-900.0, -900.0), top(900.0, 900.0), top(-900.0, 900.0)]];
    let mesh = imoq_data::world::HitMesh { name: "HIT_test".into(), tris: tris.into_iter().map(|v| (v, 0xE0_0FEF)).collect() };
    let model = imoq_world::collide::Model { mesh: Arc::new(imoq_world::collide::Mesh::new(&mesh)), pos: [0.0; 3] };
    f.zone.terrain = Some(Arc::new(imoq_world::collide::Terrain::floor(vec![model])));
    f.enter(Player::new(&t, 1, [3000.0, 3000.0, 0.0], 5, 500, 50, Element::default(), Gear::default()));
    f.staff_box(1, false, None).unwrap();
    assert!((f.drops[0].pos[2] - 100.0).abs() < 0.1, "{:?}", f.drops[0].pos);
    // no floor there: where it was
    f.zone.players[0].pos = [9000.0, 9000.0, 40.0];
    f.staff_box(1, false, None).unwrap();
    assert_eq!(f.drops[1].pos[2], 40.0);
}

#[test]
fn a_tarots_condition_waits_for_the_tarot_used() {
    // The Hanged Man (11:37) casts skill 157, paralysis: it lands before the bag shows it gone
    let mut t = (*tables()).clone();
    t.skills.resize(158, imoq_data::Skill::default());
    t.skills[157] = skill("Paralysis", 0x20000, 600.0);
    t.skills[157].cost = 10;
    t.items[1] = (0..38).map(|i| imoq_data::Item { name: Some(format!("T{i}")), skill_id: if i == 37 { 157 } else { -1 }, price: 1, code: None }).collect();
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let id = f.zone.spawn(0, [200.0, 0.0, 0.0], 0.0).unwrap();
    let logged = |out: &[Out], s: &str| out.iter().any(|o| matches!(o, Out::Log(l) if l.contains(s)));
    let lands = Affect { id: field::wire_id(id), t: 0x12, p: [0, 157, 0] };
    let tarot = (11u8, 37u16);
    f.take_inventory(1, &[(tarot, 3)]);
    f.take_sp_delta(1, 0, proto::SP_SCROLL, 157);
    assert!(f.take_affect(1, &lands).is_empty(), "it waits");
    assert_eq!(f.zone.enemies[0].cond_bits() & 1, 0);
    let out = f.take_inventory(1, &[(tarot, 2)]);
    assert!(logged(&out, "condition skill 157") && logged(&out, "Ailment"), "{out:?}");
    // no tarot used: refused with its claim
    f.hp.get_mut(&1).unwrap().paid.clear();
    f.take_sp_delta(1, 0, proto::SP_SCROLL, 157);
    f.take_affect(1, &lands);
    let mut refused = false;
    for _ in 0..=field::USE_FRAMES + 30 {
        refused |= logged(&f.step(), "skill 157 on enemy");
    }
    assert!(refused && f.bags[&1].held.is_empty());
    // and with nothing claimed, at once
    assert!(logged(&f.take_affect(1, &lands), "not paid for"));
}

#[test]
fn items_gained_in_a_field_need_a_source() {
    let mut t = (*tables()).clone();
    t.skills.push(skill("Data Drain", 2, 2000.0));
    t.enemies[0].param.item = [(10 << 16) | 5, (10 << 16) | 6, (11 << 16) | 1];
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let herb = (10u8, 0u16);
    let takes = |out: &[Out]| out.iter().filter_map(|o| if let Out::To { peer: 1, data, .. } = o { (data[0] == proto::K_TAKE_ITEM).then(|| data.clone()) } else { None }).collect::<Vec<_>>();
    // the first report is what they brought
    let out = f.take_inventory(1, &[(herb, 3), ((6, 2), 1)]);
    assert!(takes(&out).is_empty());
    assert_eq!(f.bags[&1].items[&herb], 3);
    // a loss is taken; a gain from nothing here is taken back
    let out = f.take_inventory(1, &[(herb, 2), ((6, 2), 1)]);
    assert!(takes(&out).is_empty());
    let out = f.take_inventory(1, &[(herb, 4), ((6, 2), 1)]);
    assert_eq!(takes(&out), vec![proto::take_item(herb, 2)]);
    assert_eq!(f.bags[&1].items[&herb], 2);
    // a roll won covers its item, once
    f.credit(1, vec![herb], "a roll won");
    let out = f.take_inventory(1, &[(herb, 4), ((6, 2), 1)]);
    assert_eq!(takes(&out), vec![proto::take_item(herb, 1)]);
    assert_eq!(f.bags[&1].items[&herb], 3);
    // a Data Drain covers one of the drained kind's three items
    let id = f.zone.spawn(0, [300.0, 0.0, 0.0], 0.0).unwrap();
    f.zone.enemies.iter_mut().find(|e| e.id == id).unwrap().pp_count = 200;
    f.take_affect(1, &Affect { id: field::wire_id(id), t: proto::T_DRAIN, p: [0; 3] });
    let out = f.take_inventory(1, &[(herb, 3), ((6, 2), 1), ((10, 6), 1), ((11, 1), 1)]);
    assert_eq!(takes(&out), vec![proto::take_item((11, 1), 1)], "one of the three, not two");
    // credits run out
    f.credit(1, vec![herb], "a roll won");
    for _ in 0..field::CREDIT_FRAMES {
        f.zone.frame += 1;
    }
    let out = f.take_inventory(1, &[(herb, 4), ((6, 2), 1), ((10, 6), 1)]);
    assert_eq!(takes(&out), vec![proto::take_item(herb, 1)]);
}

/// Gifts the players' games give where the server can't see their source: a story scene's (credited
/// when its step is sent, for as long as a scene runs) and the Data Drain of a boss their game runs.
#[test]
fn a_scenes_gift_and_a_game_bosss_drain_are_credited() {
    let mut tt = (*tables()).clone();
    let mut boss = MonsterParam::default();
    boss.item[0] = (15 << 16) | 70;
    tt.bosses = vec![MonsterParam::default(), boss];
    let t = Arc::new(tt);
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let takes = |out: &[Out]| out.iter().filter_map(|o| if let Out::To { peer: 1, data, .. } = o { (data[0] == proto::K_TAKE_ITEM).then(|| data.clone()) } else { None }).collect::<Vec<_>>();
    f.take_inventory(1, &[((10, 0), 1)]);
    assert!(f.credit_game_boss(1, 1));
    assert!(!f.credit_game_boss(1, 9), "no such boss");
    f.credit_for(1, vec![(15, 43)], "an event", field::STORY_CREDIT_FRAMES);
    // a long scene: past the usual window
    f.zone.frame += field::CREDIT_FRAMES * 3;
    let out = f.take_inventory(1, &[((10, 0), 1), ((15, 70), 1), ((15, 43), 1), ((15, 273), 1)]);
    assert!(takes(&out).is_empty(), "all covered (the drain's Ryu Book too)");
    let out = f.take_inventory(1, &[((10, 0), 1), ((15, 70), 1), ((15, 43), 1), ((15, 273), 1), ((15, 274), 1)]);
    assert_eq!(takes(&out), vec![proto::take_item((15, 274), 1)], "one book a drain");
    // what hasn't come yet goes with them to the next place, a gift or a drain's item
    f.credit(1, vec![(10, 1)], "a Data Drain");
    f.credit_for(1, vec![(12, 24)], field::EVENT_GIFT, field::STORY_CREDIT_FRAMES);
    f.zone.frame += 10;
    let left = f.gifts_left(1);
    let owed = |k| left.iter().find(|(c, _)| c.any_of == vec![k]).map(|(_, frames)| *frames);
    assert_eq!(owed((12, 24)), Some(field::STORY_CREDIT_FRAMES - 10));
    assert_eq!(owed((10, 1)), Some(field::CREDIT_FRAMES - 10));
}

/// kState in a dungeon: floor and room.
fn dungeon_state(zone: i32, floor: i8, block: i8, pos: [f32; 3], time: u32) -> Vec<u8> {
    let mut d = state(2, zone, pos, time);
    d[8] = floor as u8;
    d[9] = block as u8;
    d
}

#[test]
fn a_party_shares_a_dungeon_floor_and_strangers_get_their_own() {
    let mut s = server("dungeon");
    let addr = s.host.local_addr().unwrap();
    let names = ["Kite", "BlackRose", "Mia"];
    let mut gs: Vec<Guest> = names.iter().map(|n| Guest::connect(addr, n, ONLINE_BUILD, "c").unwrap()).collect();
    let mut heard: Vec<Vec<(Peer, Vec<u8>)>> = vec![Vec::new(); 3];
    let mut blocks = [1i8, 1, 1];
    let mut t = 1u32;
    // runs everyone until `done` holds on what they heard
    let mut run_all = |s: &mut Server, gs: &mut Vec<Guest>, heard: &mut Vec<Vec<(Peer, Vec<u8>)>>, blocks: &[i8; 3], frames: u32, done: &dyn Fn(&[Vec<(Peer, Vec<u8>)>]) -> bool| {
        for i in 0..frames {
            s.frame();
            for (k, g) in gs.iter_mut().enumerate() {
                if g.connected() && i % 3 == 0 {
                    t += 50;
                    g.send(BROADCAST, APP_CHANNEL, &dungeon_state(ZONE, 0, blocks[k], [30000.0, 30000.0, 0.0], t), false);
                }
                for e in g.poll() {
                    if let Event::Message { peer, channel: APP_CHANNEL, data, .. } = e {
                        heard[k].push((peer, data));
                    }
                }
            }
            if done(heard) {
                return true;
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        false
    };
    assert!(run_all(&mut s, &mut gs, &mut heard, &blocks, 600, &|h| h.iter().all(|h| h.iter().any(|(p, d)| *p == HOST && d[0] == proto::K_SERVER))));
    for (g, n) in gs.iter_mut().zip(names) {
        g.send(BROADCAST, APP_CHANNEL, &info(n), true);
    }
    let room = |block: i8| proto::serve(true, &Place { area: 2, zone: ZONE, floor: 0, block, story: -1 });
    let served = |h: &[(Peer, Vec<u8>)], block: i8| h.iter().rev().find(|(p, d)| *p != HOST && *d == room(block)).map(|(p, _)| *p);
    // alone, each is their own party: three copies of the floor
    assert!(run_all(&mut s, &mut gs, &mut heard, &blocks, 600, &|h| h.iter().all(|h| served(h, 1).is_some())));
    let peers: Vec<Peer> = heard.iter().map(|h| served(h, 1).unwrap()).collect();
    assert_eq!(s.fields.len(), 3);
    // (each game numbers its peers itself: the server's ids, and each's numbers for the others)
    let conn = |s: &Server, n: &str| s.host.peers().into_iter().find(|(_, x)| x == n).unwrap().0;
    let (kite, rose, mia) = (conn(&s, "Kite"), conn(&s, "BlackRose"), conn(&s, "Mia"));
    let fields: Vec<Option<Peer>> = [kite, rose, mia].iter().zip(&peers).map(|(&c, &l)| s.host.conn_id(c, l as u8)).collect();
    assert!(fields.iter().all(|f| f.is_some()) && fields[0] != fields[1] && fields[1] != fields[2] && fields[0] != fields[2], "{fields:?}");
    let kites_field = s.host.conn_id(kite, peers[0] as u8).unwrap();
    let rose_at_kite = s.host.local_id(kite, rose).unwrap();
    let kite_at_rose = s.host.local_id(rose, kite).unwrap() as Peer;
    let kites_field_at_mia = s.host.local_id(mia, kites_field).map(|x| x as Peer);

    // Kite invites BlackRose: BlackRose moves to Kite's copy, told their old one runs nothing now
    gs[0].send(rose_at_kite as Peer, APP_CHANNEL, &[proto::K_PARTY, 1, 2, 1, rose_at_kite, 0xFF], true);
    for h in heard.iter_mut() {
        h.clear();
    }
    let gone = proto::serve(false, &Place { area: 2, zone: ZONE, floor: 0, block: 1, story: -1 });
    assert!(run_all(&mut s, &mut gs, &mut heard, &blocks, 600, &|h| h[1].iter().position(|(p, d)| *p == peers[1] && *d == gone).is_some_and(|g| h[1][g + 1..].iter().any(|(_, d)| *d == room(1)))));
    // (the old copy's local id may be given to the new one: compare the server's ids)
    let kites_field_at_rose = s.host.local_id(rose, kites_field).map(|x| x as Peer);
    assert!(kites_field_at_rose.is_some() && served(&heard[1], 1) == kites_field_at_rose, "Kite's copy serves BlackRose");
    assert_eq!(s.fields.values().filter(|f| f.players.len() == 2).count(), 1, "the party shares one copy");

    // BlackRose walks into room 2: the same copy now runs that room for them
    blocks[1] = 2;
    assert!(run_all(&mut s, &mut gs, &mut heard, &blocks, 600, &|h| served(&h[1], 2) == kites_field_at_rose));
    // ...and Mia's copy is still Mia's alone
    assert_eq!(s.conns[&mia].field.map(|k| k.party), Some(mia));
    assert!(!heard[2].iter().any(|(p, d)| Some(*p) == kites_field_at_mia && d[0] == proto::K_SERVE), "Mia hears nothing of the party's copy");

    // the party opened a box on this floor, and its statue on floor 3 (closed since)
    let party_key = s.conns[&kite].field.unwrap();
    s.fields.get_mut(&party_key).unwrap().used.boxes.insert(3);
    let floor3 = Key { floor: 3, ..party_key }.of(kite);
    s.floors_used.insert(floor3, field::FloorState { statue: true, ..Default::default() });
    // BlackRose leaves the party: back to a copy of their own, keeping what the party opened
    gs[1].send(kite_at_rose, APP_CHANNEL, &[proto::K_LEAVE], true);
    for h in heard.iter_mut() {
        h.clear();
    }
    assert!(run_all(&mut s, &mut gs, &mut heard, &blocks, 600, &|h| served(&h[1], 2).is_some_and(|p| p != kite_at_rose)));
    // (a local id freed by a view change may be given again: compare the server's ids)
    let p = served(&heard[1], 2).unwrap();
    assert!(s.host.conn_id(rose, p as u8).is_some_and(|f| f != kites_field), "a copy of their own");
    let own = s.conns[&rose].field.unwrap();
    assert_eq!(own.party, rose);
    assert!(s.fields[&own].used.boxes.contains(&3), "their copy keeps the party's open box");
    assert!(s.floors_used.get(&floor3.of(rose)).is_some_and(|u| u.statue), "...and its used statue");
    assert!(s.fields[&party_key].used.boxes.contains(&3), "the party's copy is as it was");
    assert!(s.fields[&s.conns[&mia].field.unwrap()].used.boxes.is_empty(), "Mia's copy is Mia's own");

    // Mia's game says it is in the field's second dungeon (a field type 4's): a copy of that one
    // (the field's peer as Mia's game numbers it)
    let mias_field = s.fields[&s.conns[&mia].field.unwrap()].peer;
    let mia_peer = s.host.local_id(mia, mias_field).unwrap() as Peer;
    let mut kinds = vec![proto::K_FIELD_KINDS];
    kinds.extend_from_slice(&ZONE.to_le_bytes());
    kinds.extend_from_slice(&[0, 1]);
    kinds.extend_from_slice(&0f32.to_le_bytes());
    kinds.extend_from_slice(&0f32.to_le_bytes());
    kinds.extend_from_slice(&[0, 0, 4, 1]); // (no kinds; story 0, volume 4, dungeon 1)
    gs[2].send(mia_peer, APP_CHANNEL, &kinds, true);
    for h in heard.iter_mut() {
        h.clear();
    }
    assert!(run_all(&mut s, &mut gs, &mut heard, &blocks, 600, &|h| served(&h[2], 1).is_some()));
    assert_eq!(s.conns[&mia].field.map(|k| k.dungeon), Some(1), "the second dungeon's copy");
    assert!(s.host.conn_id(mia, served(&heard[2], 1).unwrap() as u8).is_some_and(|f| f != mias_field), "served by the new copy");
}

#[test]
fn a_floor_box_opens_once_for_the_party_and_the_statue_is_used_once() {
    use imoq_world::dungeon::{Dungeon, Floor, Gim, GimKind};
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 2, zone: 1, floor: 0, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.party = Some(1);
    let (box_at, statue_at) = ([1000.0, 1000.0, 80.0], [3000.0, 3000.0, 0.0]);
    let gim = |kind, room, pos| Gim { kind, floor: 0, room, pos, dir: 0.0, item: 0 };
    f.dungeon = Some(Dungeon {
        ty: 0,
        index: 0,
        volume: 4,
        floors: vec![Floor { rooms: Vec::new(), up: 0, down: None, cells: Vec::new(), start: [None, None] }],
        statue: Some((0, 1)),
        gims: vec![gim(GimKind::Circle, 0, [0.0; 3]), gim(GimKind::Box, 0, box_at), gim(GimKind::Statue, 1, statue_at)],
        breaks: vec![gim(GimKind::Box, 0, [2000.0, 1000.0, 0.0])],
        rand: imoq_world::fieldgen::FieldRand { seed: 1, count: 0 },
    });
    let player = |id: u8, pos| Player::new(&t, id as PlayerId, pos, 5, 500, 50, Element::default(), Gear::default());
    f.enter(player(1, [900.0, 900.0, 0.0]));
    f.enter(player(2, [3000.0, 2000.0, 0.0]));
    f.rooms.insert(1, 0);
    f.rooms.insert(2, 1);
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let to = |out: &[Out], peer: Peer, kind: u8| out.iter().filter(|o| matches!(o, Out::To { peer: p, data, .. } if *p == peer && data[0] == proto::K_LOOT && data[1] == kind)).count();
    let opened = |item: i32, pos: [f32; 3]| proto::Loot::Opened { item, pos, name: "Potion".into() };
    // player 1 opens the box: everyone hears it is open, and the room's players roll
    let out = f.take_loot(1, &[], opened(0x60, [1010.0, 990.0, 80.0]));
    assert_eq!(f.used.boxes.iter().copied().collect::<Vec<_>>(), vec![1]);
    // (1 is alone in the room: the box opens for them, with no roll to choose in)
    assert_eq!((to(&out, 1, proto::LOOT_GONE), to(&out, 2, proto::LOOT_GONE)), (2, 1));
    assert_eq!((to(&out, 1, proto::LOOT_OFFER), to(&out, 2, proto::LOOT_OFFER)), (0, 0));
    assert!(out.iter().any(|o| matches!(o, Out::Naming { peer: 1, data, .. } if data[1] == proto::LOOT_RESULT)), "theirs");
    assert!(!out.iter().any(|o| matches!(o, Out::Naming { peer: 2, .. })));
    // again (its copy in another game, or a replay): open already, no roll
    let out = f.take_loot(1, &[], opened(0x60, box_at));
    assert_eq!((to(&out, 1, proto::LOOT_OFFER), to(&out, 1, proto::LOOT_GONE)), (0, 1));
    // where the floor has no box: refused
    let out = f.take_loot(1, &[], opened(0x60, [700.0, 700.0, 0.0]));
    assert_eq!(to(&out, 1, proto::LOOT_OFFER) + to(&out, 1, proto::LOOT_GONE), 0);
    // the statue from another room, far off: refused
    f.take_loot(1, &[], proto::Loot::Statue { pos: statue_at, items: vec![0x60] });
    assert!(!f.used.statue);
    // by player 2, in its room though their last position is 1000 away (a warp): used for everyone, once
    let out = f.take_loot(2, &[], proto::Loot::Statue { pos: statue_at, items: vec![0x60, 0x61, 0x10001] });
    assert!(f.used.statue);
    assert_eq!((to(&out, 1, proto::LOOT_GONE), to(&out, 2, proto::LOOT_GONE)), (1, 1));
    let out = f.take_loot(2, &[], proto::Loot::Statue { pos: statue_at, items: vec![0x60] });
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("again"))));
    // a player arriving later hears both, once their game has the floor
    f.enter(player(3, [0.0; 3]));
    f.rooms.insert(3, 0);
    let mut heard = 0;
    for _ in 0..field::ENTRY_FRAMES + 2 {
        heard += to(&f.step(), 3, proto::LOOT_GONE);
    }
    assert_eq!(heard, 2);
}

#[test]
fn breakables_count_once_a_visit_and_the_zeit_statue_judges_its_prizes() {
    use imoq_data::world::{BoxItem, WordParam};
    use imoq_world::dungeon::{Dungeon, Floor, Gim, GimKind};
    let mut t = (*tables()).clone();
    // keywords 131, 2, 3 (a Zeit Statue's A): level 1, itemOfs 0, so floor 0 rolls 11-15
    let w = |id: i32| WordParam { word: Some(format!("W{id}")), id, pri: 900, field_type: 7, dungeon_size: 0, weather: 0, ground: 0xFF, object: 0xFF, area_level: 1, enemy_ofs: -10, item_ofs: 0, circle_ofs: 0xFF };
    t.world.words = vec![(0, vec![w(131)]), (1, vec![w(2)]), (2, vec![w(3)])];
    t.world.enemy_lists = vec![vec![vec![0, 0, 0]]];
    t.world.boxes.area = vec![(0..130).map(|i| BoxItem { code: 0x2_0000 + i, name: String::new() }).collect()];
    let t = Arc::new(t);
    let mut f = Field::new(t.clone(), Place { area: 2, zone: 131_002_003, floor: 0, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.party = Some(1);
    f.code = imoq_world::fieldgen::FieldCode::generate(&t.world, [131, 2, 3], 0);
    assert!(f.code.is_some(), "the keywords");
    let gim = |kind, room, pos| Gim { kind, floor: 0, room, pos, dir: 0.0, item: 0 };
    f.dungeon = Some(Dungeon {
        ty: 0,
        index: 0,
        volume: 4,
        floors: vec![Floor { rooms: Vec::new(), up: 0, down: None, cells: Vec::new(), start: [None, None] }],
        statue: Some((0, 1)),
        gims: vec![gim(GimKind::Statue, 1, [3000.0, 3000.0, 0.0])],
        breaks: vec![gim(GimKind::Box, 0, [2000.0, 1000.0, 0.0])],
        rand: imoq_world::fieldgen::FieldRand { seed: 1, count: 0 },
    });
    assert!(f.time_statue_here());
    f.enter(Player::new(&t, 1, [1900.0, 1000.0, 0.0], 5, 500, 50, Element::default(), Gear::default()));
    f.rooms.insert(1, 0);
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    let counted = |out: &[Out]| out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("counted") && !l.contains("not counted")));
    let broke = |item: i32| proto::Loot::Broke { item, pos: [2003.0, 998.0, 0.0] };
    assert!(counted(&f.take_loot(1, &[], broke(0x2_000C))), "a breakable's item");
    assert!(!counted(&f.take_loot(1, &[], broke(0x2_000C))), "the same one again before leaving the room");
    f.room_changed(1);
    assert!(!counted(&f.take_loot(1, &[], broke(0x2_0040))), "an item it doesn't give");
    f.room_changed(1);
    assert!(counted(&f.take_loot(1, &[], broke(0x2_000F))), "back in the room: its breakables are back");
    assert!(!counted(&f.take_loot(1, &[], proto::Loot::Broke { item: 0x2_000C, pos: [500.0, 500.0, 0.0] })), "where there is none");

    // the Zeit Statue: 3:30 after leaving town by both counts, with a list of 2:00 ... 6:00
    let mut ranks = imoq_mmo_store_ranks();
    f.rooms.insert(1, 1);
    let at = [3000.0, 3000.0, 0.0];
    let prizes = vec![crate::store::TIME_PRIZES[2], crate::store::TIME_PRIZES[3], crate::store::TIME_PRIZES[4]];
    let out = f.use_time_statue(1, at, 12600, &prizes, &mut ranks, "Kite", Some(12600));
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("3 counted"))), "{out:?}");
    assert_eq!(ranks.own, 2);
    assert!(f.used.statue);
    // again: once for the party
    let out = f.use_time_statue(1, at, 12600, &prizes, &mut ranks, "Kite", Some(12600));
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("again"))));
    // a game claiming 1:00 where the server saw 3:30 is judged at 3:30
    f.used.statue = false;
    let mut fresh = imoq_mmo_store_ranks();
    let out = f.use_time_statue(1, at, 3600, &[crate::store::TIME_PRIZES[0]], &mut fresh, "Kite", Some(12600));
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("0 counted"))), "{out:?}");
    assert_eq!(fresh.own, 2);
}

fn imoq_mmo_store_ranks() -> crate::store::TimeRanks {
    let list: Vec<(String, u32)> = ["A", "B", "C", "D", "E"].iter().enumerate().map(|(i, n)| (n.to_string(), (2 + i as u32) * 3600)).collect();
    crate::store::TimeRanks::new(&list)
}

/// A kStoryFacts core section (proto::parse_story_facts): a place, a load phase, the volume.
fn facts_core(status: i8, area: i8, field: i16, phase: i8) -> Vec<u8> {
    let mut d = vec![proto::K_STORY_FACTS, proto::FACTS_CORE, status as u8, area as u8, 0xFF];
    d.extend_from_slice(&field.to_le_bytes());
    d.extend_from_slice(&[0xFF, 0xFF, 0xFF, 0, phase as u8]);
    d.extend(std::iter::repeat(0xFFu8).take(6)); // words
    d.extend_from_slice(&0i32.to_le_bytes()); // operations forbidden
    d.extend_from_slice(&[0xFF, 0xFF, 0, 0]); // answer
    d.extend(std::iter::repeat(0u8).take(12)); // Kite
    d.push(1);
    d.extend(std::iter::repeat(0xFFu8).take(21 + 8));
    d.extend_from_slice(&[0, 0]);
    d.extend(std::iter::repeat(0xFFu8).take(8));
    d.push(0); // circles
    d.extend_from_slice(&[0xFF, 0xFF, 0]); // no boss
    d.extend_from_slice(&[1, 0xFF]); // active, no menu
    d.extend_from_slice(&0i32.to_le_bytes());
    d.extend_from_slice(&[1, 0]); // volume 1, not parody
    d.extend(std::iter::repeat(0u8).take(42));
    d
}

/// Event 50: step 0 a story change at the load's phase 0; step 1 a message once the scene is up
/// (it waits for the player's game); step 2 a story change after it.
fn story_events() -> Events {
    use imoq_data::events::{layout, layout_len, Command, Kind, Script, Step};
    let args = |kind, tag| vec![0i16; layout(kind, tag).map(layout_len).unwrap()];
    let phase = |p: i16| {
        let mut a = args(Kind::Context, 3);
        a[0] = p;
        Command { kind: Kind::Context, tag: 3, args: a }
    };
    let flag = |n: i16| Command { kind: Kind::Action, tag: 0x2, args: vec![n] };
    let message = Command { kind: Kind::Action, tag: 0x6, args: args(Kind::Action, 0x6) };
    let mut e = Events::default();
    let steps = vec![
        Step { contexts: vec![phase(0)], conditions: vec![], actions: vec![flag(0)] },
        Step { contexts: vec![phase(5)], conditions: vec![], actions: vec![message] },
        Step { contexts: vec![], conditions: vec![], actions: vec![flag(2)] },
    ];
    e.scripts.insert(50, Script { group: 50, label: "TEST".into(), table: "t".into(), header: vec![], steps, len: 0 });
    e
}

/// A server running the story of a player who joined and saved their first character.
fn story_server(name: &str) -> (Server, Guest, Vec<(Peer, Vec<u8>)>) {
    let mut s = server(name);
    s.events = Some(Arc::new(story_events()));
    let addr = s.host.local_addr().unwrap();
    let mut g = Guest::connect(addr, "Kite", ONLINE_BUILD, "c").unwrap();
    let mut heard = Vec::new();
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER && d[1] & proto::SERVER_STORY != 0)));
    let mut acc = vec![proto::K_ACCOUNT];
    acc.extend_from_slice(&[8u8; 16]);
    g.send(HOST, APP_CHANNEL, &acc, true);
    g.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_CHARACTER, proto::CHAR_NEW])));
    let mut file = saves::valid_save("Kite");
    file[0x2464..0x2464 + 1024].fill(0xFF); // (no mail yet)
    let parts = file.len().div_ceil(proto::CHAR_PART);
    for (i, c) in file.chunks(proto::CHAR_PART).enumerate() {
        g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_FIRST, i as u8, parts as u8][..], c].concat(), true);
    }
    assert!(run(&mut s, &mut g, &mut heard, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_CHARACTER, proto::CHAR_SAVED])));
    assert!(heard.iter().any(|(_, d)| *d == vec![proto::K_STORY_ON, 1]), "the server runs their story from their first save");
    (s, g, heard)
}

#[test]
fn a_players_story_runs_on_the_server() {
    let (mut s, mut g, mut heard) = story_server("story");
    let step = |grp: i16, ev: i16| move |d: &Vec<u8>| d.len() == 14 && d[0] == proto::K_MEMBER && d[1] == proto::NOTE_STEP && d[2..4] == grp.to_le_bytes() && d[4..6] == ev.to_le_bytes();
    let phase = |p: i16| move |d: &Vec<u8>| d.len() == 12 && d[0] == proto::K_MEMBER && d[1] == proto::NOTE_PHASE && d[10..12] == p.to_le_bytes();
    // the load's phase 0 in a field: step 0, then phase 1 for the players' loads
    heard.clear();
    g.send(HOST, APP_CHANNEL, &facts_core(5, 1, 17, 0), true);
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| phase(1)(d))));
    let i0 = heard.iter().position(|(_, d)| step(50, 0)(d)).expect("step 0 sent");
    assert!(i0 < heard.iter().position(|(_, d)| phase(1)(d)).unwrap(), "a phase's steps before the phase");
    assert_eq!(heard[i0].1[6..8], 1i16.to_le_bytes(), "where it opened: area 1");
    assert_eq!(heard[i0].1[8..10], 17i16.to_le_bytes(), "... event area 17");
    // up: the message waits for the player's game; step 2 comes once it says it played it
    heard.clear();
    g.send(HOST, APP_CHANNEL, &facts_core(5, 1, 17, 5), true);
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| step(50, 1)(d))));
    assert!(!run(&mut s, &mut g, &mut heard, 60, |_, _| {}, |h| h.iter().any(|(_, d)| step(50, 2)(d))), "waits for the message");
    g.send(HOST, APP_CHANNEL, &[proto::K_STORY_DONE, 50, 0, 1, 0, 1], true);
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| step(50, 2)(d))));
    // kept: the account's story has the three steps
    let story = imoq_data::story::Story::from_capture(&unhex(&s.store.load(&hex(&[8u8; 16])).unwrap().story).unwrap()).unwrap();
    assert!((0..3).all(|b| story.event_bit(50, b)), "steps 0-2 done in the kept story");
    // a post the story doesn't have can't be read
    g.send(HOST, APP_CHANNEL, &[proto::K_STORY_INPUT, proto::INPUT_BBS, 3, 0, 0, 0, 3], true);
    run(&mut s, &mut g, &mut heard, 60, |_, _| {}, |_| false);
    assert_eq!(s.stories.values().next().unwrap().runner.story.bbs(3, 0), 0);
    // dropped out mid-fight (a crash): the step whose enemy still lives is unplayed, so it plays
    // again next time; one whose enemy died stays played
    let peer = *s.conns.keys().next().unwrap();
    let key = crate::Key::new(Place { area: 1, zone: -17, floor: -1, block: -1, story: -1 }, 0, peer);
    let mut f = Field::new(s.tables.clone(), key.place(), 0, 16, 3, 30, 1);
    f.zone.spawn(0, [0.0; 3], 0.0).unwrap();
    let (t, code) = f.story_enemies()[0];
    assert_ne!(t, 0, "a type bit");
    let ty = t.trailing_zeros() as i32;
    s.fields.insert(key, f);
    s.conns.get_mut(&peer).unwrap().field = Some(key);
    let o = s.stories.get_mut(&peer).unwrap();
    o.fights = vec![(50, 2, ty, code), (50, 1, ty, code + 1)];
    s.on_event(imoq_net::Event::Left { peer, why: "test".into() });
    let story = imoq_data::story::Story::from_capture(&unhex(&s.store.load(&hex(&[8u8; 16])).unwrap().story).unwrap()).unwrap();
    assert!(!story.event_bit(50, imoq_world::story::step_bit(2)), "the fight plays again");
    assert!(story.event_bit(50, imoq_world::story::step_bit(1)), "its enemy gone: kept");
    let _ = std::fs::remove_dir_all(&s.args.data);
}

/// A scene that warps from a dungeon to another event map (G163): its portal, made by a step their
/// game plays before the server has seen them arrive, waits for the new place.
#[test]
fn an_events_portal_waits_for_the_place_a_warp_leads_to() {
    use imoq_world::story::Effect;
    let (mut s, _g, _heard) = story_server("portal_warp");
    let peer = *s.conns.keys().next().unwrap();
    let key = crate::Key::new(Place { area: 2, zone: -66, floor: 2, block: -1, story: -1 }, 0, peer);
    s.fields.insert(key, Field::new(s.tables.clone(), key.place(), 0, 16, 3, 30, 1));
    s.conns.get_mut(&peer).unwrap().field = Some(key);
    let portal = [Effect::Portal { ty: 0, code: 262, marker: 0, param: 1 }];
    let counts = |s: &Server| (s.fields[&key].spawners.len(), s.stories[&peer].held_entries.len());
    s.stories.get_mut(&peer).unwrap().ev_pos.push((-1, -1, 0, 0, [0, 0, 0]));
    for (place, want) in [([1, 67, -1, 0], (0, 1)), ([2, 65, 0, 0], (0, 2)), ([2, 66, 0, 515], (1, 2))] {
        s.stories.get_mut(&peer).unwrap().ev_place = place;
        s.apply_effects(peer, 163, 2, &portal);
        assert_eq!(counts(&s), want, "{place:?}");
    }
    let _ = std::fs::remove_dir_all(&s.args.data);
}

/// A key item from the staff is in the player's story at once: its steps can ask for it.
#[test]
fn a_given_key_item_is_in_the_story() {
    let (mut s, _g, _heard) = story_server("give_key");
    let peer = *s.conns.keys().next().unwrap();
    let has = |s: &Server| s.stories[&peer].runner.story.key_item(287);
    let was = has(&s);
    let by = roles::By::console();
    s.give(peer, "Kite", (15, 287, "E287".into(), "M:Wavemaster".into()), 1, &by);
    assert_eq!(has(&s), was + 1);
    s.give(peer, "Kite", (12, 30, "R030".into(), "an ordinary item".into()), 1, &by);
    assert_eq!(has(&s), was + 1);
    let _ = std::fs::remove_dir_all(&s.args.data);
}

/// Items for a character nobody is playing wait, and are handed over in The World: kept until a
/// save that has them is, however the first tries end; never to another character of the account.
#[test]
fn an_item_waits_for_who_isnt_on() {
    let (mut s, g, _) = story_server("held_gifts");
    s.args.keep = true;
    let row = |name: &str, code: &str| imoq_data::Item { name: Some(name.into()), code: Some(code.into()), ..Default::default() };
    let mut t = (*s.tables).clone();
    t.items[0] = vec![Default::default(); 4];
    t.items[0][3] = row("Test Drink", "R003");
    t.items[5] = vec![Default::default(); 288];
    t.items[5][287] = row("Test Key", "E287");
    s.tables = Arc::new(t);
    let item = "Test Drink";
    let addr = s.host.local_addr().unwrap();
    let key = s.conns.values().next().unwrap().key.clone().unwrap();
    let account = accounts::split_key(&key).0.to_string();
    let gone = |s: &mut Server, g: Guest| {
        let p = *s.conns.keys().next().unwrap();
        s.host.kick(p, "");
        drop(g);
        for _ in 0..20_000 {
            s.frame();
            s.ops_frame();
            if s.conns.is_empty() {
                return;
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        panic!("they never left");
    };
    // back in, with the character in `slot`
    let join = |s: &mut Server, slot: u8| {
        let mut g = Guest::connect(addr, if slot == 1 { "Kite" } else { "Elk" }, ONLINE_BUILD, "c").unwrap();
        let mut heard = Vec::new();
        assert!(run(s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[8u8; 16]].concat(), true);
        g.send(HOST, APP_CHANNEL, &[proto::K_SLOT_DO, proto::SLOT_PICK, slot], true);
        assert!(run(s, &mut g, &mut heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER)));
        g
    };
    // `frames` in town: the exchanges asked of their game
    let town = |s: &mut Server, g: &mut Guest, from: u32, frames: u32| -> Vec<Vec<u8>> {
        let mut heard = Vec::new();
        for i in 0..frames {
            if i % 10 == 0 {
                let mut d = state(0, 0, [0.0; 3], (from + i + 1) * 50);
                d[3] = 1;
                g.send(BROADCAST, APP_CHANNEL, &d, true);
            }
            s.ops_frame();
            run(s, g, &mut heard, 1, |_, _| {}, |_| false);
        }
        heard.into_iter().map(|(_, d)| d).filter(|d| d[0] == proto::K_EXCHANGE).collect()
    };
    let answer = |g: &mut Guest, result: u8| g.send(HOST, APP_CHANNEL, &[proto::K_EXCHANGE, 0, 0, result, 0], true);
    let waiting = |s: &Server| s.store.held_gifts(None).len();
    let mut g = g;
    // on: given as ever, nothing held
    assert!(s.console_line("give Kite R003 2") && waiting(&s) == 0);
    g.poll();
    gone(&mut s, g);

    // off: held, listed, one taken back
    for l in [format!("give Kite {item} 2"), "give Kite E287".into(), format!("give Kite {item} 5")] {
        assert!(s.console_line(&l));
    }
    assert_eq!(s.store.held_gifts(Some(&key)).iter().map(|h| (h.item, h.count)).collect::<Vec<_>>(), [((10, 3), 2), ((15, 287), 1), ((10, 3), 5)]);
    assert!(s.console_line("give Kite no such thing") && s.console_line("give Nobody E287") && waiting(&s) == 3);
    assert!(s.console_line("gifts") && s.console_line("gifts 3") && s.console_line("gifts 9 cancel") && waiting(&s) == 3);
    assert!(s.console_line("gifts 3 cancel") && waiting(&s) == 2);

    // another character of the account's gets none of it, and naming Kite still means Kite
    let mut g = join(&mut s, 2);
    assert!(town(&mut s, &mut g, 0, 800).is_empty());
    assert!(s.console_line(&format!("give Kite {item}")) && waiting(&s) == 3);
    let mut heard = Vec::new();
    run(&mut s, &mut g, &mut heard, 60, |_, _| {}, |_| false);
    assert!(!heard.iter().any(|(_, d)| d[0] == proto::K_GIVE_ITEM));
    assert!(s.console_line("gifts 4 cancel") && waiting(&s) == 2);
    gone(&mut s, g);

    // Kite: nothing before The World; then the first, once, until their game answers
    let one = vec![proto::K_EXCHANGE, 0, 0, 0, 1, 10, 3, 0, 2];
    let two = vec![proto::K_EXCHANGE, 0, 0, 0, 1, 15, 31, 1, 1];
    let mut g = join(&mut s, 1);
    let mut heard = Vec::new();
    run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |_| false);
    assert!(!heard.iter().any(|(_, d)| d[0] == proto::K_EXCHANGE));
    assert_eq!(town(&mut s, &mut g, 0, 2500), [one.clone()]);
    // no room: the one behind it goes, and both again later, not at once
    answer(&mut g, 2);
    assert_eq!(town(&mut s, &mut g, 2500, 50), [two.clone()]);
    answer(&mut g, 2);
    assert!(town(&mut s, &mut g, 2550, 50).is_empty() && waiting(&s) == 2);
    s.conns.values_mut().next().unwrap().giving = Default::default(); // (the half minute over)
    assert_eq!(town(&mut s, &mut g, 2600, 600), [one.clone()]);
    // in the bag, but they're gone before a save: still held
    answer(&mut g, 0);
    let next = town(&mut s, &mut g, 3200, 100);
    assert_eq!((next, waiting(&s)), (vec![two.clone()], 2));
    gone(&mut s, g);
    assert_eq!(waiting(&s), 2);

    // again, and saved this time; the key item is the story's at once, and off the list with it
    let mut g = join(&mut s, 1);
    assert_eq!(town(&mut s, &mut g, 0, 600), [one]);
    answer(&mut g, 0);
    assert_eq!(town(&mut s, &mut g, 600, 100), [two]);
    let file = saves::valid_save("Kite");
    let parts = file.len().div_ceil(proto::CHAR_PART) as u8;
    for (i, c) in file.chunks(proto::CHAR_PART).enumerate() {
        g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_AUTO, i as u8, parts][..], c].concat(), true);
    }
    town(&mut s, &mut g, 700, 200);
    assert_eq!(s.store.held_gifts(None).iter().map(|h| h.item).collect::<Vec<_>>(), [(15, 287)]);
    let was = s.stories.values().next().unwrap().runner.story.key_item(287);
    answer(&mut g, 0);
    assert!(town(&mut s, &mut g, 900, 300).is_empty() && waiting(&s) == 0);
    assert_eq!(s.stories.values().next().unwrap().runner.story.key_item(287), was + 1);
    let kept = s.store.load(&key).unwrap();
    assert_eq!(Story::from_capture(&unhex(&kept.story).unwrap()).unwrap().key_item(287), was + 1, "in the story kept for them");
    gone(&mut s, g);

    // they go with the character: deleted, restored, and gone with the account
    assert!(s.console_line("give Kite E287") && s.console_line("delete Kite") && waiting(&s) == 0);
    assert!(s.console_line("restore 1") && s.store.held_gifts(Some(&key)).len() == 1);
    s.store.delete_account(&account).unwrap();
    assert_eq!(waiting(&s), 0);
    let _ = std::fs::remove_dir_all(&s.args.data);
}

/// Everyone down in a story fight: the game gates them out to town (net_presence.cpp), which
/// leaves the field. The step whose enemy still lives plays again when they come back, as when
/// they drop out; the scene's change seen first doesn't forget the fight.
#[test]
fn a_story_fight_lost_plays_again() {
    lost_fight("fight_lost", 0x20);
}

/// ... and a Data Bug's (event 14.8's 0xb is of type 5 as any enemy's, the bug itself of type 6):
/// it was taken as gone, so back in its room the scene after the fight played, with no drain.
#[test]
fn a_data_bugs_fight_lost_plays_again() {
    lost_fight("bug_fight_lost", 0x40);
}

/// A story's fight with an enemy of base type `t`, brought by an entry of type 5, left by a wipe.
fn lost_fight(name: &str, t: i32) {
    let (mut s, mut g, mut heard) = story_server(name);
    let mut tables = (*s.tables).clone();
    tables.enemies[0].param.base.ty = t;
    s.tables = Arc::new(tables);
    let ty = 5;
    let peer = *s.conns.keys().next().unwrap();
    let key = crate::Key::new(Place { area: 1, zone: -17, floor: -1, block: -1, story: -1 }, 0, peer);
    let mut f = Field::new(s.tables.clone(), key.place(), 0, 16, 3, 30, 1);
    let kind = s.tables.enemies[0].param.base.id;
    f.event_enemies((50, 2), kind, 1, [0.0; 3], 0.0);
    let (bits, code) = f.story_enemies()[0];
    assert_eq!(bits, t);
    assert!(f.event_fight(), "the scene after the fight waits for it");
    s.fields.insert(key, f);
    s.conns.get_mut(&peer).unwrap().field = Some(key);
    let o = s.stories.get_mut(&peer).unwrap();
    for step in [1, 2] {
        o.runner.story.set_event_bit(50, imoq_world::story::step_bit(step), true);
    }
    o.fights = vec![(50, 2, ty, code), (50, 1, ty, code + 1)];
    // the town's scene reported before the field is left
    o.ev_place = [9; 4];
    run(&mut s, &mut g, &mut heard, 5, |_, _| {}, |_| false);
    s.leave_field(peer);
    let o = &s.stories[&peer];
    assert!(!o.runner.story.event_bit(50, imoq_world::story::step_bit(2)), "the fight plays again");
    assert!(o.runner.story.event_bit(50, imoq_world::story::step_bit(1)), "its enemy gone: kept");
    assert!(o.fights.is_empty());
    let f = &s.fields[&key];
    assert!(!f.event_fight() && f.story_enemies().is_empty(), "the one left there is taken away: the step brings another");
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn an_event_field_is_its_storys_copy() {
    let p = Place { area: 1, zone: -14, floor: -1, block: -1, story: 3 };
    let k = Key::new(p, 0, SHARED);
    assert_eq!((k.party, k.event_field()), (3, true));
    assert_eq!((k.place(), k.owner()), (Place { story: 0, ..p }, Some(3)), "announced with the story it follows (its owner's id per receiver)");
    assert_ne!(Key::new(Place { story: 4, ..p }, 0, SHARED), k, "another party's copy");
    let f = Place { area: 1, zone: 5_006_007, floor: -1, block: -1, story: -1 };
    assert_eq!(Key::new(f, 0, SHARED).place(), f);
}

/// 7e2c: an event dungeon's floor is its story's copy too (keyed and announced with the story
/// byte, not the player's party); a keyword dungeon's floor stays the party's.
#[test]
fn an_event_dungeon_floor_is_its_storys_copy() {
    let p = Place { area: 2, zone: -14, floor: 1, block: 2, story: 3 };
    let k = Key::new(p, 0, 7);
    assert_eq!((k.party, k.event(), k.event_field()), (3, true, false));
    assert_eq!((k.place(), k.owner()), (Place { block: -1, story: 0, ..p }, Some(3)), "announced with the story it follows");
    let kw = Place { area: 2, zone: 5_006_007, floor: 1, block: 2, story: -1 };
    let kk = Key::new(kw, 0, 7);
    assert_eq!((kk.party, kk.event()), (7, false));
    assert_eq!(kk.place().story, -1);
    // the event positions its edit data sets (the tutorial dungeon's: type 2 gimmicks)
    let pos = crate::story::edit_event_positions(14);
    assert_eq!(pos.len(), 8);
    assert_eq!(pos[0], (0, 4, 4, 0, [24046, 9000, 0]));
    assert_eq!(pos[1], (1, 1, 3, 180, [16640, 13171, 0]));
}

/// 7e2b: a hand-made map's field: its own walls (from Field::new), no circles or rings once its
/// players' kinds come (its enemies are its events'), and walls that follow the block where the
/// map changes with it (event area 15's inside).
#[test]
fn a_hand_made_map_has_only_its_events_enemies() {
    let t = tables();
    let p = Place { area: 1, zone: -15, floor: -1, block: 0, story: 2 };
    assert!(crate::ownable(&p, &t.world), "owned with its story");
    assert!(!crate::ownable(&Place { story: -1, ..p }, &t.world), "not without one");
    let mut f = Field::new(t.clone(), p, 0, 16, 3, 30, 1);
    assert_eq!(f.map, Some((15, 0)));
    let pl = Player::new(&t, 2, [1000.0, 1000.0, 0.0], 5, 500, 50, Element::default(), Gear::default());
    f.enter(pl);
    let out = f.take_kinds(2, &[(1, 0xFFFF)], imoq_world::layout::Story { crisis: false, hacked: 0, numbered: false });
    assert!(f.spawners.is_empty(), "{out:?}");
    assert!(f.map_block(0).is_none());
    assert!(f.map_block(1).is_some(), "inside: block 1's walls");
    assert_eq!(f.map, Some((15, 1)));
    assert!(f.map_block(2).is_none(), "(any block past 0 is the inside)");
    // a map without blocks keeps its walls
    let mut g = Field::new(t.clone(), Place { zone: -43, ..p }, 0, 17, 3, 30, 1);
    assert!(g.map_block(1).is_none());
}

/// 7f: a boss stage is each story's own; the story's boss comes in there, its actions, state
/// and facing go to the players, and their hits on its number (9999) reach it.
#[test]
fn a_boss_stage_runs_the_storys_boss() {
    let mut tt = (*tables()).clone();
    let mut boss = MonsterParam { max_hp: 3000, max_pp: 9000, p_def_pp: 10, m_def_pp: 10, ..Default::default() };
    boss.base.ty = 0x80;
    boss.base.width = 200.0;
    tt.bosses = vec![boss];
    let t = Arc::new(tt);
    let p = Place { area: 1, zone: -1, floor: -1, block: 0, story: 2 };
    assert!(crate::ownable(&p, &t.world), "owned with its story");
    assert!(!crate::ownable(&Place { story: -1, ..p }, &t.world));
    let mut f = Field::new(t.clone(), p, 0, 16, 3, 30, 1);
    assert_eq!(f.stage, Some(1));
    let pl = Player::new(&t, 2, [0.0, 600.0, 0.0], 5, 500, 50, Element::default(), Gear::default());
    f.enter(pl);
    let out = f.take_kinds(2, &[(1, 0xFFFF)], imoq_world::layout::Story { crisis: false, hacked: 0, numbered: false });
    assert!(f.spawners.is_empty(), "{out:?}");
    let out = f.spawn_boss(0, [0.0, 600.0, 0.0], 0.0);
    assert!(f.zone.boss.is_some(), "{out:?}");
    assert!(f.spawn_boss(0, [0.0, 600.0, 0.0], 0.0).is_empty(), "one boss");
    let mut acts = 0;
    let mut states = 0;
    for _ in 0..90 {
        for o in f.step() {
            if let Out::To { peer: 2, data, .. } = o {
                if let Some(a) = Affect::parse(&data) {
                    if a.id == 9999 && a.t == proto::T_BOSS_ACT {
                        acts += 1;
                    }
                    if a.id == 9999 && a.t == proto::T_BOSS_STATE {
                        states += 1;
                        assert_eq!(a.p[1], 3000);
                    }
                }
            }
        }
    }
    assert!(states >= 2, "its HP every 10 frames");
    assert!(acts >= 1, "its actions");
    // a hit on its number: the server's roll, which its HP (or the cheat floor) shows
    f.zone.players[0].pos = { let b = f.zone.boss.as_ref().unwrap().pos; [b[0], b[1] + 100.0, 0.0] };
    let before = f.zone.boss.as_ref().unwrap().gauge().0;
    let _ = f.take_affect(2, &Affect { id: 9999, t: proto::T_HIT, p: [99, 1, 0] });
    let ev = f.zone.take_events();
    assert!(ev.iter().any(|e| matches!(e, imoq_world::Event::Hit { to: imoq_world::Who::Enemy(9999), .. })), "{ev:?}");
    assert!(f.zone.boss.as_ref().unwrap().gauge().0 >= before);
    // a Data Drain before its protection breaks: refused
    let out = f.take_affect(2, &Affect { id: 9999, t: proto::T_DRAIN, p: [0; 3] });
    assert!(format!("{out:?}").contains("refused"), "{out:?}");
}

/// A story's boss fought to its end on a real base (`IMOQ_MMO_BASE`): told once, to whom it fell,
/// and what Discord's channel hears of it covers its name.
#[test]
fn a_bosss_fall_is_told_once() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else { return };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    let p = Place { area: 1, zone: -1, floor: -1, block: 0, story: 2 };
    let mut f = Field::new(t.clone(), p, 0, 16, 3, 30, 1);
    let elm = Element { battle_ability: imoq_data::BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    f.enter(Player::new(&t, 2, [0.0, 600.0, 0.0], 50, 30000, 50, elm, Gear::default()));
    f.spawn_boss(0, [0.0, 600.0, 0.0], 0.0);
    let mut told = Vec::new();
    for k in 0..22000 {
        let b = f.zone.boss.as_ref().unwrap();
        let (pos, count) = (b.pos, b.pp_count);
        f.zone.players[0].pos = [pos[0], pos[1] + 150.0, 0.0];
        f.zone.players[0].hp = f.zone.players[0].max_hp;
        if k % 20 == 0 {
            f.zone.player_hit_boss(2, 1);
        }
        if count > 0 {
            f.zone.drain_boss(2);
        }
        told.extend(f.step().into_iter().filter_map(|o| if let Out::BossBeaten { code, players } = o { Some((code, players)) } else { None }));
    }
    assert_eq!(told, [(0, vec![2])]);
    let mut s = server("boss_told");
    s.tables = t;
    s.hooks = webhook::Hooks::listening(false);
    for (peer, name) in [(2, "Kite"), (3, "*Elk*")] {
        s.conns.insert(peer, Conn { name: name.into(), ..Default::default() });
    }
    s.told_boss(0, &[2, 3]);
    s.told_boss(0, &[]);
    let heard = s.hooks.heard.take().unwrap();
    assert_eq!(heard.len(), 1);
    assert!(heard[0].1.starts_with("**Kite** and **\\*Elk\\*** defeated ||") && heard[0].1.contains("Skeith"), "{heard:?}");
    let _ = std::fs::remove_dir_all(&s.args.data);
}

/// The scripts' item check (7h4) against the engine's bounds (net_valid.cpp kEquipCount,
/// kItemCount), on a real base (`IMOQ_MMO_BASE`).
#[test]
fn script_items_are_bounded_as_the_engines() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else { return };
    let t = Tables::load(std::path::Path::new(&base), &[]).unwrap();
    let counts = [82, 77, 97, 75, 74, 76, 69, 68, 67, 68, 24, 72, 34, 3, 22, 291];
    for (c, &n) in counts.iter().enumerate() {
        assert!(super::item_in_tables(&t, c as u8, n - 1), "category {c}: {} isn't there", n - 1);
        assert!(!super::item_in_tables(&t, c as u8, n), "category {c}: {n} is past the end");
    }
    assert!(!super::item_in_tables(&t, 16, 0));
    // by name: every item finds itself; names that several items share are listed (--nocapture)
    let mut shared = std::collections::BTreeMap::new();
    for (c, &n) in counts.iter().enumerate() {
        for id in 0..n {
            let Some(name) = super::item_name(&t, c as u8, id) else { continue };
            let found = super::items_called(&t, &name.to_lowercase());
            assert!(found.contains(&(c as u8, id)), "{name}");
            if found.len() > 1 {
                shared.insert(name.to_string(), found);
            }
        }
    }
    println!("shared names: {shared:?}");
    assert_eq!(super::items_called(&t, "health drink"), vec![(10, 0)]);
}

/// 7h5: a script's enemy is one of the field's loaded kinds, at most 64; a death is recorded
/// with the player who last hit it.
#[test]
fn script_enemies_and_kills() {
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 5, floor: -1, block: -1, story: -1 }, 0, 16, 0, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
    assert!(f.spawn_script(0, [0.0; 3]).is_err(), "nothing loaded yet");
    f.take_kinds(1, &[(0, 0x7FF)], Default::default());
    assert!(f.spawn_script(1, [0.0; 3]).is_err());
    let before = f.zone.enemies.len();
    assert_eq!(f.spawn_script(0, [200.0, 0.0, 0.0]), Ok(true));
    assert_eq!(f.zone.enemies.len(), before + 1);
    let id = f.zone.enemies.last().unwrap().id;
    for _ in 0..field::ENTRY_FRAMES {
        f.step();
    }
    for _ in 0..40 {
        f.take_affect(1, &Affect { id: field::wire_id(id), t: proto::T_HIT, p: [30, 1, 0] });
        f.step();
        if !f.kills.is_empty() {
            break;
        }
    }
    assert_eq!(f.kills.first().map(|k| (k.0, k.1)), Some((0, Some(1))), "{:?}", f.kills);
    for _ in 1..field::SCRIPT_ENEMIES {
        assert_eq!(f.spawn_script(0, [200.0, 0.0, 0.0]), Ok(true));
    }
    assert_eq!(f.spawn_script(0, [200.0, 0.0, 0.0]), Ok(false), "at most 64");
}

#[test]
fn the_console_says_kicks_and_stops() {
    let mut s = server("console");
    let addr = s.host.local_addr().unwrap();
    let mut g = Guest::connect(addr, "Kite", ONLINE_BUILD, "c").unwrap();
    let mut heard = Vec::new();
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(p, d)| *p == HOST && d[0] == proto::K_SERVER)));
    // the metrics file at the first running frame
    s.ops_frame();
    let m: serde_json::Value = serde_json::from_slice(&std::fs::read(s.args.data.join("metrics.json")).unwrap()).unwrap();
    assert_eq!(m["players"], 1);
    assert!(m["bytes_out"].as_u64().unwrap() > 0);

    // say: everyone's chat, from the server
    assert!(s.console_line("say Maintenance soon"));
    assert!(run(&mut s, &mut g, &mut heard, 300, |_, _| {}, |h| h.iter().any(|(p, d)| *p == HOST && d[0] == proto::K_CHAT && &d[1..] == b"Maintenance soon")));

    // a stop in 12 s: warned at 10 and 5, then stopping; cancel takes it back
    assert!(s.console_line("stop 12"));
    assert!(s.ops.stop_at.is_some());
    assert!(s.console_line("cancel"));
    assert!(s.ops.stop_at.is_none());

    // kick: told why, then sent away
    assert!(s.console_line("kick kite too rude"));
    let mut left = false;
    for _ in 0..600 {
        s.frame();
        s.ops_frame();
        for e in g.poll() {
            match e {
                Event::Message { peer: HOST, channel: APP_CHANNEL, data, .. } => heard.push((HOST, data)),
                Event::Failed { .. } => left = true,
                _ => {}
            }
        }
        if left {
            break;
        }
        std::thread::sleep(Duration::from_millis(1));
    }
    assert!(heard.iter().any(|(_, d)| d[0] == proto::K_TELL && d.ends_with(b"too rude")));
    assert!(left, "the kicked player's game hears the host leave");
    s.frame(); // (the server's own Left, at its next poll)
    assert!(s.conns.is_empty());

    // the reload and lua commands are the scripts'
    assert!(!s.console_line("reload"));
    // stop 1: it stops a second later
    assert!(s.console_line("stop 1"));
    let mut frames = 0;
    while !s.ops.stopping && frames < 200 {
        s.frame();
        s.ops_frame();
        frames += 1;
    }
    assert!(s.ops.stopping && frames as u64 == FRAMES_PER_SECOND as u64, "stopped after {frames} frames");
    s.shut_down();
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn players_with_other_game_data_are_turned_away() {
    let data = std::env::temp_dir().join(format!("imoq_mmo_test_content_{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&data);
    let base = data.join("base");
    std::fs::create_dir_all(&base).unwrap();
    std::fs::write(base.join("SYSTEM.CNF"), "BOOT2 = cdrom0:\\SLUS_205.64;1\r\n").unwrap();
    let args = Args { base: base.clone(), metrics_s: 0, ..test_args(&data) };
    let store = Store::open(&data).unwrap();
    let mut s = Server::new(tables(), args, store).unwrap();
    let addr = s.host.local_addr().unwrap();
    assert_eq!(addr.ip(), std::net::Ipv4Addr::LOCALHOST);
    let right = content::of(&base, &[]).unwrap().fingerprints[0].clone();
    for (fingerprint, welcome) in [("0000", false), (right.as_str(), true)] {
        let mut g = Guest::connect(addr, "Kite", ONLINE_BUILD, fingerprint).unwrap();
        let mut why = None;
        for _ in 0..600 {
            s.frame();
            for e in g.poll() {
                if let Event::Failed { why: w } = e {
                    why = Some(w);
                }
            }
            if g.connected() || why.is_some() {
                break;
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        assert_eq!(g.connected(), welcome, "{fingerprint}: {why:?}");
        if !welcome {
            assert!(why.unwrap().contains("different game data"));
        }
    }
    let _ = std::fs::remove_dir_all(&data);
}

#[test]
fn an_options_file_reads_as_the_command_line() {
    let text = "# my server\n[server]\nname = \"My Server\"\nport=47300\n--lobby = lobby.example.org\nmods = a\nmods = b\nany-content = yes\nno-keep = false\n\n; done\n";
    assert_eq!(
        config_args(text).unwrap(),
        ["--name", "My Server", "--port", "47300", "--lobby", "lobby.example.org", "--mods", "a", "--mods", "b", "--any-content"]
    );
    assert_eq!(
        config_args("bind = 192.0.2.1\nws-bind = 127.0.0.1\nws-port = 47301").unwrap(),
        ["--bind", "192.0.2.1", "--ws-bind", "127.0.0.1", "--ws-port", "47301"]
    );
    assert!(config_args("nme = x").unwrap_err().contains("line 1: no option nme"));
    assert!(config_args("any-content = maybe").unwrap_err().contains("true or false"));
    assert!(config_args("port 47300").unwrap_err().contains("not `key = value`"));
    // a webhook's address is a secret: what's wrong with its line is said without it
    for line in ["webhook https://discord.com/api/webhooks/1/secret", "webhook-joins = https://discord.com/api/webhooks/1/secret", "webhook = https://discord.com/api/webhooks/1/secret\nstaff webhook: secret", "discord-bot-token: secret", "discord-token = secret"] {
        assert!(!config_args(line).unwrap_err().contains("secret"), "{line}");
    }
}

#[test]
fn a_bug_in_a_place_or_a_message_ends_only_that() {
    // (gap 5) a panic in a field's step: the field closes, its player is told, and the next state
    // opens it anew; after PLACE_FAILURES it's left to the players' games. A panic handling a
    // player's message sends that player away; the server goes on.
    let mut s = server("guard");
    let addr = s.host.local_addr().unwrap();
    let mut g = Guest::connect(addr, "Kite", ONLINE_BUILD, "c").unwrap();
    let mut heard = Vec::new();
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(p, d)| *p == HOST && d[0] == proto::K_SERVER)));
    g.send(BROADCAST, APP_CHANNEL, &info("Kite"), true);
    let mut t = 1u32;
    let here = [1000.0f32, 2000.0, 50.0];
    let told = |h: &[(Peer, Vec<u8>)], what: &str| h.iter().any(|(_, d)| d[0] == proto::K_TELL && String::from_utf8_lossy(&d[1..]).contains(what));
    for round in 1..=guard::PLACE_FAILURES {
        assert!(
            run(&mut s, &mut g, &mut heard, 600, |g, i| if i % 3 == 0 { t += 50; g.send(BROADCAST, APP_CHANNEL, &state(1, ZONE, here, t), false); }, |_| false) || true
        );
        assert_eq!(s.fields.len(), 1, "round {round}: the field is open again");
        heard.clear();
        s.guard.bug_zone = Some(ZONE);
        assert!(run(&mut s, &mut g, &mut heard, 300, |_, _| {}, |h| told(h, "problem with this place")), "round {round}");
        s.guard.bug_zone = None;
        assert!(s.fields.is_empty());
        assert!(s.conns.values().all(|c| c.field.is_none()));
        if round == guard::PLACE_FAILURES {
            break;
        }
    }
    // failed too often: not opened again
    run(&mut s, &mut g, &mut heard, 120, |g, i| if i % 3 == 0 { t += 50; g.send(BROADCAST, APP_CHANNEL, &state(1, ZONE, here, t), false); }, |_| false);
    assert!(s.fields.is_empty(), "a place that failed {} times isn't run again", guard::PLACE_FAILURES);
    assert!(g.connected());

    // a bug handling their message: they're told and sent away; the server goes on
    heard.clear();
    s.guard.bug_message = Some(proto::K_STATE);
    g.send(BROADCAST, APP_CHANNEL, &state(1, ZONE, here, t + 50), true);
    assert!(run(&mut s, &mut g, &mut heard, 300, |_, _| {}, |h| told(h, "a server problem (logged); join again")));
    s.guard.bug_message = None;
    for _ in 0..200 {
        s.frame();
        s.ops_frame();
        g.poll();
        std::thread::sleep(Duration::from_millis(1));
    }
    assert!(s.conns.is_empty(), "sent away");
    let mut g2 = Guest::connect(addr, "Orca", ONLINE_BUILD, "c").unwrap();
    let mut heard2 = Vec::new();
    assert!(run(&mut s, &mut g2, &mut heard2, 600, |_, _| {}, |h| h.iter().any(|(p, d)| *p == HOST && d[0] == proto::K_SERVER)), "others still join");
}

#[test]
fn an_event_box_gives_its_own_item_and_a_key_item_isnt_rolled_for() {
    // (gap 3, G22: Putrid Hot-blooded Scaffold's remedies) a box with the game's own item: that
    // item, and a key item goes to the opener at once; field 31 from Vol. 2 on rolls instead
    use imoq_world::dungeon::{Dungeon, Floor, Gim, GimKind};
    let mut t = (*tables()).clone();
    t.items[5] = (0..58).map(|i| imoq_data::Item { name: Some(format!("Key {i}")), code: Some(format!("E{i:03}")), ..Default::default() }).collect();
    let t = Arc::new(t);
    let field = |zone: i32, volume: i32| {
        let mut f = Field::new(t.clone(), Place { area: 2, zone, floor: 0, block: -1, story: -1 }, 0, 16, 3, 30, 1);
        f.party = Some(1);
        let gim = |pos, item| Gim { kind: GimKind::Box, floor: 0, room: 0, pos, dir: 0.0, item };
        f.dungeon = Some(Dungeon {
            ty: 2,
            index: 0,
            volume,
            floors: vec![Floor { rooms: Vec::new(), up: 0, down: None, cells: Vec::new(), start: [None, None] }],
            statue: None,
            gims: vec![gim([1000.0, 1000.0, 250.0], u32::from_be_bytes(*b"E054"))],
            breaks: Vec::new(),
            rand: imoq_world::fieldgen::FieldRand { seed: 1, count: 0 },
        });
        f.enter(Player::new(&t, 1, [900.0, 900.0, 0.0], 5, 500, 50, Element::default(), Gear::default()));
        f.rooms.insert(1, 0);
        for _ in 0..field::ENTRY_FRAMES {
            f.step();
        }
        f
    };
    let open = || proto::Loot::Opened { item: 15 << 16 | 54, pos: [1000.0, 1000.0, 250.0], name: "Remedy".into() };
    let mut f = field(-31, 1);
    let out = f.take_loot(1, &[], open());
    let kinds: Vec<u8> = out.iter().filter_map(|o| match o { Out::To { peer: 1, data, .. } | Out::Naming { peer: 1, data, .. } if data[0] == proto::K_LOOT => Some(data[1]), _ => None }).collect();
    assert!(kinds.contains(&proto::LOOT_RESULT) && !kinds.contains(&proto::LOOT_OFFER), "{kinds:?}");
    assert!(f.rolls.is_empty());
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("Key 54") && l.contains("player 1 wins"))), "{out:?}");
    assert!(out.iter().any(|o| matches!(o, Out::KeyItem { peer: 1, id: 54 })), "into their story's copy: {out:?}");
    assert!(!out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("not the server's"))), "{out:?}");
    // field 31 in Vol. 2: rolled from the floor's list (made-up tables: none), not the remedy
    let mut f = field(-31, 2);
    let out = f.take_loot(1, &[], open());
    assert!(!out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("Key 54"))), "{out:?}");
}

/// A statue's items are rolled for by the party's players in its room; an event statue's own goes
/// to each player on a quest that wants it, one who comes to the floor later too, and with nobody
/// on it is rolled for (a key item: its user's).
#[test]
fn a_statues_items_are_rolled_for_and_a_quests_goes_to_each_on_it() {
    use imoq_world::dungeon::{Dungeon, Floor, Gim, GimKind};
    let mut t = (*tables()).clone();
    t.items[0] = vec![imoq_data::Item { name: Some("Spiral Edge".into()), code: Some("R000".into()), ..Default::default() }];
    t.items[5] = vec![imoq_data::Item { name: Some("Demonic Sword".into()), code: Some("E000".into()), ..Default::default() }];
    let t = Arc::new(t);
    let at = [3000.0, 3000.0, 0.0];
    let player = |t: &Arc<Tables>, id: u8, pos| Player::new(t, id as PlayerId, pos, 5, 500, 50, Element::default(), Gear::default());
    // 1 and 2 in the statue's room, 3 in another, 4 a stranger to their party in the room
    let field = |code: &[u8; 4]| {
        let mut f = Field::new(t.clone(), Place { area: 2, zone: -35, floor: 0, block: -1, story: -1 }, 0, 16, 3, 30, 1);
        f.party = Some(1);
        f.dungeon = Some(Dungeon {
            ty: 0,
            index: 0,
            volume: 1,
            floors: vec![Floor { rooms: Vec::new(), up: 0, down: None, cells: Vec::new(), start: [None, None] }],
            statue: Some((0, 1)),
            gims: vec![Gim { kind: GimKind::Statue, floor: 0, room: 1, pos: at, dir: 0.0, item: u32::from_be_bytes(*code) }],
            breaks: Vec::new(),
            rand: imoq_world::fieldgen::FieldRand { seed: 1, count: 0 },
        });
        for (id, room) in [(1u8, 1i8), (2, 1), (3, 0), (4, 1)] {
            f.enter(player(&t, id, at));
            f.rooms.insert(id as Peer, room);
        }
        for _ in 0..field::ENTRY_FRAMES {
            f.step();
        }
        f
    };
    let asked = |out: &[Out]| out.iter().find_map(|o| if let Out::StatueItem { item, name, players, used } = o { Some((*item, name.clone(), players.clone(), used.clone())) } else { None });
    let offers = |out: &[Out]| -> Vec<Peer> { out.iter().filter_map(|o| match o { Out::To { peer, data, .. } if data[..2] == [proto::K_LOOT, proto::LOOT_OFFER] => Some(*peer), _ => None }).collect() };
    let won = |out: &[Out]| -> Vec<Peer> { out.iter().filter_map(|o| match o { Out::Naming { peer, data, .. } if data[..2] == [proto::K_LOOT, proto::LOOT_RESULT] => Some(*peer), _ => None }).collect() };
    let used = || proto::Loot::Statue { pos: at, items: vec![] };

    let mut f = field(b"R000");
    let out = f.take_loot(1, &[2, 3], used());
    let (item, name, players, by) = asked(&out).expect("the statue's own item asked about");
    assert_eq!((name.as_str(), players), ("Spiral Edge", vec![1, 2, 3]), "all the party on the floor");
    // 2 and 3 are on the quest: one each, no roll, and none for the one who used it
    let out = f.give_statue_item(item, &name, &[2, 3], by);
    assert_eq!((won(&out), offers(&out)), (vec![2, 3], vec![]));
    assert!(won(&f.give_statue_item(item, &name, &[2], None)).is_empty(), "once");
    // used again: nothing
    assert!(asked(&f.take_loot(2, &[1, 3], used())).is_none());
    // 5 comes to the floor after: asked about then, for them alone
    f.enter(player(&t, 5, at));
    f.rooms.insert(5, 0);
    let mut late = Vec::new();
    for _ in 0..field::ENTRY_FRAMES + 2 {
        late.extend(f.step());
    }
    let (_, _, players, by) = asked(&late).expect("asked about for the late one");
    assert_eq!((players, &by), (vec![5], &None));
    assert!(f.give_statue_item(item, &name, &[], None).is_empty(), "not on the quest: nothing");

    // nobody on the quest: rolled for by those of the party in the room
    let mut f = field(b"R000");
    let (item, name, _, by) = asked(&f.take_loot(1, &[2, 3], used())).unwrap();
    let out = f.give_statue_item(item, &name, &[], by);
    assert_eq!((won(&out), offers(&out)), (vec![], vec![1, 2]));
    // a key item nobody's quest wants: its user's, and in their story's copy
    let mut f = field(b"E000");
    let (item, name, _, by) = asked(&f.take_loot(1, &[2, 3], used())).unwrap();
    let out = f.give_statue_item(item, &name, &[], by);
    assert_eq!((won(&out), offers(&out)), (vec![1], vec![]));
    assert!(out.iter().any(|o| matches!(o, Out::KeyItem { peer: 1, id: 0 })));
    // the statue's listed items: a roll among the room's party, or the one player's there
    let mut out = Vec::new();
    f.start_statue_roll(1, "Steel Blades".into(), at, vec![1, 2], vec![1, 2, 3], &mut out);
    assert_eq!((won(&out), offers(&out)), (vec![], vec![1, 2]));
    let mut out = Vec::new();
    f.start_statue_roll(1, "Steel Blades".into(), at, vec![1], vec![1, 2, 3], &mut out);
    assert_eq!((won(&out), offers(&out)), (vec![1], vec![]));
}

/// Protocol 4 (milestone 10 step 2): views by place and distance, kSaid for those in the same
/// place who don't see the speaker, kTellTo by lasting id.
#[test]
fn protocol4_views_said_and_tells() {
    let mut s = server("p4");
    let addr = s.host.local_addr().unwrap();
    // A holds one other player (ids 3: the server, itself, one more); the others hold six
    let mut gs: Vec<Guest> = vec![
        Guest::connect_offering(addr, "A", ONLINE_BUILD, "c", 3).unwrap(),
        Guest::connect_offering(addr, "B", ONLINE_BUILD, "c", 8).unwrap(),
        Guest::connect_offering(addr, "C", ONLINE_BUILD, "c", 8).unwrap(),
        Guest::connect_offering(addr, "D", ONLINE_BUILD, "c", 8).unwrap(),
    ];
    let mut evs: Vec<Vec<Event>> = vec![Vec::new(); 4];
    let step = |s: &mut Server, gs: &mut Vec<Guest>, evs: &mut Vec<Vec<Event>>, frames: u32, send: &dyn Fn(&mut Guest, usize, u32), done: &dyn Fn(&Server, &[Vec<Event>]) -> bool| {
        for i in 0..frames {
            s.frame();
            for (k, g) in gs.iter_mut().enumerate() {
                send(g, k, i);
                evs[k].extend(g.poll());
            }
            if done(s, evs) {
                return true;
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        false
    };
    // all in the same town: B next to A, C and D farther
    let at = [[0.0, 0.0, 0.0], [100.0, 0.0, 0.0], [2000.0, 0.0, 0.0], [5000.0, 0.0, 0.0]];
    let names = ["A", "B", "C", "D"];
    let town = |k: usize, t: u32| {
        let mut d = state(0, 0, at[k], t);
        d[3] = 1; // town 1
        d
    };
    assert!(step(&mut s, &mut gs, &mut evs, 600, &|g, k, i| {
        if g.connected() && i % 20 == 0 {
            g.send(BROADCAST, APP_CHANNEL, &info(names[k]), true);
            g.send(BROADCAST, APP_CHANNEL, &town(k, i + 1), false);
        }
    }, &|s, _| s.conns.len() == 4 && s.conns.values().all(|c| c.state.is_some() && c.info.is_some())));
    for _ in 0..40 {
        step(&mut s, &mut gs, &mut evs, 1, &|_, _, _| {}, &|_, _| false);
    }
    let conn = |s: &Server, n: &str| *s.conns.iter().find(|(_, c)| c.name == n).unwrap().0;
    let (a, b, c, d) = (conn(&s, "A"), conn(&s, "B"), conn(&s, "C"), conn(&s, "D"));
    assert!(gs.iter().all(|g| g.protocol == imoq_net::PROTOCOL && g.server_run));
    // A sees only B, its nearest
    assert!(s.host.local_id(a, b).is_some() && s.host.local_id(a, c).is_none() && s.host.local_id(a, d).is_none(), "A's view");
    assert!(s.host.local_id(b, c).is_some() && s.host.local_id(b, d).is_some(), "B sees everyone");
    // stand-in lasting ids (no accounts here), told in SYS_JOIN
    assert!(s.conns.values().all(|c| c.player >= 0x8000_0000));
    let b_player = s.conns[&b].player;
    assert!(evs[0].iter().any(|e| matches!(e, Event::Joined { name, player, .. } if name == "B" && *player == b_player)), "{:?}", evs[0]);

    // C speaks: B hears it relayed, A (who doesn't see C) from the server as kSaid
    let line = [&[proto::K_CHAT][..], b"hello town"].concat();
    gs[2].send(BROADCAST, APP_CHANNEL, &line, true);
    let c_player = s.conns[&c].player;
    let heard = |e: &[Event], f: &dyn Fn(Peer, &[u8]) -> bool| e.iter().any(|x| matches!(x, Event::Message { peer, data, .. } if f(*peer, data)));
    assert!(step(&mut s, &mut gs, &mut evs, 300, &|_, _, _| {}, &|_, e| {
        heard(&e[0], &|p, d| p == 0 && d == &proto::said(proto::K_SAID, c_player, "C", "hello town")[..]) && heard(&e[1], &|_, d| d == &line[..])
    }));
    assert!(!heard(&evs[1], &|_, d| d[0] == proto::K_SAID), "B sees C: no kSaid");

    // A tells D (out of A's view) by D's lasting id
    let d_player = s.conns[&d].player;
    let mut tell = vec![proto::K_TELL_TO];
    tell.extend_from_slice(&d_player.to_le_bytes());
    tell.push(5);
    tell.extend_from_slice(b"psst!");
    gs[0].send(HOST, APP_CHANNEL, &tell, true);
    let a_player = s.conns[&a].player;
    assert!(step(&mut s, &mut gs, &mut evs, 300, &|_, _, _| {}, &|_, e| heard(&e[3], &|p, d| p == 0 && d == &proto::said(proto::K_TELL_TO, a_player, "A", "psst!")[..])));
    // to nobody: "not here"; mail to nobody: "no such player"
    let mut tell = vec![proto::K_TELL_TO];
    tell.extend_from_slice(&0x7000_0000u32.to_le_bytes());
    tell.extend_from_slice(&[2, b'h', b'i']);
    gs[0].send(HOST, APP_CHANNEL, &tell, true);
    let mut mail = vec![proto::K_MAIL_TO];
    mail.extend_from_slice(&0x7000_0000u32.to_le_bytes());
    mail.extend_from_slice(&[0, 2, b'h', b'i', 3, 0, b'y', b'o', b'!']);
    gs[0].send(HOST, APP_CHANNEL, &mail, true);
    assert!(step(&mut s, &mut gs, &mut evs, 300, &|_, _, _| {}, &|_, e| {
        heard(&e[0], &|_, d| d == &proto::said(proto::K_TELL_TO, 0, "", "not here")[..]) && heard(&e[0], &|_, d| d == &proto::said(proto::K_TELL_TO, 0, "", "no such player")[..])
    }));
    // mail by id to someone here arrives as kMail from the server
    let mut mail = vec![proto::K_MAIL_TO];
    mail.extend_from_slice(&d_player.to_le_bytes());
    mail.extend_from_slice(&[7, 2, b'h', b'i', 3, 0, b'y', b'o', b'!']);
    gs[0].send(HOST, APP_CHANNEL, &mail, true);
    assert!(step(&mut s, &mut gs, &mut evs, 300, &|_, _, _| {}, &|_, e| heard(&e[3], &|p, d| p == 0 && d == &[proto::K_MAIL, 7, 2, b'h', b'i', 1, b'A', 3, 0, b'y', b'o', b'!'][..])));
}

#[test]
fn a_taken_name_is_shown_tagged_and_kept_per_account() {
    let mut s = server("names");
    let addr = s.host.local_addr().unwrap();
    let account = |k: u8| {
        let mut m = vec![proto::K_ACCOUNT];
        m.extend_from_slice(&[k; 16]);
        m
    };
    let run = |s: &mut Server, gs: &mut Vec<Guest>, evs: &mut Vec<Vec<Event>>, keys: &[u8], done: &dyn Fn(&Server, &[Vec<Event>]) -> bool| {
        evs.resize(gs.len(), Vec::new());
        for i in 0..900 {
            s.frame();
            for (k, g) in gs.iter_mut().enumerate() {
                if g.connected() && i % 30 == 0 {
                    g.send(HOST, APP_CHANNEL, &account(keys[k]), true);
                    g.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
                    g.send(BROADCAST, APP_CHANNEL, &info("Kite"), true);
                    let mut d = state(0, 0, [0.0, 0.0, 0.0], i + 1);
                    d[3] = 1;
                    g.send(BROADCAST, APP_CHANNEL, &d, false);
                }
                evs[k].extend(g.poll());
            }
            if done(s, evs) {
                return true;
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        false
    };
    let named = |s: &Server, n: &str| s.conns.values().any(|c| c.info.as_ref().is_some_and(|i| i.name == n));
    // the first Kite keeps the name
    let mut gs = vec![Guest::connect(addr, "One", ONLINE_BUILD, "c").unwrap()];
    let mut evs = Vec::new();
    assert!(run(&mut s, &mut gs, &mut evs, &[1], &|s, _| named(s, "Kite")));
    // the second is Kite#2: to the first (in its kInfo) and told so itself
    gs.push(Guest::connect(addr, "Two", ONLINE_BUILD, "c").unwrap());
    let info_named = |e: &[Event], n: &str| e.iter().any(|x| matches!(x, Event::Message { data, .. } if Info::parse(data).is_some_and(|i| i.name == n)));
    let told = |e: &[Event]| e.iter().any(|x| matches!(x, Event::Message { peer: 0, data, .. } if data[0] == proto::K_SAID && String::from_utf8_lossy(data).contains("Kite#2")));
    assert!(run(&mut s, &mut gs, &mut evs, &[1, 2], &|s, e| named(s, "Kite#2") && info_named(&e[0], "Kite#2") && info_named(&e[1], "Kite") && told(&e[1])));
    assert!(!evs[1].iter().any(|x| matches!(x, Event::Message { data, .. } if Info::parse(data).is_some_and(|i| i.name == "Kite#2"))), "not its own kInfo echoed");
    // each told the name it goes by (kNamed)
    let told_named = |e: &[Event], n: &str| e.iter().any(|x| matches!(x, Event::Message { peer: 0, data, .. } if data[0] == proto::K_NAMED && data[2..] == *n.as_bytes()));
    assert!(told_named(&evs[0], "Kite") && told_named(&evs[1], "Kite#2"));
    // both gone; the second comes back alone: still Kite#2 (the name is the first account's)
    drop(gs);
    let ids: Vec<Peer> = s.conns.keys().copied().collect();
    for p in ids {
        s.host.kick(p, "test");
    }
    for _ in 0..50 {
        s.frame();
        std::thread::sleep(Duration::from_millis(2));
    }
    assert!(s.conns.is_empty());
    let mut gs = vec![Guest::connect(addr, "Two", ONLINE_BUILD, "c").unwrap()];
    let mut evs = Vec::new();
    assert!(run(&mut s, &mut gs, &mut evs, &[2], &|s, _| named(s, "Kite#2")));
    assert_eq!(s.store.claim_name(&"01".repeat(16), "Kite").as_deref(), Some("Kite"));
    assert_eq!(proto::tagged_name("ABCDEFGHIJKLMNOPQRSTUVW", 12), "ABCDEFGHIJKLMNOPQRST#12"); // (23: kInfo's most)
}

#[test]
fn town_channels_split_a_town_and_keep_parties_together() {
    let mut s = server("channels");
    s.args.channel_size = 2;
    let addr = s.host.local_addr().unwrap();
    let names = ["A", "B", "C", "D", "E"];
    let mut gs: Vec<Guest> = names.iter().map(|n| Guest::connect(addr, n, ONLINE_BUILD, "c").unwrap()).collect();
    let mut evs: Vec<Vec<Event>> = vec![Vec::new(); 5];
    let town = |t: u32| {
        let mut d = state(0, 0, [0.0, 0.0, 0.0], t);
        d[3] = 1;
        d
    };
    let mut t = 0u32;
    // they arrive one by one (each a few frames after the last), so the channels fill in order
    let mut step = |s: &mut Server, gs: &mut Vec<Guest>, evs: &mut Vec<Vec<Event>>, upto: usize, frames: u32| {
        for _ in 0..frames {
            s.frame();
            t += 1;
            for (k, g) in gs.iter_mut().enumerate().take(upto) {
                if g.connected() && t % 10 == 0 {
                    g.send(BROADCAST, APP_CHANNEL, &town(t), false);
                }
                evs[k].extend(g.poll());
            }
            std::thread::sleep(Duration::from_millis(1));
        }
    };
    for k in 1..=5 {
        step(&mut s, &mut gs, &mut evs, k, 60);
    }
    step(&mut s, &mut gs, &mut evs, 5, 40);
    let conn = |s: &Server, n: &str| *s.conns.iter().find(|(_, c)| c.name == n).unwrap().0;
    let ids: Vec<Peer> = names.iter().map(|n| conn(&s, n)).collect();
    let chans: Vec<u8> = ids.iter().map(|p| s.conns[p].channel).collect();
    assert_eq!(chans, vec![1, 1, 2, 2, 3], "filled in order, 2 a channel");
    // another channel is never in view; the same one is
    assert!(s.host.local_id(ids[0], ids[1]).is_some() && s.host.local_id(ids[0], ids[2]).is_none() && s.host.local_id(ids[4], ids[0]).is_none());
    // kChannels: E's town, channel 3, counts 2 2 1, total 5, cap 2
    let last_ch = |e: &[Event]| e.iter().rev().find_map(|x| if let Event::Message { peer: 0, data, .. } = x { (data[0] == proto::K_CHANNELS).then(|| data.clone()) } else { None });
    assert_eq!(last_ch(&evs[4]).unwrap(), proto::channels(1, 3, &[2, 2, 1], 5, 2, proto::CH_OK));
    // chat is the whole server's: C's line reaches D (in view, relayed), and A and E, in other
    // channels, from the server; each of them once, and not C again
    for e in evs.iter_mut() {
        e.clear();
    }
    gs[2].send(BROADCAST, APP_CHANNEL, &[&[proto::K_CHAT][..], b"hi two"].concat(), true);
    step(&mut s, &mut gs, &mut evs, 5, 40);
    let heard = |e: &[Event]| e.iter().any(|x| matches!(x, Event::Message { data, .. } if data.ends_with(b"hi two")));
    assert!(heard(&evs[3]) && heard(&evs[0]) && heard(&evs[4]));
    let times = |e: &[Event]| e.iter().filter(|x| matches!(x, Event::Message { data, .. } if data.ends_with(b"hi two"))).count();
    assert_eq!(evs.iter().map(|e| times(e)).collect::<Vec<_>>(), [1, 1, 0, 1, 1]);
    // E asks for channel 1: full; then a new one (4): moved
    gs[4].send(HOST, APP_CHANNEL, &[proto::K_CHANNELS, 1], true);
    step(&mut s, &mut gs, &mut evs, 5, 30);
    let any_why = |e: &[Event], why: u8| e.iter().any(|x| matches!(x, Event::Message { peer: 0, data, .. } if data[0] == proto::K_CHANNELS && data.last() == Some(&why)));
    assert!(any_why(&evs[4], proto::CH_FULL));
    assert_eq!(s.conns[&ids[4]].channel, 3);
    gs[4].send(HOST, APP_CHANNEL, &[proto::K_CHANNELS, 4], true);
    step(&mut s, &mut gs, &mut evs, 5, 30);
    assert_eq!(s.conns[&ids[4]].channel, 4);
    // a party (A leads, B): B's own request is refused; A's moves both to a new channel
    s.parties.insert(ids[0], vec![ids[0], ids[1]]);
    gs[1].send(HOST, APP_CHANNEL, &[proto::K_CHANNELS, 5], true);
    step(&mut s, &mut gs, &mut evs, 5, 30);
    assert!(any_why(&evs[1], proto::CH_PARTY));
    assert_eq!(s.conns[&ids[1]].channel, 1);
    for e in evs.iter_mut() {
        e.clear();
    }
    gs[0].send(HOST, APP_CHANNEL, &[proto::K_CHANNELS, 0], true);
    step(&mut s, &mut gs, &mut evs, 5, 30);
    let (a, b) = (s.conns[&ids[0]].channel, s.conns[&ids[1]].channel);
    assert!(a == b && a != 1, "moved together: {a} {b}");
    // and A heard the move's kChannels after the newcomers' joins (none in a new channel: just the reason)
    assert_eq!(last_ch(&evs[0]).unwrap().last(), Some(&proto::CH_OK));
    // outside a town: kept as the wish, why 3
    let mut d = state(1, 7, [0.0, 0.0, 0.0], 100_000);
    d[3] = 0xFF;
    for i in 0..40u32 {
        if i % 10 == 0 {
            d[14..18].copy_from_slice(&(100_000 + i).to_le_bytes());
            gs[3].send(BROADCAST, APP_CHANNEL, &d, false);
        }
        s.frame();
        evs[3].extend(gs[3].poll());
        std::thread::sleep(Duration::from_millis(1));
    }
    assert_eq!(s.conns[&ids[3]].state.map(|x| x.area), Some(1));
    gs[3].send(HOST, APP_CHANNEL, &[proto::K_CHANNELS, 2], true);
    for _ in 0..30 {
        s.frame();
        evs[3].extend(gs[3].poll());
        std::thread::sleep(Duration::from_millis(1));
    }
    assert_eq!(s.conns[&ids[3]].channel, 0);
    assert_eq!(last_ch(&evs[3]).unwrap(), proto::channels(-1, 0, &[], 5, 2, proto::CH_KEPT));
    // the gate: town 1's channels listed (channel 0, why 4); a wish for town 2 kept as that town's
    gs[3].send(HOST, APP_CHANNEL, &[proto::K_CHANNELS, 0xFF, 1], true);
    gs[3].send(HOST, APP_CHANNEL, &[proto::K_CHANNELS, 2, 2], true);
    for _ in 0..30 {
        s.frame();
        evs[3].extend(gs[3].poll());
        std::thread::sleep(Duration::from_millis(1));
    }
    let a_ch = s.conns[&ids[0]].channel as usize;
    let listing = evs[3].iter().find_map(|x| if let Event::Message { peer: 0, data, .. } = x { (data[0] == proto::K_CHANNELS && data.last() == Some(&proto::CH_LISTING)).then(|| data.clone()) } else { None }).unwrap();
    assert_eq!((listing[1], listing[2]), (1, 0));
    assert!(listing[3] as usize >= a_ch, "lists town 1's channels");
    assert_eq!((s.conns[&ids[3]].want_channel, s.conns[&ids[3]].want_town), (2, Some(2)));
}

#[test]
fn a_player_has_slots_and_links_a_second_device() {
    let mut s = server("slots");
    let addr = s.host.local_addr().unwrap();
    let file = |name: &str| saves::valid_save(name);
    let join = |s: &mut Server, key: u8| {
        let mut g = Guest::connect(addr, "Kite", ONLINE_BUILD, "c").unwrap();
        let mut heard = Vec::new();
        assert!(run(s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER && d[1] & proto::SERVER_SLOTS != 0)));
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[key; 16]].concat(), true);
        assert!(run(s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SLOTS)));
        (g, heard)
    };
    let act = |s: &mut Server, g: &mut Guest, op: u8, slot: u8, text: &str, want: u8| -> Vec<u8> {
        let mut heard = Vec::new();
        g.send(HOST, APP_CHANNEL, &[&[proto::K_SLOT_DO, op, slot][..], text.as_bytes()].concat(), true);
        assert!(run(s, g, &mut heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == want)), "op {op}");
        heard.into_iter().find(|(_, d)| d[0] == want).unwrap().1
    };
    let says = |d: &[u8], t: &str| String::from_utf8_lossy(d).contains(t);
    let start = |s: &mut Server, key: u8, slot: u8, name: &str| {
        let (mut g, _) = join(s, key);
        assert_eq!(act(s, &mut g, proto::SLOT_PICK, slot, "", proto::K_CHARACTER), [proto::K_CHARACTER, proto::CHAR_NEW]);
        let f = file(name);
        let parts = f.len().div_ceil(proto::CHAR_PART);
        for (i, c) in f.chunks(proto::CHAR_PART).enumerate() {
            g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_FIRST, i as u8, parts as u8][..], c].concat(), true);
        }
        let mut heard = Vec::new();
        assert!(run(s, &mut g, &mut heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| *d == [proto::K_CHARACTER, proto::CHAR_SAVED])));
        g
    };
    // two characters on one device, and one on another
    let g1 = start(&mut s, 1, 1, "Kite");
    let g2 = start(&mut s, 1, 5, "Orca");
    let g3 = start(&mut s, 2, 1, "Elk");
    let pc = hex(&[1; 16]);
    assert_eq!(s.store.slots(&pc).iter().flatten().map(|c| (c.slot, c.name.clone())).collect::<Vec<_>>(), [(1, "Kite".into()), (5, "Orca".into())]);
    // nothing of one is the other's, and both play at once
    assert_eq!(s.conns.values().filter(|c| c.account.as_deref() == Some(&pc)).count(), 2);
    // the same character from elsewhere: the one there leaves, then it comes
    let (mut g4, heard) = join(&mut s, 1);
    let list = &heard.iter().find(|(_, d)| d[0] == proto::K_SLOTS).unwrap().1;
    assert_eq!(list[..3], [proto::K_SLOTS, 8, 0]);
    assert!(says(list, "Kite") && says(list, "Orca") && !says(list, "Elk"));
    // deleting: the name, and not one being played
    assert!(says(&act(&mut s, &mut g4, proto::SLOT_DELETE, 5, "Orc", proto::K_SLOTS), "That isn't the character's name"));
    assert!(says(&act(&mut s, &mut g4, proto::SLOT_DELETE, 5, "orca", proto::K_SLOTS), "being played"));
    let kept = act(&mut s, &mut g4, proto::SLOT_PICK, 5, "", proto::K_CHARACTER);
    assert_eq!(kept[1], proto::CHAR_KEPT);
    assert_eq!(s.conns.values().filter(|c| c.key.as_deref() == Some(&format!("{pc}-5"))).count(), 1);
    drop((g1, g2, g3, g4));
    for p in s.conns.keys().copied().collect::<Vec<_>>() {
        s.host.kick(p, "test");
    }
    for _ in 0..20 {
        s.frame();
    }
    let (mut g1, _) = join(&mut s, 1);
    let left = act(&mut s, &mut g1, proto::SLOT_DELETE, 5, "ORCA", proto::K_SLOTS);
    assert!(says(&left, "Deleted Orca") && !says(&left[15..], "Orca"));
    // the second device joins the account by the first's code, bringing its character
    let code = act(&mut s, &mut g1, proto::SLOT_CODE, 0, "", proto::K_LINK_CODE);
    assert_eq!(code[1], 10);
    let code = String::from_utf8_lossy(&code[2..]).into_owned();
    let (mut g3, _) = join(&mut s, 2);
    assert!(says(&act(&mut s, &mut g3, proto::SLOT_LINK, 0, "AAAA-AAAA", proto::K_SLOTS), "Wrong code"));
    let both = act(&mut s, &mut g3, proto::SLOT_LINK, 0, &code, proto::K_SLOTS);
    assert!(says(&both, "Kite") && says(&both, "Elk"));
    // once, and not without end
    let (mut g5, _) = join(&mut s, 3);
    for _ in 0..5 {
        assert!(says(&act(&mut s, &mut g5, proto::SLOT_LINK, 0, &code, proto::K_SLOTS), "Wrong code"));
    }
    assert!(says(&act(&mut s, &mut g5, proto::SLOT_LINK, 0, &code, proto::K_SLOTS), "Too many"));
    // the console: the deleted back, a code for a player whose key is lost
    assert!(s.console_line("characters") && s.console_line("deleted") && s.console_line("restore 1"));
    assert_eq!(s.store.slots(&pc).iter().flatten().map(|c| c.name.clone()).collect::<Vec<_>>(), ["Kite", "Elk", "Orca"]);
    assert!(s.console_line("delete Elk"));
    assert_eq!(s.store.slots(&pc).iter().flatten().count(), 2);
    assert!(s.console_line(&format!("forget {}/1", &pc[..8])));
    assert_eq!(s.store.devices(&pc), 0);
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn staff_commands_follow_the_accounts_role() {
    let mut s = server("roles");
    s.hooks = webhook::Hooks::listening(true);
    let addr = s.host.local_addr().unwrap();
    // joins a device's account and starts its character in `slot`
    let start = |s: &mut Server, key: u8, slot: u8, name: &str| {
        let mut g = Guest::connect(addr, name, ONLINE_BUILD, "c").unwrap();
        let mut heard = Vec::new();
        assert!(run(s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        g.send(BROADCAST, APP_CHANNEL, &info(name), true);
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[key; 16]].concat(), true);
        if !run(s, &mut g, &mut heard, 300, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SLOTS || d[0] == proto::K_TELL)) || heard.iter().any(|(_, d)| d[0] == proto::K_TELL) {
            return Err(heard.iter().filter(|(_, d)| d[0] == proto::K_TELL).map(|(_, d)| String::from_utf8_lossy(&d[1..]).into_owned()).collect::<Vec<_>>().join(" "));
        }
        g.send(HOST, APP_CHANNEL, &[proto::K_SLOT_DO, proto::SLOT_PICK, slot], true);
        assert!(run(s, &mut g, &mut heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER)));
        Ok(g)
    };
    // a line typed in the chat, as a game sends it (to the server) or an older one did (to all): the
    // answer
    let say = |s: &mut Server, g: &mut Guest, to: Peer, line: &str| -> String {
        g.send(to, APP_CHANNEL, &[&[proto::K_CHAT][..], line.as_bytes()].concat(), true);
        let mut heard = Vec::new();
        run(s, g, &mut heard, 60, |_, _| {}, |_| false);
        heard.iter().filter(|(_, d)| d[0] == proto::K_TELL).map(|(_, d)| String::from_utf8_lossy(&d[1..]).into_owned()).collect::<Vec<_>>().join(" ")
    };
    let mut kite = start(&mut s, 1, 1, "Kite").unwrap();
    let mut elk = start(&mut s, 2, 1, "Elk").unwrap();
    let mut orca = start(&mut s, 3, 1, "Orca").unwrap();
    let (pc, elks) = (hex(&[1; 16]), hex(&[2; 16]));
    // all in one town, each in the others' sight: what one says, the others hear
    let mut heard = Vec::new();
    for i in 0..120u32 {
        for (k, g) in [&mut kite, &mut elk, &mut orca].into_iter().enumerate() {
            if i % 10 == 0 {
                let mut d = state(0, 0, [100.0 * k as f32, 0.0, 0.0], (i + 1) * 50);
                d[3] = 1;
                g.send(BROADCAST, APP_CHANNEL, &d, true);
            }
            g.poll();
        }
        s.frame();
        std::thread::sleep(Duration::from_millis(1));
    }
    kite.send(BROADCAST, APP_CHANNEL, &[&[proto::K_CHAT][..], b"hello"].concat(), true);
    assert!(run(&mut s, &mut orca, &mut heard, 300, |_, _| drop(kite.poll()), |h| h.iter().any(|(_, d)| d.ends_with(b"hello"))), "they hear each other");
    // a player has none, and isn't told there are any; the console's word makes one
    assert!(say(&mut s, &mut kite, HOST, "/kick Elk").contains("no command /kick"));
    assert!(s.console_line("role kite moderator") && s.store.role(&pc) == roles::Role::Moderator);
    assert!(say(&mut s, &mut kite, HOST, "/help").contains("/kick"));
    assert!(say(&mut s, &mut kite, HOST, "/ban Elk").contains("isn't for a moderator"));
    assert!(say(&mut s, &mut kite, HOST, "/lua os.exit()").contains("no command"));
    assert!(say(&mut s, &mut kite, HOST, "/role Kite admin").contains("isn't for"));
    assert!(say(&mut s, &mut kite, HOST, "/kick Kite").contains("that's you"));
    assert!(say(&mut s, &mut kite, HOST, "/kick El").contains("no player El"));
    // muted: nobody hears them, their own game says why; a command is heard by nobody either
    assert!(say(&mut s, &mut kite, BROADCAST, "/mute elk 2h too loud").contains("Elk is muted for 2 hours: too loud"));
    heard.clear();
    run(&mut s, &mut orca, &mut heard, 30, |_, _| {}, |_| false);
    assert!(say(&mut s, &mut elk, HOST, "/help").contains("Yours: /block /unblock /blocks /report."));
    elk.send(BROADCAST, APP_CHANNEL, &[&[proto::K_CHAT][..], b"psst"].concat(), true);
    elk.send(BROADCAST, APP_CHANNEL, &[&[proto::K_PARTY_CHAT][..], b"psst"].concat(), true);
    let mut told = Vec::new();
    for _ in 0..60 {
        s.frame();
        s.ops_frame();
        for (g, l) in [(&mut elk, &mut told), (&mut orca, &mut heard)] {
            l.extend(g.poll().into_iter().filter_map(|e| if let Event::Message { data, channel: APP_CHANNEL, .. } = e { Some((0, data)) } else { None }));
        }
        std::thread::sleep(Duration::from_millis(1));
    }
    assert!(told.iter().any(|(_, d)| d[0] == proto::K_TELL && String::from_utf8_lossy(d).contains("You are muted")));
    let words = |d: &[u8]| matches!(d[0], proto::K_CHAT | proto::K_SAID | proto::K_PARTY_CHAT);
    assert!(!heard.iter().any(|(_, d)| words(d)), "Orca hears neither the command nor the muted");
    assert!(say(&mut s, &mut kite, HOST, "/unmute Elk").contains("no longer muted"));
    orca.poll();
    elk.send(BROADCAST, APP_CHANNEL, &[&[proto::K_CHAT][..], b"free"].concat(), true);
    heard.clear();
    assert!(run(&mut s, &mut orca, &mut heard, 300, |_, _| drop(elk.poll()), |h| h.iter().any(|(_, d)| d.ends_with(b"free"))));
    // a game master gives by an item's name; nobody acts on their own rank or above
    assert!(s.console_line("role Kite gm") && s.console_line("role Orca gm"));
    assert!(say(&mut s, &mut kite, HOST, "/kick Orca").contains("Orca is a game master"));
    let (name, at) = {
        let t = s.tables.clone();
        let i = t.equipment.arm.iter().position(|e| e.name.is_some()).expect("an item with a name");
        (t.equipment.arm[i].name.clone().unwrap(), i as u8)
    };
    elk.poll();
    assert!(say(&mut s, &mut kite, HOST, &format!("/give Elk {name} 3")).contains("x3"));
    heard.clear();
    assert!(run(&mut s, &mut elk, &mut heard, 300, |_, _| {}, |h| h.iter().any(|(_, d)| d[..] == [proto::K_GIVE_ITEM, 8, at, 0, 3])));
    assert!(say(&mut s, &mut kite, HOST, "/give Elk no such thing").contains("no item"));
    // a ban is the account's: none of its characters gets in, until it's lifted
    assert!(say(&mut s, &mut kite, HOST, "/ban Elk 7d cheating").contains("Elk is banned for 7 days: cheating"));
    for _ in 0..(FRAMES_PER_SECOND * 2) {
        s.frame();
        s.ops_frame();
    }
    assert!(!s.conns.values().any(|c| c.account.as_deref() == Some(&elks)));
    drop(elk);
    assert!(start(&mut s, 2, 4, "Other").is_err_and(|w| w.contains("banned for 7 days")));
    assert!(s.console_line("bans") && say(&mut s, &mut kite, HOST, "/unban elk").contains("no longer banned"));
    assert!(start(&mut s, 2, 4, "Other").is_ok());
    // the role goes as fast as it came, and all of it is on record
    assert!(s.console_line("role Kite player"));
    assert!(say(&mut s, &mut kite, HOST, "/kick Orca").contains("no command"));
    assert!(s.console_line("stafflog 50") && s.console_line("staff"));
    // Discord's channels: who came and went in everyone's, what staff did in theirs and only there
    let heard = s.hooks.heard.take().unwrap();
    let (staff, all): (Vec<_>, Vec<_>) = heard.into_iter().partition(|h| h.0);
    let text = |l: Vec<(bool, String)>| l.into_iter().map(|h| h.1).collect::<Vec<_>>().join("\n");
    let (staff, all) = (text(staff), text(all));
    assert!(all.contains("**Elk** entered The World") && all.contains("**Elk** left"), "{all}");
    assert!(!all.contains("cheating") && !all.contains("psst") && !staff.contains("psst") && !staff.contains("hello"), "{all}\n{staff}");
    assert!(staff.contains("**Kite** (game master): /ban Elk 7d cheating → Elk is banned for 7 days"), "{staff}");
    assert!(!staff.contains("/players") && !staff.contains("/help") && !staff.contains("127.0.0.1"), "{staff}");
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn a_cast_names_its_target_in_each_receivers_numbers() {
    // ActionNote: skill 178 as an item, on a player (2), themselves (1)
    let note = |target: u8| [&[proto::K_MEMBER, 1, 178, 0, 2, target, 1, 0, 0, 0][..], &[0; 16]].concat();
    assert_eq!(proto::peer_fields(1, &note(2)), [6]);
    for other in [0, 1, 3] {
        assert!(proto::peer_fields(1, &note(other)).is_empty(), "an enemy's number, or an NPC's, is everyone's");
    }
    let mut condition = note(2);
    condition[1] = 2;
    assert!(proto::peer_fields(1, &condition).is_empty(), "another kind of note");
}

/// IMOQ_MMO_BASE: on a real field, a Risky Treasure holds by its trap: Fortune Wires or the like
/// sprung, a Treasure's better list disarmed. And its enemies keep to the game's speeds there.
#[test]
fn real_fields_boxes_and_speeds() {
    let Ok(base) = std::env::var("IMOQ_MMO_BASE") else { return };
    let t = Arc::new(Tables::load(base.as_ref(), &[]).unwrap());
    let mut seen = std::collections::BTreeMap::new();
    for (n, zone) in [13026, 5010020, 12020033, 20030011, 30012025, 41033040, 8008008, 25040012].into_iter().enumerate() {
        for server in 0..4 {
            let mut f = Field::new(t.clone(), Place { area: 1, zone, floor: -1, block: -1, story: -1 }, server, 16, 3, 300, 1 + n as u64);
            let mut p = Player::new(&t, 1, [0.0; 3], 90, 9999, 100, Element::default(), Gear::default());
            p.max_hp = 9999;
            f.enter(p);
            for _ in 0..field::ENTRY_FRAMES {
                f.step();
            }
            if f.code.is_none() {
                continue;
            }
            let kinds: Vec<(i32, u16)> = f.own_kinds.iter().map(|&k| (k, 0x1FFF)).collect();
            f.take_kinds(1, &kinds, Default::default());
            if n < 2 {
                let lists = |l: u8| -> Vec<i32> { (0..5).filter_map(|r| f.code.as_ref().unwrap().box_item(&t.world, l, -1, r).map(|b| b.code)).collect() };
                let (danger, suka) = (lists(1), lists(2));
                for (claim, from) in [(danger[0], &danger), (suka[0], &suka)] {
                    let at = f.zone.players[0].pos;
                    f.zone.events.push(imoq_world::Event::Dropped { enemy: 0, gimmick: 1, pos: at, dir: 0.0 });
                    let out = f.step();
                    assert!(out.iter().any(|o| matches!(o, Out::To { data, .. } if data[0] == proto::K_DROP && data[13..17] == (-1i32).to_le_bytes())), "its game rolls by the trap");
                    let out = f.take_loot(1, &[], proto::Loot::Opened { item: claim, pos: at, name: "x".into() });
                    let got = out.iter().find_map(|o| if let Out::Naming { data, .. } = o { (data[0] == proto::K_LOOT && data[1] == proto::LOOT_RESULT).then(|| i32::from_le_bytes([data[4], data[5], data[6], data[7]])) } else { None }).expect("a result");
                    assert!(from.contains(&got), "{got:x} of {from:x?}");
                }
            }
            let spots: Vec<[f32; 3]> = f.spawners.iter().map(|s| s.pos).collect();
            let mut last: std::collections::HashMap<u32, [f32; 3]> = Default::default();
            for frame in 0..2400usize {
                if let Some(s) = spots.get(frame / 300 % spots.len().max(1)) {
                    let a = frame as f32 / 60.0;
                    f.zone.players[0].pos = [s[0] + 700.0 * a.cos(), s[1] + 700.0 * a.sin(), s[2]];
                }
                f.zone.players[0].hp = 9999;
                f.step();
                for e in &f.zone.enemies {
                    if let Some(l) = last.insert(e.id, e.pos) {
                        let mut d = [e.pos[0] - l[0], e.pos[1] - l[1]];
                        for k in 0..2 {
                            let w = f.zone.wrap[k];
                            if w > 0.0 && d[k].abs() > w / 2.0 {
                                d[k] -= w * d[k].signum();
                            }
                        }
                        let d = d[0].hypot(d[1]);
                        let s = seen.entry(e.kind).or_insert((0.0f32, e.table.think.max_spd, 0, e.table.param.base.name.clone()));
                        if d > s.0 {
                            (s.0, s.2) = (d, e.act);
                        }
                    }
                }
            }
        }
    }
    let mut all: Vec<_> = seen.into_iter().collect();
    all.sort_by(|a, b| (b.1 .0 / b.1 .1).total_cmp(&(a.1 .0 / a.1 .1)));
    for (k, (d, max, act, name)) in all.iter().take(15) {
        println!("kind {k} {}: {d:.0} a frame at most in act {act}, maxSpd {max}", name.as_deref().unwrap_or("?"));
    }
    println!("{} kinds seen", all.len());
}

/// Two players trade; the server makes both halves on the characters it keeps as the offer is
/// accepted, so neither leaving right away nor an accept that finds the other gone makes copies.
#[test]
fn a_trade_is_made_on_the_kept_characters() {
    let mut s = server("trade");
    let addr = s.host.local_addr().unwrap();
    let item = |category, id, num| saves::Item { category, id, num };
    let send_file = |g: &mut Guest, what: u8, file: &[u8]| {
        let parts = file.len().div_ceil(proto::CHAR_PART);
        for (i, c) in file.chunks(proto::CHAR_PART).enumerate() {
            g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, what, i as u8, parts as u8][..], c].concat(), true);
        }
    };
    let start = |s: &mut Server, key: u8, name: &str, has: &[saves::Item]| {
        let mut g = Guest::connect(addr, name, ONLINE_BUILD, "c").unwrap();
        let mut heard = Vec::new();
        assert!(run(s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        g.send(BROADCAST, APP_CHANNEL, &info(name), true);
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[key; 16]].concat(), true);
        g.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
        assert!(run(s, &mut g, &mut heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER)));
        send_file(&mut g, proto::UP_FIRST, &saves::trade(&saves::valid_save(name), &[], has).unwrap());
        assert!(run(s, &mut g, &mut heard, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == [proto::K_CHARACTER, proto::CHAR_SAVED])));
        g
    };
    let has = |s: &Server, key: u8, i: saves::Item| {
        let f = unhex(&s.store.load(&hex(&[key; 16])).unwrap().save).unwrap();
        saves::trade(&f, &[i], &[]).is_ok()
    };
    let mut kite = start(&mut s, 1, "Kite", &[item(10, 3, 2)]);
    let mut elk = start(&mut s, 2, "Elk", &[item(11, 7, 5)]);
    let frames = |s: &mut Server, gs: &mut [&mut Guest], n: usize, heard: &mut Vec<Vec<u8>>| {
        for i in 0..n {
            for (k, g) in gs.iter_mut().enumerate() {
                if i % 10 == 0 {
                    let mut d = state(0, 0, [100.0 * k as f32, 0.0, 0.0], (i as u32 + 1) * 50);
                    d[3] = 1;
                    g.send(BROADCAST, APP_CHANNEL, &d, true);
                }
                heard.extend(g.poll().into_iter().filter_map(|e| if let Event::Message { data, channel: APP_CHANNEL, .. } = e { Some(data) } else { None }));
            }
            s.frame();
            std::thread::sleep(Duration::from_millis(1));
        }
    };
    let mut heard = Vec::new();
    frames(&mut s, &mut [&mut kite, &mut elk], 150, &mut heard);
    // each is the other's player 2; Kite offers both potions for one of Elk's items
    let offer = [proto::K_TRADE, proto::TRADE_OFFER, 11, 7, 0, 1, 0, 1, 10, 3, 0, 2, 0];
    kite.send(2, APP_CHANNEL, &offer, true);
    frames(&mut s, &mut [&mut kite, &mut elk], 60, &mut heard);
    assert!(heard.iter().any(|d| *d == offer));
    assert!(has(&s, 1, item(10, 3, 2)), "nothing moves before the answer");
    // Elk accepts; neither game saves afterwards
    elk.send(2, APP_CHANNEL, &[proto::K_TRADE, proto::TRADE_ANSWER, proto::TRADE_DONE], true);
    frames(&mut s, &mut [&mut kite, &mut elk], 60, &mut heard);
    assert!(has(&s, 1, item(11, 7, 1)) && !has(&s, 1, item(10, 3, 1)), "Kite's half");
    assert!(has(&s, 2, item(10, 3, 2)) && has(&s, 2, item(11, 7, 4)) && !has(&s, 2, item(11, 7, 5)), "Elk's half");
    // a second answer makes nothing more
    elk.send(2, APP_CHANNEL, &[proto::K_TRADE, proto::TRADE_ANSWER, proto::TRADE_DONE], true);
    frames(&mut s, &mut [&mut kite, &mut elk], 30, &mut heard);
    assert!(!has(&s, 2, item(10, 3, 3)));
    // declined: nothing
    let offer = [proto::K_TRADE, proto::TRADE_OFFER, 11, 7, 0, 1, 0, 1, 11, 7, 0, 1, 0];
    kite.send(2, APP_CHANNEL, &offer, true);
    frames(&mut s, &mut [&mut kite, &mut elk], 30, &mut heard);
    elk.send(2, APP_CHANNEL, &[proto::K_TRADE, proto::TRADE_ANSWER, 2], true);
    frames(&mut s, &mut [&mut kite, &mut elk], 30, &mut heard);
    assert!(has(&s, 1, item(11, 7, 1)) && has(&s, 2, item(11, 7, 4)));
    // Kite offers and leaves; Elk's yes finds them gone: both halves all the same
    let offer = [proto::K_TRADE, proto::TRADE_OFFER, 10, 3, 0, 2, 0, 1, 11, 7, 0, 1, 0];
    kite.send(2, APP_CHANNEL, &offer, true);
    frames(&mut s, &mut [&mut kite, &mut elk], 30, &mut heard);
    drop(kite);
    for _ in 0..40000 {
        if s.conns.len() == 1 {
            break;
        }
        elk.poll();
        s.frame();
        std::thread::sleep(Duration::from_millis(1));
    }
    assert_eq!(s.conns.len(), 1, "Kite left");
    elk.send(2, APP_CHANNEL, &[proto::K_TRADE, proto::TRADE_ANSWER, proto::TRADE_DONE], true);
    frames(&mut s, &mut [&mut elk], 60, &mut heard);
    assert!(has(&s, 1, item(10, 3, 2)) && !has(&s, 1, item(11, 7, 1)), "Kite's, kept for when they're back");
    assert!(has(&s, 2, item(11, 7, 5)) && !has(&s, 2, item(10, 3, 1)));
    // a save their game sends by itself is kept as one they asked for
    let f = saves::trade(&saves::valid_save("Elk"), &[], &[item(12, 1, 1)]).unwrap();
    send_file(&mut elk, proto::UP_AUTO, &f);
    frames(&mut s, &mut [&mut elk], 200, &mut heard);
    assert!(has(&s, 2, item(12, 1, 1)));
}

/// IMOQ_MMO_BASE: a portal's beaten group doesn't come back while anyone is in the field, near or
/// far, however long; it does once everyone has left.
#[test]
fn a_beaten_group_waits_for_everyone_to_leave() {
    let Ok(base) = std::env::var("IMOQ_MMO_BASE") else { return };
    let t = Arc::new(Tables::load(base.as_ref(), &[]).unwrap());
    let frames = |f: &mut Field, at: [f32; 3], n: usize| {
        for _ in 0..n {
            f.zone.players[0].pos = at;
            f.zone.players[0].hp = 9999;
            f.step();
        }
    };
    // a field with a portal that gives enemies (not a box)
    let (mut f, i) = [5010020, 12020033, 20030011, 30012025, 41033040, 8008008, 25040012]
        .into_iter()
        .find_map(|zone| {
            let mut f = Field::new(t.clone(), Place { area: 1, zone, floor: -1, block: -1, story: -1 }, 0, 16, 3, 5, 1);
            let mut p = Player::new(&t, 1, [0.0; 3], 90, 9999, 100, Element::default(), Gear::default());
            p.max_hp = 9999;
            f.enter(p);
            frames(&mut f, [0.0; 3], field::ENTRY_FRAMES as usize);
            let kinds: Vec<(i32, u16)> = f.own_kinds.iter().map(|&k| (k, 0x1FFF)).collect();
            f.take_kinds(1, &kinds, Default::default());
            let spots: Vec<(field::SpotKind, [f32; 3])> = f.spawners.iter().map(|s| (s.kind, s.pos)).collect();
            let i = (0..spots.len()).find(|&i| {
                spots[i].0 == field::SpotKind::Portal && {
                    frames(&mut f, spots[i].1, 300);
                    !f.spawners[i].members.is_empty()
                }
            })?;
            Some((f, i))
        })
        .expect("a portal's group");
    let spots: Vec<[f32; 3]> = f.spawners.iter().map(|s| s.pos).collect();
    let (here, away) = (spots[i], [spots[i][0] + 6000.0, spots[i][1] + 6000.0, 0.0]);
    let members = f.spawners[i].members.clone();
    f.zone.enemies.retain(|e| !members.contains(&e.id));
    frames(&mut f, here, 60 * 20);
    assert!(f.spawners[i].members.is_empty(), "four times the respawn time, and the player never left");
    // away as long again, and back: still cleared, as the game's portals are for a visit
    frames(&mut f, away, 60 * 20);
    frames(&mut f, here, 60 * 8);
    assert!(f.spawners[i].members.is_empty() && f.spawners[i].due == u64::MAX, "cleared while anyone is in the field");
    // everyone gone from the field, and back
    f.leave(1);
    for _ in 0..10 {
        f.step();
    }
    assert_eq!(f.enter(Player::new(&t, 1, here, 5, 500, 50, Element::default(), Gear::default())), 1, "back for whoever comes next");
}

#[test]
fn places_step_at_the_games_pace() {
    // the game runs its logic 30 times a second in The World; at the loop's 60 the server's enemies
    // moved, struck and recovered twice as fast as the game's
    assert_eq!(imoq_world::FRAMES_PER_SECOND, 30);
    let mut s = server("pace");
    let key = Key { party: SHARED, area: 1, zone: 13026, dungeon: 0, floor: -1 };
    assert!(s.open_field(key, 0));
    let from = s.fields[&key].zone.frame;
    for _ in 0..FRAMES_PER_SECOND * 2 {
        s.frame();
    }
    assert_eq!(s.fields[&key].zone.frame - from, 60, "two seconds of the server's loop");
    assert!(SERVE_FRAMES % FRAMES_PER_STEP == 0 && SNAPSHOT_FRAMES % FRAMES_PER_STEP == 0);
}

/// The shared looks (port/net/looks.cpp): a game offers its looks to each player it comes to see,
/// once. Players' views are brought up to date at different frames, so one sees the other first and
/// its offer can come while the other doesn't see it yet: the server tells it with the player.
#[test]
fn players_hear_each_others_looks_whoever_sees_first() {
    // [kOffer, 1 look, (kind, key, size u32, sha1)]
    let offer = |k: u8| [&[1, 1, 1, k, 9, 0, 0, 0][..], &[k; 20]].concat();
    for after in 0..10 {
        let mut s = server(&format!("offers{after}"));
        let addr = s.host.local_addr().unwrap();
        let mut guests = vec![Guest::connect(addr, "A", ONLINE_BUILD, "c").unwrap()];
        let mut heard = [Vec::new(), Vec::new()];
        for i in 0..150 {
            if i == 30 + after {
                guests.push(Guest::connect(addr, "B", ONLINE_BUILD, "c").unwrap());
            }
            for (k, g) in guests.iter_mut().enumerate() {
                for e in g.poll() {
                    match e {
                        Event::Joined { peer, .. } => drop(g.send(peer, looks::CHANNEL, &offer(k as u8 + 1), true)), // (looks.cpp: on_joined)
                        Event::Message { channel: looks::CHANNEL, data, .. } => heard[k].push(data),
                        _ => {}
                    }
                }
            }
            s.frame();
            std::thread::sleep(Duration::from_millis(1));
        }
        assert!(heard[0].contains(&offer(2)), "A hears B's, B joining {after} frames on");
        assert!(heard[1].contains(&offer(1)), "B hears A's, B joining {after} frames on");
    }
}

#[test]
fn staff_move_players_and_wear_their_tag() {
    let mut s = server("moves");
    let addr = s.host.local_addr().unwrap();
    let names = ["Kite", "[GM] Elk", "Orca"];
    let mut gs: Vec<Guest> = Vec::new();
    let mut heard: Vec<Vec<(Peer, Vec<u8>)>> = vec![Vec::new(); 3];
    for (k, n) in names.iter().enumerate() {
        let mut g = Guest::connect(addr, n, ONLINE_BUILD, "c").unwrap();
        assert!(run(&mut s, &mut g, &mut heard[k], 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        g.send(BROADCAST, APP_CHANNEL, &info(n), true);
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[k as u8 + 1; 16]].concat(), true);
        assert!(run(&mut s, &mut g, &mut heard[k], 300, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SLOTS)));
        g.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
        assert!(run(&mut s, &mut g, &mut heard[k], 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER)));
        gs.push(g);
    }
    let town = |t: i8, x: f32| {
        let mut d = state(0, 0, [x, 5.0, 0.0], 0);
        d[3] = t as u8;
        d
    };
    let mut places = [town(1, 100.0), town(0, 200.0), dungeon_state(ZONE, 2, 3, [700.0, 800.0, 9.0], 0)];
    let mut time = 0u32;
    // everyone's game says where it is, for `frames`
    let mut go = |s: &mut Server, gs: &mut [Guest], heard: &mut [Vec<(Peer, Vec<u8>)>], places: &[Vec<u8>; 3], frames: u32| {
        for i in 0..frames {
            for (k, g) in gs.iter_mut().enumerate() {
                if i % 10 == 0 {
                    time += 50;
                    let mut d = places[k].clone();
                    d[14..18].copy_from_slice(&time.to_le_bytes());
                    g.send(BROADCAST, APP_CHANNEL, &d, true);
                }
                heard[k].extend(g.poll().into_iter().filter_map(|e| if let Event::Message { peer, data, channel: APP_CHANNEL, .. } = e { Some((peer, data)) } else { None }));
            }
            s.frame();
            s.ops_frame();
            std::thread::sleep(Duration::from_millis(1));
        }
    };
    let cmd = |g: &mut Guest, line: &str| g.send(HOST, APP_CHANNEL, &[&[proto::K_CHAT][..], line.as_bytes()].concat(), true);
    let told = |h: &[(Peer, Vec<u8>)], t: &str| h.iter().any(|(_, d)| d[0] == proto::K_TELL && String::from_utf8_lossy(&d[1..]).contains(t));
    let sent = |h: &[(Peer, Vec<u8>)]| h.iter().rev().find(|(p, d)| *p == HOST && d[0] == proto::K_MOVE).map(|(_, d)| d.clone());
    go(&mut s, &mut gs, &mut heard, &places, 60);
    let conn = |s: &Server, n: &str| s.conns.iter().find(|(_, c)| c.info.as_ref().is_some_and(|i| i.name == n)).map(|(&p, _)| p);
    let (kite, elk, orca) = (conn(&s, "Kite").unwrap(), conn(&s, "Elk").expect("a tag of their own making is dropped"), conn(&s, "Orca").unwrap());

    // the tag: told to the others and to the player, and no player's game can say it
    assert!(s.console_line("role Kite gm"));
    gs[1].send(BROADCAST, APP_CHANNEL, &[proto::K_STAFF, 3], true);
    gs[1].send(BROADCAST, APP_CHANNEL, &proto::moved(&State::parse(&places[0]).unwrap(), 0, false), true);
    go(&mut s, &mut gs, &mut heard, &places, 60);
    let kite_at_elks = s.host.local_id(elk, kite).unwrap() as Peer;
    assert!(heard[1].contains(&(kite_at_elks, vec![proto::K_STAFF, 2])) && heard[0].contains(&(HOST, vec![proto::K_STAFF, 2])));
    assert!(!heard[0].iter().chain(&heard[2]).any(|(p, d)| *p != HOST && (d[0] == proto::K_MOVE || d[0] == proto::K_STAFF && d[1] == 3)));

    // summon: their game is told where; once it's there the staff member hears
    cmd(&mut gs[1], "/summon Kite");
    cmd(&mut gs[0], "/summon Elk");
    go(&mut s, &mut gs, &mut heard, &places, 30);
    assert!(told(&heard[1], "no command /summon") && sent(&heard[0]).is_none());
    assert!(told(&heard[1], "Kite summons you.") && !told(&heard[0], "Elk is here."));
    let m = sent(&heard[1]).unwrap();
    assert_eq!((m.len(), m[1], m[2], &m[11..15]), (24, 0, 1, &100f32.to_le_bytes()[..]));
    places[1] = town(1, 100.0);
    go(&mut s, &mut gs, &mut heard, &places, 30);
    assert!(told(&heard[0], "Elk is here.") && s.moves.is_empty());

    // teleport into a dungeon: that party's copy of the floor, as long as the visit lasts
    cmd(&mut gs[0], "/teleport Orca");
    go(&mut s, &mut gs, &mut heard, &places, 30);
    let m = sent(&heard[0]).unwrap();
    assert_eq!((m[1], i32::from_le_bytes(m[3..7].try_into().unwrap()), m[7], m[8]), (2, ZONE, 2, 3));
    places[0] = places[2].clone();
    go(&mut s, &mut gs, &mut heard, &places, 60);
    assert!(told(&heard[0], "You are with Orca."));
    assert_eq!((s.copy_of(kite, ZONE), s.copy_of(kite, ZONE + 1)), (orca, kite));
    assert!(s.conns[&kite].field.is_some() && s.conns[&kite].field == s.conns[&orca].field);
    places[0] = town(1, 100.0);
    go(&mut s, &mut gs, &mut heard, &places, 60);
    assert_eq!(s.copy_of(kite, ZONE), kite, "over once they're back in town");

    // not into a story's area, not oneself, not staff as high; a game that doesn't go is told of
    let event = dungeon_state(-27, 0, 0, [1.0; 3], 0);
    places[2] = event;
    go(&mut s, &mut gs, &mut heard, &places, 30);
    cmd(&mut gs[0], "/teleport Orca");
    cmd(&mut gs[0], "/summon Kite");
    cmd(&mut gs[0], "/summon Orca");
    go(&mut s, &mut gs, &mut heard, &places, 30);
    assert!(told(&heard[0], "story area") && told(&heard[0], "that's you") && s.moves.len() == 1);
    s.frame += 101 * FRAMES_PER_SECOND as u64;
    go(&mut s, &mut gs, &mut heard, &places, 10);
    assert!(told(&heard[0], "Orca didn't get there") && s.moves.is_empty());
    assert!(s.console_line("role Orca gm"));
    cmd(&mut gs[0], "/summon Orca");
    go(&mut s, &mut gs, &mut heard, &places, 30);
    assert!(told(&heard[0], "Orca is a game master") && s.moves.is_empty());
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn names_lose_a_staff_tag_of_their_own() {
    for (n, want) in [("Elk", "Elk"), ("[GM] Elk", "Elk"), ("(g.m.)<Admin>Elk", "Elk"), ("[GM]", "Player"), ("<Aura> Elk", "<Aura> Elk"), ("GMork", "GMork"), ("[GM Elk", "[GM Elk"), ("", "Player")] {
        assert_eq!(proto::untagged(n), want, "{n}");
    }
}

#[cfg(unix)]
#[test]
fn a_restart_is_tried_first_and_warned_of() {
    let mut s = server("restart");
    let until = |s: &mut Server, done: &dyn Fn(&Server) -> bool| {
        for _ in 0..2000 {
            s.frame();
            s.ops_frame();
            if done(s) {
                return true;
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        false
    };
    // it couldn't start again (its options, its base): the server goes on
    s.updates.set_program("/bin/false");
    assert!(s.console_line("restart 2") && s.updates.restart_asked());
    assert!(until(&mut s, &|s| !s.updates.restart_asked()));
    assert!(s.ops.stop_at.is_none() && !s.ops.restarting);
    // it can: a warning, then the stop that starts it again; cancel takes it back, a stop stays one
    s.updates.set_program("/bin/true");
    assert!(s.console_line("restart 2"));
    assert!(until(&mut s, &|s| s.ops.stop_at.is_some()) && s.ops.restarting);
    assert_eq!(s.stop_text("2 seconds"), "The server restarts in 2 seconds.");
    assert!(s.console_line("cancel") && s.ops.stop_at.is_none() && !s.ops.restarting);
    assert!(s.console_line("restart 9"));
    assert!(until(&mut s, &|s| s.ops.stop_at.is_some()));
    assert!(s.console_line("stop 9") && !s.ops.restarting);
    assert!(s.console_line("restart 1"));
    assert!(until(&mut s, &|s| s.ops.stopping) && s.updates.restart);
    s.shut_down();
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn grunty_food_and_the_spring_are_sources() {
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 60, Element::default(), Gear::default()));
    f.enter(Player::new(&t, 2, [0.0; 3], 5, 500, 60, Element::default(), Gear::default()));
    f.step();
    let counted = |out: &[Out]| out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("counted") && !l.contains("not counted")));
    let food = |item: i32, x: f32| proto::Loot::Food { item, pos: [x, 0.0, 0.0] };
    assert!(counted(&f.take_loot(1, &[], food(0xF_001A, 100.0))), "a food near them");
    assert!(!counted(&f.take_loot(1, &[], food(0xF_001B, 120.0))), "the same place again");
    assert!(counted(&f.take_loot(1, &[], food(0xF_0029, 400.0))), "another food");
    assert!(!counted(&f.take_loot(1, &[], food(0xF_0050, 600.0))), "not a food's item");
    assert!(!counted(&f.take_loot(1, &[], food(0xF_001C, 5000.0))), "far from them");
    let spring = |thrown: i32, item: i32| proto::Loot::Spring { item, thrown, pos: [300.0, 0.0, 0.0] };
    assert!(!counted(&f.take_loot(1, &[], spring(0x0_0001, 0x1_0002))), "another kind of equipment");
    assert!(!counted(&f.take_loot(1, &[], spring(0x0_0001, 0xF_0002))), "not equipment");
    assert!(counted(&f.take_loot(1, &[], spring(0x0_0001, 0x0_0002))), "the next rank");
    assert!(!counted(&f.take_loot(1, &[], spring(0x0_0002, 0x0_0003))), "one of the kind a field");
    // honest with one it can't change: it back and both axes (a report: all three were taken back)
    assert!(counted(&f.take_loot(2, &[], spring(0x9_0029, 0x9_0029))), "the thrown one back");
    assert!(counted(&f.take_loot(2, &[], spring(0x9_0029, 0x3_003C))), "the gold axe");
    assert!(counted(&f.take_loot(2, &[], spring(0x9_0029, 0x3_003D))), "the silver axe");
    assert!(!counted(&f.take_loot(2, &[], spring(0x9_0029, 0x3_003D))), "not an axe twice");
    // used from the edge of its reach (gamectrl.cpp: its width 500 + 300 + the player's 45), and
    // from far off
    let at = |thrown: i32, item: i32, x: f32| proto::Loot::Spring { item, thrown, pos: [x, 0.0, 0.0] };
    f.enter(Player::new(&t, 3, [0.0; 3], 5, 500, 60, Element::default(), Gear::default()));
    f.enter(Player::new(&t, 4, [0.0; 3], 5, 500, 60, Element::default(), Gear::default()));
    f.step();
    assert!(counted(&f.take_loot(3, &[], at(0x2_0002, 0x2_0004, 845.0))), "at the edge of its reach");
    assert!(!counted(&f.take_loot(4, &[], at(0x2_0002, 0x2_0004, 5000.0))), "far from them");
    assert!(!counted(&f.take_loot(2, &[], spring(0x9_0029, 0x9_002A))), "three at most");
}

// A spring the character used on an earlier visit (the server's record: Account::springs) gives
// nothing; on the visit it's used, the honest answer's three still come.
#[test]
fn a_spring_used_before_gives_nothing() {
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 60, Element::default(), Gear::default()));
    f.enter(Player::new(&t, 2, [0.0; 3], 5, 500, 60, Element::default(), Gear::default()));
    f.step();
    let counted = |out: &[Out]| out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("counted") && !l.contains("not counted")));
    let spring = |thrown: i32, item: i32| proto::Loot::Spring { item, thrown, pos: [300.0, 0.0, 0.0] };
    f.spring_spent.insert(1);
    let out = f.take_loot(1, &[], spring(0x0_0001, 0x0_0002));
    assert!(!counted(&out), "used on an earlier visit");
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("used on an earlier visit"))));
    assert!(!f.spring_gave(1));
    // player 2 hasn't used it: their first gift counts, and the rest of that use's three too
    // (the record has it from the first: main.rs marks them spent for the next ones)
    assert!(counted(&f.take_loot(2, &[], spring(0x9_0029, 0x9_0029))));
    assert!(f.spring_gave(2));
    f.spring_spent.insert(2);
    assert!(counted(&f.take_loot(2, &[], spring(0x9_0029, 0x3_003C))), "the same visit's gold axe");
}




// A field's portal cleared, everyone gone to town, and back before the server closed the field:
// the portal stays cleared, and the arriving player's game hears so (kLoot 6, 2), as its fresh
// copy of the field would show it.
#[test]
fn cleared_portals_told_to_arriving_players() {
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 300, 1);
    let portal = |pos: [f32; 3], due: u64, again: bool| field::Spawner { pos, kind: field::SpotKind::Portal, members: Vec::new(), due, opens_at: None, filled: true, again, room: None, fixed: None };
    // (someone already there, who cleared it: a field nobody is in has it back for whoever
    // arrives, a_field_nobody_was_in_has_its_cleared_portals_back)
    f.enter(Player::new(&t, 2, [-50_000.0, -50_000.0, 0.0], 5, 500, 60, Element::default(), Gear::default()));
    f.spawners.push(portal([1000.0, 0.0, 0.0], u64::MAX / 2, false)); // cleared
    f.spawners.push(portal([9000.0, 0.0, 0.0], 0, true)); // ready
    f.kinds = vec![(0, 0x7FF)]; // (spawners are only looked at with the field's kinds)
    f.enter(Player::new(&t, 1, [50_000.0, 50_000.0, 0.0], 5, 500, 60, Element::default(), Gear::default()));
    let told = |out: &[Out]| -> Vec<Vec<u8>> { out.iter().filter_map(|o| match o { Out::To { peer: 1, data, .. } if data[..2] == [proto::K_LOOT, proto::LOOT_GONE] => Some(data.clone()), _ => None }).collect() };
    let mut got = Vec::new();
    for _ in 0..(4 * field::ENTRY_FRAMES) {
        got.extend(told(&f.step()));
    }
    assert_eq!(got, vec![proto::loot_gone(2, [1000.0, 0.0, 0.0])], "the cleared one, once");
    // one that left a box nobody opened is cleared too: its circle would stand round the box
    f.leave(1);
    f.spawners[0].again = true;
    f.spawners[0].due = 0;
    f.drops.push(field::Drop { num: 1, gimmick: 0, root: 2, pos: [1000.0, 0.0, 0.0], dir: 0.0, spawner: Some(0), told: vec![2], item: None, trap: -1, disarmed: None });
    f.enter(Player::new(&t, 1, [50_000.0, 50_000.0, 0.0], 5, 500, 60, Element::default(), Gear::default()));
    let mut got = Vec::new();
    for _ in 0..(4 * field::ENTRY_FRAMES) {
        got.extend(told(&f.step()));
    }
    assert_eq!(got, vec![proto::loot_gone(2, [1000.0, 0.0, 0.0])], "the box's");
}

#[test]
fn enemies_are_sent_where_the_players_game_has_them() {
    // A player who walked one way across the seams: the server's copy of them is two field sizes
    // out, their game's own position inside the field. An enemy beside them goes to their game in
    // the game's copy (it folds back only one field size: the enemy showed a field away,
    // untargetable, in Delta Sleepy Law's March and 131139150).
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.zone.wrap = [48000.0, 48000.0];
    f.enter(Player::new(&t, 1, [1000.0, -95000.0, 0.0], 5, 500, 50, Element::default(), Gear::default()));
    f.reported.insert(1, [1000.0, 1000.0, 0.0]);
    f.zone.spawn(0, [1200.0, 1000.0, 0.0], 0.0).unwrap();
    let snap = f.snapshot(1, 0).unwrap();
    assert_eq!(snap[1], 1, "the enemy is within reach");
    let at = |o: usize| f32::from_le_bytes([snap[o], snap[o + 1], snap[o + 2], snap[o + 3]]);
    assert_eq!((at(12 + 14), at(12 + 18)), (1200.0, 1000.0), "in the game's copy");
    assert_eq!(f.for_game(1, [1200.0, 1000.0 - 96000.0, 0.0]), [1200.0, 1000.0, 0.0]);
    // gone: the server's copy again
    f.leave(1);
    assert!(f.reported.is_empty());
}

/// kAi bytes: each member's slot, HP (of 300) and position.
fn ai_report(members: &[(u8, i32, [f32; 3])]) -> Vec<u8> {
    let mut d = vec![proto::K_AI, members.len() as u8];
    for &(slot, hp, pos) in members {
        let mut m = vec![0u8; proto::AI_MEMBER_SIZE];
        m[0] = slot;
        m[4..6].copy_from_slice(&5i16.to_le_bytes()); // level
        m[6..8].copy_from_slice(&(hp as i16).to_le_bytes());
        m[8..10].copy_from_slice(&300i16.to_le_bytes());
        m[10..12].copy_from_slice(&40i16.to_le_bytes());
        for (k, v) in pos.iter().enumerate() {
            m[52 + 4 * k..56 + 4 * k].copy_from_slice(&v.to_le_bytes());
        }
        d.extend(m);
    }
    d
}

#[test]
fn enemies_choose_ai_party_members_too() {
    // A player down with their AI party member up: the enemies went still, having nobody to
    // choose (the server didn't know the member), and the party never fell to gate out. The
    // member is now a target as the game's party members are, and the hits go to its player's
    // game with its slot.
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    let mut p = Player::new(&t, 1, [0.0, 0.0, 0.0], 5, 500, 50, Element::default(), Gear::default());
    p.hp = 0;
    f.enter(p);
    let members = proto::parse_ai(&ai_report(&[(1, 300, [300.0, 0.0, 0.0])])).unwrap();
    assert_eq!(members[0].slot, 1);
    assert_eq!((members[0].hp, members[0].max_hp, members[0].level, members[0].pos), (300, 300, 5, [300.0, 0.0, 0.0]));
    let out = f.take_ai(1, &members);
    assert!(out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("AI party member"))));
    let ai = imoq_world::ai_id(1, 1);
    assert_eq!(imoq_world::ai_parts(ai), Some((1, 1)));
    assert_eq!(imoq_world::ai_parts(1), None);
    assert!(f.zone.players.iter().any(|p| p.id == ai && p.ai_of == Some(1)));
    f.zone.spawn(0, [600.0, 0.0, 0.0], 0.0).unwrap();
    let (mut on_ai, mut on_player) = (0, 0);
    for _ in 0..600 {
        for o in f.step() {
            if let Out::To { peer: 1, data, .. } = o {
                match Affect::parse(&data) {
                    Some(a) if a.t == proto::T_ON_AI + proto::T_HIT && a.p[2] == 1 => on_ai += 1,
                    Some(a) if a.t == proto::T_HIT => on_player += 1,
                    _ => {}
                }
            }
        }
    }
    assert!(on_ai > 0, "the enemy goes for the AI member, its hits to the player's game");
    assert_eq!(on_player, 0, "nothing on the player, who is down");
    // gone from their game's report: gone here; and with the player
    f.take_ai(1, &[]);
    assert_eq!(f.zone.players.len(), 1);
    f.take_ai(1, &members);
    f.leave(1);
    assert!(f.zone.players.is_empty());
    // malformed reports
    assert!(proto::parse_ai(&ai_report(&[(3, 300, [0.0; 3])])).is_none(), "slot 3");
    assert!(proto::parse_ai(&ai_report(&[(1, 300, [0.0; 3]), (1, 300, [0.0; 3])])).is_none(), "one slot twice");
    let mut short = ai_report(&[(1, 300, [0.0; 3])]);
    short.pop();
    assert!(proto::parse_ai(&short).is_none());
    assert!(proto::parse_ai(&ai_report(&[(2, 300, [f32::NAN, 0.0, 0.0])])).is_none(), "not a position");
}

#[test]
fn an_ai_party_members_hit_is_its_own() {
    // An AI member's hit (AI_MEMBER) was worked out as its player's: from the player's place, so
    // a member fighting beside an enemy the player stood back from was refused (out of reach), as
    // with the player down (down). The enemy couldn't be hurt and went on hitting the party. It's
    // the member's now (the player's nearest one to the enemy), credited to the player.
    let t = tables();
    for player_down in [false, true] {
        let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
        let mut p = Player::new(&t, 1, [0.0, 0.0, 0.0], 5, 500, 50, Element::default(), Gear::default());
        if player_down {
            p.hp = 0;
        }
        f.enter(p);
        let members = proto::parse_ai(&ai_report(&[(1, 300, [3000.0, 0.0, 0.0]), (2, 300, [9000.0, 0.0, 0.0])])).unwrap();
        f.take_ai(1, &members);
        let e = f.zone.spawn(0, [3100.0, 0.0, 0.0], 0.0).unwrap();
        let hit = |ai: bool| Affect { id: field::wire_id(e), t: proto::T_HIT, p: [0, 1, if ai { field::AI_MEMBER } else { 0 }] };
        let refused = |out: &[Out]| out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("refused")));
        assert!(refused(&f.take_affect(1, &hit(false))), "the player's own hit, from 3000 away: refused");
        f.zone.take_events();
        let out = f.take_affect(1, &hit(true));
        assert!(!refused(&out), "the member's, beside it: taken (player down: {player_down}): {out:?}");
        let near = imoq_world::ai_id(1, 1);
        assert!(f.zone.events.iter().any(|ev| matches!(ev, imoq_world::Event::Hit { by: imoq_world::Who::Player(b), to: imoq_world::Who::Enemy(x), .. } if *b == near && *x == e)), "the nearer member's hit");
        // shown to the player's game as theirs, an AI member's
        let shown = f.step().into_iter().any(|o| {
            matches!(o, Out::Naming { peer: 1, ref data, ref ids } if *ids == [(proto::AFFECT_P1, 1)] && Affect::parse(data).is_some_and(|a| a.t == proto::T_SHOW_ONLY + proto::T_HIT && a.p[1] & proto::SHOWN_BY != 0 && a.p[2] == 1))
        });
        assert!(shown, "shown as player 1's AI member's");
    }
}

#[test]
fn enemies_leave_a_quiet_player_alone() {
    // A game that stopped sending its state left a still copy of its player here, which enemies
    // went on fighting until it was down, while the player, unheard, fought on (enemies they
    // couldn't hurt downed them). A quiet player (and their AI members) is off the target list.
    let t = tables();
    let hits = |quiet: bool| {
        let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
        let mut p = Player::new(&t, 1, [0.0, 0.0, 0.0], 1, 500, 10, Element::default(), Gear::default());
        p.quiet = quiet;
        f.enter(p);
        f.take_ai(1, &proto::parse_ai(&ai_report(&[(1, 300, [100.0, 0.0, 0.0])])).unwrap());
        f.zone.spawn(0, [300.0, 0.0, 0.0], 0.0).unwrap();
        let mut n = 0;
        for _ in 0..1500 {
            for o in f.step() {
                if let Out::To { peer: 1, data, .. } = o {
                    if matches!(Affect::parse(&data), Some(a) if a.t == proto::T_HIT || a.t == proto::T_ON_AI + proto::T_HIT) {
                        n += 1;
                    }
                }
            }
        }
        n
    };
    assert!(hits(false) > 0, "heard: the enemy fights them");
    assert_eq!(hits(true), 0, "quiet: nobody of theirs is hit");
}

#[test]
fn grunty_foods_side_by_side_each_count_once() {
    // Issue #26: foods 146-190 apart, picked one after another, were taken as the first one
    // again (a 200 radius) and every gain after the first was taken back. Each counts now; the
    // same food (its game sends the food's own place) still doesn't count twice.
    let t = tables();
    let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
    f.enter(Player::new(&t, 1, [0.0, 0.0, 0.0], 5, 500, 50, Element::default(), Gear::default()));
    let mut pick = |f: &mut Field, x: f32| {
        f.zone.player_mut(1).unwrap().pos = [x, 0.0, 0.0];
        let out = f.take_loot(1, &[], proto::Loot::Food { item: (15 << 16) | 0x23, pos: [x, 20.0, 0.0] });
        out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("counted") && !l.contains("not counted")))
    };
    let mut x = 0.0;
    for gap in [0.0, 146.0, 190.0, 160.0] {
        x += gap;
        assert!(pick(&mut f, x), "the food at {x} counts");
    }
    assert!(!pick(&mut f, x), "the same food again doesn't");
    assert!(!pick(&mut f, 146.0), "nor an earlier one");
}

#[test]
fn nobody_is_downed_in_the_tutorial_field() {
    // The tutorial's Goblin, held by Orca's lesson, still hits back when struck, for as long as
    // the player takes: a weak character went down there with no way on. In its field (event area
    // 14: Zone::no_death) enemies' hits leave a player at 1 HP; elsewhere they down them.
    let t = tables();
    for no_death in [true, false] {
        let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
        f.zone.no_death = no_death;
        let p = Player::new(&t, 1, [0.0, 0.0, 0.0], 1, 30, 10, Element::default(), Gear::default());
        f.enter(p);
        f.zone.spawn(0, [300.0, 0.0, 0.0], 0.0).unwrap();
        let mut hits = 0;
        for _ in 0..3000 {
            for o in f.step() {
                if let Out::To { peer: 1, data, .. } = o {
                    if matches!(Affect::parse(&data), Some(a) if a.t == proto::T_HIT && a.p[0] > 0) {
                        hits += 1;
                    }
                }
            }
        }
        let hp = f.zone.players.iter().find(|p| p.id == 1).map(|p| p.hp).unwrap();
        assert!(hits > 0, "the enemy hit them");
        if no_death {
            assert_eq!(hp, 1, "left at 1 HP");
        } else {
            assert_eq!(hp, 0, "downed");
        }
    }
}

#[test]
fn the_lessons_goblin_never_swings_however_long_its_struck() {
    // Orca's lesson holds the tutorial's Goblin each frame (evmng.cpp: ccThEvHold) in a puppet
    // show, where the game's thinks keep a held enemy still (enemy.cpp: mycon->hold &&
    // eventMng->puppetShow): struck for a whole minute it never swings. The hold says so
    // (proto::HOLD_SCENE); in the tutorial's field any hold does (games from before it). A skill's
    // hold elsewhere lets one struck hit back, as in the game.
    let t = tables();
    for (tutorial, p1, swings_back) in [(true, 0, false), (false, proto::HOLD_SCENE, false), (true, proto::HOLD_SCENE, false), (false, 0, true)] {
        let mut f = Field::new(t.clone(), Place { area: 1, zone: 1, floor: -1, block: -1, story: -1 }, 0, 16, 3, 30, 1);
        f.zone.no_death = tutorial;
        let mut p = Player::new(&t, 1, [0.0, 0.0, 0.0], 1, 30, 10, Element::default(), Gear::default());
        p.hp = 1_000_000;
        p.max_hp = 1_000_000;
        f.enter(p);
        for _ in 0..field::ENTRY_FRAMES {
            f.step();
        }
        let id = f.zone.spawn(0, [80.0, 0.0, 0.0], 0.0).unwrap();
        f.zone.enemies[0].max_hp = 1_000_000;
        f.zone.enemies[0].hp = 1_000_000;
        let (mut swung, mut struck) = (0, 0);
        for step in 0..(60 * 30) {
            let out = f.take_affect(1, &Affect { id: field::wire_id(id), t: 5, p: [0, p1, 0] });
            assert!(!out.iter().any(|o| matches!(o, Out::Log(l) if l.contains("refused"))), "{out:?}");
            if step % 10 == 0 {
                f.take_affect(1, &Affect { id: field::wire_id(id), t: proto::T_HIT, p: [10, 1, 0] });
            }
            f.step();
            let e = &mut f.zone.enemies[0];
            if e.hp < e.max_hp {
                struck += 1;
                e.hp = e.max_hp; // (struck, never killed)
            }
            if e.act == 6 {
                swung += 1;
            }
        }
        assert!(struck > 30, "its hits landed ({struck})");
        if swings_back {
            assert!(swung > 0, "a skill's hold outside a scene: it hits back");
        } else {
            assert_eq!(swung, 0, "the lesson's hold (tutorial field {tutorial}, p1 {p1}): it never swings");
        }
    }
}

#[test]
fn a_field_nobody_was_in_has_its_cleared_portals_back() {
    // Downed in a field and back at once (the wipe's gate out, the gate again): the field is still
    // open (FIELD_CLOSE_FRAMES) but nobody was in it, so what they cleared comes back for them,
    // as the game makes a field anew each visit. With someone still there it waits its respawn.
    use imoq_data::world::{FieldObjects, WordParam};
    let mut t = (*tables()).clone();
    t.enemies[0].entry.esize = 3;
    let w = |id: i32| WordParam { word: Some(format!("W{id}")), id, pri: 900, field_type: 7, dungeon_size: 0, weather: 0, ground: 0, object: 0xFF, area_level: 1, enemy_ofs: -10, item_ofs: 0xFF, circle_ofs: 1 };
    t.world.words = vec![(0, vec![w(1)]), (1, vec![w(2)]), (2, vec![w(3)])];
    t.world.enemy_lists = vec![vec![vec![0, 0, 0]]];
    t.world.objects = vec![FieldObjects { covers: 7, ..Default::default() }; 11];
    let t = Arc::new(t);
    for someone_stays in [false, true] {
        let mut f = Field::new(t.clone(), Place { area: 1, zone: 1_002_003, floor: -1, block: -1, story: -1 }, 0, 16, 3, 300, 1);
        f.enter(Player::new(&t, 1, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
        f.take_kinds(1, &[(0, 0x7FF)], Default::default());
        if someone_stays {
            f.enter(Player::new(&t, 2, [0.0; 3], 5, 500, 50, Element::default(), Gear::default()));
        }
        let l = f.layout.clone().expect("laid out");
        f.zone.move_player(1, l.start, 0.0);
        f.step();
        // a portal opened, its enemies beaten (as step leaves a cleared one: 300 s to wait)
        let p = f.spawners.iter().position(|s| s.kind == field::SpotKind::Portal).unwrap();
        let at = f.spawners[p].pos;
        f.zone.move_player(1, [at[0] + 500.0, at[1], at[2]], 0.0);
        f.step();
        for _ in 0..field::PORTAL_FRAMES + 2 {
            f.step();
        }
        let members = f.spawners[p].members.clone();
        f.zone.enemies.retain(|e| !members.contains(&e.id));
        f.drops.retain(|d| d.spawner != Some(p)); // (a box it may have left: taken)
        f.step();
        {
            let s = &mut f.spawners[p];
            s.members.clear();
            s.due = u64::MAX;
            s.again = false;
        }
        // downed: gated out to town, and back at once
        f.leave(1);
        for _ in 0..90 {
            f.step();
        }
        let back = f.enter(Player::new(&t, 1, [at[0] + 500.0, at[1], at[2]], 5, 500, 50, Element::default(), Gear::default()));
        f.zone.move_player(1, [at[0] + 500.0, at[1], at[2]], 0.0);
        let out = f.step();
        let opened = out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::circle(at)));
        if someone_stays {
            assert_eq!(back, 0, "someone was there: the field's state is shared");
            assert!(!opened, "it waits its respawn");
        } else {
            assert!(back >= 1, "the cleared portal came back");
            assert!(opened, "the portal they cleared opens for them again");
        }
    }
}

/// The admin panel: nothing without its key, and what it shows and does with a player on.
#[test]
fn the_panel_shows_and_manages_accounts_and_places() {
    use serde_json::{json, Value};
    let mut s = server("panel");
    s.args.panel_port = Some(0); // (any free one)
    s.start_panel();
    let at = s.panel.as_ref().unwrap().at;
    // a request, the server running meanwhile
    fn http(s: &mut Server, g: &mut Guest, at: std::net::SocketAddr, method: &str, path: &str, head: &str, body: &str) -> (u16, Option<String>, String) {
        let (m, p, h, b) = (method.to_string(), path.to_string(), head.to_string(), body.to_string());
        let t = std::thread::spawn(move || panel::tests::http(at, &m, &p, &h, &b));
        while !t.is_finished() {
            s.frame();
            s.ops_frame();
            s.panel_frame();
            g.poll();
            std::thread::sleep(Duration::from_millis(1));
        }
        t.join().unwrap()
    }
    let join = |s: &mut Server, key: u8, name: &str, heard: &mut Vec<(Peer, Vec<u8>)>| {
        let mut g = Guest::connect(s.host.local_addr().unwrap(), name, ONLINE_BUILD, "c").unwrap();
        assert!(run(s, &mut g, heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        g.send(BROADCAST, APP_CHANNEL, &info(name), true);
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[key; 16]].concat(), true);
        assert!(run(s, &mut g, heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SLOTS)));
        g.send(HOST, APP_CHANNEL, &[proto::K_SLOT_DO, proto::SLOT_PICK, 1], true);
        assert!(run(s, &mut g, heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER)));
        let f = saves::valid_save(name);
        let parts = f.len().div_ceil(proto::CHAR_PART);
        for (i, c) in f.chunks(proto::CHAR_PART).enumerate() {
            g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_FIRST, i as u8, parts as u8][..], c].concat(), true);
        }
        assert!(run(s, &mut g, heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| *d == [proto::K_CHARACTER, proto::CHAR_SAVED])));
        g
    };
    let mut heard = Vec::new();
    let nasty = "<b>Mia";
    let mut g = join(&mut s, 7, nasty, &mut heard);
    let account = hex(&[7; 16]);

    // no key, no session, or from another site's page: nothing
    let page = http(&mut s, &mut g, at, "GET", "/", "", "");
    assert!(page.0 == 200 && page.2.contains("panel.js"));
    for p in ["/api/live", "/api/accounts", "/api/account?id=x", "/api/character?id=x&slot=1", "/api/deleted", "/api/record", "/api/items", "/api/nothing"] {
        assert_eq!(http(&mut s, &mut g, at, "GET", p, "", "").0, 401, "{p}");
        assert_eq!(http(&mut s, &mut g, at, "GET", p, "Cookie: aura_panel=00\r\n", "").0, 401, "{p}");
    }
    let mine = "X-Aura-Panel: 1\r\n";
    assert_eq!(http(&mut s, &mut g, at, "POST", "/api/do", mine, "{\"op\":\"backup\"}").0, 401);
    let key = std::fs::read_to_string(s.args.data.join(panel::KEY_FILE)).unwrap();
    let wrong = http(&mut s, &mut g, at, "POST", "/api/login", mine, "{\"key\":\"no\"}");
    assert!(wrong.0 == 401 && wrong.1.is_none());
    let (code, cookie, _) = http(&mut s, &mut g, at, "POST", "/api/login", mine, &json!({ "key": key.trim() }).to_string());
    assert_eq!(code, 200);
    let cookie = format!("Cookie: {}\r\n", cookie.unwrap());
    assert_eq!(http(&mut s, &mut g, at, "POST", "/api/do", &cookie, "{\"op\":\"backup\"}").0, 403, "no header of the page's own");

    let get = |s: &mut Server, g: &mut Guest, path: &str| -> Value {
        let (code, _, b) = http(s, g, at, "GET", path, &cookie, "");
        assert_eq!(code, 200, "{path}: {b}");
        assert!(!b.contains(&hex(&[7; 16])), "{path}: the account's whole id is never sent");
        serde_json::from_str(&b).unwrap()
    };
    let act = |s: &mut Server, g: &mut Guest, v: Value| -> Result<Value, String> {
        let (code, _, b) = http(s, g, at, "POST", "/api/do", &format!("{cookie}{mine}"), &v.to_string());
        let b: Value = serde_json::from_str(&b).unwrap();
        if code == 200 { Ok(b) } else { Err(b["error"].as_str().unwrap().to_string()) }
    };
    // the accounts, by name and by id
    let l = get(&mut s, &mut g, "/api/accounts?find=%3Cb%3Emia");
    assert_eq!((&l["total"], &l["accounts"][0]["characters"][0]["name"]), (&json!(1), &json!(nasty)));
    let id = l["accounts"][0]["id"].as_str().unwrap().to_string();
    assert_eq!(get(&mut s, &mut g, "/api/accounts?find=nobody")["total"], 0);
    assert_eq!(get(&mut s, &mut g, "/api/accounts?show=banned")["total"], 0);
    let c = get(&mut s, &mut g, &format!("/api/character?id={id}&slot=1"));
    assert_eq!(c["character"]["name"], nasty);
    assert_eq!(http(&mut s, &mut g, at, "GET", &format!("/api/character?id={id}&slot=9"), &cookie, "").0, 400);

    // a field they go to, with who and what is in it
    for i in 0..200u32 {
        if i % 10 == 0 {
            g.send(BROADCAST, APP_CHANNEL, &state(1, 1, [100.0, 50.0, 0.0], (i + 1) * 50), true);
        }
        s.frame();
        g.poll();
        std::thread::sleep(Duration::from_millis(1));
    }
    let l = get(&mut s, &mut g, "/api/live");
    assert_eq!(l["players"][0]["name"], nasty);
    let place = l["places"][0]["id"].as_str().expect("a field is open").to_string();
    assert_eq!((&l["places"][0]["players"], &l["players"][0]["place_id"]), (&json!([nasty]), &json!(place)));
    let l = get(&mut s, &mut g, &format!("/api/live?place={place}"));
    assert_eq!(l["place"]["there"][0]["name"], nasty);
    assert_eq!(l["place"]["monsters"].as_array().unwrap().len() as u64, l["place"]["enemies"].as_u64().unwrap());
    assert!(get(&mut s, &mut g, "/api/live?place=gone")["place"].is_null());

    // an item, to the one on
    let items = get(&mut s, &mut g, "/api/items");
    let item = &items["items"][0];
    heard.clear();
    act(&mut s, &mut g, json!({ "op": "give", "id": id, "slot": 1, "category": item["category"], "item": item["id"], "count": 2 })).unwrap();
    assert!(act(&mut s, &mut g, json!({ "op": "give", "id": id, "slot": 1, "category": 3, "item": 9999, "count": 2 })).is_err());
    assert!(act(&mut s, &mut g, json!({ "op": "give", "id": id, "slot": 1, "category": item["category"], "item": item["id"], "count": 100 })).is_err());
    // roles, mutes; being played, it's neither deleted nor rolled back
    act(&mut s, &mut g, json!({ "op": "role", "id": id, "role": "gm" })).unwrap();
    assert_eq!(s.store.role(&account), roles::Role::GameMaster);
    act(&mut s, &mut g, json!({ "op": "mute", "id": id, "why": "7d of noise" })).unwrap();
    let a = get(&mut s, &mut g, &format!("/api/account?id={id}"));
    assert_eq!((&a["mute"]["why"], &a["role"]), (&json!("7d of noise"), &json!("gm")));
    assert!(a["mute"]["lasts"].as_str().unwrap().contains("30 minutes"), "a reason's first word isn't the time: {}", a["mute"]);
    act(&mut s, &mut g, json!({ "op": "unmute", "id": id })).unwrap();
    assert!(act(&mut s, &mut g, json!({ "op": "ban", "id": id, "time": "soon" })).is_err());
    assert!(act(&mut s, &mut g, json!({ "op": "delete", "id": id, "slot": 1 })).unwrap_err().contains("being played"));
    assert!(act(&mut s, &mut g, json!({ "op": "delete", "id": "0000", "slot": 1 })).is_err());
    assert!(act(&mut s, &mut g, json!({ "op": "rename", "id": id, "slot": 1, "name": "Mia" })).unwrap_err().contains("being played"));
    assert!(act(&mut s, &mut g, json!({ "op": "stop" })).is_err());
    // a link code: told to the panel, not to the record
    let code = act(&mut s, &mut g, json!({ "op": "code", "id": id })).unwrap()["code"].as_str().unwrap().to_string();
    assert_eq!(s.codes.account(&code), Some(account.clone()));
    // a backup, then a ban sends them away
    act(&mut s, &mut g, json!({ "op": "backup" })).unwrap();
    act(&mut s, &mut g, json!({ "op": "ban", "id": id, "time": "7d", "why": "cheating" })).unwrap();
    for _ in 0..(FRAMES_PER_SECOND * 2) {
        s.frame();
        s.ops_frame();
        g.poll();
        std::thread::sleep(Duration::from_millis(2));
    }
    assert!(s.conns.is_empty());
    assert_eq!(get(&mut s, &mut g, "/api/accounts?show=banned")["total"], 1);
    act(&mut s, &mut g, json!({ "op": "unban", "id": id })).unwrap();
    let c = get(&mut s, &mut g, &format!("/api/character?id={id}&slot=1"));
    let stamp = c["backups"][0].as_str().expect("the backup").to_string();
    assert!(!s.args.data.join("backups").join(&stamp).join(panel::KEY_FILE).exists(), "the key isn't in it");
    // rolled back, deleted, restored, its devices forgotten
    assert!(act(&mut s, &mut g, json!({ "op": "rollback", "id": id, "slot": 1, "backup": "../.." })).is_err());
    act(&mut s, &mut g, json!({ "op": "rollback", "id": id, "slot": 1, "backup": stamp })).unwrap();
    // an item for the one who's off waits for them, and shows on their page
    let said = act(&mut s, &mut g, json!({ "op": "give", "id": id, "slot": 1, "category": item["category"], "item": item["id"], "count": 2 })).unwrap();
    assert!(said["said"].as_str().unwrap().contains("waits for them"), "{said}");
    let c = get(&mut s, &mut g, &format!("/api/character?id={id}&slot=1"));
    assert_eq!((&c["gifts"][0]["name"], &c["gifts"][0]["count"]), (&item["name"], &json!(2)));
    act(&mut s, &mut g, json!({ "op": "delete", "id": id, "slot": 1 })).unwrap();
    assert_eq!(s.store.slots(&account).iter().flatten().count(), 0);
    let d = get(&mut s, &mut g, "/api/deleted");
    assert_eq!(d["deleted"].as_array().unwrap().len(), 2);
    act(&mut s, &mut g, json!({ "op": "restore", "number": d["deleted"][0]["number"] })).unwrap();
    assert_eq!(s.store.slots(&account).iter().flatten().count(), 1);
    act(&mut s, &mut g, json!({ "op": "forget", "id": id })).unwrap();
    assert!(s.store.devices(&account) == 0 && s.codes.account(&code).is_none());
    // the whole account: not with its player on, and all it had goes, its characters to the deleted
    let mut g = join(&mut s, 8, "Elk", &mut Vec::new());
    let elks = hex(&[8; 16]);
    let id8 = panel::public_id(&elks);
    act(&mut s, &mut g, json!({ "op": "role", "id": id8, "role": "gm" })).unwrap();
    assert!(act(&mut s, &mut g, json!({ "op": "delete-account", "id": id8 })).unwrap_err().contains("kick them first"));
    act(&mut s, &mut g, json!({ "op": "kick", "id": id8 })).unwrap();
    for _ in 0..(FRAMES_PER_SECOND * 2) {
        s.frame();
        s.ops_frame();
        g.poll();
        std::thread::sleep(Duration::from_millis(2));
    }
    let code8 = act(&mut s, &mut g, json!({ "op": "code", "id": id8 })).unwrap()["code"].as_str().unwrap().to_string();
    act(&mut s, &mut g, json!({ "op": "delete-account", "id": id8 })).unwrap();
    assert!(s.store.slots(&elks).iter().flatten().count() == 0 && s.store.devices(&elks) == 0 && s.store.role(&elks) == roles::Role::Player);
    assert!(s.codes.account(&code8).is_none() && s.store.slots(&account).iter().flatten().count() == 1, "the other account is as it was");
    assert_eq!(get(&mut s, &mut g, "/api/accounts?show=all&find=elk")["total"], 0);
    let left = |s: &Server| s.store.deleted().iter().filter(|d| d.account == elks).count();
    assert!(left(&s) == 0 && s.store.load(&elks).is_none() && s.store.name_of(&elks).is_none(), "for good");
    // the device starts over; what was deleted before goes with an account too
    let save = |s: &Server, slot: u8, name: &str| {
        let key = accounts::slot_key(&elks, slot);
        s.store.save(&crate::store::Account { key: key.clone(), save: hex(&saves::valid_save(name)), ..Default::default() }).unwrap();
        s.store.claim_own_name(&key);
    };
    save(&s, 1, "Elk");
    save(&s, 2, "Orca");
    assert!(s.console_line("delete Orca") && left(&s) == 1);
    // a new name, from here and from the console
    act(&mut s, &mut g, json!({ "op": "rename", "id": id8, "slot": 1, "name": "Mistral" })).unwrap();
    assert!(act(&mut s, &mut g, json!({ "op": "rename", "id": id8, "slot": 1, "name": "50%" })).is_err());
    assert!(s.console_line("rename Mistral Elk") && s.store.name_of(&elks).as_deref() == Some("Elk"));
    // a banned one's device stays with the ban
    roles::copy_log(true);
    assert!(s.console_line("code Elk"));
    let said = roles::copy_log(false).join("\n");
    let file = std::fs::read_to_string(s.args.data.join(accounts::CODE_FILE)).unwrap();
    let code = file.trim().rsplit(' ').next().unwrap();
    assert!(s.codes.account(code).as_ref() == Some(&elks) && said.contains("link-code.txt") && !said.contains(code), "a file has the code, the log doesn't: {said}");
    s.store.link(&hex(&[9; 16]), &elks, &[]).unwrap();
    act(&mut s, &mut g, json!({ "op": "ban", "id": id8, "time": "forever" })).unwrap();
    assert!(s.console_line("delete-account Elk"));
    assert!(s.store.slots(&elks).iter().flatten().count() == 0 && left(&s) == 0 && s.store.ban(&elks).is_some());
    assert_eq!(s.store.device_account(&hex(&[9; 16])).unwrap(), elks);
    // all of it on record, the code nowhere; signed out is out
    let r = get(&mut s, &mut g, "/api/record").to_string();
    for w in ["give", "role", "mute", "unmute", "code", "backup", "ban", "unban", "rollback", "delete", "restore", "forget", "delete-account", "rename"] {
        assert!(r.contains(&format!("the panel (console): {w}")), "{w}: {r}");
    }
    assert!(!r.contains(&code));
    // an admin's own login: invited by the owner, used from afar through an https proxy, where the
    // owner's key is nothing
    let invite = act(&mut s, &mut g, json!({ "op": "invite", "name": "Natsume" })).unwrap()["code"].as_str().unwrap().to_string();
    let afar = format!("{mine}Host: 127.0.0.1\r\nOrigin: https://aura.example\r\nX-Forwarded-For: 198.51.100.7, 203.0.113.9\r\n");
    let post = |s: &mut Server, g: &mut Guest, head: &str, path: &str, v: Value| http(s, g, at, "POST", path, head, &v.to_string());
    assert_eq!(post(&mut s, &mut g, &afar, "/api/login", json!({ "key": key.trim() })).0, 401);
    assert_eq!(http(&mut s, &mut g, at, "GET", "/api/live", &format!("{cookie}X-Forwarded-For: 203.0.113.9\r\n"), "").0, 401, "nor is what it signed in");
    assert!(post(&mut s, &mut g, &format!("{mine}Origin: http://aura.example\r\n"), "/api/invite", json!({ "invite": invite })).2.contains("https"));
    let (code, _, b) = post(&mut s, &mut g, &afar, "/api/invite", json!({ "invite": invite }));
    let b: Value = serde_json::from_str(&b).unwrap();
    assert_eq!((code, &b["name"]), (200, &json!("Natsume")));
    let secret: Vec<u8> = {
        let l = b"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        let bits: Vec<u8> = b["secret"].as_str().unwrap().bytes().flat_map(|c| { let n = l.iter().position(|x| *x == c).unwrap(); (0..5).rev().map(move |i| (n >> i & 1) as u8) }).collect();
        bits.chunks(8).map(|c| c.iter().fold(0, |n, b| n << 1 | b)).collect()
    };
    let otp = |d: i64| logins::digits(&secret, crate::store::now() / 30 + d);
    let up = post(&mut s, &mut g, &afar, "/api/setup", json!({ "invite": invite, "password": "correct horse battery", "code": otp(-1) }));
    assert_eq!(up.0, 200, "{}", up.2);
    assert_eq!(post(&mut s, &mut g, &afar, "/api/invite", json!({ "invite": invite })).0, 401, "used");
    let sign = json!({ "name": "natsume", "password": "correct horse battery", "code": otp(0) });
    let (code, theirs, b) = post(&mut s, &mut g, &afar, "/api/login", sign.clone());
    assert_eq!(code, 200, "{b}");
    assert_eq!(post(&mut s, &mut g, &afar, "/api/login", sign).0, 401, "the same code again");
    let theirs = format!("Cookie: {}\r\n{afar}", theirs.unwrap());
    let l: Value = serde_json::from_str(&http(&mut s, &mut g, at, "GET", "/api/live", &theirs, "").2).unwrap();
    assert_eq!(l["me"], "Natsume");
    // they manage the server, not who manages it, and it's on record by their name
    assert_eq!(post(&mut s, &mut g, &theirs, "/api/do", json!({ "op": "unban", "id": id8 })).0, 200);
    assert_eq!(http(&mut s, &mut g, at, "GET", "/api/logins", &theirs, "").0, 404);
    for op in ["invite", "remove-login"] {
        assert_eq!(post(&mut s, &mut g, &theirs, "/api/do", json!({ "op": op, "name": "Natsume" })).0, 400);
    }
    assert_eq!(get(&mut s, &mut g, "/api/logins")["logins"][0]["ready"], true);
    let r = get(&mut s, &mut g, "/api/record").to_string();
    assert!(r.contains("Natsume on the panel (console): unban") && r.contains("from 203.0.113.9") && !r.contains(&invite));
    // taken away: out at once
    assert!(s.console_line("panel-admins") && s.console_line("panel-remove natsume"));
    assert_eq!(http(&mut s, &mut g, at, "GET", "/api/live", &theirs, "").0, 401);
    // the console's invite is in a file of its own
    assert!(s.console_line("panel-invite Mimiru") && std::fs::read_to_string(s.args.data.join(logins::INVITE_FILE)).unwrap().starts_with("Mimiru: "));
    // guessing runs out
    let tries: Vec<u16> = (0..12).map(|_| post(&mut s, &mut g, &afar, "/api/login", json!({ "name": "x", "password": "y", "code": "1" }))).map(|a| { assert_eq!(a.0, 401); a.2.contains("Wait 15") as u16 }).collect();
    assert_eq!((tries[0], tries[11]), (0, 1));
    assert_eq!(http(&mut s, &mut g, at, "POST", "/api/logout", &format!("{cookie}{mine}"), "{}").0, 200);
    assert_eq!(http(&mut s, &mut g, at, "GET", "/api/live", &cookie, "").0, 401);
    // the port is free once the server is gone
    let data = s.args.data.clone();
    drop(s);
    drop(std::net::TcpListener::bind(at).expect("the panel let go of its port"));
    let _ = std::fs::remove_dir_all(data);
}

#[test]
fn chat_reaches_everyone_once_wherever_they_are() {
    // each holds one other player (ids 3: the server, itself, one more): most of the five are out of
    // each other's view, in two towns, a field and a dungeon, and one is still on the desktop
    let mut s = server("everyone");
    s.args.keep = false;
    let (bridge, discord) = bridge::Bridge::listening();
    s.bridge = bridge;
    let addr = s.host.local_addr().unwrap();
    let names = ["A", "B", "C", "D", "E"];
    let mut gs: Vec<Guest> = names.iter().map(|n| Guest::connect_offering(addr, n, ONLINE_BUILD, "c", 3).unwrap()).collect();
    let mut evs: Vec<Vec<Event>> = vec![Vec::new(); 5];
    let at = |k: usize, t: u32| {
        let (area, town) = [(0, 1), (0, 2), (1, 0), (2, 0), (0, 0)][k];
        let mut d = state(area, 0, [100.0 * k as f32, 0.0, 0.0], t);
        d[3] = town;
        d
    };
    let mut t = 0u32;
    let mut step = |s: &mut Server, gs: &mut [Guest], evs: &mut [Vec<Event>], frames: u32| {
        for _ in 0..frames {
            t += 1;
            s.frame();
            s.ops_frame();
            for (k, g) in gs.iter_mut().enumerate() {
                if g.connected() && t % 20 == 0 {
                    g.send(BROADCAST, APP_CHANNEL, &info(names[k]), true);
                    if k < 4 {
                        g.send(BROADCAST, APP_CHANNEL, &at(k, t), false);
                    }
                }
                evs[k].extend(g.poll());
            }
            std::thread::sleep(Duration::from_millis(1));
        }
    };
    step(&mut s, &mut gs, &mut evs, 300);
    assert_eq!(s.conns.values().filter(|c| c.state.is_some()).count(), 4);
    let times = |evs: &[Vec<Event>], end: &[u8]| evs.iter().map(|e| e.iter().filter(|x| matches!(x, Event::Message { data, .. } if data.ends_with(end))).count()).collect::<Vec<_>>();
    for (k, n) in names.iter().enumerate() {
        let line = format!("I am {n} speaking");
        gs[k].send(BROADCAST, APP_CHANNEL, &[&[proto::K_CHAT][..], line.as_bytes()].concat(), true);
        step(&mut s, &mut gs, &mut evs, 40);
        let mut want = vec![1; 5];
        want[k] = 0;
        assert_eq!(times(&evs, line.as_bytes()), want, "{n}");
    }
    // Discord has each line once too; not a party line, a command or what a muted player says
    let b = *s.conns.iter().find(|(_, c)| c.name == "B").unwrap().0;
    gs[0].send(b, APP_CHANNEL, &[&[proto::K_PARTY_CHAT][..], b"secret plan"].concat(), true);
    gs[0].send(BROADCAST, APP_CHANNEL, &[&[proto::K_CHAT][..], b"/secret command"].concat(), true);
    step(&mut s, &mut gs, &mut evs, 20);
    assert_eq!(s.bridge.heard.as_deref().unwrap(), ["**A**\\: I am A speaking", "**B**\\: I am B speaking", "**C**\\: I am C speaking", "**D**\\: I am D speaking", "**E**\\: I am E speaking"].map(|l| l.replace("\\:", ":")));
    // what's said on Discord reaches them all, only to be read
    discord.send(bridge::Line { user: 5, name: "Mia".into(), code: None, lines: vec!["/kick A".into()] }).unwrap();
    step(&mut s, &mut gs, &mut evs, 40);
    let line = proto::said(proto::K_SAID, 0, "[Discord] Mia", "/kick A");
    assert_eq!(times(&evs, &line), [1; 5]);
    assert_eq!(s.conns.len(), 5);
    // each in The World was told, once, that the chat is shown there
    assert_eq!(times(&evs, b"messages aren't."), [1, 1, 1, 1, 0]);
    assert_eq!((proto::untagged("[Discord] Kite"), proto::untagged("[Discordia] Kite")), ("Kite".into(), "[Discordia] Kite".into()));
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn a_discord_account_is_linked_with_a_code_and_shows_its_character() {
    let mut s = server("discordlink");
    let addr = s.host.local_addr().unwrap();
    let start = |s: &mut Server, key: u8, name: &str| {
        let mut g = Guest::connect(addr, name, ONLINE_BUILD, "c").unwrap();
        let mut heard = Vec::new();
        assert!(run(s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        g.send(BROADCAST, APP_CHANNEL, &info(name), true);
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[key; 16]].concat(), true);
        g.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
        assert!(run(s, &mut g, &mut heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER)));
        let f = saves::valid_save(name);
        let parts = f.len().div_ceil(proto::CHAR_PART);
        for (i, c) in f.chunks(proto::CHAR_PART).enumerate() {
            g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, proto::UP_FIRST, i as u8, parts as u8][..], c].concat(), true);
        }
        assert!(run(s, &mut g, &mut heard, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == [proto::K_CHARACTER, proto::CHAR_SAVED])));
        g
    };
    // what the server tells them, and the names and texts of what others say
    let hear = |s: &mut Server, g: &mut Guest| -> (String, Vec<Vec<u8>>) {
        let mut heard = Vec::new();
        s.bridge_frame();
        run(s, g, &mut heard, 60, |_, _| {}, |_| false);
        let told = heard.iter().filter(|(_, d)| d[0] == proto::K_TELL).map(|(_, d)| String::from_utf8_lossy(&d[1..]).into_owned()).collect::<Vec<_>>().join(" ");
        (told, heard.into_iter().map(|(_, d)| d).filter(|d| d[0] == proto::K_SAID).collect())
    };
    let ask = |s: &mut Server, g: &mut Guest, line: &str| {
        g.send(HOST, APP_CHANNEL, &[&[proto::K_CHAT][..], line.as_bytes()].concat(), true);
        hear(s, g).0
    };
    let code_of = |told: &str| told.split("LINK-").nth(1).map(|c| c[..9].to_string()).unwrap();
    let line = |user: u64, name: &str, text: &str| bridge::Line { user, name: name.into(), code: links::code_in(text), lines: vec![text.into()] };
    let said = |name: &str, text: &str| proto::said(proto::K_SAID, 0, name, text);
    let mut kite = start(&mut s, 1, "Kite");
    let mut elk = start(&mut s, 2, "Elk");
    // no channel joined: the command isn't there
    assert!(ask(&mut s, &mut kite, "/discord").contains("no command /discord"));
    let (bridge, discord) = bridge::Bridge::listening();
    s.bridge = bridge;
    assert!(ask(&mut s, &mut kite, "/discord off").contains("aren't linked"));
    let code = code_of(&ask(&mut s, &mut kite, "/discord"));
    // it opens no account, and a device's code links nothing
    assert!(s.codes.account(&code).is_none());
    let pc = hex(&[1; 16]);
    let device = s.codes.make(&pc, 5);
    discord.send(line(70, "mia_s", &format!("LINK-{device}"))).unwrap();
    discord.send(line(70, "mia_s", &format!(" `link-{}`", code.to_lowercase()))).unwrap();
    discord.send(line(70, "mia_s", "hi all")).unwrap();
    discord.send(line(71, "Elk", "I am Elk, honest")).unwrap();
    let (told, lines) = hear(&mut s, &mut kite);
    assert!(told.contains("linked to mia_s on Discord"), "{told}");
    // the codes are shown to nobody; the one linked has their character's name, and no one else's
    assert_eq!(lines, [said("[Discord] Kite", "hi all"), said("[Discord] Elk?", "I am Elk, honest")]);
    let heard = s.bridge.heard.take().unwrap();
    assert!(heard.len() == 2 && heard[0].contains("isn't good") && heard[1].contains("**Kite** is linked"), "{heard:?}");
    s.bridge.heard = Some(Vec::new());
    assert_eq!(std::mem::take(&mut s.bridge.gave), [(70, true)]);
    // once
    discord.send(line(71, "elk", &format!("LINK-{code}"))).unwrap();
    hear(&mut s, &mut kite);
    assert_eq!(s.store.discord_of(&pc).map(|l| l.user), Some(70));
    // muted: nothing from there either, and no way out of it by unlinking or another account
    hear(&mut s, &mut elk); // (what came for them before)
    s.staff_command("mute", "Kite 5m", &roles::By::console());
    discord.send(line(70, "mia_s", "still here")).unwrap();
    assert!(hear(&mut s, &mut elk).1.is_empty());
    assert!(ask(&mut s, &mut kite, "/discord off").contains("while you are muted"));
    let other = code_of(&ask(&mut s, &mut elk, "/discord"));
    discord.send(line(70, "mia_s", &format!("LINK-{other}"))).unwrap();
    hear(&mut s, &mut elk);
    assert!(s.store.discord_of(&hex(&[2; 16])).is_none());
    s.staff_command("unmute", "Kite", &roles::By::console());
    // the same Discord account on another account leaves the first
    let other = code_of(&ask(&mut s, &mut elk, "/discord"));
    discord.send(line(70, "mia_s", &format!("LINK-{other}"))).unwrap();
    hear(&mut s, &mut elk);
    assert!(s.store.discord_of(&pc).is_none());
    assert!(ask(&mut s, &mut elk, "/discord off").contains("any more"));
    assert_eq!(std::mem::take(&mut s.bridge.gave), [(70, true), (70, false)]);
    // the staff's unlink, and an account joining another brings its link
    let code = code_of(&ask(&mut s, &mut elk, "/discord"));
    discord.send(line(72, "el", &format!("LINK-{code}"))).unwrap();
    hear(&mut s, &mut elk);
    s.staff_command("unlink", "Elk", &roles::By::console());
    assert!(s.store.discord_of(&hex(&[2; 16])).is_none());
    let code = code_of(&ask(&mut s, &mut elk, "/discord"));
    discord.send(line(72, "el", &format!("LINK-{code}"))).unwrap();
    hear(&mut s, &mut elk);
    drop((kite, elk));
    for p in s.conns.keys().copied().collect::<Vec<_>>() {
        s.kick_peer(p, "done");
    }
    for _ in 0..2000 {
        s.frame();
        s.ops_frame();
        if s.conns.is_empty() {
            break;
        }
        std::thread::sleep(Duration::from_millis(1));
    }
    s.store.link(&hex(&[2; 16]), &pc, &[]).unwrap();
    s.store.joined(&hex(&[2; 16]), &pc);
    assert_eq!(s.store.discord_of(&pc).map(|l| l.user), Some(72));
    discord.send(line(72, "el", "moved")).unwrap();
    s.bridge_frame();
    // and it goes with its account, and the role with it
    s.bridge.gave.clear();
    s.delete_account(&pc).unwrap();
    assert!(s.store.discord_of(&pc).is_none());
    assert_eq!(s.bridge.gave, [(72, false)]);
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn a_story_runs_from_a_save_that_stays_the_players() {
    let mut s = server("shown");
    s.args.keep = false;
    s.events = Some(Arc::new(story_events()));
    let mut g = Guest::connect(s.host.local_addr().unwrap(), "Kite", ONLINE_BUILD, "c").unwrap();
    let mut heard = Vec::new();
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER && d[1] & proto::SERVER_SHOW != 0 && d[1] & proto::SERVER_KEEPS == 0)));
    let mut file = saves::valid_save("Kite");
    file[0x2464..0x2464 + 1024].fill(0xFF); // (no mail yet)
    let show = |g: &mut Guest, what: u8, file: &[u8]| {
        let parts = file.len().div_ceil(proto::CHAR_PART);
        for (i, c) in file.chunks(proto::CHAR_PART).enumerate() {
            g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, what, i as u8, parts as u8][..], c].concat(), true);
        }
    };
    show(&mut g, proto::UP_SHOW, &file);
    assert!(run(&mut s, &mut g, &mut heard, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_STORY_ON, 1])));
    // it runs: the load's first step comes
    g.send(HOST, APP_CHANNEL, &facts_core(5, 1, 17, 0), true);
    assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d.len() == 14 && d[0] == proto::K_MEMBER && d[1] == proto::NOTE_STEP)));
    // what they own since is known to it, and its own progress stays
    file[0xCFC + 54] = 1;
    show(&mut g, proto::UP_AUTO, &file);
    for _ in 0..10 {
        run(&mut s, &mut g, &mut heard, 60, |_, _| {}, |_| false);
    }
    let story = &s.stories.values().next().unwrap().runner.story;
    assert!(story.event_bit(50, 0) && story.key_item(54) == 1);
    // nothing is kept
    assert_eq!(s.store.accounts(), 0);
    // a save that doesn't read leaves the story to their game
    heard.clear();
    show(&mut g, proto::UP_SHOW, &vec![0; proto::CHAR_FILE_MIN - 1]);
    assert!(run(&mut s, &mut g, &mut heard, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_STORY_ON, 0])));
    assert!(s.stories.is_empty());
}

/// A save sent while a trade's scene still plays has the traded key items already: the step counts
/// them once (RACHEL-1's second trade wants exactly one of the first's), whoever keeps the save.
#[test]
fn a_save_from_during_a_trade_doesnt_count_its_item_twice() {
    use imoq_data::events::{Command, Kind};
    let mut events = story_events();
    let item = |tag, id| Command { kind: Kind::Action, tag, args: vec![0, 15, id, 1] };
    events.scripts.get_mut(&50).unwrap().steps[1].actions.extend([item(0x5e, 63), item(0x5f, 66)]);
    for keep in [true, false] {
        let mut s = server(if keep { "trade_kept" } else { "trade_shown" });
        s.args.keep = keep;
        s.events = Some(Arc::new(events.clone()));
        let mut g = Guest::connect(s.host.local_addr().unwrap(), "Kite", ONLINE_BUILD, "c").unwrap();
        let mut heard = Vec::new();
        assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        if keep {
            g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[9u8; 16]].concat(), true);
            g.send(HOST, APP_CHANNEL, &PICK_FIRST, true);
            assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_CHARACTER, proto::CHAR_NEW])));
        }
        let up = |g: &mut Guest, what: u8, file: &[u8]| {
            let parts = file.len().div_ceil(proto::CHAR_PART);
            for (i, c) in file.chunks(proto::CHAR_PART).enumerate() {
                g.send(HOST, APP_CHANNEL, &[&[proto::K_CHARACTER_UP, what, i as u8, parts as u8][..], c].concat(), true);
            }
        };
        let mut file = saves::valid_save("Kite");
        file[0x2464..0x2464 + 1024].fill(0xFF); // (no mail yet)
        file[0xCFC + 66] = 1;
        up(&mut g, if keep { proto::UP_FIRST } else { proto::UP_SHOW }, &file);
        assert!(run(&mut s, &mut g, &mut heard, 1200, |_, _| {}, |h| h.iter().any(|(_, d)| *d == vec![proto::K_STORY_ON, 1])));
        g.send(HOST, APP_CHANNEL, &facts_core(5, 1, 17, 5), true);
        assert!(run(&mut s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_MEMBER && d[1] == proto::NOTE_STEP && d[2..6] == [50, 0, 1, 0])));
        let counts = |s: &Server| [63, 66, 54].map(|id| s.stories.values().next().unwrap().runner.story.key_item(id));
        // mid-scene: the trade made in their game, and something else found
        (file[0xCFC + 63], file[0xCFC + 66], file[0xCFC + 54]) = (1, 0, 1);
        up(&mut g, proto::UP_AUTO, &file);
        for _ in 0..10 {
            run(&mut s, &mut g, &mut heard, 60, |_, _| {}, |_| false);
        }
        assert_eq!(counts(&s), [0, 1, 1], "keep {keep}: the trade's wait for its step, the rest is taken");
        g.send(HOST, APP_CHANNEL, &[proto::K_STORY_DONE, 50, 0, 1, 0, 1], true);
        for _ in 0..10 {
            run(&mut s, &mut g, &mut heard, 60, |_, _| {}, |_| false);
        }
        assert_eq!(counts(&s), [1, 0, 1], "keep {keep}: once");
        // the save after it counts as ever
        file[0xCFC + 63] = 0;
        up(&mut g, proto::UP_AUTO, &file);
        for _ in 0..10 {
            run(&mut s, &mut g, &mut heard, 60, |_, _| {}, |_| false);
        }
        assert_eq!(counts(&s), [0, 0, 1], "keep {keep}: after the scene");
        let _ = std::fs::remove_dir_all(&s.args.data);
    }
}

#[test]
fn update_auto_is_kept_over_a_restart() {
    let mut s = server("update_auto");
    let data = s.args.data.clone();
    let kept = || std::fs::read_to_string(data.join("update-auto.txt")).ok();
    assert!(s.console_line("update auto 90"));
    assert_eq!(kept().as_deref(), Some("90\n"));
    assert!(s.updates.auto_is() == (true, Some(90)));
    // another start reads it, though its options say not to look
    let mut again = updates::Updates::new(None, None, false, false);
    again.at_start(&data);
    assert!(again.auto_is() == (true, Some(90)));
    assert!(s.console_line("update auto nonsense") && kept().is_some());
    assert!(s.console_line("update auto") && s.updates.auto_is().1 == Some(60));
    assert!(s.console_line("update auto off") && kept().is_none() && s.updates.auto_is().1.is_none());
    let _ = std::fs::remove_dir_all(&data);
}

#[test]
fn a_floor_made_again_keeps_its_opened_portals_shut() {
    // A party back on a floor it left (closed meanwhile, a minute after): its games keep the
    // portals that opened gone, so the server opened them again unseen, its enemies and boxes
    // coming out of nothing (2026-12-21). The floor's FloorState has them, as its boxes.
    use imoq_world::dungeon::{Dungeon, Floor};
    let t = tables();
    let at = [1000.0, 1000.0, 0.0];
    let floor = |used: field::FloorState| {
        let mut f = Field::new(t.clone(), Place { area: 2, zone: 1, floor: 0, block: -1, story: -1 }, 0, 16, 3, 30, 1);
        f.party = Some(1);
        f.dungeon = Some(Dungeon {
            ty: 0,
            index: 0,
            volume: 4,
            floors: vec![Floor { rooms: Vec::new(), up: 0, down: None, cells: Vec::new(), start: [None, None] }],
            statue: None,
            gims: Vec::new(),
            breaks: Vec::new(),
            rand: imoq_world::fieldgen::FieldRand { seed: 1, count: 0 },
        });
        f.spawners.push(field::Spawner { pos: at, kind: field::SpotKind::Portal, members: Vec::new(), due: 0, opens_at: None, filled: false, again: true, room: Some(0), fixed: None });
        f.kinds = vec![(0, 0x7FF)];
        f.used = used;
        f.enter(Player::new(&t, 1, [1200.0, 1000.0, 0.0], 5, 500, 60, Element::default(), Gear::default()));
        f.rooms.insert(1, 0);
        f
    };
    let opened = |out: &[Out]| out.iter().any(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::circle(at)));
    // the first stay: it opens, and the floor remembers it
    let mut f = floor(Default::default());
    let mut open = false;
    for _ in 0..field::ENTRY_FRAMES + field::PORTAL_FRAMES + 2 {
        open |= opened(&f.step());
    }
    assert!(open, "it opens for the player beside it");
    assert!(f.used.portals.contains(&0));
    let s = &f.spawners[0];
    assert!(s.opens_at.is_none() && (s.filled || !s.members.is_empty()), "...and something comes out");
    // made again with what the party used: it stays shut, and the arriving game hears it's gone
    let mut f = floor(f.used.clone());
    let (mut open, mut gone) = (false, 0);
    for _ in 0..4 * field::ENTRY_FRAMES + field::PORTAL_FRAMES {
        let out = f.step();
        open |= opened(&out);
        gone += out.iter().filter(|o| matches!(o, Out::To { peer: 1, data, .. } if *data == proto::loot_gone(2, at))).count();
    }
    assert!(!open && f.spawners[0].members.is_empty() && f.spawners[0].opens_at.is_none(), "opened once a visit");
    assert_eq!(gone, 1, "told once");
}

/// A program beside the game: a WebSocket client's side of docs/randomizer-api.md.
struct Program {
    s: std::net::TcpStream,
    buf: Vec<u8>,
    /// The gifts and lines the player's game was sent.
    game: Vec<Vec<u8>>,
}

impl Program {
    /// Asks for an upgrade with these header lines; the answer's first line once the server has run.
    fn ask(s: &mut Server, g: &mut Guest, at: std::net::SocketAddr, head: &str) -> (Program, String) {
        use std::io::Write;
        let mut c = std::net::TcpStream::connect(at).unwrap();
        c.set_nonblocking(true).unwrap();
        c.write_all(format!("GET /randomizer HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n{head}\r\n").as_bytes()).unwrap();
        let mut p = Program { s: c, buf: Vec::new(), game: Vec::new() };
        for _ in 0..500 {
            p.turn(s, g);
            if let Some(i) = p.buf.windows(4).position(|w| w == b"\r\n\r\n") {
                let head = String::from_utf8_lossy(&p.buf[..i]).into_owned();
                p.buf.drain(..i + 4);
                return (p, head.lines().next().unwrap().to_string());
            }
        }
        panic!("no answer");
    }

    fn turn(&mut self, s: &mut Server, g: &mut Guest) {
        use std::io::Read;
        assert!(s.guarded_frame());
        for e in g.poll() {
            match e {
                Event::Message { data, .. } if data[0] == proto::K_RANDOMIZER && data[1] >= proto::RANDOMIZER_GIFT => self.game.push(data),
                _ => {}
            }
        }
        let mut b = [0u8; 4096];
        while let Ok(n @ 1..) = self.s.read(&mut b) {
            self.buf.extend_from_slice(&b[..n]);
        }
        std::thread::sleep(Duration::from_millis(1));
    }

    fn say(&mut self, v: serde_json::Value) {
        use std::io::Write;
        let t = v.to_string();
        let mut f = vec![0x81, 0x80 | 126, (t.len() >> 8) as u8, t.len() as u8, 0, 0, 0, 0]; // (a mask of zeros)
        f.extend_from_slice(t.as_bytes());
        self.s.write_all(&f).unwrap();
    }

    /// The next message, or the code the server closed with as {"closed": code}.
    fn hear(&mut self, s: &mut Server, g: &mut Guest) -> serde_json::Value {
        for _ in 0..400 {
            self.turn(s, g);
            let b = &self.buf;
            if b.len() < 2 {
                continue;
            }
            let (len, at) = match b[1] {
                126 if b.len() >= 4 => (u16::from_be_bytes([b[2], b[3]]) as usize, 4),
                126 => continue,
                n => (n as usize, 2),
            };
            if b.len() < at + len {
                continue;
            }
            let f: Vec<u8> = self.buf.drain(..at + len).collect();
            return match f[0] & 15 {
                8 => serde_json::json!({ "closed": u16::from_be_bytes([f[at], f[at + 1]]) }),
                _ => serde_json::from_slice(&f[at..]).unwrap(),
            };
        }
        serde_json::Value::Null
    }
}

/// kRandomizer's report, as the game writes it (port/game/randomizer.cpp).
fn randomizer_report(save: u32, chests: i32, bound: [&str; 3]) -> Vec<u8> {
    let mut m = vec![proto::K_RANDOMIZER, proto::RANDOMIZER_REPORT];
    m.extend_from_slice(&save.to_le_bytes());
    m.extend_from_slice(&[2, 0]); // a town, delta
    m.extend_from_slice(&9i16.to_le_bytes());
    m.push(0);
    m.extend_from_slice(&4210i32.to_le_bytes());
    m.extend_from_slice(&14i16.to_le_bytes());
    m.extend_from_slice(&0u32.to_le_bytes());
    for c in [6, 31, 2, 3, chests, 57, 4, 3, 8] {
        m.extend_from_slice(&c.to_le_bytes());
    }
    for n in ["Kite", bound[0], bound[1], bound[2]] {
        m.push(n.len() as u8);
        m.extend_from_slice(n.as_bytes());
    }
    m
}

#[test]
fn a_randomizer_client_follows_the_hosting_player() {
    use serde_json::json;
    let (mut s, mut g, _) = story_server("randomizer");
    s.args.randomizer_api = Some(0);
    s.start_randomizer();
    assert!(s.randomizer.is_none(), "not on a server for others");
    s.args.hosted = true;
    s.start_randomizer();
    let peer = *s.conns.keys().next().unwrap();
    s.randomizer_joined(peer);
    let at = s.randomizer.as_ref().unwrap().at();
    let host = format!("Host: {at}\r\n");
    // a web page, and a name of someone's own that leads here
    let (_, a) = Program::ask(&mut s, &mut g, at, &format!("{host}Origin: https://example.com\r\n"));
    assert!(a.contains("403"), "{a}");
    let (_, a) = Program::ask(&mut s, &mut g, at, "Host: example.com:47271\r\n");
    assert!(a.contains("403"), "{a}");
    let (_, a) = Program::ask(&mut s, &mut g, at, "");
    assert!(a.contains("403"), "{a}");

    let hello = |seed: &str| json!({ "type": "hello", "id": 5, "api": 1, "client": "Test", "world": "W", "seed": seed, "slot": "Kite", "token": null });
    let (mut p, a) = Program::ask(&mut s, &mut g, at, &host);
    assert!(a.contains("101"), "{a}");
    // out of order, or another API's
    p.say(json!({ "type": "bind", "id": 1 }));
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["code"], &m["re"]), (&json!("bad_message"), &json!(1)));
    p.say(json!({ "type": "hello", "api": 2 }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "api");
    assert_eq!(p.hear(&mut s, &mut g)["closed"], 1008);

    // the game's report comes once it's asked for: the welcome has the save
    let (mut p, _) = Program::ask(&mut s, &mut g, at, &host);
    p.say(hello("1"));
    p.turn(&mut s, &mut g);
    g.send(HOST, APP_CHANNEL, &randomizer_report(1, 0, ["", "", ""]), true);
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["type"], &m["re"], &m["features"]), (&json!("welcome"), &json!(5), &json!(["state", "give", "message", "rules", "shops", "trades", "members"])));
    assert_eq!(m["save"], json!({ "status": "unbound", "character": "Kite", "volume": 1 }));

    // what isn't built is refused, and a binding never leaves out what it was asked to start with
    p.say(json!({ "type": "stock", "id": 6 }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "not_bound");
    p.say(json!({ "type": "rules", "id": 6 }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "not_bound");
    p.say(json!({ "type": "give", "id": 6, "first": 0, "gifts": [] }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "not_bound");
    p.say(json!({ "type": "bind", "id": 7, "start": { "pets": [{ "member": "mia" }] } }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "unsupported");
    // the player says no
    p.say(json!({ "type": "bind", "id": 8, "start": { "skip": [] } }));
    for _ in 0..20 {
        p.turn(&mut s, &mut g);
    }
    g.send(HOST, APP_CHANNEL, &[proto::K_RANDOMIZER, proto::RANDOMIZER_ANSWER, 1, 0, 0], true);
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["code"], &m["re"]), (&json!("declined"), &json!(8)));
    // ... then yes: bound, and the whole state
    p.say(json!({ "type": "bind", "id": 9 }));
    for _ in 0..20 {
        p.turn(&mut s, &mut g);
    }
    let kills = |n: u8| [proto::K_RANDOMIZER, proto::RANDOMIZER_KILLS, 0, 0, 4, 0, 0, 4, 0, n];
    g.send(HOST, APP_CHANNEL, &kills(1), true);
    g.send(HOST, APP_CHANNEL, &randomizer_report(1, 0, ["W", "1", "Kite"]), true);
    g.send(HOST, APP_CHANNEL, &[proto::K_RANDOMIZER, proto::RANDOMIZER_ANSWER, 2, 0, 1], true);
    assert_eq!(p.hear(&mut s, &mut g), json!({ "type": "bound", "re": 9 }));
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["type"], &m["applied"], &m["counters"]["data_drains"]), (&json!("state"), &json!(0), &json!(8)));
    assert_eq!(m["place"], json!({ "area": "town", "server": "delta" }));
    assert_eq!(m["kite"], json!({ "level": 9, "class": "Twin Blade", "gp": 4210, "infection": 14 }));
    assert_eq!((&m["kills"], &m["areas_received"]["theta"]), (&json!({ "1": 4, "3": 1 }), &json!([])));

    // what changes, and only that, in its new values: the game's part and the story's
    g.send(HOST, APP_CHANNEL, &randomizer_report(1, 1, ["W", "1", "Kite"]), true);
    assert_eq!(p.hear(&mut s, &mut g), json!({ "type": "changed", "counters": { "chests": 1 } }));
    g.send(HOST, APP_CHANNEL, &kills(0), true);
    assert_eq!(p.hear(&mut s, &mut g), json!({ "type": "changed", "kills": { "3": null } }));
    let story = &mut s.stories.get_mut(&peer).unwrap().runner.story;
    story.set_event_bit(31, 0, true);
    story.set_gate_list(0, 14);
    story.set_key_item(12, 1);
    let m = p.hear(&mut s, &mut g);
    assert_eq!(m, json!({ "type": "changed", "events": { "31": [0] }, "areas_received": { "delta": [14] }, "key_items": { "12": 1 } }));
    assert!(p.hear(&mut s, &mut g).is_null(), "nothing while nothing changes");

    // another save, then the same again
    g.send(HOST, APP_CHANNEL, &randomizer_report(2, 0, ["W", "2", "Kite"]), true);
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["type"], &m["save"]["status"]), (&json!("save"), &json!("other")));
    assert!(p.hear(&mut s, &mut g).is_null(), "nothing of another seed's save");
    p.say(json!({ "type": "bind", "id": 10 }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "other_save");
    g.send(HOST, APP_CHANNEL, &randomizer_report(3, 0, ["W", "1", "Kite"]), true);
    assert_eq!(p.hear(&mut s, &mut g)["save"]["status"], "bound");
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["type"], &m["counters"]["chests"]), (&json!("state"), &json!(0)));

    // a second program takes the first one's place
    let (mut q, _) = Program::ask(&mut s, &mut g, at, &host);
    q.say(hello("1"));
    assert_eq!(p.hear(&mut s, &mut g)["closed"], 4001);
    let m = q.hear(&mut s, &mut g);
    assert_eq!((&m["type"], &m["save"]["status"]), (&json!("welcome"), &json!("bound")));
    assert_eq!(q.hear(&mut s, &mut g)["type"], "state");
    let _ = std::fs::remove_dir_all(&s.args.data);
}

/// The report with this many of the seed's gifts in the save.
fn with_applied(mut report: Vec<u8>, applied: u32) -> Vec<u8> {
    report[17..21].copy_from_slice(&applied.to_le_bytes());
    report
}

#[test]
fn a_randomizer_client_gives() {
    use serde_json::json;
    let (mut s, mut g, _) = story_server("randomizer_gives");
    {
        let t = Arc::get_mut(&mut s.tables).expect("the tables are the server's alone here");
        t.items[0] = vec![Default::default(), Default::default()];
        t.items[0][1].name = Some("Antidote".into());
        t.items[5] = vec![Default::default(); 14];
        t.world.event_areas = vec![imoq_data::world::EventArea { code: 14, server: 1, ..Default::default() }];
    }
    s.args.randomizer_api = Some(0);
    s.args.hosted = true;
    s.start_randomizer();
    let peer = *s.conns.keys().next().unwrap();
    s.randomizer_joined(peer);
    let at = s.randomizer.as_ref().unwrap().at();
    let host = format!("Host: {at}\r\n");
    let hello = || json!({ "type": "hello", "api": 1, "client": "Test", "world": "W", "seed": "1", "slot": "Kite" });
    let bound = |save: u32, applied: u32| with_applied(randomizer_report(save, 0, ["W", "1", "Kite"]), applied);
    let welcome = |s: &mut Server, g: &mut Guest, save: u32, applied: u32| {
        let (mut p, _) = Program::ask(s, g, at, &host);
        p.say(hello());
        p.turn(s, g);
        g.send(HOST, APP_CHANNEL, &bound(save, applied), true);
        assert_eq!(p.hear(s, g)["save"]["status"], "bound");
        assert_eq!(p.hear(s, g)["applied"], applied);
        p.game.clear();
        p
    };
    let settle = |p: &mut Program, s: &mut Server, g: &mut Guest| (0..20).for_each(|_| p.turn(s, g));
    // [64, 2, save u32, number u32, kind, to, category, id u16, count i32, ...]
    let gift = |save: u32, n: u8, what: &[u8; 5], count: i32| [&[proto::K_RANDOMIZER, proto::RANDOMIZER_GIFT, save as u8, 0, 0, 0, n, 0, 0, 0][..], what, &count.to_le_bytes()].concat();
    let mut p = welcome(&mut s, &mut g, 1, 0);

    // a gap, and what isn't a list of gifts
    p.say(json!({ "type": "give", "id": 1, "first": 2, "gifts": [{ "none": true }] }));
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["code"], &m["want"], &m["re"]), (&json!("gap"), &json!(0), &json!(1)));
    p.say(json!({ "type": "give", "id": 2, "first": 0, "gifts": 3 }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "bad_message");
    // each kind; the ones that can't be given are said, and count all the same
    p.say(json!({ "type": "give", "id": 3, "first": 0, "gifts": [
        { "item": { "name": "antidote" }, "count": 3, "text": "From Alice\nand Bob", "color": "#40E0E0" },
        { "item": { "category": 10, "id": 1 }, "to": "bag" },
        { "key_item": 12, "count": 2 },
        { "area": 14 },
        { "infection": -10 },
        { "gp": 500 },
        { "ability": "data_drain" },
        { "item": { "category": 10, "id": 77 } },
        { "area": 15 },
        { "gp": 5, "infection": 1 },
        { "none": true }
    ] }));
    for (n, code) in [(7, "unknown"), (8, "unknown"), (9, "bad_message")] {
        let m = p.hear(&mut s, &mut g);
        assert_eq!((&m["code"], &m["gift"], &m["re"]), (&json!(code), &json!(n), &json!(3)), "{m}");
    }
    settle(&mut p, &mut s, &mut g);
    let sent = std::mem::take(&mut p.game);
    assert_eq!(sent.len(), 11, "{sent:?}");
    let want = [
        gift(1, 0, &[1, 0, 10, 1, 0], 3),
        gift(1, 1, &[1, 1, 10, 1, 0], 1),
        gift(1, 2, &[2, 0, 15, 12, 0], 2),
        gift(1, 3, &[3, 0, 0, 14, 0], 1),
        gift(1, 4, &[4, 0, 0, 0, 0], -10),
        gift(1, 5, &[5, 0, 0, 0, 0], 500),
        gift(1, 6, &[6, 0, 0, 0, 0], 1),
        gift(1, 7, &[0, 0, 0, 0, 0], 0),
    ];
    for (a, b) in sent.iter().zip(&want) {
        assert_eq!(a[..19], b[..]);
    }
    assert_eq!(sent[0][19..23], [0xE0, 0xE0, 0x40, 1], "its colour");
    assert_eq!(&sent[0][25..], b"From Alice and Bob");

    // their game takes some: told, and into the server's copy of the story once
    let story = &mut s.stories.get_mut(&peer).unwrap().runner.story;
    story.set_i16(imoq_data::story::field::EROSION, 14);
    let had = story.key_item(12);
    g.send(HOST, APP_CHANNEL, &bound(1, 5), true);
    assert_eq!(p.hear(&mut s, &mut g), json!({ "type": "given", "applied": 5 }));
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["type"], &m["applied"], &m["areas_received"]["theta"]), (&json!("changed"), &json!(5), &json!([14])));
    g.send(HOST, APP_CHANNEL, &bound(1, 5), true);
    settle(&mut p, &mut s, &mut g);
    let story = &s.stories[&peer].runner.story;
    assert_eq!((story.key_item(12), story.i16_at(imoq_data::story::field::EROSION)), (had + 2, 4));
    // one waits for room, and says so
    g.send(HOST, APP_CHANNEL, &[proto::K_RANDOMIZER, proto::RANDOMIZER_WAITING, 1, 0, 0, 0, 5, 0, 0, 0, 1], true);
    assert_eq!(p.hear(&mut s, &mut g), json!({ "type": "waiting", "gift": 5, "why": "storage_full" }));
    // given again: what's known already is passed over, the new one is sent; all of it had, answered
    p.say(json!({ "type": "give", "first": 4, "gifts": [{ "none": true }, { "none": true }, { "none": true }, { "none": true }, { "none": true }, { "none": true }, { "none": true }, { "gp": 1 }] }));
    settle(&mut p, &mut s, &mut g);
    assert_eq!(std::mem::take(&mut p.game).iter().map(|m| (m[6], m[10])).collect::<Vec<_>>(), [(11, 5)]);
    p.say(json!({ "type": "give", "id": 4, "first": 0, "gifts": [{ "gp": 1 }] }));
    assert_eq!(p.hear(&mut s, &mut g), json!({ "type": "given", "re": 4, "applied": 5 }));

    // an older save: nothing of the other's is sent, and the program gives again from what it has
    g.send(HOST, APP_CHANNEL, &bound(2, 3), true);
    assert_eq!(p.hear(&mut s, &mut g)["type"], "save");
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["type"], &m["applied"]), (&json!("state"), &json!(3)));
    settle(&mut p, &mut s, &mut g);
    assert!(p.game.is_empty(), "{:?}", p.game);
    p.say(json!({ "type": "give", "first": 4, "gifts": [{ "gp": 1 }] }));
    assert_eq!(p.hear(&mut s, &mut g)["want"], 3);
    // many: some at a time
    p.say(json!({ "type": "give", "first": 3, "gifts": vec![json!({ "gp": 1 }); 40] }));
    settle(&mut p, &mut s, &mut g);
    assert_eq!(std::mem::take(&mut p.game).len(), 16);
    g.send(HOST, APP_CHANNEL, &bound(2, 13), true);
    assert_eq!(p.hear(&mut s, &mut g)["type"], "given");
    settle(&mut p, &mut s, &mut g);
    assert_eq!(std::mem::take(&mut p.game).iter().map(|m| m[6]).collect::<Vec<_>>(), (19..29).collect::<Vec<u8>>());
    p.say(json!({ "type": "give", "first": 43, "gifts": vec![json!({ "none": 1 }); 4090] }));
    assert_eq!(p.hear(&mut s, &mut g)["type"], "changed");
    assert_eq!(p.hear(&mut s, &mut g)["code"], "busy");

    // the program comes back: it starts from what the save has, and nothing is sent until it gives
    let mut p = welcome(&mut s, &mut g, 2, 13);
    settle(&mut p, &mut s, &mut g);
    assert!(p.game.is_empty(), "{:?}", p.game);
    p.say(json!({ "type": "give", "first": 13, "gifts": [{ "gp": 2 }] }));
    settle(&mut p, &mut s, &mut g);
    assert_eq!(std::mem::take(&mut p.game).iter().map(|m| (m[6], m[15])).collect::<Vec<_>>(), [(13, 2)]);

    // lines to show: some wait, no more than that
    p.say(json!({ "type": "message", "id": 8, "text": " " }));
    assert_eq!(p.hear(&mut s, &mut g)["code"], "bad_message");
    for i in 0..25 {
        p.say(json!({ "type": "message", "id": 9, "text": format!("line {i}"), "color": "red" }));
    }
    assert_eq!(p.hear(&mut s, &mut g)["code"], "busy");
    settle(&mut p, &mut s, &mut g);
    let first = p.game.iter().find(|m| m[1] == proto::RANDOMIZER_LINE).expect("a line");
    assert_eq!((&first[2..6], &first[8..]), (&[0u8; 4][..], &b"line 0"[..]));
    let _ = std::fs::remove_dir_all(&s.args.data);
}

#[test]
fn a_randomizer_client_sets_rules() {
    use serde_json::json;
    let (mut s, mut g, _) = story_server("randomizer_rules");
    {
        let t = Arc::get_mut(&mut s.tables).expect("the tables are the server's alone here");
        t.equipment.head.resize(1, Default::default());
        t.equipment.weapons[1].resize(2, Default::default());
    }
    {
        let t = Arc::get_mut(&mut s.tables).expect("the tables are the server's alone here");
        t.items[5] = vec![Default::default(); 14];
        t.world.event_areas = vec![imoq_data::world::EventArea { code: 14, server: 1, ..Default::default() }];
    }
    s.args.randomizer_api = Some(0);
    s.args.hosted = true;
    s.start_randomizer();
    let peer = *s.conns.keys().next().unwrap();
    s.randomizer_joined(peer);
    let at = s.randomizer.as_ref().unwrap().at();
    let (mut p, _) = Program::ask(&mut s, &mut g, at, &format!("Host: {at}\r\n"));
    p.say(json!({ "type": "hello", "api": 1, "client": "Test", "world": "W", "seed": "1", "slot": "Kite" }));
    p.turn(&mut s, &mut g);
    g.send(HOST, APP_CHANNEL, &randomizer_report(1, 0, ["", "", ""]), true);
    assert_eq!(p.hear(&mut s, &mut g)["save"]["status"], "unbound");
    let settle = |p: &mut Program, s: &mut Server, g: &mut Guest| (0..20).for_each(|_| p.turn(s, g));

    // steps to start past: ones that can't be refuse the binding, the rest are marked once it's made
    for (skip, code) in [(json!([[2, 3]]), "bad_message"), (json!([[-1, [0]]]), "unknown"), (json!([[2, [300]]]), "unknown")] {
        p.say(json!({ "type": "bind", "start": { "skip": skip } }));
        assert_eq!(p.hear(&mut s, &mut g)["code"], code);
    }
    // members to start with: likewise, and their game hears of them before it's asked
    for (list, code) in [
        (json!({ "member": "mia" }), "bad_message"),
        (json!([{ "member": "kite" }]), "unknown"),
        (json!([{ "member": "mia" }, { "member": "mia" }]), "bad_message"),
        (json!([{ "member": "mia", "level": 100 }]), "bad_message"),
        (json!([{ "member": "mia", "gear": { "hat": 1 } }]), "bad_message"),
        (json!([{ "member": "mia", "gear": { "weapon": 5000 } }]), "unknown"),
    ] {
        p.say(json!({ "type": "bind", "start": { "members": list } }));
        assert_eq!(p.hear(&mut s, &mut g)["code"], code);
    }
    let cast = json!([{ "member": "mia", "level": 1, "gear": { "head": 0, "weapon": 1 } }, { "member": "helba", "level": null }]);
    p.say(json!({ "type": "bind", "start": { "skip": [[2, [1, 0, 62, 63]], [11, [70]]], "members": cast } }));
    settle(&mut p, &mut s, &mut g);
    let asked: Vec<Vec<u8>> = p.game.drain(..).filter(|m| m[1] == proto::RANDOMIZER_MEMBERS).collect();
    assert_eq!((asked.len(), &asked[0][2..4]), (1, &[1u8, 0][..]));
    assert_eq!(asked[0][4..], [&[2u8, 1, 1][..], &[0, 0], &[255; 6], &[1, 0], &[17, 0], &[255; 10]].concat());
    assert!(!s.stories[&peer].runner.story.event_bit(2, 0), "not before the player's yes");
    let bound = |save: u32| randomizer_report(save, 0, ["W", "1", "Kite"]);
    g.send(HOST, APP_CHANNEL, &bound(1), true);
    g.send(HOST, APP_CHANNEL, &[proto::K_RANDOMIZER, proto::RANDOMIZER_ANSWER, 1, 0, 1], true);
    assert_eq!(p.hear(&mut s, &mut g)["type"], "bound");
    let story = &s.stories[&peer].runner.story;
    assert_eq!((story.event_bits(2), story.event_bit(11, 70)), (vec![0, 1, 62, 63], true));
    assert_eq!(p.hear(&mut s, &mut g)["events"]["2"], json!([0, 1, 62, 63]));
    p.game.clear();

    // rules with something wrong in them change nothing
    for (rules, code) in [
        (json!({ "open": 3 }), "bad_message"),
        (json!({ "open": { "servers": ["alpha"] } }), "unknown"),
        (json!({ "open": { "members": ["kite"] } }), "unknown"),
        (json!({ "open": { "areas": [15] } }), "unknown"),
        (json!({ "open": { "ryu_books": [9] } }), "unknown"),
        (json!({ "counters_paused": ["steps"] }), "unknown"),
        (json!({ "class": "Kite" }), "unknown"),
        (json!({ "read_mail": 1 }), "bad_message"),
        (json!({ "keep": [{ "key_item": 999 }] }), "unknown"),
    ] {
        let mut m = rules.clone();
        m["type"] = "rules".into();
        p.say(m);
        assert_eq!(p.hear(&mut s, &mut g)["code"], code, "{rules}");
    }
    settle(&mut p, &mut s, &mut g);
    assert!(p.game.is_empty());
    // the whole set, then one that leaves all of it to the game
    p.say(json!({ "type": "rules", "open": { "servers": ["delta", "lambda"], "members": ["mia", "black_rose"], "areas": [14], "ryu_books": [1, 8] },
        "counters_paused": ["portals"], "class": "Long Arm", "read_mail": true, "keep": [{ "key_item": 12, "count": 2 }] }));
    settle(&mut p, &mut s, &mut g);
    let whole = |save: u8| vec![64, 4, save, 0, 0, 0, 63, 5, 0x81, 4, 2, 0x80, 0, 0, 2, 0, 1, 0, 14, 0, 1, 12, 0, 2];
    assert_eq!(p.game, [whole(1)]);
    // another save of the seed has older rules: they're sent for it
    g.send(HOST, APP_CHANNEL, &bound(2), true);
    settle(&mut p, &mut s, &mut g);
    assert_eq!(p.game[1..], [whole(2)]);
    p.say(json!({ "type": "rules", "open": { "members": [] } }));
    settle(&mut p, &mut s, &mut g);
    assert_eq!(p.game[2..], [[&[64u8, 4, 2, 0, 0, 0, 2][..], &[0; 12]].concat()]);
    // a key item their game tops up is theirs
    g.send(HOST, APP_CHANNEL, &[proto::K_RANDOMIZER, proto::RANDOMIZER_KEPT, 2, 0, 0, 0, 12, 0, 1], true);
    settle(&mut p, &mut s, &mut g);
    assert_eq!(s.stories[&peer].runner.story.key_item(12), 1);
}

#[test]
fn a_randomizer_client_stocks_shops_and_trades() {
    use serde_json::json;
    let (mut s, mut g, _) = story_server("randomizer_stock");
    s.args.randomizer_api = Some(0);
    s.args.hosted = true;
    s.start_randomizer();
    let peer = *s.conns.keys().next().unwrap();
    s.randomizer_joined(peer);
    let at = s.randomizer.as_ref().unwrap().at();
    let (mut p, _) = Program::ask(&mut s, &mut g, at, &format!("Host: {at}\r\n"));
    p.say(json!({ "type": "hello", "api": 1, "client": "Test", "world": "W", "seed": "1", "slot": "Kite" }));
    p.turn(&mut s, &mut g);
    let bound = |save: u32| randomizer_report(save, 0, ["W", "1", "Kite"]);
    let taken = |first: u8, all: u8, ids: &[(u8, &str)]| {
        let mut m = vec![proto::K_RANDOMIZER, proto::RANDOMIZER_TAKEN, first, 0, all, 0];
        for (traded, id) in ids {
            m.extend([*traded, id.len() as u8]);
            m.extend(id.as_bytes());
        }
        m
    };
    g.send(HOST, APP_CHANNEL, &taken(0, 0, &[]), true);
    g.send(HOST, APP_CHANNEL, &bound(1), true);
    assert_eq!(p.hear(&mut s, &mut g)["save"]["status"], "bound");
    let m = p.hear(&mut s, &mut g);
    assert_eq!((&m["bought"], &m["traded"]), (&json!([]), &json!([])));
    let settle = |p: &mut Program, s: &mut Server, g: &mut Guest| (0..20).for_each(|_| p.turn(s, g));

    // a stock with something wrong in it changes nothing
    let shop = |shop: &str, id: &str, price: i64| json!({ "shop": shop, "id": id, "name": "AP Item", "text": "What's inside?", "price": price });
    let trade = |trader: serde_json::Value, id: &str| json!({ "trader": trader, "id": id, "name": "AP Item", "value": 1450 });
    let many: Vec<_> = (0..21).map(|i| shop("delta_item", &i.to_string(), 5)).collect();
    for (stock, code) in [
        (json!({ "shops": 3 }), "bad_message"),
        (json!({ "shops": [shop("delta_armor", "A", 5)] }), "unknown"),
        (json!({ "shops": [shop("delta", "A", 5)] }), "unknown"),
        (json!({ "shops": [shop("delta_item", "", 5)] }), "bad_message"),
        (json!({ "shops": [shop("delta_item", "A", 0)] }), "bad_message"),
        (json!({ "shops": [shop("delta_item", "A", 5), shop("theta_item", "A", 5)] }), "bad_message"),
        (json!({ "shops": many }), "bad_message"),
        (json!({ "shops": [{ "shop": "delta_item", "id": "A", "price": 5 }] }), "bad_message"),
        (json!({ "trades": [trade(json!({ "member": "kite" }), "A")] }), "unknown"),
        (json!({ "trades": [trade(json!({ "npc": 45 }), "A")] }), "unknown"),
        (json!({ "trades": [trade(json!({ "npc": 0, "member": "mia" }), "A")] }), "unknown"),
    ] {
        let mut m = stock.clone();
        m["type"] = "stock".into();
        p.say(m);
        assert_eq!(p.hear(&mut s, &mut g)["code"], code, "{stock}");
    }
    settle(&mut p, &mut s, &mut g);
    assert!(p.game.is_empty());

    // the whole of it: a text is written once, and an id may be in both lists
    let whole = json!({ "type": "stock", "shops": [shop("theta_magic", "A", 1450)],
        "trades": [{ "trader": { "member": "helba" }, "id": "A", "name": "Gift #1 \u{e9}", "value": 9_999_999 }, trade(json!({ "npc": 53 }), "B")] });
    p.say(whole);
    settle(&mut p, &mut s, &mut g);
    let mut bytes = vec![6, 0];
    for t in ["A", "AP Item", "What's inside?", "Gift  1 ?", "", "B"] {
        bytes.push(t.len() as u8);
        bytes.extend(t.as_bytes());
    }
    for (place, texts, worth) in [([0, 5], [0, 1, 2], 1450u32), ([1, 17], [0, 3, 4], 9_999_999), ([2, 53], [5, 1, 4], 1450)] {
        bytes.extend(place);
        texts.iter().for_each(|t: &u8| bytes.extend([*t, 0]));
        bytes.extend(worth.to_le_bytes());
    }
    let sent = |save: u8| [&[64, 5, save, 0, 0, 0, 0, 0, bytes.len() as u8, 0][..], &bytes].concat();
    assert_eq!(p.game, [sent(1)]);
    // what the save has taken, in two parts; another save has less, and is sent the stock too
    g.send(HOST, APP_CHANNEL, &taken(0, 2, &[(0, "A")]), true);
    g.send(HOST, APP_CHANNEL, &taken(1, 2, &[(1, "B")]), true);
    settle(&mut p, &mut s, &mut g);
    let heard: Vec<_> = (0..2).map(|_| p.hear(&mut s, &mut g)).filter(|m| !m.is_null()).collect();
    assert!(heard.iter().any(|m| m["bought"] == json!(["A"])) && heard.iter().any(|m| m["traded"] == json!(["B"])), "{heard:?}");
    g.send(HOST, APP_CHANNEL, &taken(0, 0, &[]), true);
    g.send(HOST, APP_CHANNEL, &bound(2), true);
    settle(&mut p, &mut s, &mut g);
    assert_eq!(p.game[1..], [sent(2)]);
    assert!((0..3).any(|_| p.hear(&mut s, &mut g)["bought"] == json!([])));
    // a long one comes in parts
    let long: Vec<_> = (0..60).map(|i| shop(["delta_item", "theta_item", "sigma_item"][i / 20], &format!("an entry with a long id {i}"), 5)).collect();
    p.say(json!({ "type": "stock", "shops": long }));
    settle(&mut p, &mut s, &mut g);
    let parts = &p.game[2..];
    assert!(parts.len() > 1 && parts.iter().all(|m| m.len() <= 1010));
    let all = u16::from_le_bytes([parts[0][8], parts[0][9]]) as usize;
    assert_eq!(parts.iter().map(|m| m.len() - 10).sum::<usize>(), all);
}

#[test]
fn a_player_blocks_another_and_reports_them() {
    let mut s = server("safety");
    let addr = s.host.local_addr().unwrap();
    // joins a device's account and starts its character in `slot`
    let start = |s: &mut Server, key: u8, slot: u8, name: &str| {
        let mut g = Guest::connect(addr, name, ONLINE_BUILD, "c").unwrap();
        let mut heard = Vec::new();
        assert!(run(s, &mut g, &mut heard, 600, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SERVER)));
        g.send(BROADCAST, APP_CHANNEL, &info(name), true);
        g.send(HOST, APP_CHANNEL, &[&[proto::K_ACCOUNT][..], &[key; 16]].concat(), true);
        if !run(s, &mut g, &mut heard, 300, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_SLOTS || d[0] == proto::K_TELL)) || heard.iter().any(|(_, d)| d[0] == proto::K_TELL) {
            return Err(heard.iter().filter(|(_, d)| d[0] == proto::K_TELL).map(|(_, d)| String::from_utf8_lossy(&d[1..]).into_owned()).collect::<Vec<_>>().join(" "));
        }
        g.send(HOST, APP_CHANNEL, &[proto::K_SLOT_DO, proto::SLOT_PICK, slot], true);
        assert!(run(s, &mut g, &mut heard, 900, |_, _| {}, |h| h.iter().any(|(_, d)| d[0] == proto::K_CHARACTER)));
        Ok(g)
    };
    let mut kite = start(&mut s, 1, 1, "Kite").unwrap();
    let mut elk = start(&mut s, 2, 1, "Elk").unwrap();
    let mut orca = start(&mut s, 3, 1, "Orca").unwrap();
    let (kites, elks) = (hex(&[1; 16]), hex(&[2; 16]));
    // one player sends what they like, and everyone's games say what came
    fn all(s: &mut Server, gs: [&mut Guest; 3]) -> [Vec<Vec<u8>>; 3] {
        let mut out = [Vec::new(), Vec::new(), Vec::new()];
        let [a, b, c] = gs;
        for _ in 0..80 {
            s.frame();
            s.ops_frame();
            for (g, l) in [&mut *a, &mut *b, &mut *c].into_iter().zip(&mut out) {
                l.extend(g.poll().into_iter().filter_map(|e| if let Event::Message { data, channel: APP_CHANNEL, .. } = e { Some(data) } else { None }));
            }
            std::thread::sleep(Duration::from_millis(1));
        }
        out
    }
    let told = |l: &[Vec<u8>]| l.iter().filter(|d| d[0] == proto::K_TELL).map(|d| String::from_utf8_lossy(&d[1..]).into_owned()).collect::<Vec<_>>().join(" ");
    let has = |l: &[Vec<u8>], w: &[u8]| l.iter().any(|d| d[0] != proto::K_TELL && d.windows(w.len()).any(|x| x == w));
    let line = |kind: u8, text: &str| [&[kind][..], text.as_bytes()].concat();
    let post = |id: &str, text: &str| {
        let mut d = vec![proto::K_BBS];
        for f in [id, "Thread", "Title", "Elk"] {
            d.push(f.len() as u8);
            d.extend_from_slice(f.as_bytes());
        }
        d.extend_from_slice(&(text.len() as u16).to_le_bytes());
        d.extend_from_slice(text.as_bytes());
        d
    };
    macro_rules! say {
        ($g:ident, $t:expr) => {{
            $g.send(HOST, APP_CHANNEL, &line(proto::K_CHAT, $t), true);
            all(&mut s, [&mut kite, &mut elk, &mut orca])
        }};
    }
    // all in one town, in each other's sight
    for i in 0..12u32 {
        for (k, g) in [&mut kite, &mut elk, &mut orca].into_iter().enumerate() {
            let mut d = state(0, 0, [100.0 * k as f32, 0.0, 0.0], (i + 1) * 50);
            d[3] = 1;
            g.send(BROADCAST, APP_CHANNEL, &d, true);
        }
        all(&mut s, [&mut kite, &mut elk, &mut orca]);
    }
    let words = |g: &mut Guest, n: &str| {
        g.send(BROADCAST, APP_CHANNEL, &line(proto::K_CHAT, &format!("chat {n}")), true);
        for to in 2..=3u8 { // (a game is 1 to itself)
            g.send(to.into(), APP_CHANNEL, &line(proto::K_PARTY_CHAT, &format!("party {n}")), true);
            g.send(to.into(), APP_CHANNEL, &line(proto::K_TELL, &format!("secret {to} {n}")), true);
            g.send(to.into(), APP_CHANNEL, &[proto::K_INVITE], true);
        }
        g.send(HOST, APP_CHANNEL, &post(&format!("Elk@{n}"), &format!("post {n}")), true);
    };
    words(&mut elk, "one");
    let l = all(&mut s, [&mut kite, &mut elk, &mut orca]);
    for g in [&l[0], &l[2]] {
        assert!(has(g, b"chat one") && has(g, b"party one") && has(g, b"post one") && g.iter().any(|d| d[..] == [proto::K_INVITE]), "before: everyone gets it all");
    }
    // blocked: by one of them, who alone hears no more of it; the other isn't told
    assert!(told(&say!(kite, "/block Kite")[0]).contains("that's you"));
    assert!(told(&say!(kite, "/block El")[0]).contains("no player of that name"));
    assert!(told(&say!(kite, "/block 2")[0]).contains("no player of that name"));
    let l = say!(kite, "/block elk");
    assert!(told(&l[0]).contains("Elk is blocked") && told(&l[1]).is_empty(), "{}", told(&l[0]));
    assert!(l[0].iter().any(|d| d[..] == [&[proto::K_BLOCKED, 1, 3][..], b"Elk", &[1, 3], b"Elk"].concat()), "their game has the list");
    words(&mut elk, "two");
    let elks_id = s.conns.values().find(|c| c.account.as_ref() == Some(&elks)).unwrap().player;
    let kites_id = s.conns.values().find(|c| c.account.as_ref() == Some(&kites)).unwrap().player;
    let mut far = vec![proto::K_TELL_TO];
    far.extend_from_slice(&kites_id.to_le_bytes());
    far.extend_from_slice(b"\x07far two");
    elk.send(HOST, APP_CHANNEL, &far, true);
    let l = all(&mut s, [&mut kite, &mut elk, &mut orca]);
    assert!(![&b"chat two"[..], b"party two", b"post two", b"far two"].iter().any(|w| has(&l[0], w)) && !told(&l[0]).contains("two") && !l[0].iter().any(|d| d[0] == proto::K_INVITE));
    assert!(has(&l[2], b"chat two") && has(&l[2], b"party two") && has(&l[2], b"post two"));
    assert!(!told(&l[1]).contains("here") && elks_id != 0, "nothing tells Elk");
    // the staff hear of a report; what it says isn't in the log or on Discord
    assert!(s.console_line("role Orca moderator"));
    all(&mut s, [&mut kite, &mut elk, &mut orca]);
    s.hooks.heard = Some(Vec::new());
    assert!(told(&say!(kite, "/report Elk")[0]).contains("say why"));
    roles::copy_log(true);
    let l = say!(kite, "/report Elk rude words");
    let logged = roles::copy_log(false).join(" ");
    assert!(told(&l[0]).contains("went to the staff") && told(&l[2]).contains("Report 1: Kite reported Elk") && told(&l[1]).is_empty());
    let hooked = format!("{:?}", s.hooks.heard);
    assert!(hooked.contains("Report 1") && !hooked.contains("rude") && !logged.contains("rude") && !logged.contains("Elk"), "{hooked} {logged}");
    roles::copy_log(true);
    let l = say!(orca, "/reports 1");
    let logged = roles::copy_log(false).join(" ");
    let t = told(&l[2]);
    assert!(t.contains("rude words") && t.contains("chat one") && t.contains("chat two") && t.contains("post one"), "{t}");
    assert!(!logged.contains("rude") && !logged.contains("chat one"), "{logged}");
    // (private lines: those to the one reporting, and no one else's)
    let r = s.store.reports(false).remove(0);
    let private: Vec<&String> = r.lines.iter().filter(|l| l.contains("secret")).collect();
    assert!(private.len() == 1 && private[0].contains("one"), "{private:?}");
    assert!(told(&say!(elk, "/reports")[1]).contains("no command"));
    // a report about a moderator isn't theirs to read
    say!(elk, "/report Orca unfair");
    assert!(told(&say!(orca, "/reports 2")[2]).contains("no report 2") && !told(&say!(orca, "/reports")[2]).contains("unfair"));
    assert!(told(&say!(orca, "/reports 1 done")[2]).contains("closed") && s.store.reports(false).len() == 1);
    for _ in 0..4 {
        say!(kite, "/report Elk again");
    }
    assert!(told(&say!(kite, "/report Elk again")[0]).contains("wait a few minutes"));
    // it's the account's: mail while they're off isn't kept, and the list is there when they're back
    drop(kite);
    for _ in 0..(FRAMES_PER_SECOND * 12) {
        s.frame();
        s.ops_frame();
        elk.poll();
        orca.poll();
        if s.conns.len() == 2 {
            break;
        }
        std::thread::sleep(Duration::from_millis(20));
    }
    assert_eq!(s.conns.len(), 2);
    let mut mail = vec![proto::K_MAIL_TO];
    mail.extend_from_slice(&kites_id.to_le_bytes());
    mail.extend_from_slice(b"\x00\x02hi\x03\x00you");
    elk.send(HOST, APP_CHANNEL, &mail, true);
    for _ in 0..60 {
        s.frame();
        elk.poll();
        std::thread::sleep(Duration::from_millis(1));
    }
    assert!(s.store.take_mail(&kites).is_empty());
    kite = start(&mut s, 1, 1, "Kite").unwrap();
    assert!(told(&say!(kite, "/blocks")[0]).contains("Blocked: Elk."));
    assert!(told(&say!(kite, "/unblock Elk")[0]).contains("isn't blocked any more"));
    elk.send(BROADCAST, APP_CHANNEL, &line(proto::K_CHAT, "chat three"), true);
    assert!(has(&all(&mut s, [&mut kite, &mut elk, &mut orca])[0], b"chat three"));
    // another device's account: blocks move with it
    s.store.blocks_joined(&elks, &hex(&[9; 16]));
    say!(kite, "/block Elk");
    s.store.blocks_joined(&elks, &hex(&[9; 16]));
    assert!(s.store.blocked(&kites, &hex(&[9; 16])) && !s.store.blocked(&kites, &elks));
    let _ = std::fs::remove_dir_all(&s.args.data);
}
