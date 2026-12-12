//! Prints an event's script as the server reads it: each step's contexts, conditions and actions
//! with their fields' names (evmng.cpp's).
//!   cargo run -p imoq_data --example event -- <an unpacked base> GROUP [STEP]
use imoq_data::events::{Command, Events};

fn show(what: &str, c: &Command) {
    let mut at = 0;
    let mut fields = Vec::new();
    for &(n, count) in c.layout().fields {
        let v = c.args.get(at..at + count as usize).unwrap_or(&[]);
        fields.push(format!("{n}={}", if v.len() == 1 { v[0].to_string() } else { format!("{v:?}") }));
        at += count as usize;
    }
    println!("    {what} tag {:#x} ({}): {}", c.tag, c.layout().name, fields.join(" "));
}

fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    let (Some(base), Some(group)) = (a.first(), a.get(1).and_then(|g| g.parse::<usize>().ok())) else {
        eprintln!("usage: event <unpacked base> GROUP [STEP]");
        std::process::exit(2);
    };
    let only = a.get(2).and_then(|s| s.parse::<usize>().ok());
    let (events, _) = Events::load(&[base.into()]).expect("the event scripts");
    let Some(s) = events.scripts.get(&group) else {
        eprintln!("no event {group}");
        std::process::exit(1);
    };
    println!("event {group} ({}), {}", s.label, s.table);
    for c in &s.header {
        show("header", c);
    }
    for (i, st) in s.steps.iter().enumerate().filter(|(i, _)| only.is_none_or(|o| o == *i)) {
        println!("  step {i}");
        for c in &st.contexts {
            show("context", c);
        }
        for c in &st.conditions {
            show("if", c);
        }
        for c in &st.actions {
            show("do", c);
        }
    }
}
