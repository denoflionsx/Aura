// imoq.ini, the game's options (port/main.cpp: each key is a command-line option without its
// dashes), kept as its lines so comments and other options survive the launcher's edits.

use std::fs;
use std::path::{Path, PathBuf};

pub struct Ini {
    path: PathBuf,
    lines: Vec<String>,
}

impl Ini {
    pub fn load(path: &Path) -> Ini {
        let text = fs::read_to_string(path).unwrap_or_default();
        Ini { path: path.to_path_buf(), lines: text.lines().map(str::to_owned).collect() }
    }

    // The line holding key (not commented out), and where its value starts.
    fn find(&self, key: &str) -> Option<usize> {
        self.lines.iter().position(|l| {
            let t = l.trim_start();
            !t.starts_with('#') && !t.starts_with(';') && t.split('=').next().map(str::trim) == Some(key) && t.contains('=')
        })
    }

    pub fn get(&self, key: &str) -> Option<String> {
        let line = &self.lines[self.find(key)?];
        let v = line.splitn(2, '=').nth(1)?;
        let v = v.split(';').next().unwrap_or("").split(" #").next().unwrap_or("");
        Some(v.trim().to_owned())
    }

    pub fn get_or(&self, key: &str, default: &str) -> String {
        self.get(key).filter(|v| !v.is_empty()).unwrap_or_else(|| default.to_owned())
    }

    pub fn flag(&self, key: &str) -> bool {
        matches!(self.get(key).as_deref(), Some("true") | Some("1") | Some("yes") | Some("on"))
    }

    /// Sets key (None: removes it, so the game's default applies).
    pub fn set(&mut self, key: &str, value: Option<&str>) {
        match (self.find(key), value) {
            (Some(i), Some(v)) => self.lines[i] = format!("{key} = {v}"),
            (Some(i), None) => {
                self.lines.remove(i);
            }
            (None, Some(v)) => self.lines.push(format!("{key} = {v}")),
            (None, None) => {}
        }
    }

    pub fn set_flag(&mut self, key: &str, on: bool) {
        self.set(key, if on { Some("true") } else { None });
    }

    pub fn save(&self) -> std::io::Result<()> {
        let mut text = self.lines.join("\n");
        text.push('\n');
        fs::write(&self.path, text)
    }

    pub fn path(&self) -> &Path {
        &self.path
    }
}
