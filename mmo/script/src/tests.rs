//! The engine's `--scripts-selftest` checks, on this host.
use super::*;

fn dir(name: &str, files: &[(&str, &str)]) -> PathBuf {
    let d = std::env::temp_dir().join(format!("imoq_script_test_{name}_{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&d);
    std::fs::create_dir_all(&d).unwrap();
    for (f, text) in files {
        std::fs::write(d.join(f), text).unwrap();
    }
    d
}

fn host(name: &str, files: &[(&str, &str)]) -> Host {
    Host::start(&dir(name, files), "own").unwrap()
}

fn has(log: &[String], part: &str) -> bool {
    log.iter().any(|l| l.contains(part))
}

#[test]
fn scripts_reach_nothing_outside() {
    let mut h = host("outside", &[]);
    h.take_log();
    for name in ["io", "os", "debug", "package", "require", "dofile", "loadfile", "collectgarbage", "string.dump"] {
        h.eval(&format!("type({name})"));
        let log = h.take_log();
        assert_eq!(log, vec!["= nil".to_string()], "{name}: {log:?}");
    }
    // what they do have
    h.eval("type(string.format), type(table.concat), type(math.floor), type(utf8.char), type(coroutine.wrap), type(server.role)");
    assert_eq!(h.take_log(), vec!["= function\tfunction\tfunction\tfunction\tfunction\tfunction".to_string()]);
}

#[test]
fn binary_chunks_are_refused() {
    let mut h = host("binary", &[]);
    h.take_log();
    h.eval("select(2, load('\\27Lua'))");
    let log = h.take_log();
    assert!(log[0].contains("binary") || log[0].contains("attempt to load"), "{log:?}");
    h.eval("load('return 1 + 1')()");
    assert_eq!(h.take_log(), vec!["= 2".to_string()]);
}

#[test]
fn an_endless_loop_is_stopped_and_the_state_goes_on() {
    std::env::set_var("IMOQ_SCRIPT_BUDGET", "2000000");
    let mut h = host("loop", &[("a.lua", "on('load', function() while true do end end)\non('load', function() log('second handler ran') end)")]);
    let log = h.take_log();
    assert!(has(&log, "took too long"), "{log:?}");
    assert!(has(&log, "second handler ran"), "one handler's error doesn't stop the rest: {log:?}");
    h.eval("1 + 2");
    assert_eq!(h.take_log(), vec!["= 3".to_string()]);
}

#[test]
fn a_memory_bomb_is_stopped_and_the_state_goes_on() {
    std::env::set_var("IMOQ_SCRIPT_MEMORY", "16");
    let mut h = host("memory", &[]);
    h.take_log();
    h.eval("local t = {} for i = 1, 1e9 do t[i] = string.rep('x', 1000) .. i end");
    let log = h.take_log();
    assert!(has(&log, "not enough memory") || has(&log, "took too long"), "{log:?}");
    assert!(h.memory() <= 16 << 20);
    h.eval("'still ' .. 'here'");
    assert_eq!(h.take_log(), vec!["= still here".to_string()]);
}

#[test]
fn files_load_in_name_order_and_errors_are_logged_with_their_place() {
    let mut h = host("order", &[("b.lua", "log('b')"), ("a.lua", "log('a')"), ("c.lua", "error('broken')"), ("d.lua", "this isn't lua")]);
    let log = h.take_log();
    let a = log.iter().position(|l| l.ends_with(" a")).unwrap();
    let b = log.iter().position(|l| l.ends_with(" b")).unwrap();
    assert!(a < b, "{log:?}");
    assert_eq!(log[a], "a.lua:1: a", "log's place");
    assert!(has(&log, "c.lua:1: broken"), "{log:?}");
    assert!(has(&log, "d.lua doesn't load"), "{log:?}");
    assert!(has(&log, "2 of 4 scripts loaded"), "{log:?}");
}

#[test]
fn timers_run_cancel_and_survive_errors() {
    let mut h = host("timers", &[("a.lua", "n = 0\nid = every(0.05, function() n = n + 1 end)\nevery(0.05, function() error('timer broke') end)")]);
    h.take_log();
    let t0 = Instant::now();
    h.frame(t0 + Duration::from_millis(60));
    h.frame(t0 + Duration::from_millis(120));
    h.eval("n");
    let log = h.take_log();
    assert!(has(&log, "timer broke"), "{log:?}");
    assert_eq!(log.last().unwrap(), "= 2", "{log:?}");
    h.eval("cancel(id), cancel(id)");
    assert_eq!(h.take_log(), vec!["= true\tfalse".to_string()]);
    h.frame(t0 + Duration::from_millis(500));
    h.eval("n");
    assert_eq!(h.take_log().last().unwrap(), "= 2");
}

#[test]
fn a_timer_out_of_budget_twice_is_cancelled() {
    std::env::set_var("IMOQ_SCRIPT_BUDGET", "2000000");
    let mut h = host("timer_budget", &[("a.lua", "every(0.05, function() while true do end end)")]);
    h.take_log();
    let t0 = Instant::now();
    h.frame(t0 + Duration::from_millis(60));
    assert_eq!(h.timers(), 1);
    h.frame(t0 + Duration::from_millis(120));
    assert_eq!(h.timers(), 0);
    assert!(has(&h.take_log(), "cancelled"));
}

#[test]
fn the_console_logs_values_and_statements_run() {
    let mut h = host("console", &[]);
    h.take_log();
    h.eval("x = 5");
    assert!(h.take_log().is_empty());
    h.eval("x * 2, 'y'");
    assert_eq!(h.take_log(), vec!["= 10\ty".to_string()]);
    h.eval("server.role()");
    assert_eq!(h.take_log(), vec!["= own".to_string()]);
    h.eval("((");
    assert!(h.take_log()[0].starts_with("console:"));
}

#[test]
fn a_reload_starts_a_new_state() {
    let d = dir("reload", &[("a.lua", "loaded = (loaded or 0) + 1\non('load', function() log('load ' .. loaded) end)")]);
    let mut h = Host::start(&d, "own").unwrap();
    h.eval("kept = 1");
    h.take_log();
    h.reload();
    let log = h.take_log();
    assert!(has(&log, "reloading") && has(&log, "load 1"), "{log:?}");
    h.eval("kept");
    assert_eq!(h.take_log(), vec!["= nil".to_string()]);
}

fn npc_msgs(out: &[Out]) -> Vec<&[u8]> {
    out.iter().filter_map(|o| match o {
        Out::All(m) => Some(m.as_slice()),
        _ => None,
    }).collect()
}

fn f32_at(m: &[u8], at: usize) -> f32 {
    f32::from_le_bytes(m[at..at + 4].try_into().unwrap())
}

#[test]
fn an_npc_is_sent_as_the_engines_knpc() {
    let mut h = host("npc_wire", &[("a.lua", "guard = spawn_npc{ body = 'cbu4body', name = 'Gate Guard', town = 1, pos = {100, -200, 5}, facing = 90, anim = 'walk' }")]);
    let log = h.take_log();
    assert!(!has(&log, "error") && has(&log, "1 of 1"), "{log:?}");
    let out = h.take_out();
    let m = npc_msgs(&out);
    assert_eq!(m.len(), 1);
    let m = m[0];
    assert_eq!(m.len(), NPC_MSG_LEN);
    assert_eq!(&m[..8], &[30, 0, 1, 0, 2, 1, 1, 0], "type, flags, id, body 2 (cbu4body), town 1, walk, no look");
    assert_eq!(&m[8..18], b"Gate Guard");
    assert!(m[18..32].iter().all(|&b| b == 0));
    assert_eq!([f32_at(m, 32), f32_at(m, 36), f32_at(m, 40)], [100.0, -200.0, 5.0]);
    assert_eq!([f32_at(m, 44), f32_at(m, 48), f32_at(m, 52)], [100.0, -200.0, 5.0], "standing: target = pos");
    assert_eq!(f32_at(m, 56), 0.0);
    assert!((f32_at(m, 60) - std::f32::consts::FRAC_PI_2).abs() < 1e-5);
    assert_eq!(h.greeting().len(), 1);
    h.eval("guard.id, guard.name, guard:position()");
    assert_eq!(h.take_log(), vec!["= 1\tGate Guard\t100.0\t-200.0\t5.0".to_string()]);
}

#[test]
fn an_npc_moves_faces_and_goes() {
    let mut h = host("npc_move", &[("a.lua", "n = spawn_npc{ body = 0, pos = {0, 0, 0} }")]);
    h.take_log();
    h.take_out();
    h.eval("n:move_to({0, 300, 0}, 'run')");
    let out = h.take_out();
    let m = npc_msgs(&out)[0];
    assert_eq!([f32_at(m, 44), f32_at(m, 48)], [0.0, 300.0]);
    assert_eq!(f32_at(m, 56), 400.0);
    assert!((f32_at(m, 60).abs() - std::f32::consts::PI).abs() < 1e-5, "facing +y is atan2(0, -300) = pi");
    std::thread::sleep(Duration::from_millis(250));
    h.eval("select(2, n:position())");
    let y: f32 = h.take_log()[0][2..].split('\t').next().unwrap().parse().unwrap();
    assert!(y > 50.0 && y < 300.0, "part way along: {y}");
    h.eval("n:face(180)");
    let out = h.take_out();
    let m = npc_msgs(&out)[0];
    assert_eq!(f32_at(m, 32 + 4), f32_at(m, 44 + 4), "stopped: target = pos");
    h.eval("n:remove()");
    let out = h.take_out();
    assert_eq!(&npc_msgs(&out)[0][..4], &[30, 1, 1, 0], "gone");
    h.eval("n:move_to({1, 1, 1})");
    assert!(h.take_log()[0].contains("that NPC was removed"));
    assert!(h.greeting().is_empty());
}

#[test]
fn an_npc_can_be_a_shopkeeper_or_the_administrator() {
    let mut h = host("npc_shop", &[("a.lua", "for _, b in ipairs{ 'administrator', 'ctr1', 'ctr4', 201 } do spawn_npc{ body = b, pos = {0, 0, 0} } end")]);
    h.take_log();
    let out = h.take_out();
    assert_eq!(npc_msgs(&out).iter().map(|m| m[4]).collect::<Vec<_>>(), [200, 200, 203, 201]);
}

#[test]
fn spawn_npc_checks_its_arguments() {
    let mut h = host("npc_args", &[]);
    h.take_log();
    for (code, why) in [
        ("spawn_npc{ body = 18, pos = {0, 0, 0} }", "body is 0-17"),
        ("spawn_npc{ body = 199, pos = {0, 0, 0} }", "body is 0-17"),
        ("spawn_npc{ body = 204, pos = {0, 0, 0} }", "body is 0-17"),
        ("spawn_npc{ body = 'nobody', pos = {0, 0, 0} }", "body is 0-17"),
        ("spawn_npc{ body = 0, pos = {0, 0} }", "a position is {x, y, z}"),
        ("spawn_npc{ body = 0, pos = {0, 0, 1e7} }", "out of range"),
        ("spawn_npc{ body = 0, town = 5, pos = {0, 0, 0} }", "town is 0-4"),
        ("spawn_npc{ body = 0, name = 'caf\\u{e9}', pos = {0, 0, 0} }", "printable ASCII"),
        ("spawn_npc{ body = 0, anim = 'dance', pos = {0, 0, 0} }", "idle, walk or run"),
        ("spawn_npc{ body = 0, look = 'x', pos = {0, 0, 0} }", "no look x (looks/x.look)"),
    ] {
        h.eval(code);
        let log = h.take_log();
        assert!(log.len() == 1 && log[0].contains(why), "{code}: {log:?}");
    }
    assert!(h.take_out().is_empty());
    h.eval("for i = 1, 64 do spawn_npc{ body = 0, pos = {i, 0, 0} } end");
    assert!(h.take_log().is_empty());
    h.eval("spawn_npc{ body = 0, pos = {0, 0, 0} }");
    assert!(h.take_log()[0].contains("at most 64"));
    // a handle can't be forged, nor its methods swapped
    let mut h = host("npc_forge", &[("a.lua", "real = spawn_npc{ body = 0, pos = {0, 0, 0} }")]);
    h.take_log();
    h.eval("getmetatable(real), pcall(setmetatable, real, {})");
    assert!(h.take_log()[0].starts_with("= imoq.npc\tfalse"));
    h.eval("getmetatable(real).__index");
    assert_eq!(h.take_log(), vec!["= nil".to_string()], "the methods are out of reach");
    h.eval("local m = { __index = {} } local fake = setmetatable({ id = real.id }, m) return pcall(real.move_to, fake, {1, 1, 1})");
    assert!(h.take_log()[0].contains("that NPC was removed"), "a look-alike table isn't a handle");
}

#[test]
fn a_reload_clears_the_npcs_from_players_games() {
    let mut h = host("npc_reload", &[("a.lua", "spawn_npc{ body = 0, name = 'A', pos = {0, 0, 0} }")]);
    h.take_out();
    h.reload();
    let out = h.take_out();
    let m = npc_msgs(&out);
    assert_eq!(m.len(), 2, "clear, then the new state's NPC");
    assert_eq!(&m[0][..2], &[30, 2]);
    assert_eq!(&m[1][..2], &[30, 0]);
    assert_eq!(h.greeting().len(), 1);
}

#[test]
fn players_join_enter_and_leave() {
    let mut h = host("players", &[("a.lua", r#"
seen = {}
on("join", function(p) seen[#seen + 1] = "join " .. p.name; first = first or p end)
on("enter", function(p, place)
    local x, y = p:position()
    seen[#seen + 1] = ("enter %s %s %s %s"):format(p.name, place.kind, place.town or place.zone, x)
    if place.kind == "town" then spawn_npc{ body = 0, name = "Greeter", town = place.town, pos = { x + 100, y, 0 } } end
end)
on("leave", function(p) seen[#seen + 1] = "leave " .. p.name .. " " .. tostring(p == first) end)
"#)]);
    h.take_log();
    h.player_joined(3, "Kite");
    h.player_at(3, [0, 1, 0, -1, -1], 0, [50.0, 60.0, 0.0]);
    h.frame(Instant::now());
    h.player_at(3, [0, 1, 0, -1, -1], 0, [55.0, 60.0, 0.0]); // (same place: no enter)
    h.player_at(3, [1, -1, 42, -1, -1], 0, [1.0, 2.0, 3.0]);
    h.frame(Instant::now());
    h.player_left(3);
    h.frame(Instant::now());
    h.eval("table.concat(seen, ', ')");
    let log = h.take_log();
    assert_eq!(log, vec!["= join Kite, enter Kite town 1 50.0, enter Kite field 42 1.0, leave Kite true".to_string()], "{log:?}");
    let npcs: Vec<&Npc> = h.npcs().collect();
    assert_eq!((npcs.len(), npcs[0].town, npcs[0].pos[0]), (1, 1, 150.0));
    // a handle of a player who left is no use
    h.eval("select(2, pcall(first.position, first))");
    assert!(h.take_log()[0].contains("a player"));
}

fn to(out: &[Out], peer: crate::Peer) -> Vec<Vec<u8>> {
    out.iter().filter_map(|o| match o {
        Out::To(p, m) if *p == peer => Some(m.clone()),
        _ => None,
    }).collect()
}

/// A host with a player (peer 2, "Kite") standing in town 1 at (0, 3500), and an NPC 100 away.
fn town_host(name: &str, script: &str) -> Host {
    let mut h = host(name, &[("a.lua", &format!("elder = spawn_npc{{ body = 0, name = 'Elder', town = 1, pos = {{100, 3500, 0}} }}\n{script}"))]);
    h.player_joined(2, "Kite");
    h.player_at(2, [0, 1, 0, -1, -1], 0, [0.0, 3500.0, 0.0]);
    h.frame(Instant::now());
    h.take_log();
    h.take_out();
    h
}

#[test]
fn a_talk_runs_on_talk_and_a_question_takes_one_answer() {
    let mut h = town_host("talk", r#"
function elder.on_talk(p)
    elder:say(p, "Welcome,\ntraveller.")
    elder:ask(p, "Need help?", { "Yes", "No" }, function(choice, who) log("answer " .. choice .. " from " .. who.name) end)
end
on("talk", function(p, npc) log("talk to " .. npc.name) end)
"#);
    h.talk(2, 1);
    h.frame(Instant::now());
    let out = h.take_out();
    let m = to(&out, 2);
    assert_eq!(m.len(), 2, "{out:?}");
    // a line: ask 0, npc 1, name, text, no choices
    let mut line = vec![32, 0, 0, 1, 0];
    line.extend_from_slice(b"Elder");
    line.extend_from_slice(&[0; 19]);
    line.extend_from_slice(&[19, 0]);
    line.extend_from_slice(b"Welcome,\ntraveller.");
    line.push(0);
    assert_eq!(m[0], line);
    let q = &m[1];
    assert_eq!(&q[1..3], &[1, 0], "ask 1");
    assert_eq!(&q[q.len() - 7..], &[2, 3, b'Y', b'e', b's', 2, b'N', b'o'][1..], "choices");
    assert!(has(&h.take_log(), "talk to Elder"));
    h.answer(3, 1, 1); // (someone else's answer: ignored)
    h.answer(2, 1, 2);
    h.answer(2, 1, 1); // (once)
    h.frame(Instant::now());
    assert_eq!(h.take_log(), vec!["a.lua:5: answer 2 from Kite".to_string()]);
    // out of reach: nothing
    h.player_at(2, [0, 1, 0, -1, -1], 0, [0.0, 4500.0, 0.0]);
    h.talk(2, 1);
    h.frame(Instant::now());
    assert!(h.take_out().is_empty() && h.take_log().is_empty());
}

#[test]
fn dialogue_checks_its_text() {
    let mut h = town_host("talk_args", "on('talk', function(p, npc) _G.p = p end)");
    h.talk(2, 1);
    h.frame(Instant::now());
    for (code, why) in [
        ("elder:say(p, 'caf\\u{e9}')", "printable ASCII"),
        ("elder:say(p, string.rep('x', 601))", "at most 600"),
        ("elder:ask(p, 'q', {}, print)", "1 to 24 choices"),
        ("local t = {} for i = 1, 25 do t[i] = 'a' end elder:ask(p, 'q', t, print)", "1 to 24 choices"),
        ("elder:ask(p, 'q', {'sixteen letters!'}, print)", "at most 15"),
        ("elder:ask(p, 'q', {'a'}, 3)", "is a function"),
        ("elder:ask(p, 'q', {'a'})", "only a conversation"),
        ("coroutine.wrap(function() elder:ask(p, 'q', {'a'}) end)()", "only a conversation"),
        ("p:exchange({ take = { 10, 0 } })", "only a conversation"),
        ("elder:say({ peer = 2 }, 'hi')", "a player"),
    ] {
        h.eval(code);
        let log = h.take_log();
        assert!(log.len() == 1 && log[0].contains(why), "{code}: {log:?}");
    }
    assert!(h.take_out().is_empty());
}

#[test]
fn items_are_given_taken_and_counted() {
    let mut h = town_host("items", "on('talk', function(p) _G.p = p end)");
    h.set_item_check(|c, id| c == 10 && id < 24);
    h.talk(2, 1);
    h.frame(Instant::now());
    h.eval("p:item_count(10, 3), p:has_item(10, 3), p:take_item(10, 3)");
    assert_eq!(h.take_log(), vec!["= nil\tfalse\tfalse".to_string()], "before their game has said");
    h.inventory(2, &[((10, 3), 2), ((10, 5), 0)]);
    h.eval("p:item_count(10, 3), p:has_item(10, 3, 2), p:has_item(10, 3, 3), p:item_count(10, 5)");
    assert_eq!(h.take_log(), vec!["= 2\ttrue\tfalse\t0".to_string()]);
    h.eval("p:take_item(10, 3, 3), p:take_item(10, 3), p:item_count(10, 3)");
    assert_eq!(h.take_log(), vec!["= false\ttrue\t1".to_string()]);
    assert_eq!(h.take_out(), vec![Out::To(2, vec![36, 10, 3, 0, 1])]);
    h.eval("p:give_item(10, 7, 2)");
    assert_eq!(h.take_out(), vec![Out::To(2, vec![35, 10, 7, 0, 2]), Out::Gift { peer: 2, item: (10, 7), n: 2 }]);
    h.eval("p:item_count(10, 7)");
    assert_eq!(h.take_log(), vec!["= 2".to_string()]);
    for (code, why) in [("p:give_item(10, 24)", "no such item"), ("p:give_item(16, 1)", "no such item"), ("p:give_item(10, 1, 100)", "1 to 99"), ("p:give_item(10, 1.5)", "no such item")] {
        h.eval(code);
        let log = h.take_log();
        assert!(log.len() == 1 && log[0].contains(why), "{code}: {log:?}");
    }
    h.eval("elder:open_shop(p, 'equipment', {{10, 1}, {10, 23}})");
    assert_eq!(h.take_out(), vec![Out::To(2, vec![37, 1, 0, 1, 2, 10, 1, 0, 10, 23, 0])]);
    h.eval("elder:open_shop(p, 'weapons', {{10, 1}})");
    assert!(h.take_log()[0].contains("\"item\", \"equipment\" or \"magic\""));
}

#[test]
fn a_class_change_is_asked_and_answered_once() {
    let mut h = town_host("class", "on('talk', function(p) _G.p = p end)\nfunction report(...) log(...) end");
    h.talk(2, 1);
    h.frame(Instant::now());
    h.eval("p:class(), p:level()");
    assert_eq!(h.take_log(), vec!["= nil\tnil".to_string()], "before their game has said");
    h.player_class(2, 2, 31);
    h.eval("p:class(), p:level(), server.time() > 1700000000");
    assert_eq!(h.take_log(), vec!["= Heavy Blade\t31\ttrue".to_string()]);
    for code in ["p:set_class('Monk')", "p:set_class(6)", "p:set_class(nil)"] {
        h.eval(code);
        let log = h.take_log();
        assert!(log.len() == 1 && log[0].contains("a class is a name"), "{code}: {log:?}");
    }
    h.eval("p:set_class('wavemaster', function(ok, why, n, who) report(ok, why, n, who.name) end)");
    assert_eq!(h.take_out(), vec![Out::To(2, vec![61, 5, 1, 0])]);
    h.eval("p:set_class('Long Arm', function(ok, why) report(ok, why) end)"); // (one at a time)
    assert!(h.take_out().is_empty());
    assert!(has(&h.take_log(), "false\tbusy"));
    h.class_answer(3, 1, 0, 0); // (someone else's)
    h.class_answer(2, 9, 0, 0); // (another change's)
    h.frame(Instant::now());
    assert!(h.take_log().is_empty());
    h.class_answer(2, 1, 1, 3);
    h.class_answer(2, 1, 0, 0); // (once)
    h.frame(Instant::now());
    let log = h.take_log();
    assert!(log.len() == 1 && log[0].contains("false\tbag\t3\tKite"), "{log:?}");
    h.eval("p:set_class(4, function(ok, why) report(ok, why) end)");
    assert_eq!(h.take_out(), vec![Out::To(2, vec![61, 4, 2, 0])]);
    h.class_answer(2, 2, 0, 0);
    h.frame(Instant::now());
    assert!(has(&h.take_log(), "true\tnil"));
}

#[test]
fn the_class_change_example_charges_only_for_a_change() {
    let script = include_str!("../../../examples/server-content/class_change.lua");
    let mut h = host("class_example", &[("class_change.lua", script)]);
    names(&mut h);
    h.player_joined(2, "Kite");
    h.player_at(2, [0, 0, 0, -1, -1], 0, [350.0, 5100.0, 600.0]);
    h.player_class(2, 0, 10);
    h.inventory(2, &[((10, 0), 6)]);
    h.frame(Instant::now());
    h.take_out();
    let mut ask = 0;
    let mut walk = |h: &mut Host| {
        h.talk(2, 1);
        h.frame(Instant::now());
        for c in [6, 1] { // Wavemaster, yes
            ask += 1;
            h.answer(2, ask, c);
            h.frame(Instant::now());
        }
        to(&h.take_out(), 2)
    };
    let m = walk(&mut h);
    assert_eq!(m[0][m[0].len() - 3..], [1, 0, 0], "their own class is greyed");
    let order = |ticket: u8| Some(vec![61, 5, ticket, 0, 1, 10, 0, 0, 5]);
    assert_eq!(m.last().cloned(), order(1), "the cost goes with it: {:?}", h.take_log());
    // refused: told why, nothing taken
    for (ticket, result, need, said) in [(1, 1, 2, "Free 2 slots"), (2, 5, 0, "Come back with 5 Health Drinks")] {
        assert!(h.class_answer(2, ticket, result, need).is_empty());
        h.frame(Instant::now());
        let m = to(&h.take_out(), 2);
        assert!(m.len() == 1 && String::from_utf8_lossy(&m[0]).contains(said), "{m:?}");
        assert_eq!(walk(&mut h).last().cloned(), order(ticket as u8 + 1));
    }
    assert_eq!(h.class_answer(2, 3, 0, 0), vec![((10, 0), -5)]);
    h.frame(Instant::now());
    assert!(String::from_utf8_lossy(&to(&h.take_out(), 2)[0]).contains("It is done"));
    h.talk(2, 1);
    h.frame(Instant::now());
    assert!(String::from_utf8_lossy(&to(&h.take_out(), 2)[0]).contains("24 hours"), "the cooldown");
}

#[test]
fn the_core_decompiler_example_changes_cores() {
    let script = include_str!("../../../examples/server-content/core_decompiler.lua");
    for (text, combine) in [(script.to_string(), false), (script.replace("COMBINE = nil", "COMBINE = 3"), true)] {
        let mut h = host(if combine { "cores_combine" } else { "cores" }, &[("cores.lua", &text)]);
        h.player_joined(2, "Kite");
        h.player_at(2, [0, 0, 0, -1, -1], 0, [-350.0, 5100.0, 600.0]);
        h.inventory(2, &[((15, 0), 4), ((15, 1), 98), ((15, 12), 1)]);
        h.take_log();
        let (mut ask, mut ticket) = (0u16, 0u16);
        let mut go = |h: &mut Host, answers: &[u8]| {
            h.talk(2, 1);
            h.frame(Instant::now());
            let mut said = to(&h.take_out(), 2);
            for &c in answers {
                ask += 1;
                h.answer(2, ask, c);
                h.frame(Instant::now());
                let mut out = to(&h.take_out(), 2);
                if let Some(x) = out.iter().find(|m| m[0] == 63) {
                    ticket += 1;
                    assert_eq!(x[1], ticket as u8);
                    assert!(!h.exchange_answer(2, ticket, 0, 0).is_empty());
                    h.frame(Instant::now());
                    out.extend(to(&h.take_out(), 2));
                }
                said.append(&mut out);
            }
            said
        };
        if combine { // 3 Core A for a Core E, then out; and none of what isn't there
            let m = go(&mut h, &[2, 1, 2, 0]);
            assert!(m.contains(&vec![63, 1, 0, 1, 1, 15, 0, 0, 3, 15, 4, 0, 1]), "{m:?}");
            assert!(h.take_log().iter().any(|l| l.contains("Kite: 3 Core A for 1 Core E")));
            continue;
        }
        // nothing to take apart (the story's core M doesn't count)
        let m = go(&mut h, &[]);
        assert!(m.len() == 1 && String::from_utf8_lossy(&m[0]).contains("D to L"), "{m:?}");
        h.inventory(2, &[((15, 0), 4), ((15, 1), 98), ((15, 3), 1), ((15, 11), 7)]);
        // L (after D) for G, all 7; then one G (after D) for D, and out
        let m = go(&mut h, &[2, 1, 3, 2, 1, 1, 0]);
        assert!(m[0].ends_with(b"\x02\x0aCore D  x1\x0aCore L  x7"), "the cores they carry: {m:?}");
        assert!(m.contains(&vec![63, 1, 0, 1, 1, 15, 11, 0, 7, 15, 6, 0, 14]), "{m:?}");
        assert!(m.contains(&vec![63, 2, 0, 1, 1, 15, 6, 0, 1, 15, 3, 0, 2]), "{m:?}");
        // D for B: 98 of them, no room for two more
        let m = go(&mut h, &[1]);
        assert_eq!(m[1][m[1].len() - 3..], [0b010, 0, 0]);
        assert!(h.take_log().iter().all(|l| l.contains(" Core ")), "no errors");
    }
}

/// Items 10:0 (Health Drink), 10:3 (Antidote) and two called Twin.
fn names(h: &mut Host) {
    const N: [((u8, u16), &str); 4] = [((10, 0), "Health Drink"), ((10, 3), "Antidote"), ((11, 1), "Twin"), ((11, 2), "Twin")];
    h.set_item_check(|c, id| c == 10 && id < 24 || c == 11 && id < 3 || c == 15);
    h.set_item_names(
        |n| N.iter().filter(|x| x.1.eq_ignore_ascii_case(n)).map(|x| x.0).collect(),
        |c, id| N.iter().find(|x| x.0 == (c, id)).map(|x| x.1.to_string()),
    );
}

#[test]
fn a_conversation_waits_for_its_answers() {
    let mut h = town_host("waits", r#"
function elder.on_talk(p)
    local c = elder:ask(p, "One?", { "a", { "b", enabled = false }, "c", "d" })
    local d = elder:ask(p, "Two?", { "a", "b" })
    log("chose " .. c .. " and " .. d)
    if c == 4 then error("on purpose") end
    if c == 3 then while true do end end
end
"#);
    let mut ask = 0u16;
    let mut talk = |h: &mut Host, c: u8, d: u8| {
        h.talk(2, 1);
        h.frame(Instant::now());
        for x in [c, d] {
            ask += 1;
            h.answer(2, ask, x);
            h.frame(Instant::now());
        }
        h.take_log()
    };
    assert_eq!(talk(&mut h, 1, 2), vec!["a.lua:6: chose 1 and 2"]);
    let m = to(&h.take_out(), 2);
    assert_eq!(m[0][m[0].len() - 12..], [4, 1, b'a', 1, b'b', 1, b'c', 1, b'd', 2, 0, 0], "four choices, the second greyed");
    assert_eq!(*m[1].last().unwrap(), b'b', "nothing after the choices when none is greyed");
    // a greyed row, or one that isn't there, is as backing out
    assert_eq!(talk(&mut h, 2, 9), vec!["a.lua:6: chose 0 and 0"]);
    // errors and endless loops after a wait end only that conversation
    let log = talk(&mut h, 4, 1);
    assert!(log.len() == 2 && log[1].contains("a.lua:7: on purpose"), "{log:?}");
    let log = talk(&mut h, 3, 1);
    assert!(log.len() == 2 && log[1].contains("took too long"), "{log:?}");
    assert_eq!(talk(&mut h, 1, 1), vec!["a.lua:6: chose 1 and 1"]);
    // they leave in the middle: it never goes on
    h.talk(2, 1);
    h.frame(Instant::now());
    h.player_left(2);
    h.frame(Instant::now());
    h.answer(2, 11, 1);
    h.frame(Instant::now());
    assert!(h.take_log().is_empty());
}

#[test]
fn an_exchange_is_all_or_nothing() {
    let mut h = town_host("exchange", r#"
function elder.on_talk(p)
    _G.p = p
    log(p:exchange{ take = { "health drink", 5 }, give = { { "Antidote", 2 }, { 15, 7 }, "Antidote" } })
end
"#);
    names(&mut h);
    h.inventory(2, &[((10, 0), 6)]);
    let go = |h: &mut Host, ticket: u8, result: u8, need: u8| {
        h.talk(2, 1);
        h.frame(Instant::now());
        assert_eq!(to(&h.take_out(), 2), vec![vec![63, ticket, 0, 1, 2, 10, 0, 0, 5, 10, 3, 0, 3, 15, 7, 0, 1]], "{:?}", h.take_log());
        assert!(h.exchange_answer(3, ticket as u16, 0, 0).is_empty(), "someone else's");
        let changes = h.exchange_answer(2, ticket as u16, result, need);
        h.frame(Instant::now());
        (changes, h.take_log())
    };
    assert_eq!(go(&mut h, 1, 2, 1), (vec![], vec!["a.lua:5: false\tbag\t1".to_string()]));
    assert_eq!(go(&mut h, 2, 1, 0), (vec![], vec!["a.lua:5: false\tmissing\t0".to_string()]));
    h.eval("p:item_count('Health Drink')");
    assert_eq!(h.take_log(), vec!["= 6"]);
    let (changes, log) = go(&mut h, 3, 0, 0);
    assert_eq!(changes, vec![((10, 0), -5), ((10, 3), 3), ((15, 7), 1)]);
    assert_eq!(log, vec!["a.lua:5: true\tnil\t0"]);
    assert!(h.exchange_answer(2, 3, 0, 0).is_empty(), "once");
    h.eval("p:item_count('Health Drink'), p:item_count(10, 3), p:item_count(15, 7)");
    assert_eq!(h.take_log(), vec!["= 1\t3\t1"]);
    // an answer after a reload still counts what changed hands
    h.talk(2, 1);
    h.frame(Instant::now());
    h.take_out();
    h.reload();
    assert_eq!(h.exchange_answer(2, 4, 0, 0).len(), 3);
    h.frame(Instant::now());
}

#[test]
fn items_go_by_name() {
    let mut h = town_host("names", "function elder.on_talk(p) _G.p = p end");
    names(&mut h);
    h.inventory(2, &[((10, 0), 6)]);
    h.talk(2, 1);
    h.frame(Instant::now());
    h.eval("p:give_item('antidote', 2)");
    h.eval("elder:open_shop(p, 'item', { 'Antidote', { 'Health Drink' }, { 10, 5 } })");
    assert_eq!(to(&h.take_out(), 2), vec![vec![35, 10, 3, 0, 2], vec![37, 1, 0, 0, 3, 10, 3, 0, 10, 0, 0, 10, 5, 0]]);
    h.eval("p:has_item('Health Drink', 6), p:has_item('Health Drink', 7), p:take_item('Health Drink', 7), server.item('ANTIDOTE')");
    h.eval("server.item_name(10, 0), server.item_name(10, 1), server.item('Twin'), server.item('Nothing')");
    assert_eq!(h.take_log(), vec!["= true\tfalse\tfalse\t10\t3", "= Health Drink\tnil\tnil\tnil"]);
    for (code, why) in [
        ("p:give_item('Nothing')", "give_item: no item is called \"Nothing\""),
        ("p:give_item('Twin')", "2 items are called"),
        ("p:give_item('Antidote', 100)", "1 to 99"),
        ("p:exchange({ give = { 'Nothing', 1 } }, print)", "exchange: no item is called"),
        ("p:exchange({ give = { { 'Antidote', 60 }, { 'Antidote', 60 } } }, print)", "1 to 99"),
        ("p:exchange({}, print)", "nothing to take or give"),
        ("p:set_class(1, { cost = 5 })", "items are"),
    ] {
        h.eval(code);
        let log = h.take_log();
        assert!(log.len() == 1 && log[0].contains(why), "{code}: {log:?}");
    }
    assert!(h.take_out().is_empty());
}

#[test]
fn players_data_is_kept_in_their_files() {
    let d = dir("data", &[("a.lua", "on('join', function(p) p.data.visits = (p.data.visits or 0) + 1 p.data.list = {1, 2.5, 'x\"y', true, {deep = {}}} p.data.bad = print end)")]);
    let data = d.join("data");
    {
        let mut h = Host::start(&d, "own").unwrap();
        h.set_data_dir(&data);
        h.player_joined(2, "Kite");
        h.player_account(2, "00ff");
        h.frame(Instant::now());
        let log = h.take_log();
        assert!(!has(&log, "error"), "{log:?}");
        h.player_left(2);
        h.frame(Instant::now());
        assert!(has(&h.take_log(), "function values: left out"));
    }
    let text = std::fs::read_to_string(data.join("players/account_00ff.json")).unwrap();
    assert!(text.contains("\"visits\":1") && text.contains("[1,2.5,\"x\\\"y\",true,{\"deep\":{}}]") && !text.contains("bad"), "{text}");
    // a new server: the visits go on
    let mut h = Host::start(&d, "own").unwrap();
    h.set_data_dir(&data);
    h.player_joined(5, "Kite");
    h.player_account(5, "00ff");
    h.frame(Instant::now());
    h.save_data();
    let text = std::fs::read_to_string(data.join("players/account_00ff.json")).unwrap();
    assert!(text.contains("\"visits\":2"), "{text}");
    // without an account: their name, its other characters escaped
    h.player_joined(6, "Odd/Name ..");
    h.frame(Instant::now());
    h.save_data();
    assert!(data.join("players/name_Odd%2FName%20%2E%2E.json").exists());
}

fn round_trip(h: &mut Host, text: &str) -> String {
    let s = &mut *h.inner;
    unsafe {
        s.push_api(c"encode");
        s.push_api(c"decode");
        push_str(s.l, text);
        assert!(s.call(1, 1, "decode"), "{:?}", s.log);
        assert!(s.call(1, 2, "encode"));
        let out = to_string(s.l, -2).unwrap();
        lua_settop(s.l, -3);
        out
    }
}

#[test]
fn the_json_codec_round_trips() {
    let mut h = host("json", &[]);
    for v in [r#"{"a":[1,2,{"b":"é\n\"\\\u0001"}]}"#, r#"[-1.5,1e+20,0.25,true,false,{},"x"]"#, r#"{"deep":{"er":[[{}]]}}"#] {
        assert_eq!(round_trip(&mut h, v), v);
    }
    assert_eq!(round_trip(&mut h, r#" { "s" : "\u00e9\ud83d\ude00" } "#), "{\"s\":\"é😀\"}");
    assert_eq!(round_trip(&mut h, "[1.0]"), "[1]", "(JSON numbers: 1.0 reads as an integer)");
    assert_eq!(round_trip(&mut h, "[[]]"), "[{}]", "(an empty table is an object, as the engine's)");
    let s = &mut *h.inner;
    unsafe {
        for bad in ["{", "[1,]", "{\"a\" 1}", "tru", "[1] 2", "\"\\x\""] {
            s.push_api(c"decode");
            push_str(s.l, bad);
            assert!(!s.call(1, 1, "decode"), "{bad}");
        }
    }
}

#[test]
fn places_spawns_and_kills() {
    let mut h = host("places", &[("a.lua", r#"
on("place", function(p)
    log(("place %d: %s %d, kinds %s"):format(p.id, p.kind, p.zone, table.concat(server.enemy_kinds(p), ",")))
    made = spawn_enemy{ place = p, kind = 9, pos = {10, 20, 0} }
end)
on("enter", function(who, p) log("enter " .. who.name .. " " .. p.kind .. " id " .. tostring(p.id)) end)
on("kill", function(kind, who, pos, p) log(("kill %d by %s at %.0f in %d"):format(kind, who and who.name or "nobody", pos[1], p.id)) end)
"#)]);
    h.take_log();
    let view = |kinds: Vec<i32>| PlaceView { id: 7, place: [1, -1, 42, -1, -1], server: 0, kinds };
    h.sync_places(vec![view(vec![])]);
    h.frame(Instant::now());
    assert!(h.take_log().is_empty(), "no on(\"place\") before its kinds are known");
    h.sync_places(vec![view(vec![5, 9])]);
    h.player_joined(2, "Kite");
    h.player_at(2, [1, -1, 42, -1, -1], 0, [0.0, 0.0, 0.0]);
    h.player_field(2, Some(7));
    h.frame(Instant::now());
    let log = h.take_log();
    assert!(has(&log, "place 7: field 42, kinds 5,9") && has(&log, "enter Kite field id 7"), "{log:?}");
    assert_eq!(h.take_out(), vec![Out::Spawn { place: 7, kind: 9, pos: [10.0, 20.0, 0.0] }]);
    h.frame(Instant::now());
    assert!(h.take_log().is_empty(), "on(\"place\") once");
    for (code, why) in [
        ("spawn_enemy{ place = server.places()[1], kind = 6, pos = {0, 0, 0} }", "isn't loaded"),
        ("spawn_enemy{ place = 8, kind = 5, pos = {0, 0, 0} }", "a place this server runs"),
        ("spawn_enemy{ place = 7, kind = 'x', pos = {0, 0, 0} }", "kind is"),
    ] {
        h.eval(code);
        let log = h.take_log();
        assert!(log.len() == 1 && log[0].contains(why), "{code}: {log:?}");
    }
    h.eval("local n = 0 for i = 1, 70 do if spawn_enemy{ place = 7, kind = 5, pos = {0, 0, 0} } then n = n + 1 end end return n");
    assert_eq!(h.take_log(), vec!["= 63".to_string()], "64 a place, with the first");
    h.kill(7, 9, Some(2), [10.0, 20.0, 0.0]);
    h.kill(7, 5, None, [3.0, 0.0, 0.0]);
    h.frame(Instant::now());
    assert_eq!(h.take_log(), vec!["a.lua:7: kill 9 by Kite at 10 in 7".to_string(), "a.lua:7: kill 5 by nobody at 3 in 7".to_string()]);
    h.sync_places(vec![]);
    h.eval("#server.places()");
    assert_eq!(h.take_log(), vec!["= 0".to_string()]);
}

#[test]
fn scripts_read_a_players_story_and_never_change_it() {
    use imoq_data::story::{Story, SLOT_SIZE};
    let mut st = Story::from_file(&vec![0u8; SLOT_SIZE]).unwrap();
    st.set_event_word(12, 1 << 62 | 0b100);
    st.set_event_word(30, 1 << 62);
    st.set_event_status(3, -2);
    st.count_clear();
    st.go_on();
    let before = st.clone();
    let mut h = host("story", &[("a.lua", "on('join', function(p) who = p end)")]);
    h.player_joined(2, "Kite");
    h.frame(Instant::now());
    h.take_log();
    h.with_stories(&[(2, &st)], |h| {
        h.eval("local s = who:story() return s.volume, s.clears, table.concat(s.completed, ',')");
        h.eval("who:event_done(12), who:event_done(13), who:event_bit(12, 2), who:event_bit(12, 0), who:event_status(3), who:keyword_known(1), who:key_item(0)");
        h.eval("local s = who:story() s.volume = 4 s.completed[1] = 99 return who:story().volume");
        h.eval("who:event_done('x')");
    });
    let log = h.take_log();
    assert_eq!(log[..3], ["= 2\t1\t12,30,100".to_string(), "= true\tfalse\ttrue\tfalse\t-2\tfalse\t0".to_string(), "= 2".to_string()], "{log:?}");
    assert!(log[3].contains("a number"), "{log:?}");
    assert_eq!(st, before, "read only");
    // outside a lent call (and for a player the server has no story of): nil
    h.eval("who:story(), who:event_done(12)");
    assert_eq!(h.take_log(), vec!["= nil\tnil".to_string()]);
}

#[test]
fn a_server_bug_in_a_call_ends_only_that_call() {
    // (gap 5) a panic in Rust under a script's call: an error in that call, logged, and the state
    // goes on (it can't unwind into Lua's C: that would abort the server)
    let mut h = town_host("panic", "on('talk', function(p) _G.p = p end)");
    h.set_item_check(|_, _| panic!("item check bug"));
    h.talk(2, 1);
    h.frame(Instant::now());
    h.take_log();
    h.eval("p:give_item(10, 7)");
    let log = h.take_log();
    assert!(has(&log, "a call into the server failed (a server bug): item check bug"), "{log:?}");
    assert!(has(&log, "the server failed in this call"), "{log:?}");
    h.set_item_check(|c, id| c == 10 && id < 24);
    h.eval("p:give_item(10, 7), 1 + 2");
    assert_eq!(h.take_log(), vec!["= nil\t3".to_string()]);
    // a script's own errors still raise from the callbacks
    h.eval("select(2, pcall(every, 'x'))");
    assert_eq!(h.take_log(), vec!["= every(seconds, fn)".to_string()]);
}

#[test]
fn npcs_wear_the_servers_looks() {
    // (gap 7) looks/NAME.look (imoq --npc-look's output: the body, then the recipe)
    let d = dir("looks", &[]);
    std::fs::create_dir_all(d.join("looks")).unwrap();
    std::fs::write(d.join("looks/redcoat.look"), [2u8, 1, 2, 3]).unwrap();
    std::fs::write(d.join("looks/odd.look"), [40u8, 1]).unwrap();
    std::fs::write(d.join("looks/raw.ccs"), [0u8; 8]).unwrap();
    std::fs::write(
        d.join("a.lua"),
        "a = spawn_npc{ body = 'cbu4body', name = 'Redcoat', town = 1, pos = {0, 0, 0}, look = 'redcoat' }\n\
         b = spawn_npc{ body = 2, name = 'Second', town = 1, pos = {9, 0, 0}, look = 'redcoat' }\n\
         c = spawn_npc{ body = 2, name = 'Plain', town = 1, pos = {1, 0, 0} }",
    )
    .unwrap();
    let mut h = Host::start(&d, "own").unwrap();
    let log = h.take_log();
    assert!(has(&log, "NPC look redcoat: body 2"), "{log:?}");
    assert_eq!(h.take_looks(), Some(vec![(0, vec![2, 1, 2, 3])]), "one look, offered once");
    assert_eq!(h.take_looks(), None);
    // kNpc's byte 7: the look's number + 1, 0 for none
    let looks: Vec<u8> = h.greeting().iter().map(|m| m[7]).collect();
    assert_eq!(looks, vec![1, 1, 0]);
    for (code, why) in [
        ("spawn_npc{ body = 5, pos = {0, 0, 0}, look = 'redcoat' }", "is for body 2, not 5"),
        ("spawn_npc{ body = 4, pos = {0, 0, 0}, look = 'nothere' }", "no look nothere"),
        ("spawn_npc{ body = 4, pos = {0, 0, 0}, look = '../x' }", "letters, digits"),
        ("spawn_npc{ body = 4, pos = {0, 0, 0}, look = 'odd' }", "isn't a look"),
        ("spawn_npc{ body = 4, pos = {0, 0, 0}, look = 'raw' }", "imoq --npc-look looks/raw.ccs looks/raw.look"),
    ] {
        h.eval(&format!("select(2, pcall(function() return {code} end))"));
        let log = h.take_log();
        assert!(has(&log, why), "{code}: {log:?}");
    }
    // a reload takes them back (offered again: none until the scripts spawn them again)
    std::fs::write(d.join("a.lua"), "").unwrap();
    h.reload();
    assert_eq!(h.take_looks(), Some(vec![]));
}

#[test]
fn a_player_is_heard_of_by_their_characters_name() {
    let mut h = host("names", &[("a.lua", r#"
on("join", function(p) who = p; p.data.seen = 1; log("join " .. p.name) end)
on("enter", function(p, place) log("enter " .. p.name .. " " .. place.kind .. " " .. tostring(p == who)) end)
on("leave", function(p) log("leave " .. p.name) end)
"#)]);
    h.take_log();
    h.player_coming(2);
    h.player_at(2, [0, 0, -1, -1, -1], 0, [0.0; 3]);
    h.frame(Instant::now());
    assert!(h.take_log().is_empty(), "nothing before their character's name is known");
    h.player_named(2, "Kite");
    h.player_named(2, "Kite");
    h.player_at(2, [0, 0, -1, -1, -1], 0, [0.0; 3]);
    h.frame(Instant::now());
    assert_eq!(h.take_log(), vec!["a.lua:2: join Kite", "a.lua:3: enter Kite town true"]);
    // renamed: the same player, no second join
    h.player_named(2, "Rena");
    h.player_at(2, [0, 1, -1, -1, -1], 0, [0.0; 3]);
    h.frame(Instant::now());
    assert_eq!(h.take_log(), vec!["a.lua:3: enter Rena town true"]);
    h.player_left(2);
    h.player_coming(3);
    h.player_left(3); // (never named: no leave either)
    h.frame(Instant::now());
    assert_eq!(h.take_log(), vec!["a.lua:4: leave Rena"]);
}
