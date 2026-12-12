//! Which condition tags the scripts use, with their arguments' spread (milestone 7c).
use imoq_data::events::Events;
use std::collections::BTreeMap;
fn main() {
    let base = std::env::args().nth(1).expect("base");
    let (ev, _) = Events::load(&[base.into()]).unwrap();
    let mut tags: BTreeMap<i16, (usize, std::collections::BTreeSet<Vec<i16>>)> = BTreeMap::new();
    for s in ev.scripts.values() {
        let all = s.header.iter().chain(s.steps.iter().flat_map(|st| st.contexts.iter().chain(&st.conditions)));
        for c in all.filter(|c| c.kind == imoq_data::events::Kind::Condition) {
            let e = tags.entry(c.tag).or_default();
            e.0 += 1;
            if matches!(c.tag, 33 | 34 | 13 | 28 | 29 | 36 | 15 | 35 | 16 | 3 | 4 | 5) {
                e.1.insert(c.args.clone());
            }
        }
    }
    for (t, (n, a)) in tags {
        let shown: Vec<_> = a.iter().take(12).collect();
        println!("{t:3}: {n:5}  {}{shown:?}", if a.len() > 12 { format!("({} kinds) ", a.len()) } else { String::new() });
    }
}
