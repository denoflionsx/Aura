//! Editing a table: records as a list beside a form, lists as rows, anything else as a form.
//! Every field shows its name in words, what it means on hover, and whether the mod changed it
//! (an accent and a button to put the original back).

use crate::catalog;
use crate::json::{Key, Value};
use egui::{Color32, RichText, Ui};

pub const CHANGED: Color32 = Color32::from_rgb(0xe0, 0xb0, 0x50);

/// What a table's editor keeps between frames.
#[derive(Default)]
pub struct TableState {
    pub row: usize,
    pub filter: String,
}

/// A record's name for the list: its name, title or word, else its number.
pub fn record_label(v: &Value, i: usize) -> String {
    let named = |v: &Value| -> Option<String> {
        for k in ["name", "title", "word", "from", "transname"] {
            if let Some(s) = v.get(k).and_then(Value::as_str) {
                if !s.is_empty() {
                    return Some(s.to_owned());
                }
            }
        }
        None
    };
    let found = named(v)
        .or_else(|| v.get("base").and_then(named))
        .or_else(|| v.get("param").and_then(|p| p.get("base")).and_then(named))
        .or_else(|| v.get("lines").and_then(text_lines).and_then(|l| l.into_iter().find(|s| !s.trim().is_empty())));
    match found {
        Some(n) => format!("{i}. {n}"),
        None => format!("{i}."),
    }
}

/// Text as the tables hold it: a string, a list of lines, `{lines, pad}`, or nothing.
pub fn text_lines(v: &Value) -> Option<Vec<String>> {
    match v {
        Value::Str(s) => Some(vec![s.clone()]),
        Value::Arr(a) if !a.is_empty() && a.iter().all(|x| matches!(x, Value::Str(_))) => {
            Some(a.iter().map(|x| x.as_str().unwrap().to_owned()).collect())
        }
        Value::Obj(_) if v.get("lines").is_some() && v.get("pad").is_some() => text_lines(v.get("lines").unwrap()),
        _ => None,
    }
}

/// Puts lines back in the value's own shape (a string stays one while it's one line).
fn set_text_lines(v: &mut Value, lines: Vec<String>) {
    let arr = Value::Arr(lines.iter().cloned().map(Value::Str).collect());
    match v {
        Value::Obj(_) => {
            if let Some(l) = v.get_mut("lines") {
                *l = arr;
            }
        }
        Value::Str(_) | Value::Null if lines.len() == 1 => *v = Value::Str(lines.into_iter().next().unwrap()),
        _ => *v = arr,
    }
}

fn is_text(v: &Value) -> bool {
    text_lines(v).is_some()
}

/// An array of records (objects, perhaps with empty slots).
fn is_records(v: &Value) -> bool {
    matches!(v, Value::Arr(a) if a.iter().any(|x| matches!(x, Value::Obj(_))) && a.iter().all(|x| matches!(x, Value::Obj(_) | Value::Null)))
}

/// A table's editor. Returns true when something changed.
pub fn table(ui: &mut Ui, cur: &mut Value, base: &Value, st: &mut TableState) -> bool {
    if is_records(cur) {
        return records(ui, cur, base, st);
    }
    let mut changed = false;
    egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
        changed = value_form(ui, None, cur, Some(base), 0);
    });
    changed
}

fn records(ui: &mut Ui, cur: &mut Value, base: &Value, st: &mut TableState) -> bool {
    let Value::Arr(rows) = cur else { return false };
    let base_rows = base.as_arr();
    st.row = st.row.min(rows.len().saturating_sub(1));
    let mut changed = false;
    ui.horizontal_top(|ui| {
        // The list of records, searchable.
        ui.vertical(|ui| {
            ui.set_width(230.0);
            let l = ui.label("Search");
            ui.add(egui::TextEdit::singleline(&mut st.filter).hint_text("A name").desired_width(220.0)).labelled_by(l.id);
            let f = st.filter.to_lowercase();
            egui::ScrollArea::vertical().id_salt("rows").auto_shrink(false).show(ui, |ui| {
                for (i, r) in rows.iter().enumerate() {
                    let label = record_label(r, i);
                    if !f.is_empty() && !label.to_lowercase().contains(&f) {
                        continue;
                    }
                    let modified = base_rows.and_then(|b| b.get(i)).is_some_and(|b| b != r);
                    let text = if modified { RichText::new(format!("{label}  *")).color(CHANGED) } else { RichText::new(label) };
                    if ui.selectable_label(st.row == i, text).clicked() {
                        st.row = i;
                    }
                }
            });
        });
        ui.separator();
        // The selected record's form.
        ui.vertical(|ui| {
            let i = st.row;
            let base_row = base_rows.and_then(|b| b.get(i));
            if let Some(row) = rows.get_mut(i) {
                ui.heading(record_label(row, i));
                if let Some(b) = base_row {
                    if row != b && ui.button("Put this one back as it was").clicked() {
                        *row = b.clone();
                        changed = true;
                    }
                }
                egui::ScrollArea::vertical().id_salt("form").auto_shrink(false).show(ui, |ui| {
                    if matches!(row, Value::Null) {
                        ui.label(RichText::new("An empty slot.").italics());
                    } else {
                        changed |= value_form(ui, None, row, base_row, 0);
                    }
                });
            }
        });
    });
    changed
}

/// A value's form: objects as labelled fields (nested ones in sections), lists as rows.
fn value_form(ui: &mut Ui, key: Option<&str>, v: &mut Value, base: Option<&Value>, depth: usize) -> bool {
    let mut changed = false;
    match v {
        Value::Obj(m) if !is_text(&Value::Obj(m.clone())) => {
            egui::Grid::new(ui.next_auto_id()).num_columns(3).spacing([12.0, 6.0]).striped(true).show(ui, |ui| {
                for (k, x) in m.iter_mut() {
                    let b = base.and_then(|b| b.get(k));
                    if x.is_container() && !is_text(x) && !is_scalar_list(x) {
                        continue; // (sections after the grid)
                    }
                    changed |= field_row(ui, k, x, b);
                    ui.end_row();
                }
            });
            for (k, x) in m.iter_mut() {
                if !(x.is_container() && !is_text(x) && !is_scalar_list(x)) {
                    continue;
                }
                let b = base.and_then(|b| b.get(k));
                let (label, _) = catalog::field(k);
                let modified = b.is_some_and(|b| b != x);
                let title = if modified { RichText::new(format!("{label}  *")).color(CHANGED) } else { RichText::new(label).strong() };
                egui::CollapsingHeader::new(title).id_salt(k.as_str()).default_open(depth < 1).show(ui, |ui| {
                    changed |= value_form(ui, Some(k), x, b, depth + 1);
                });
            }
        }
        Value::Arr(a) => {
            for (i, x) in a.iter_mut().enumerate() {
                let b = base.and_then(|b| b.as_arr()).and_then(|b| b.get(i));
                ui.push_id(i, |ui| {
                    if x.is_container() && !is_text(x) && !is_scalar_list(x) {
                        let label = format!("{} {}", key.map(|k| catalog::field(k).0).unwrap_or_default(), i + 1);
                        egui::CollapsingHeader::new(label.trim()).default_open(a_len_small(i)).show(ui, |ui| {
                            changed |= value_form(ui, None, x, b, depth + 1);
                        });
                    } else {
                        ui.horizontal(|ui| {
                            let n = ui.label(RichText::new(format!("{} {}", key.map(|k| catalog::field(k).0).unwrap_or_default(), i + 1).trim().to_owned()).weak());
                            changed |= widget(ui, x, b, None, n.id);
                        });
                    }
                });
            }
        }
        _ => {
            let n = ui.label(RichText::new(key.map(|k| catalog::field(k).0).unwrap_or_else(|| "Value".into())).weak());
            changed |= widget(ui, v, base, key, n.id);
        }
    }
    changed
}

fn a_len_small(i: usize) -> bool {
    i < 3
}

fn is_scalar_list(v: &Value) -> bool {
    matches!(v, Value::Arr(a) if !a.is_empty() && a.len() <= 8 && a.iter().all(|x| matches!(x, Value::Int(_) | Value::Float(_))))
}

/// A row of a form: the label (the game's name on hover), the widget, and a revert button.
fn field_row(ui: &mut Ui, k: &str, x: &mut Value, base: Option<&Value>) -> bool {
    let (label, help) = catalog::field(k);
    let modified = base.is_some_and(|b| b != x);
    let text = if modified { RichText::new(&label).color(CHANGED).strong() } else { RichText::new(&label) };
    let r = ui.label(text);
    let label_id = r.id;
    let tip = match help {
        Some(h) => format!("{h}\n\nIn the game's data: {k}"),
        None => format!("In the game's data: {k}"),
    };
    r.on_hover_text(tip);
    let mut changed = false;
    if let Some(why) = catalog::read_only(k) {
        ui.label(RichText::new(display(x)).weak()).on_hover_text(why);
    } else if is_scalar_list(x) {
        ui.horizontal(|ui| {
            if let Value::Arr(a) = x {
                for (i, y) in a.iter_mut().enumerate() {
                    ui.push_id(i, |ui| changed |= widget(ui, y, None, None, label_id));
                }
            }
        });
    } else {
        changed |= widget(ui, x, None, Some(k), label_id);
    }
    match (modified, base) {
        (true, Some(b)) => {
            if ui.small_button("↺").on_hover_text(format!("Put back the original: {}", display(b))).clicked() {
                *x = b.clone();
                changed = true;
            }
        }
        _ => {
            ui.label("");
        }
    }
    changed
}

fn display(v: &Value) -> String {
    match v {
        Value::Null => "(none)".into(),
        Value::Str(s) => s.clone(),
        _ => crate::json::dump(v),
    }
}

/// The widget for one value.
fn widget(ui: &mut Ui, v: &mut Value, base: Option<&Value>, key: Option<&str>, label: egui::Id) -> bool {
    let modified = base.is_some_and(|b| b != v);
    let mut changed = false;
    if let Some(lines) = text_lines(v) {
        let mut t = lines.join("\n");
        let rows = lines.len().max(1);
        let multi = rows > 1 || t.len() > 40;
        let r = if multi {
            let h = rows.max(2) as f32 * 18.0 + 8.0;
            ui.add_sized([440.0, h], egui::TextEdit::multiline(&mut t).font(egui::TextStyle::Monospace))
        } else {
            ui.add_sized([320.0, 20.0], egui::TextEdit::singleline(&mut t))
        }
        .labelled_by(label);
        if r.changed() {
            set_text_lines(v, t.split('\n').map(str::to_owned).collect());
            changed = true;
        }
        if modified {
            r.on_hover_text(format!("Changed. The original: {}", display(base.unwrap())));
        }
        return changed;
    }
    match v {
        Value::Int(i) => {
            changed = ui.add(egui::DragValue::new(i).speed(1.0)).labelled_by(label).changed();
        }
        Value::Float(f) => {
            changed = ui.add(egui::DragValue::new(f).speed(1.0).max_decimals(3)).labelled_by(label).changed();
        }
        Value::Bool(b) => {
            changed = ui.checkbox(b, "").labelled_by(label).changed();
        }
        Value::Null => {
            ui.label(RichText::new("(none)").weak());
            if key.is_some() && ui.small_button("Add text").clicked() {
                *v = Value::Str(String::new());
                changed = true;
            }
        }
        Value::Str(s) => {
            changed = ui.add_sized([320.0, 20.0], egui::TextEdit::singleline(s)).labelled_by(label).changed();
        }
        _ => {
            ui.label(RichText::new(display(v)).weak());
        }
    }
    changed
}

/// A path's keys, for tests and the status line.
#[allow(dead_code)]
pub fn path_text(path: &[Key]) -> String {
    path.iter()
        .map(|k| match k {
            Key::Name(n) => n.clone(),
            Key::Index(i) => i.to_string(),
        })
        .collect::<Vec<_>>()
        .join(".")
}
