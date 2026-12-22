//! A character's story, read from its save (docs/mmo-server.md, milestone 7b).
//!
//! The server keeps a character as the file the game sends (port/game/net_saves.cpp:
//! `pack_current`): the PS2-layout save (0x8530 bytes, sdmng.cpp `PC_SaveDataPack`), its
//! ccSaveDataEx (0x854), then the save extension (savext.cpp `ccSaveExtension::Write`). The
//! runner's story saves are the same two parts as two card files (`dhdata01`, `dhext01`).
//!
//! The story is what the online branch's borrowed story carries (port/game/net_story.cpp:
//! `kRegions` and `capture`, "STB1"): eight regions of the save and the extension's story lists.
//! `Story::capture` writes the same bytes as the game's `capture()` for the same save, which is how
//! this is checked (IMOQ_STORY_DUMP).

/// The PS2-layout save's size (`PC_SAVE_FILE_SIZE`).
pub const SAVE_SIZE: usize = 0x8530;
/// ... with ccSaveDataEx after it (`PC_SAVE_SLOT_FILE_SIZE`): where the extension starts.
pub const SLOT_SIZE: usize = SAVE_SIZE + 0x854;

/// The story's regions of the save as (file offset, bytes), in net_story.cpp's `kRegions` order.
/// Offsets before `spcParam` (0x7488) are the struct's; `clearFlag` is past `playTime`, where the
/// file is 0xD8 bytes shorter than the port's struct (0x8502 there, 0x842A in the file).
pub const REGIONS: [(usize, usize); 8] = [
    (0xCFC, 0x140),   // impItemList: key items
    (0x2220, 0x16),   // partyMemberFlag .. townMoveFlag: members, addresses, towns
    (0x2238, 0xC),    // dtWallpaperList
    (0x2244, 0xC),    // dtBgmList
    (0x2250, 0x14),   // dtStrList
    (0x2264, 0x4378), // mailList .. protectArea: mail, news, BBS, gates, words, events, bans
    (0x676E, 2),      // erosion
    (0x842A, 1),      // clearFlag (the volume: clearFlag + 1)
];

const EVENT_FLAG: usize = 0x54F8; // slong eventFlag[512]
const EVENT_WORDS: usize = 512;
const EVENT_STATUS: usize = 0x64F8; // char eventStatus[80]
const EVENT_STATUSES: usize = 80;
const WORD_LIST: usize = 0x523C; // int wordList[15]
const KEYWORD_COUNT: usize = 480;
const CLEAR_FLAG: usize = 0x842A;

const EXT_MAGIC: u32 = 0x5851_4D49; // "IMQX"
const EXT_VERSION: u32 = 8;
const STORY_MAGIC: u32 = 0x3142_5453; // "STB1"
/// `SaveTable::Trade`: trade counts are the player's, not the story's.
const TABLE_TRADE: i32 = 7;

/// A table value past a retail table (savext.h `TableValue`).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct TableValue {
    pub table: i32,
    pub id: i32,
    pub sub: i32,
    pub value: i32,
}

/// A character's story.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Story {
    /// The regions' bytes, as `REGIONS`.
    pub regions: Vec<Vec<u8>>,
    /// Keyword bits past the retail 480.
    pub keyword_bits: Vec<u32>,
    /// Event step bits past 64, per event.
    pub event_steps: Vec<(i32, Vec<u32>)>,
    /// Whole flag words for events past the retail 512.
    pub event_words: Vec<(i32, i64)>,
    /// Key item counts past the retail table.
    pub key_items: Vec<i8>,
    /// Table values past the retail tables, trade counts left out.
    pub table_values: Vec<TableValue>,
    /// Event statuses past the retail 80.
    pub event_status: Vec<i8>,
}

#[derive(Debug, PartialEq, Eq)]
pub enum StoryError {
    /// The file is shorter than a save.
    Short(usize),
    /// The extension doesn't read (bad magic, cut short).
    Extension(&'static str),
    /// A capture doesn't read.
    Capture(&'static str),
}

impl std::fmt::Display for StoryError {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        match self {
            StoryError::Short(n) => write!(f, "the save is {n} bytes, less than a save's {SAVE_SIZE}"),
            StoryError::Extension(w) => write!(f, "the save's extension: {w}"),
            StoryError::Capture(w) => write!(f, "the story: {w}"),
        }
    }
}

impl std::error::Error for StoryError {}

struct Words<'a> {
    b: &'a [u8],
    at: usize,
}

impl Words<'_> {
    fn u32(&mut self) -> Option<u32> {
        let v = self.b.get(self.at..self.at + 4)?;
        self.at += 4;
        Some(u32::from_le_bytes(v.try_into().unwrap()))
    }
    fn i64(&mut self) -> Option<i64> {
        let v = self.b.get(self.at..self.at + 8)?;
        self.at += 8;
        Some(i64::from_le_bytes(v.try_into().unwrap()))
    }
    fn u8(&mut self) -> Option<u8> {
        let v = *self.b.get(self.at)?;
        self.at += 1;
        Some(v)
    }
    fn count(&mut self) -> Option<usize> {
        // (as the game's readers: a count past a million is a bad file)
        self.u32().filter(|&n| n < 1 << 20).map(|n| n as usize)
    }
}

impl Story {
    /// The story of a save as the server keeps it: the save, ccSaveDataEx and the extension. A
    /// save without an extension (a retail save, or one from before the extension) has none.
    pub fn from_file(file: &[u8]) -> Result<Story, StoryError> {
        if file.len() < SAVE_SIZE {
            return Err(StoryError::Short(file.len()));
        }
        let mut s = Story { regions: REGIONS.iter().map(|&(at, n)| file[at..at + n].to_vec()).collect(), ..Default::default() };
        if file.len() > SLOT_SIZE {
            s.read_extension(&file[SLOT_SIZE..])?;
        }
        Ok(s)
    }

    /// The extension's story lists (`ccSaveExtension::Read`'s order; the shared storage and
    /// enemy records are skipped: they aren't story).
    fn read_extension(&mut self, b: &[u8]) -> Result<(), StoryError> {
        let mut r = Words { b, at: 0 };
        if r.u32() != Some(EXT_MAGIC) {
            return Err(StoryError::Extension("no IMQX magic"));
        }
        if r.u32() != Some(EXT_VERSION) {
            return Err(StoryError::Extension("another format version"));
        }
        let cut = StoryError::Extension("cut short");
        (|| -> Option<()> {
            for _ in 0..r.count()? {
                self.keyword_bits.push(r.u32()?);
            }
            for _ in 0..r.count()? {
                let grp = r.u32()? as i32;
                let mut bits = Vec::new();
                for _ in 0..r.count()? {
                    bits.push(r.u32()?);
                }
                self.event_steps.push((grp, bits));
            }
            for _ in 0..r.count()? {
                r.u32()?; // storage
            }
            for _ in 0..r.count()? {
                r.u32()?; // enemies: kills, areas
                r.u32()?;
                r.u32()?;
            }
            for _ in 0..r.count()? {
                let grp = r.u32()? as i32;
                let lo = r.u32()? as u64;
                let hi = r.u32()? as u64;
                self.event_words.push((grp, (hi << 32 | lo) as i64));
            }
            for _ in 0..r.count()? {
                self.event_status.push(r.u32()? as i8);
            }
            for _ in 0..r.count()? {
                let t = TableValue { table: r.u32()? as i32, id: r.u32()? as i32, sub: r.u32()? as i32, value: r.u32()? as i32 };
                if t.table != TABLE_TRADE {
                    self.table_values.push(t);
                }
            }
            for _ in 0..r.count()? {
                self.key_items.push(r.u32()? as i8);
            }
            Some(())
        })()
        .ok_or(cut)
    }

    /// The story as net_story.cpp's `capture()` writes it ("STB1").
    /// A save file (as `from_file` takes) with this story in place of its own (milestone 7d3:
    /// the server's story in every save it hands back): the regions written over the save's, and
    /// the extension rewritten with this story's lists, keeping the save's own storage, enemy
    /// records and trade counts, and what follows the lists. A save without an extension gets one.
    pub fn write_into(&self, file: &[u8]) -> Result<Vec<u8>, StoryError> {
        if file.len() < SAVE_SIZE {
            return Err(StoryError::Short(file.len()));
        }
        let mut out = file[..file.len().min(SLOT_SIZE)].to_vec();
        for (&(at, n), r) in REGIONS.iter().zip(&self.regions) {
            if r.len() == n {
                out[at..at + n].copy_from_slice(r);
            }
        }
        if out.len() < SLOT_SIZE {
            return Ok(out); // (a save alone, without its ccSaveDataEx: no place for an extension)
        }
        // the save's own: storage, enemy records, trade counts
        let (mut storage, mut enemies, mut trades) = (Vec::new(), Vec::new(), Vec::new());
        // (and what follows the lists: its Archipelago room's record)
        let mut rest: &[u8] = &[];
        if file.len() > SLOT_SIZE {
            let mut r = Words { b: &file[SLOT_SIZE..], at: 0 };
            if r.u32() != Some(EXT_MAGIC) || r.u32() != Some(EXT_VERSION) {
                return Err(StoryError::Extension("no IMQX magic, or another format version"));
            }
            (|| -> Option<()> {
                for _ in 0..r.count()? {
                    r.u32()?;
                }
                for _ in 0..r.count()? {
                    r.u32()?;
                    for _ in 0..r.count()? {
                        r.u32()?;
                    }
                }
                for _ in 0..r.count()? {
                    storage.push(r.u32()?);
                }
                for _ in 0..r.count()? {
                    enemies.push([r.u32()?, r.u32()?, r.u32()?]);
                }
                for _ in 0..r.count()? {
                    r.u32()?;
                    r.u32()?;
                    r.u32()?;
                }
                for _ in 0..r.count()? {
                    r.u32()?;
                }
                for _ in 0..r.count()? {
                    let t = [r.u32()?, r.u32()?, r.u32()?, r.u32()?];
                    if t[0] as i32 == TABLE_TRADE {
                        trades.push(t);
                    }
                }
                for _ in 0..r.count()? {
                    r.u32()?;
                }
                rest = &r.b[r.at..];
                Some(())
            })()
            .ok_or(StoryError::Extension("cut short"))?;
        }
        let mut w = |v: u32| out.extend_from_slice(&v.to_le_bytes());
        w(EXT_MAGIC);
        w(EXT_VERSION);
        w(self.keyword_bits.len() as u32);
        self.keyword_bits.iter().for_each(|&b| w(b));
        w(self.event_steps.len() as u32);
        for (grp, bits) in &self.event_steps {
            w(*grp as u32);
            w(bits.len() as u32);
            bits.iter().for_each(|&b| w(b));
        }
        w(storage.len() as u32);
        storage.iter().for_each(|&v| w(v));
        w(enemies.len() as u32);
        enemies.iter().flatten().for_each(|&v| w(v));
        w(self.event_words.len() as u32);
        for &(grp, word) in &self.event_words {
            w(grp as u32);
            w(word as u64 as u32);
            w((word as u64 >> 32) as u32);
        }
        w(self.event_status.len() as u32);
        self.event_status.iter().for_each(|&v| w(v as u8 as u32));
        w((self.table_values.len() + trades.len()) as u32);
        for t in &self.table_values {
            [t.table as u32, t.id as u32, t.sub as u32, t.value as u32].iter().for_each(|&v| w(v));
        }
        trades.iter().flatten().for_each(|&v| w(v));
        w(self.key_items.len() as u32);
        self.key_items.iter().for_each(|&v| w(v as u8 as u32));
        out.extend_from_slice(rest);
        Ok(out)
    }

    pub fn capture(&self) -> Vec<u8> {
        let mut b = Vec::new();
        let n = |b: &mut Vec<u8>, v: usize| b.extend_from_slice(&(v as i32).to_le_bytes());
        b.extend_from_slice(&STORY_MAGIC.to_le_bytes());
        for r in &self.regions {
            b.extend_from_slice(r);
        }
        n(&mut b, self.keyword_bits.len());
        for w in &self.keyword_bits {
            b.extend_from_slice(&w.to_le_bytes());
        }
        n(&mut b, self.event_steps.len());
        for (grp, bits) in &self.event_steps {
            b.extend_from_slice(&grp.to_le_bytes());
            n(&mut b, bits.len());
            for w in bits {
                b.extend_from_slice(&w.to_le_bytes());
            }
        }
        n(&mut b, self.event_words.len());
        for (grp, word) in &self.event_words {
            b.extend_from_slice(&grp.to_le_bytes());
            b.extend_from_slice(&word.to_le_bytes());
        }
        n(&mut b, self.key_items.len());
        b.extend(self.key_items.iter().map(|&k| k as u8));
        n(&mut b, self.table_values.len());
        for t in &self.table_values {
            for v in [t.table, t.id, t.sub, t.value] {
                b.extend_from_slice(&v.to_le_bytes());
            }
        }
        n(&mut b, self.event_status.len());
        b.extend(self.event_status.iter().map(|&s| s as u8));
        b
    }

    /// ... and back (net_story.cpp's `take_story` reading).
    pub fn from_capture(b: &[u8]) -> Result<Story, StoryError> {
        let mut r = Words { b, at: 0 };
        if r.u32() != Some(STORY_MAGIC) {
            return Err(StoryError::Capture("no STB1 magic"));
        }
        let mut s = Story::default();
        for &(_, n) in &REGIONS {
            let p = b.get(r.at..r.at + n).ok_or(StoryError::Capture("cut short"))?;
            s.regions.push(p.to_vec());
            r.at += n;
        }
        (|| -> Option<()> {
            for _ in 0..r.count()? {
                s.keyword_bits.push(r.u32()?);
            }
            for _ in 0..r.count()? {
                let grp = r.u32()? as i32;
                let mut bits = Vec::new();
                for _ in 0..r.count()? {
                    bits.push(r.u32()?);
                }
                s.event_steps.push((grp, bits));
            }
            for _ in 0..r.count()? {
                let grp = r.u32()? as i32;
                s.event_words.push((grp, r.i64()?));
            }
            for _ in 0..r.count()? {
                s.key_items.push(r.u8()? as i8);
            }
            for _ in 0..r.count()? {
                s.table_values.push(TableValue { table: r.u32()? as i32, id: r.u32()? as i32, sub: r.u32()? as i32, value: r.u32()? as i32 });
            }
            for _ in 0..r.count()? {
                s.event_status.push(r.u8()? as i8);
            }
            Some(())
        })()
        .ok_or(StoryError::Capture("cut short"))?;
        if r.at != b.len() {
            return Err(StoryError::Capture("bytes past its end"));
        }
        Ok(s)
    }

    /// Bytes at a save file offset inside the regions.
    fn at(&self, offset: usize, n: usize) -> Option<&[u8]> {
        REGIONS.iter().zip(&self.regions).find_map(|(&(at, len), r)| (offset >= at && offset + n <= at + len).then(|| &r[offset - at..offset - at + n]))
    }

    /// An event's flag word (savext.cpp `ccEventWordValue`): bits 0-61 its steps, 62 and 63 its
    /// complete and locked marks.
    pub fn event_word(&self, grp: i32) -> i64 {
        if (0..EVENT_WORDS as i32).contains(&grp) {
            let b = self.at(EVENT_FLAG + grp as usize * 8, 8).expect("eventFlag is in the regions");
            return i64::from_le_bytes(b.try_into().unwrap());
        }
        self.event_words.iter().find(|(g, _)| *g == grp).map_or(0, |(_, w)| *w)
    }

    /// One flag bit of an event (`ccCheckEventBit`): past 63, the extension's step bits.
    pub fn event_bit(&self, grp: i32, bit: usize) -> bool {
        if bit < 64 {
            return self.event_word(grp) >> bit & 1 != 0;
        }
        let n = bit - 64;
        self.event_steps.iter().find(|(g, _)| *g == grp).is_some_and(|(_, bits)| bits.get(n / 32).is_some_and(|w| w >> (n % 32) & 1 != 0))
    }

    /// The events with any flag set, in order.
    pub fn event_groups(&self) -> Vec<i32> {
        let past = self.event_words.iter().map(|e| e.0).chain(self.event_steps.iter().map(|e| e.0));
        let mut out: Vec<i32> = (0..EVENT_WORDS as i32).chain(past).filter(|&g| !self.event_bits(g).is_empty()).collect();
        out.sort_unstable();
        out.dedup();
        out
    }

    /// An event's flag bits that are set (`event_bit`).
    pub fn event_bits(&self, grp: i32) -> Vec<usize> {
        let past = self.event_steps.iter().find(|(g, _)| *g == grp).map_or(0, |(_, b)| b.len() * 32);
        (0..64 + past).filter(|&b| self.event_bit(grp, b)).collect()
    }

    /// How many key items have a count here.
    pub fn key_item_count(&self) -> usize {
        field::KEY_ITEMS_RETAIL + self.key_items.len()
    }

    /// The areas a server's gate lists (`set_gate_list`), marked or not, by number.
    pub fn gate_areas(&self, server: usize) -> Vec<i32> {
        (0..160).filter(|n| self.i32_at(field::GATE_LIST + (server * 5 + n / 32) * 4) >> (n % 32) & 1 != 0).map(|n| n as i32).collect()
    }

    /// An event status counter (`ccEventStatus`).
    pub fn event_status(&self, id: i32) -> i32 {
        if id < 0 {
            return 0;
        }
        if (id as usize) < EVENT_STATUSES {
            return self.at(EVENT_STATUS + id as usize, 1).unwrap()[0] as i8 as i32;
        }
        self.event_status.get(id as usize - EVENT_STATUSES).map_or(0, |&s| s as i32)
    }

    /// Whether a Chaos Gate keyword is known (`ccKeywordKnown`).
    pub fn keyword_known(&self, id: i32) -> bool {
        if id < 0 {
            return false;
        }
        let id = id as usize;
        let (w, bit) = if id < KEYWORD_COUNT {
            let b = self.at(WORD_LIST + id / 32 * 4, 4).unwrap();
            (u32::from_le_bytes(b.try_into().unwrap()), id % 32)
        } else {
            let n = id - KEYWORD_COUNT;
            (self.keyword_bits.get(n / 32).copied().unwrap_or(0), n % 32)
        };
        w >> bit & 1 != 0
    }

    /// How far the main story is (net_story.cpp `PC_StoryProgress`, which a party invitation
    /// carries): volume * 1000 + the first main group not done, and that group's step bits. Two
    /// stories at the same progress share a party's story for good; others borrow the leader's.
    pub fn progress(&self) -> (i32, i64) {
        let v = self.game_volume();
        let (first, end) = if v <= 1 { (1, 50) } else { ((v - 1) * 100, (v - 1) * 100 + 50) };
        let mut next = first;
        for g in first..end {
            if self.event_word(g) & (3 << 62) != 0 {
                next = g + 1;
            }
        }
        let mask = if next < end { self.event_word(next) & ((1 << 62) - 1) } else { 0 };
        (v * 1000 + next, mask)
    }

    /// The volume the story is in (mother.cpp `ccGetVolumeFromSave`): `clearFlag + 1`, within Vol.
    /// 1 to 4 (a Vol. 4 cleared stays in Vol. 4), or the one cleared until the player goes on.
    pub fn volume(&self) -> i32 {
        if self.between_volumes() {
            self.clears()
        } else {
            (self.clears() + 1).clamp(1, 4)
        }
    }

    /// Vol. 1 to 3 cleared and not gone on: the next volume's first event isn't complete
    /// (`ccSaveBetweenVolumes`).
    pub fn between_volumes(&self) -> bool {
        let clears = self.clears();
        (1..4).contains(&clears) && self.event_word(clears * 100) & (1 << 62) == 0
    }

    /// On to the next volume (`LoadGame(true)`: its first event complete). False if there's none to
    /// go on to.
    pub fn go_on(&mut self) -> bool {
        let first = self.clears() * 100;
        let between = self.between_volumes();
        if between {
            self.set_event_word(first, self.event_word(first) | 1 << 62);
        }
        between
    }

    /// The volumes cleared (`clearFlag`).
    pub fn clears(&self) -> i32 {
        self.at(CLEAR_FLAG, 1).unwrap()[0] as i8 as i32
    }

    /// A volume cleared (evmng.cpp 0x94: `clearFlag++`). The story stays in it until `go_on`.
    pub fn count_clear(&mut self) {
        let b = self.at_mut(CLEAR_FLAG, 1);
        b[0] = (b[0] as i8).saturating_add(1) as u8;
    }

    /// The volume the game plays (`volume`).
    pub fn game_volume(&self) -> i32 {
        self.volume()
    }

    /// Events whose complete mark (bit 62) is set, in order: a summary for logs.
    pub fn completed(&self) -> Vec<i32> {
        let mut out: Vec<i32> = (0..EVENT_WORDS as i32).filter(|&g| self.event_word(g) >> 62 & 1 != 0).collect();
        out.extend(self.event_words.iter().filter(|(_, w)| w >> 62 & 1 != 0).map(|(g, _)| *g));
        out
    }
}

/// How many items a save stores past its own 99 places (the extension's storage); 0 without one.
pub fn stored_past(file: &[u8]) -> usize {
    let mut r = Words { b: file.get(SLOT_SIZE..).unwrap_or(&[]), at: 0 };
    (|| -> Option<usize> {
        (r.u32()? == EXT_MAGIC && r.u32()? == EXT_VERSION).then_some(())?;
        for _ in 0..r.count()? {
            r.u32()?; // keywords
        }
        for _ in 0..r.count()? {
            r.u32()?; // an event's steps
            for _ in 0..r.count()? {
                r.u32()?;
            }
        }
        let mut n = 0;
        for _ in 0..r.count()? {
            n += ((r.u32()? & 0xFFFF) as u16 as i16 >= 0) as usize;
        }
        Some(n)
    })()
    .unwrap_or(0)
}

/// `SaveTable`'s tables (savext.h) whose IDs past the retail tables the extension keeps.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Table {
    Wallpaper = 1,
    Bgm = 2,
    Movie = 3,
    Mail = 4,
    WebNews = 5,
    Bbs = 6,
    MailOrder = 8,
}

/// Save file offsets of the story's fields (ccSaveData.h; all before `spcParam`, so the struct's).
pub mod field {
    pub const KEY_ITEMS: usize = 0xCFC; // char impItemList[320]
    pub const KEY_ITEMS_RETAIL: usize = 0x140;
    pub const MEMBER_FLAG: usize = 0x2220;
    pub const MEMBER_CALL: usize = 0x2224;
    pub const MEMBER_CALL_STORE: usize = 0x2228;
    pub const MEMBER_EXP: usize = 0x222C;
    pub const MEMBER_SAVE: usize = 0x2230;
    pub const TOWN_MOVE: usize = 0x2234; // short
    pub const WALLPAPERS: (usize, usize) = (0x2238, 3); // int[3]
    pub const BGMS: (usize, usize) = (0x2244, 3);
    pub const MOVIES: (usize, usize) = (0x2250, 5);
    pub const MAIL: (usize, usize) = (0x2264, 512); // char
    pub const MAIL_ORDER: (usize, usize) = (0x2464, 512); // short
    pub const WEB_NEWS: (usize, usize) = (0x2864, 128); // char
    pub const BBS: usize = 0x28E4; // char[128][48]
    pub const GATE_LIST: usize = 0x4FE4; // int[5][5]
    pub const GATE_MARK: usize = 0x5048; // int[5][5]
    pub const GATE_RECORD: (usize, usize) = (0x50AC, 100); // int[5][20]
    pub const GATE_ORDER: usize = 0x5278; // short[5][64]
    pub const AREA_BAN: usize = 0x6548; // char[32][4]
    pub const PROTECT: usize = 0x65C8; // int[5]
    pub const EVENT_ENTRY: (usize, usize) = (0x40E4, 960); // int[160][6]
    pub const EROSION: usize = 0x676E; // short
}

impl Story {
    fn at_mut(&mut self, offset: usize, n: usize) -> &mut [u8] {
        REGIONS.iter().zip(self.regions.iter_mut()).find_map(|(&(at, len), r)| (offset >= at && offset + n <= at + len).then(move || &mut r[offset - at..offset - at + n])).expect("a story field")
    }

    pub fn i32_at(&self, offset: usize) -> i32 {
        i32::from_le_bytes(self.at(offset, 4).expect("a story field").try_into().unwrap())
    }
    pub fn set_i32(&mut self, offset: usize, v: i32) {
        self.at_mut(offset, 4).copy_from_slice(&v.to_le_bytes());
    }
    pub fn i16_at(&self, offset: usize) -> i16 {
        i16::from_le_bytes(self.at(offset, 2).expect("a story field").try_into().unwrap())
    }
    pub fn set_i16(&mut self, offset: usize, v: i16) {
        self.at_mut(offset, 2).copy_from_slice(&v.to_le_bytes());
    }
    pub fn i8_at(&self, offset: usize) -> i8 {
        self.at(offset, 1).expect("a story field")[0] as i8
    }
    pub fn set_i8(&mut self, offset: usize, v: i8) {
        self.at_mut(offset, 1)[0] = v as u8;
    }

    /// `ccSaveTableValue`.
    pub fn table_value(&self, table: Table, id: i32, sub: i32) -> i32 {
        self.table_values.iter().find(|t| t.table == table as i32 && t.id == id && t.sub == sub).map_or(0, |t| t.value)
    }
    /// `ccSetSaveTableValue`.
    pub fn set_table_value(&mut self, table: Table, id: i32, value: i32, sub: i32) {
        if let Some(t) = self.table_values.iter_mut().find(|t| t.table == table as i32 && t.id == id && t.sub == sub) {
            t.value = value;
        } else if value != 0 {
            self.table_values.push(TableValue { table: table as i32, id, sub, value });
        }
    }

    /// `ccEventWord(grp) = word` (an extension entry made for an event past 511).
    pub fn set_event_word(&mut self, grp: i32, word: i64) {
        if (0..EVENT_WORDS as i32).contains(&grp) {
            self.at_mut(EVENT_FLAG + grp as usize * 8, 8).copy_from_slice(&word.to_le_bytes());
        } else if let Some(e) = self.event_words.iter_mut().find(|(g, _)| *g == grp) {
            e.1 = word;
        } else {
            self.event_words.push((grp, word));
        }
    }

    /// `ccSetEventBit`.
    pub fn set_event_bit(&mut self, grp: i32, bit: usize, on: bool) {
        if bit < 64 {
            if on {
                let w = self.event_word(grp) | 1 << bit;
                self.set_event_word(grp, w);
            } else if (0..EVENT_WORDS as i32).contains(&grp) || self.event_words.iter().any(|(g, _)| *g == grp) {
                let w = self.event_word(grp) & !(1 << bit);
                self.set_event_word(grp, w);
            }
            return;
        }
        let n = bit - 64;
        let i = match self.event_steps.iter().position(|(g, _)| *g == grp) {
            Some(i) => i,
            None if on => {
                self.event_steps.push((grp, Vec::new()));
                self.event_steps.len() - 1
            }
            None => return,
        };
        let bits = &mut self.event_steps[i].1;
        if on {
            if n / 32 >= bits.len() {
                bits.resize(n / 32 + 1, 0);
            }
            bits[n / 32] |= 1 << (n % 32);
        } else if n / 32 < bits.len() {
            bits[n / 32] &= !(1 << (n % 32));
        }
    }

    /// `ccSetEventStatus`.
    pub fn set_event_status(&mut self, id: i32, value: i32) {
        if id < 0 {
            return;
        }
        let id = id as usize;
        if id < EVENT_STATUSES {
            self.set_i8(EVENT_STATUS + id, value as i8);
            return;
        }
        let n = id - EVENT_STATUSES;
        if n >= self.event_status.len() {
            self.event_status.resize(n + 1, 0);
        }
        self.event_status[n] = value as i8;
    }

    /// `SetWordFlag` / `ccLearnKeyword`.
    pub fn learn_keyword(&mut self, id: i32) {
        if id < 0 {
            return;
        }
        let id = id as usize;
        if id < KEYWORD_COUNT {
            let o = WORD_LIST + id / 32 * 4;
            let w = self.i32_at(o) | 1 << (id % 32);
            self.set_i32(o, w);
            return;
        }
        let n = id - KEYWORD_COUNT;
        if n / 32 >= self.keyword_bits.len() {
            self.keyword_bits.resize(n / 32 + 1, 0);
        }
        self.keyword_bits[n / 32] |= 1 << (n % 32);
    }

    /// A key item's count (`ccKeyItems`: the retail table, then the extension's).
    pub fn key_item(&self, id: i32) -> i32 {
        if id < 0 {
            return 0;
        }
        let id = id as usize;
        if id < field::KEY_ITEMS_RETAIL {
            return self.i8_at(field::KEY_ITEMS + id) as i32;
        }
        self.key_items.get(id - field::KEY_ITEMS_RETAIL).map_or(0, |&k| k as i32)
    }
    /// Sets a key item's count (one past the extension's list grows it, as the catalog would hold it).
    pub fn set_key_item(&mut self, id: i32, n: i32) {
        if id < 0 {
            return;
        }
        let id = id as usize;
        if id < field::KEY_ITEMS_RETAIL {
            self.set_i8(field::KEY_ITEMS + id, n as i8);
            return;
        }
        let k = id - field::KEY_ITEMS_RETAIL;
        if k >= self.key_items.len() {
            self.key_items.resize(k + 1, 0);
        }
        self.key_items[k] = n as i8;
    }

    /// What a player's own game changes outside events, taken from a save of theirs (`theirs`): the
    /// regions hold it, but no event brings it, so nothing else tells the server. Key items (virus
    /// cores, Ryu Books and Grunty food found, cores and food spent), protects broken at the gate,
    /// the Ryu Books' wallpapers, music and movies, the gates' latest areas, the corruption, and the
    /// event areas' things taken. The story itself (events, mail, members, towns) stays. Whether
    /// anything changed.
    pub fn take_players(&mut self, theirs: &Story) -> bool {
        let was = self.clone();
        for id in 0..(field::KEY_ITEMS_RETAIL + self.key_items.len().max(theirs.key_items.len())) as i32 {
            if self.key_item(id) != theirs.key_item(id) {
                self.set_key_item(id, theirs.key_item(id));
            }
        }
        // only ever set (an event may have set some their game hasn't played yet), or only cleared
        for (list, table) in [(field::WALLPAPERS, Table::Wallpaper), (field::BGMS, Table::Bgm), (field::MOVIES, Table::Movie)] {
            for i in 0..list.1 {
                self.set_i32(list.0 + i * 4, self.i32_at(list.0 + i * 4) | theirs.i32_at(list.0 + i * 4));
            }
            for t in theirs.table_values.iter().filter(|t| t.table == table as i32 && t.value != 0) {
                self.set_table_value(table, t.id, t.value, t.sub);
            }
        }
        for o in (0..5).map(|i| field::PROTECT + i * 4) {
            self.set_i32(o, self.i32_at(o) | theirs.i32_at(o));
        }
        for o in (0..field::EVENT_ENTRY.1).map(|i| field::EVENT_ENTRY.0 + i * 4) {
            self.set_i32(o, self.i32_at(o) & theirs.i32_at(o));
        }
        for o in (0..field::GATE_RECORD.1).map(|i| field::GATE_RECORD.0 + i * 4) {
            self.set_i32(o, theirs.i32_at(o));
        }
        self.set_i16(field::EROSION, theirs.i16_at(field::EROSION));
        *self != was
    }

    /// A desktop unlock (`DesktopUnlocked`): wallpapers, music, movies.
    pub fn desktop_unlocked(&self, list: (usize, usize), table: Table, id: i32) -> bool {
        if id < 0 {
            return false;
        }
        if (id as usize) < list.1 * 32 {
            return self.i32_at(list.0 + id as usize / 32 * 4) >> (id % 32) & 1 != 0;
        }
        self.table_value(table, id - list.1 as i32 * 32, 0) != 0
    }
    /// `SetDesktopUnlocked`.
    pub fn set_desktop_unlocked(&mut self, list: (usize, usize), table: Table, id: i32) {
        if id < 0 {
            return;
        }
        if (id as usize) < list.1 * 32 {
            let o = list.0 + id as usize / 32 * 4;
            let w = self.i32_at(o) | 1 << (id % 32);
            self.set_i32(o, w);
        } else {
            self.set_table_value(table, id - list.1 as i32 * 32, 1, 0);
        }
    }

    /// A char list with its extension table past the retail entries (mail status, web news).
    fn list_value(&self, list: (usize, usize), table: Table, id: i32) -> i32 {
        if id >= 0 && (id as usize) < list.1 {
            return self.i8_at(list.0 + id as usize) as i32;
        }
        self.table_value(table, id - list.1 as i32, 0)
    }
    fn set_list_value(&mut self, list: (usize, usize), table: Table, id: i32, v: i32) {
        if id >= 0 && (id as usize) < list.1 {
            self.set_i8(list.0 + id as usize, v as i8);
        } else if id >= 0 {
            self.set_table_value(table, id - list.1 as i32, v, 0);
        }
    }
    pub fn mail_status(&self, id: i32) -> i32 {
        self.list_value(field::MAIL, Table::Mail, id)
    }
    pub fn set_mail_status(&mut self, id: i32, v: i32) {
        self.set_list_value(field::MAIL, Table::Mail, id, v)
    }
    pub fn web_news(&self, id: i32) -> i32 {
        self.list_value(field::WEB_NEWS, Table::WebNews, id)
    }
    pub fn set_web_news(&mut self, id: i32, v: i32) {
        self.set_list_value(field::WEB_NEWS, Table::WebNews, id, v)
    }

    /// `GetMailOrder`: the no-th mail received, -1 past the last.
    pub fn mail_order(&self, no: i32) -> i32 {
        if no >= 0 && (no as usize) < field::MAIL_ORDER.1 {
            return self.i16_at(field::MAIL_ORDER.0 + no as usize * 2) as i32;
        }
        if no >= 0 {
            self.table_value(Table::MailOrder, no - field::MAIL_ORDER.1 as i32, 0) - 1
        } else {
            -1
        }
    }
    /// sdmng.cpp `AddMailOrder`: false if the mail was received already.
    fn add_mail_order(&mut self, mail: i32) -> bool {
        let mut free = 0;
        loop {
            let m = self.mail_order(free);
            if m == mail {
                return false;
            }
            if m < 0 {
                break;
            }
            free += 1;
        }
        if (free as usize) < field::MAIL_ORDER.1 {
            self.set_i16(field::MAIL_ORDER.0 + free as usize * 2, mail as i16);
        } else {
            self.set_table_value(Table::MailOrder, free - field::MAIL_ORDER.1 as i32, mail + 1, 0);
        }
        true
    }
    /// `ccSaveData::ReadNewMail`: received, status 4.
    pub fn read_new_mail(&mut self, mail: i32) {
        if self.add_mail_order(mail) {
            self.set_mail_status(mail, 4);
        }
    }
    /// `ccSaveData::NewMail`: received, status 1 (new).
    pub fn new_mail(&mut self, mail: i32) {
        if self.add_mail_order(mail) {
            self.set_mail_status(mail, 1);
        }
    }

    /// `ccBbsState`.
    pub fn bbs(&self, thread: i32, post: i32) -> i32 {
        if (0..128).contains(&thread) && (0..48).contains(&post) {
            return self.i8_at(field::BBS + thread as usize * 48 + post as usize) as i32;
        }
        if thread >= 0 && post >= 0 {
            self.table_value(Table::Bbs, thread, post)
        } else {
            0
        }
    }
    /// `ccSetBbsState`.
    pub fn set_bbs(&mut self, thread: i32, post: i32, v: i32) {
        if (0..128).contains(&thread) && (0..48).contains(&post) {
            self.set_i8(field::BBS + thread as usize * 48 + post as usize, v as i8);
        } else if thread >= 0 && post >= 0 {
            self.set_table_value(Table::Bbs, thread, v, post);
        }
    }

    /// `ccSaveData::SetGateList`: an event area's keywords listed on its server's gate, newest first.
    pub fn set_gate_list(&mut self, server: i32, code: i32) {
        let (t, n) = (server as usize, code as usize);
        let o = field::GATE_LIST + (t * 5 + n / 32) * 4;
        let w = self.i32_at(o) | 1 << (n % 32);
        self.set_i32(o, w);
        let order = |i: usize| field::GATE_ORDER + (t * 64 + i) * 2;
        for i in 0..64 {
            if self.i16_at(order(i)) as i32 == code {
                self.set_i16(order(i), -1);
            }
        }
        for i in (1..64).rev() {
            let v = self.i16_at(order(i - 1));
            self.set_i16(order(i), v);
        }
        self.set_i16(order(0), code as i16);
    }
    /// `SetGateMark` / `ClearGateMark`.
    pub fn set_gate_mark(&mut self, server: i32, code: i32, on: bool) {
        let o = field::GATE_MARK + (server as usize * 5 + code as usize / 32) * 4;
        let bit = 1 << (code % 32);
        let w = self.i32_at(o);
        self.set_i32(o, if on { w | bit } else { w & !bit });
    }

    /// `ccSaveData::SetAreaBan`.
    pub fn set_area_ban(&mut self, place: [i32; 4]) {
        let row = |s: &Story, i: usize| -> [i32; 4] { std::array::from_fn(|k| s.i8_at(field::AREA_BAN + i * 4 + k) as i32) };
        if (0..32).any(|i| row(self, i) == place) {
            return;
        }
        if let Some(i) = (0..32).find(|&i| row(self, i) == [-1; 4]) {
            for (k, v) in place.iter().enumerate() {
                self.set_i8(field::AREA_BAN + i * 4 + k, *v as i8);
            }
        }
    }
    /// `ccSaveData::ClearAreaBan`.
    pub fn clear_area_ban(&mut self, place: [i32; 4]) {
        for i in 0..32 {
            let r: [i32; 4] = std::array::from_fn(|k| self.i8_at(field::AREA_BAN + i * 4 + k) as i32);
            if r == place {
                for k in 0..4 {
                    self.set_i8(field::AREA_BAN + i * 4 + k, -1);
                }
            }
        }
    }

    /// `BreakProtect`: an event area's protect broken.
    pub fn break_protect(&mut self, code: i32) {
        let o = field::PROTECT + code as usize / 32 * 4;
        let w = self.i32_at(o) | 1 << (code % 32);
        self.set_i32(o, w);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_players_own_things_come_from_their_save_and_the_story_stays() {
        let mut kept = Story::from_file(&save()).unwrap();
        kept.set_key_item(0, 3);
        kept.set_i32(field::EVENT_ENTRY.0, 0b111);
        kept.break_protect(4);
        kept.set_event_bit(20, 62, true);
        let mut theirs = Story::from_file(&save()).unwrap();
        theirs.set_key_item(0, 1); // two cores spent
        theirs.set_key_item(274, 1); // a Ryu Book
        theirs.set_key_item(400, 2); // a mod's, past the retail table
        theirs.break_protect(7);
        theirs.set_desktop_unlocked(field::MOVIES, Table::Movie, 9);
        theirs.set_desktop_unlocked(field::BGMS, Table::Bgm, 200);
        theirs.set_i32(field::GATE_RECORD.0, 1_002_003);
        theirs.set_i16(field::EROSION, 42);
        theirs.set_i32(field::EVENT_ENTRY.0, 0b101);
        theirs.set_event_bit(33, 62, true); // a story of their own: not taken
        theirs.set_mail_status(5, 1);
        theirs.learn_keyword(77);
        let words = (kept.event_word(20), kept.event_word(33), kept.mail_status(5));
        assert!(kept.take_players(&theirs));
        assert_eq!([0, 274, 400].map(|i| kept.key_item(i)), [1, 1, 2]);
        assert_eq!(kept.i32_at(field::PROTECT), 1 << 4 | 1 << 7);
        assert!(kept.desktop_unlocked(field::MOVIES, Table::Movie, 9) && kept.desktop_unlocked(field::BGMS, Table::Bgm, 200));
        assert_eq!((kept.i32_at(field::GATE_RECORD.0), kept.i16_at(field::EROSION)), (1_002_003, 42));
        assert_eq!(kept.i32_at(field::EVENT_ENTRY.0), 0b101);
        assert_eq!((kept.event_word(20), kept.event_word(33), kept.mail_status(5)), words);
        assert!(!kept.keyword_known(77));
        assert!(!kept.take_players(&theirs), "nothing new the second time");
        // ... and back into a save
        let back = Story::from_file(&kept.write_into(&save()).unwrap()).unwrap();
        assert_eq!([0, 274, 400].map(|i| back.key_item(i)), [1, 1, 2]);
    }

    fn save() -> Vec<u8> {
        let mut f = vec![0u8; SLOT_SIZE];
        f[EVENT_FLAG + 12 * 8..EVENT_FLAG + 13 * 8].copy_from_slice(&((1i64 << 62) | 0b101).to_le_bytes());
        f[EVENT_STATUS + 3] = 0xFE;
        f[WORD_LIST + 4] = 0x02; // keyword 33
        f[CLEAR_FLAG] = 2;
        let mut ext = Vec::new();
        for w in [EXT_MAGIC, EXT_VERSION, 1, 0x10, 1, 600, 2, 0, 1, 1, 0xAAAA, 1, 1, 2, 3, 1, 700, 0, 1u32 << 30, 1, 5, 2, 7, 1, 0, 9, 4, 2, 0, 1, 1, 2] {
            ext.extend_from_slice(&w.to_le_bytes());
        }
        f.extend(ext);
        f
    }

    #[test]
    fn reads_a_saves_story_and_round_trips_its_capture() {
        let s = Story::from_file(&save()).unwrap();
        assert_eq!(s.event_word(12), (1 << 62) | 0b101);
        assert!(s.event_bit(12, 0) && !s.event_bit(12, 1) && s.event_bit(12, 2));
        assert!(s.event_bit(600, 64 + 32), "the extension's second step word, bit 0");
        assert_eq!(s.event_word(700) >> 62 & 1, 1);
        assert_eq!(s.completed(), vec![12, 700]);
        assert_eq!(s.event_status(3), -2);
        assert_eq!(s.event_status(80), 5);
        assert!(s.keyword_known(33) && !s.keyword_known(32));
        assert!(s.keyword_known(480 + 4));
        assert_eq!(s.volume(), 2, "Vol. 2 cleared, not gone on");
        {
            let mut on = s.clone();
            assert!(on.go_on());
            assert_eq!(on.volume(), 3);
        }
        assert_eq!(s.table_values, vec![TableValue { table: 4, id: 2, sub: 0, value: 1 }], "the trade count is left out");
        assert_eq!(s.key_items, vec![2]);
        let c = s.capture();
        assert_eq!(Story::from_capture(&c).unwrap(), s);
        assert!(Story::from_capture(&c[..c.len() - 1]).is_err());
        assert_eq!(Story::from_file(&save()[..SLOT_SIZE]).unwrap().event_words, vec![]);
        assert!(Story::from_file(&save()[..100]).is_err());
    }

    #[test]
    fn writes_a_story_into_a_save_keeping_the_saves_own() {
        let f = save();
        let s = Story::from_file(&f).unwrap();
        let same = s.write_into(&f).unwrap();
        let order = b"ACQ1\x01\0\0\0\x06\0\x0a\0";
        let acquired = [&f[..], order].concat();
        assert!(s.write_into(&acquired).unwrap().ends_with(order));
        let room = [&f[..], b"AP01 and its record"].concat();
        assert!(s.write_into(&room).unwrap().ends_with(b"AP01 and its record"), "the room's record stays");
        assert_eq!((same.len(), &same[..SLOT_SIZE]), (f.len(), &f[..SLOT_SIZE]), "its own story: the same save");
        assert_eq!(Story::from_file(&same).unwrap(), s, "(table rows: the trade counts after the story's)");
        let mut other = s.clone();
        other.set_event_bit(12, 1, true);
        other.set_event_bit(900, 3, true);
        other.key_items = vec![1, 1, 0];
        let g = other.write_into(&f).unwrap();
        assert_eq!(Story::from_file(&g).unwrap(), other);
        // the save's own lists stand: storage 0xAAAA, the enemy record, the trade count
        let words: Vec<u32> = g[SLOT_SIZE..].chunks(4).map(|c| u32::from_le_bytes(c.try_into().unwrap())).collect();
        assert!(words.windows(2).any(|w| w == [1, 0xAAAA]));
        assert!(words.windows(3).any(|w| w == [1, 2, 3]));
        assert!(words.windows(4).any(|w| w == [7, 1, 0, 9]));
        // no extension yet: one is added
        let h = other.write_into(&f[..SLOT_SIZE]).unwrap();
        assert_eq!(Story::from_file(&h).unwrap(), other);
    }

    /// The game's own captures (IMOQ_STORY_DUMP=DIR writes <name>.save and <name>.stb1 per save
    /// loaded): IMOQ_STORY_DUMPS=<that dir> checks the Rust capture of each .save is the game's.
    #[test]
    fn the_capture_matches_the_games() {
        let Some(dir) = std::env::var_os("IMOQ_STORY_DUMPS") else {
            eprintln!("IMOQ_STORY_DUMPS not set: skipped");
            return;
        };
        let mut checked = 0;
        let mut stack = vec![std::path::PathBuf::from(dir)];
        while let Some(d) = stack.pop() {
            for e in std::fs::read_dir(&d).unwrap() {
                let p = e.unwrap().path();
                if p.is_dir() {
                    stack.push(p);
                    continue;
                }
                if p.extension().is_none_or(|x| x != "save") {
                    continue;
                }
                let game = std::fs::read(p.with_extension("stb1")).unwrap();
                let s = Story::from_file(&std::fs::read(&p).unwrap()).unwrap();
                let ours = s.capture();
                if ours != game {
                    let g = Story::from_capture(&game).unwrap();
                    for (i, (a, b)) in s.regions.iter().zip(&g.regions).enumerate() {
                        if let Some(k) = (0..a.len()).find(|&k| a[k] != b[k]) {
                            eprintln!("{}: region {i} differs first at file offset {:#x}: ours {:#x}, the game's {:#x}", p.display(), REGIONS[i].0 + k, a[k], b[k]);
                        }
                    }
                    let lists = |s: &Story| (s.keyword_bits.clone(), s.event_steps.clone(), s.event_words.clone(), s.key_items.clone(), s.table_values.clone(), s.event_status.clone());
                    if lists(&s) != lists(&g) {
                        eprintln!("{}: the lists differ:\n ours {:?}\n game {:?}", p.display(), lists(&s), lists(&g));
                    }
                    panic!("{}: the capture differs from the game's", p.display());
                }
                eprintln!("{}: volume {}, {} events complete: the same as the game's", p.display(), s.volume(), s.completed().len());
                checked += 1;
            }
        }
        assert!(checked > 0, "no .save/.stb1 pairs found");
    }
}
