//! JSON as the game's unpacked tree writes it (port/assets/json.cpp): objects keep their keys'
//! order, whole numbers and floats stay apart (`200.0` is written back as `200.0`), floats print
//! as Python's repr, and the layout is jsonfmt's: a container stays on one line when it fits in
//! 120 characters from its depth (or sits at the inline level), else one member per line,
//! indented a space a level. A file read and written unchanged comes out byte for byte the same.

use std::fmt::Write as _;

#[derive(Clone, Debug, PartialEq)]
pub enum Value {
    Null,
    Bool(bool),
    Int(i64),
    Float(f64),
    Str(String),
    Arr(Vec<Value>),
    Obj(Vec<(String, Value)>),
}

impl Value {
    pub fn get(&self, key: &str) -> Option<&Value> {
        match self {
            Value::Obj(m) => m.iter().find(|(k, _)| k == key).map(|(_, v)| v),
            _ => None,
        }
    }

    pub fn get_mut(&mut self, key: &str) -> Option<&mut Value> {
        match self {
            Value::Obj(m) => m.iter_mut().find(|(k, _)| k == key).map(|(_, v)| v),
            _ => None,
        }
    }

    pub fn as_str(&self) -> Option<&str> {
        match self {
            Value::Str(s) => Some(s),
            _ => None,
        }
    }

    pub fn as_i64(&self) -> Option<i64> {
        match self {
            Value::Int(i) => Some(*i),
            _ => None,
        }
    }

    pub fn as_arr(&self) -> Option<&Vec<Value>> {
        match self {
            Value::Arr(a) => Some(a),
            _ => None,
        }
    }

    pub fn is_container(&self) -> bool {
        matches!(self, Value::Arr(_) | Value::Obj(_))
    }

    /// Follows a path of keys and indexes.
    pub fn at(&self, path: &[Key]) -> Option<&Value> {
        let mut v = self;
        for k in path {
            v = match (k, v) {
                (Key::Name(n), Value::Obj(_)) => v.get(n)?,
                (Key::Index(i), Value::Arr(a)) => a.get(*i)?,
                _ => return None,
            };
        }
        Some(v)
    }

    pub fn at_mut(&mut self, path: &[Key]) -> Option<&mut Value> {
        let mut v = self;
        for k in path {
            v = match k {
                Key::Name(n) => v.get_mut(n)?,
                Key::Index(i) => match v {
                    Value::Arr(a) => a.get_mut(*i)?,
                    _ => return None,
                },
            };
        }
        Some(v)
    }
}

/// A step into a value: an object's key or an array's index.
#[derive(Clone, Debug, PartialEq, Eq, Hash)]
pub enum Key {
    Name(String),
    Index(usize),
}

// ---------------------------------------------------------------- reading

pub fn parse(text: &str) -> Result<Value, String> {
    let mut p = Parser { t: text.as_bytes(), p: 0, depth: 0 };
    p.ws();
    let v = p.value()?;
    p.ws();
    if p.p != p.t.len() {
        return Err(p.err("text after the value"));
    }
    Ok(v)
}

struct Parser<'a> {
    t: &'a [u8],
    p: usize,
    depth: u32,
}

impl Parser<'_> {
    fn err(&self, what: &str) -> String {
        format!("JSON: {what} at byte {}", self.p)
    }

    fn ws(&mut self) {
        while self.p < self.t.len() && matches!(self.t[self.p], b' ' | b'\n' | b'\r' | b'\t') {
            self.p += 1;
        }
    }

    fn eat(&mut self, word: &str) -> bool {
        if self.t[self.p..].starts_with(word.as_bytes()) {
            self.p += word.len();
            true
        } else {
            false
        }
    }

    fn value(&mut self) -> Result<Value, String> {
        if self.p >= self.t.len() {
            return Err(self.err("the end too soon"));
        }
        match self.t[self.p] {
            b'{' => {
                self.enter()?;
                self.p += 1;
                let mut m = Vec::new();
                self.ws();
                if self.eat("}") {
                    self.depth -= 1;
                    return Ok(Value::Obj(m));
                }
                loop {
                    self.ws();
                    if self.t.get(self.p) != Some(&b'"') {
                        return Err(self.err("a key"));
                    }
                    let k = self.string()?;
                    self.ws();
                    if !self.eat(":") {
                        return Err(self.err("':'"));
                    }
                    self.ws();
                    let v = self.value()?;
                    m.push((k, v));
                    self.ws();
                    if self.eat(",") {
                        continue;
                    }
                    if self.eat("}") {
                        break;
                    }
                    return Err(self.err("',' or '}'"));
                }
                self.depth -= 1;
                Ok(Value::Obj(m))
            }
            b'[' => {
                self.enter()?;
                self.p += 1;
                let mut a = Vec::new();
                self.ws();
                if self.eat("]") {
                    self.depth -= 1;
                    return Ok(Value::Arr(a));
                }
                loop {
                    self.ws();
                    a.push(self.value()?);
                    self.ws();
                    if self.eat(",") {
                        continue;
                    }
                    if self.eat("]") {
                        break;
                    }
                    return Err(self.err("',' or ']'"));
                }
                self.depth -= 1;
                Ok(Value::Arr(a))
            }
            b'"' => Ok(Value::Str(self.string()?)),
            _ => {
                for (word, v) in [("true", Value::Bool(true)), ("false", Value::Bool(false)), ("null", Value::Null), ("NaN", Value::Float(f64::NAN)), ("Infinity", Value::Float(f64::INFINITY))] {
                    if self.eat(word) {
                        return Ok(v);
                    }
                }
                self.number()
            }
        }
    }

    fn enter(&mut self) -> Result<(), String> {
        self.depth += 1;
        if self.depth > 200 {
            return Err(self.err("nested too deep"));
        }
        Ok(())
    }

    fn number(&mut self) -> Result<Value, String> {
        let start = self.p;
        if self.eat("-Infinity") {
            return Ok(Value::Float(f64::NEG_INFINITY));
        }
        let mut float = false;
        while self.p < self.t.len() {
            match self.t[self.p] {
                b'0'..=b'9' | b'-' | b'+' => {}
                b'.' | b'e' | b'E' => float = true,
                _ => break,
            }
            self.p += 1;
        }
        let s = std::str::from_utf8(&self.t[start..self.p]).map_err(|_| self.err("a number"))?;
        if s.is_empty() {
            return Err(self.err("a value"));
        }
        if float {
            s.parse::<f64>().map(Value::Float).map_err(|_| self.err("a number"))
        } else {
            s.parse::<i64>().map(Value::Int).map_err(|_| self.err("a whole number"))
        }
    }

    fn string(&mut self) -> Result<String, String> {
        self.p += 1;
        let mut out = String::new();
        loop {
            let Some(&c) = self.t.get(self.p) else {
                return Err(self.err("an unterminated string"));
            };
            self.p += 1;
            match c {
                b'"' => return Ok(out),
                b'\\' => {
                    let Some(&e) = self.t.get(self.p) else {
                        return Err(self.err("an escape"));
                    };
                    self.p += 1;
                    match e {
                        b'"' => out.push('"'),
                        b'\\' => out.push('\\'),
                        b'/' => out.push('/'),
                        b'b' => out.push('\u{8}'),
                        b'f' => out.push('\u{c}'),
                        b'n' => out.push('\n'),
                        b'r' => out.push('\r'),
                        b't' => out.push('\t'),
                        b'u' => {
                            let mut cp = self.hex4()?;
                            if (0xD800..0xDC00).contains(&cp) && self.eat("\\u") {
                                let lo = self.hex4()?;
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            }
                            out.push(char::from_u32(cp).unwrap_or('\u{FFFD}'));
                        }
                        _ => return Err(self.err("an escape")),
                    }
                }
                _ => {
                    // UTF-8 as it is: copy the whole character.
                    let start = self.p - 1;
                    let n = if c < 0x80 { 1 } else if c < 0xE0 { 2 } else if c < 0xF0 { 3 } else { 4 };
                    let end = (start + n).min(self.t.len());
                    out.push_str(std::str::from_utf8(&self.t[start..end]).map_err(|_| self.err("UTF-8"))?);
                    self.p = end;
                }
            }
        }
    }

    fn hex4(&mut self) -> Result<u32, String> {
        let s = self.t.get(self.p..self.p + 4).ok_or_else(|| self.err("\\u"))?;
        self.p += 4;
        u32::from_str_radix(std::str::from_utf8(s).unwrap_or(""), 16).map_err(|_| self.err("\\u"))
    }
}

// ---------------------------------------------------------------- writing

/// Python's float repr: the shortest digits that read back the same, positional for decimal
/// exponents -4 <= e < 16, else `d.ddde+XX`.
pub fn float_repr(v: f64) -> String {
    if v.is_nan() {
        return "NaN".into();
    }
    if v.is_infinite() {
        return if v < 0.0 { "-Infinity".into() } else { "Infinity".into() };
    }
    if v == 0.0 {
        return if v.is_sign_negative() { "-0.0".into() } else { "0.0".into() };
    }
    let sci = format!("{:e}", v.abs()); // shortest round-trip digits: d.ddde<exp>
    let (mant, exp) = sci.split_once('e').unwrap();
    let exp: i32 = exp.parse().unwrap();
    let digits: String = mant.chars().filter(|c| *c != '.').collect();
    let out = if (-4..16).contains(&exp) {
        if exp < 0 {
            format!("0.{}{}", "0".repeat((-exp - 1) as usize), digits)
        } else if digits.len() as i32 <= exp + 1 {
            format!("{}{}.0", digits, "0".repeat((exp + 1 - digits.len() as i32) as usize))
        } else {
            format!("{}.{}", &digits[..(exp + 1) as usize], &digits[(exp + 1) as usize..])
        }
    } else {
        let mut o = digits[..1].to_string();
        if digits.len() > 1 {
            o.push('.');
            o.push_str(&digits[1..]);
        }
        let _ = write!(o, "e{}{:02}", if exp < 0 { '-' } else { '+' }, exp.abs());
        o
    };
    if v < 0.0 {
        format!("-{out}")
    } else {
        out
    }
}

fn put_string(o: &mut String, s: &str) {
    o.push('"');
    for c in s.chars() {
        match c {
            '"' => o.push_str("\\\""),
            '\\' => o.push_str("\\\\"),
            '\n' => o.push_str("\\n"),
            '\r' => o.push_str("\\r"),
            '\t' => o.push_str("\\t"),
            '\u{8}' => o.push_str("\\b"),
            '\u{c}' => o.push_str("\\f"),
            c if (c as u32) < 0x20 => {
                let _ = write!(o, "\\u{:04x}", c as u32);
            }
            c => o.push(c),
        }
    }
    o.push('"');
}

/// json.dumps(value, ensure_ascii=False): one line.
pub fn dump(v: &Value) -> String {
    let mut o = String::new();
    dump_to(v, &mut o);
    o
}

fn dump_to(v: &Value, o: &mut String) {
    match v {
        Value::Null => o.push_str("null"),
        Value::Bool(b) => o.push_str(if *b { "true" } else { "false" }),
        Value::Int(i) => {
            let _ = write!(o, "{i}");
        }
        Value::Float(f) => o.push_str(&float_repr(*f)),
        Value::Str(s) => put_string(o, s),
        Value::Arr(a) => {
            o.push('[');
            for (i, x) in a.iter().enumerate() {
                if i > 0 {
                    o.push_str(", ");
                }
                dump_to(x, o);
            }
            o.push(']');
        }
        Value::Obj(m) => {
            o.push('{');
            for (i, (k, x)) in m.iter().enumerate() {
                if i > 0 {
                    o.push_str(", ");
                }
                put_string(o, k);
                o.push_str(": ");
                dump_to(x, o);
            }
            o.push('}');
        }
    }
}

fn emit(v: &Value, level: usize, inline_level: Option<usize>) -> String {
    let flat = dump(v);
    let empty = match v {
        Value::Arr(a) => a.is_empty(),
        Value::Obj(m) => m.is_empty(),
        _ => true,
    };
    if empty || Some(level) == inline_level || level + flat.chars().count() <= 120 {
        return flat;
    }
    let indent = " ".repeat(level + 1);
    let close = " ".repeat(level);
    let mut o = String::new();
    match v {
        Value::Obj(m) => {
            o.push_str("{\n");
            for (i, (k, x)) in m.iter().enumerate() {
                if i > 0 {
                    o.push_str(",\n");
                }
                o.push_str(&indent);
                put_string(&mut o, k);
                o.push_str(": ");
                o.push_str(&emit(x, level + 1, inline_level));
            }
            o.push('\n');
            o.push_str(&close);
            o.push('}');
        }
        Value::Arr(a) => {
            o.push_str("[\n");
            for (i, x) in a.iter().enumerate() {
                if i > 0 {
                    o.push_str(",\n");
                }
                o.push_str(&indent);
                o.push_str(&emit(x, level + 1, inline_level));
            }
            o.push('\n');
            o.push_str(&close);
            o.push(']');
        }
        _ => unreachable!(),
    }
    o
}

/// jsonfmt.dumps: the unpacked tree's layout (`inline_level`: a depth always kept on one line), as
/// a file: with its final newline.
pub fn dumps(v: &Value, inline_level: Option<usize>) -> String {
    emit(v, 0, inline_level) + "\n"
}

/// The layout a file was written with: whichever inline level gives its text back exactly.
/// None when none does (a file written by something else: it's written in the default layout).
pub fn layout_of(text: &str, v: &Value) -> Option<Option<usize>> {
    [None, Some(2), Some(1), Some(3)].into_iter().find(|&level| dumps(v, level) == text)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn floats_print_as_python() {
        for (v, s) in [(200.0, "200.0"), (0.5, "0.5"), (1e-5, "1e-05"), (1e16, "1e+16"), (123456.789, "123456.789"), (-0.0001, "-0.0001"), (0.1 + 0.2, "0.30000000000000004")] {
            assert_eq!(float_repr(v), s);
        }
    }

    #[test]
    fn round_trip() {
        let t = "{\n \"a\": [1, 2.0, \"\u{394} x\", null, true],\n \"b\": {}\n}";
        let v = parse(t).unwrap();
        assert_eq!(dump(&v), "{\"a\": [1, 2.0, \"\u{394} x\", null, true], \"b\": {}}");
        assert_eq!(parse(&dump(&v)).unwrap(), v);
    }
}
