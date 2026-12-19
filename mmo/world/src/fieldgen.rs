//! A field from its keywords, as the game lays it out (docs/mmo-server.md, milestone 4):
//! `fieldrand` and `WORLD_MAN::SimGenerateCode` (world_man.cpp), `GetFieldAttrb`, and the
//! field's three enemy kinds (`ccRegisterEnemyList`, entctrl.cpp; the rank from
//! `ccRegisterDifficultyEnemy`, evmng.cpp).

use imoq_data::world::{BoxItem, EventArea, WordParam, WorldTables};

// Volumes 1 and 2 use enelist.cpp's early event lists in place of Quarantine's.
const EARLY_EVENT_LISTS: [[i32; 130]; 3] = [
    [
        130, 219, 185, 268, 151, 67, 189, 19, 130, 80, 151, 268, 1, 151, 67, 268, 151, 67, 189, 117, 19, 151, 268, 117, 151, 189,
        252, 171, 228, 194, 271, 252, 228, 171, 271, 187, 280, 139, 183, 14, 271, 194, 187, 183, 139, 271, 187, 90, 105, 187, 240, 183,
        105, 87, 90, 105, 199, 14, 240, 87, 199, 220, 187, 87, 105, 199, 240, 49, 220, 223, 199, 175, 49, 122, 223, 220, 49, 81,
        175, 113, 49, 223, 5, 37, 220, 223, 5, 37, 223, 220, 5, 37, 246, 230, 144, 168, 287, 83, 246, 83, 168, 152, 287, 83,
        233, 71, 106, 56, 10, 82, 71, 106, 10, 226, 51, 281, 241, 2, 36, 186, 20, 241, 2, 241, 20, 249, 231, 274, 20, 241,
    ],
    [
        240, 122, 223, 220, 49, 81, 220, 223, 5, 37, 223, 220, 179, 51, 118, 3, 233, 226, 51, 281, 269, 179, 38, 281, 269, 179,
        38, 281, 269, 179, 38, 281, 269, 179, 38, 68, 12, 269, 186, 68, 36, 38, 186, 36, 12, 20, 38, 196, 15, 181, 284, 196,
        234, 186, 20, 241, 2, 36, 249, 241, 2, 231, 20, 241, 23, 249, 274, 231, 241, 23, 274, 162, 231, 241, 23, 190, 274, 221,
        195, 23, 158, 282, 190, 195, 221, 123, 158, 282, 190, 195, 221, 123, 282, 145, 272, 123, 7, 145, 160, 272, 85, 7, 222, 160,
        145, 85, 188, 56, 180, 82, 160, 188, 56, 82, 180, 172, 56, 188, 107, 198, 275, 52, 93, 198, 172, 10, 82, 71, 106, 10,
    ],
    [
        56, 10, 82, 71, 106, 10, 6, 120, 69, 39, 169, 6, 120, 69, 39, 247, 285, 24, 106, 56, 10, 106, 71, 10, 50, 227,
        39, 98, 285, 197, 98, 285, 192, 197, 161, 227, 98, 192, 161, 39, 98, 21, 192, 161, 227, 21, 153, 254, 153, 196, 169, 21,
        254, 196, 119, 108, 153, 242, 254, 15, 119, 15, 242, 196, 153, 181, 196, 234, 15, 153, 284, 181, 234, 196, 284, 4, 234, 40,
        4, 232, 86, 40, 4, 232, 40, 270, 232, 173, 40, 86, 270, 159, 250, 40, 121, 25, 159, 250, 25, 16, 250, 207, 25, 16,
        121, 163, 25, 25, 182, 8, 29, 253, 97, 182, 253, 97, 182, 70, 30, 70, 41, 97, 70, 11, 107, 212, 52, 275, 198, 93,
    ],
];

/// The game's field generator (`fieldrand`, world_man.cpp): every field and dungeon roll.
#[derive(Clone, Debug, PartialEq)]
pub struct FieldRand {
    pub seed: u32,
    /// How many numbers drawn since the last seeding (`randcnt`).
    pub count: u32,
}

impl FieldRand {
    pub fn new(seed: u32) -> FieldRand {
        FieldRand { seed, count: 0 }
    }

    /// `fieldrand(range)`: 0..range.
    pub fn next(&mut self, range: u32) -> u32 {
        self.count += 1;
        self.seed = self.seed.wrapping_mul(109).wrapping_add(1021) % 0xFFFF_FFFE;
        self.seed % range
    }

    /// `fieldrand(n) - k` into a signed value, as the game stores it.
    fn signed(&mut self, range: u32, minus: i32) -> i32 {
        self.next(range) as i32 - minus
    }
}

/// What the keywords made (`WORLD_MAN`'s `wordparam` and seeds after `SimGenerateCode`).
#[derive(Clone, Debug, PartialEq)]
pub struct FieldCode {
    pub words: [i32; 3],
    pub server: i32,
    pub volume: i32,
    pub field_type: i32,
    pub dungeon_size: i32,
    pub weather: i32,
    pub ground: i32,
    pub object: i32,
    pub area_level: i32,
    pub enemy_ofs: i32,
    pub item_ofs: i32,
    pub circle_ofs: i32,
    /// `eventAreaNumber`: the event area these keywords open on this server, or 0.
    pub event_area: i32,
    /// The event area's own enemy rank (`info->enemy`, 255 for the keywords'), when there is one.
    pub event_enemy: Option<i32>,
    /// `fieldSeed`: the layout's seed (`WORLD_MAN::GO`), and the three dungeons'.
    pub field_seed: u32,
    pub dungeon_seeds: [u32; 3],
}

/// `CopyWordParam`: the values `from` sets (not 0xFF; `dungeon_size` not 0) onto `to`.
fn copy_word(to: &mut WordParam, from: &WordParam) {
    let set = |t: &mut i32, f: i32| {
        if f != 0xFF {
            *t = f
        }
    };
    set(&mut to.field_type, from.field_type);
    if from.dungeon_size != 0 {
        to.dungeon_size = from.dungeon_size;
    }
    set(&mut to.weather, from.weather);
    set(&mut to.ground, from.ground);
    set(&mut to.object, from.object);
    set(&mut to.area_level, from.area_level);
    set(&mut to.enemy_ofs, from.enemy_ofs);
    set(&mut to.item_ofs, from.item_ofs);
    set(&mut to.circle_ofs, from.circle_ofs);
}

/// `CheckWeather`: a weather the field type can't have falls back.
fn check_weather(field_type: i32, weather: i32) -> i32 {
    match field_type {
        0..=4 if weather > 3 => 0,
        7..=10 if weather > 7 => 0,
        5 | 6 => match weather {
            8 => 4,
            9 => 5,
            w if w > 3 => 0,
            w => w,
        },
        _ => weather,
    }
}

/// `ccCheckEventAreaNum`: the event area these keywords open on `server` (by the words' text), or 0.
fn event_area_of(t: &WorldTables, words: [i32; 3], server: i32) -> i32 {
    let text = |id| t.word(id, None).and_then(|w| w.word.as_deref());
    let (Some(a), Some(b), Some(c)) = (text(words[0]), text(words[1]), text(words[2])) else {
        return 0;
    };
    t.event_areas
        .iter()
        .find(|e| e.word_a.is_some() && e.server == server && e.word_a.as_deref() == Some(a) && e.word_b.as_deref() == Some(b) && e.word_c.as_deref() == Some(c))
        .map_or(0, |e| e.code)
}

/// `ccGetEventAreaInfo`. (The game swaps in another entry for area 71 after a story flag, and for
/// 47 on volume 3 and later: a server has no story flags, so the table's own.)
pub fn event_area_info(t: &WorldTables, code: i32) -> Option<&EventArea> {
    t.event_areas.iter().find(|e| e.code == code)
}

/// The story's choice among an event area's entries (`FindEventAreaInfo`): area 71's stand-in once
/// event 217 is complete, area 47's from Vol. 3. The default: neither.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct StandIns {
    pub alt71: bool,
    pub vol: i32,
}

/// `event_area_info` as a story sees it.
pub fn event_area_info_in(t: &WorldTables, code: i32, s: StandIns) -> Option<&EventArea> {
    t.event_area(code, s.alt71, s.vol)
}

impl FieldCode {
    /// `SimGenerateCode(w0, w1, w2)` on `server`. None when a keyword isn't in the tables.
    pub fn generate(t: &WorldTables, words: [i32; 3], server: i32) -> Option<FieldCode> {
        FieldCode::generate_in(t, words, server, StandIns::default())
    }

    /// `generate` with the story's stand-ins for event areas.
    pub fn generate_in(t: &WorldTables, words: [i32; 3], server: i32, stand: StandIns) -> Option<FieldCode> {
        let mut by_pri = [t.word(words[0], Some(0))?.clone(), t.word(words[1], Some(1))?.clone(), t.word(words[2], Some(2))?.clone()];
        let mut r = FieldRand::new((words[0].wrapping_mul(1_000_000).wrapping_add(words[1] * 1000).wrapping_add(words[2])) as u32);
        let field_seed = r.next(0xFFFF_FFFE);
        let dungeon_seeds = [r.next(0xFFFF_FFFE), r.next(0xFFFF_FFFE), r.next(0xFFFF_FFFE)];
        // the game's insertion sort, lowest priority first
        for i in 1..3 {
            let mut j = i;
            while j > 0 && by_pri[j - 1].pri > by_pri[j].pri {
                by_pri.swap(j - 1, j);
                j -= 1;
            }
        }
        let mut wp = WordParam::default();
        wp.field_type = r.next(11) as i32;
        wp.weather = check_weather(wp.field_type, r.next(10) as i32);
        wp.dungeon_size = r.next(10) as i32 + 1;
        wp.ground = r.next(3) as i32;
        wp.object = r.next(3) as i32;
        wp.area_level = r.next(5) as i32 + 1;
        wp.enemy_ofs = r.signed(20, 9);
        wp.item_ofs = r.signed(20, 9);
        wp.circle_ofs = r.next(3) as i32;
        let [mut top, second, third] = by_pri;
        copy_word(&mut top, &second);
        copy_word(&mut top, &third);
        copy_word(&mut wp, &top);

        let event_area = event_area_of(t, words, server);
        let mut event_enemy = None;
        if event_area != 0 {
            if let Some(info) = event_area_info_in(t, event_area, stand) {
                let set = |t: &mut i32, f: i32| {
                    if f != 0xFF {
                        *t = f
                    }
                };
                set(&mut wp.circle_ofs, info.circle);
                set(&mut wp.enemy_ofs, info.enemy);
                set(&mut wp.item_ofs, info.item);
                set(&mut wp.field_type, info.ty);
                set(&mut wp.weather, info.bgnum);
                event_enemy = Some(info.enemy);
            }
        }
        wp.weather = check_weather(wp.field_type, wp.weather);
        Some(FieldCode {
            words,
            server,
            volume: stand.vol,
            field_type: wp.field_type,
            dungeon_size: wp.dungeon_size,
            weather: wp.weather,
            ground: wp.ground,
            object: wp.object,
            area_level: wp.area_level,
            enemy_ofs: wp.enemy_ofs,
            item_ofs: wp.item_ofs,
            circle_ofs: wp.circle_ofs,
            event_area,
            event_enemy,
            field_seed,
            dungeon_seeds,
        })
    }

    /// An event area's field (`zone` -code: the games' `game->field`), when it is a generated one
    /// (`WORLD_MAN::SetABC`: code past 12, not 126, model 0): its keywords' field on its server,
    /// with the area's overrides. Hand-made maps (model 1) and unknown codes: None.
    pub fn of_event_area(t: &WorldTables, code: i32) -> Option<FieldCode> {
        FieldCode::of_event_area_in(t, code, StandIns::default())
    }

    pub fn of_event_area_in(t: &WorldTables, code: i32, stand: StandIns) -> Option<FieldCode> {
        FieldCode::of_event_words_in(t, code, stand).filter(|_| event_area_info_in(t, code, stand).is_some_and(|i| i.model == 0))
    }

    /// An event area's keywords' code, whether its field is generated or hand-made (an event
    /// dungeon's: its dungeon type comes from the field type).
    pub fn of_event_words(t: &WorldTables, code: i32) -> Option<FieldCode> {
        FieldCode::of_event_words_in(t, code, StandIns::default())
    }

    pub fn of_event_words_in(t: &WorldTables, code: i32, stand: StandIns) -> Option<FieldCode> {
        let info = event_area_info_in(t, code, stand)?;
        if code <= 12 || code == 126 {
            return None;
        }
        let words = [t.event_area_word(info, 0)?.id, t.event_area_word(info, 1)?.id, t.event_area_word(info, 2)?.id];
        FieldCode::generate_in(t, words, info.server, stand).filter(|c| c.event_area == code)
    }

    /// A zone's field: a keyword field's (zone A * 1000000 + B * 1000 + C, on `server`) or an
    /// event area's (zone < 0): a generated field's, or for its dungeons (`dungeon`) any's.
    pub fn of_zone(t: &WorldTables, zone: i32, server: i32, dungeon: bool) -> Option<FieldCode> {
        FieldCode::of_zone_in(t, zone, server, dungeon, StandIns::default())
    }

    /// `of_zone` as a story sees it (an event area's stand-ins).
    pub fn of_zone_in(t: &WorldTables, zone: i32, server: i32, dungeon: bool, stand: StandIns) -> Option<FieldCode> {
        match FieldCode::words_of_zone(zone) {
            Some(w) => FieldCode::generate_in(t, w, server, stand),
            None if dungeon => FieldCode::of_event_words_in(t, -zone, stand),
            None => FieldCode::of_event_area_in(t, -zone, stand),
        }
    }

    /// The keywords of a field's `zone` (A * 1000000 + B * 1000 + C).
    pub fn words_of_zone(zone: i32) -> Option<[i32; 3]> {
        (zone >= 0).then(|| [zone / 1_000_000, zone / 1000 % 1000, zone % 1000])
    }

    /// `GetFieldAttrb`: which of the server's enemy lists the field draws from.
    pub fn attribute(&self) -> usize {
        match self.field_type {
            4 if self.weather > 5 => 4,
            4 => 3,
            5 | 6 => 1,
            7 => 0,
            8 if self.weather > 5 => 4,
            8 => 5,
            9 | 10 if self.weather < 4 => 3,
            9 if self.weather < 6 => 1,
            10 if self.weather < 6 => 5,
            9 | 10 => 4,
            _ => 2,
        }
    }

    /// The enemy list and the rank into it (`ccRegisterDifficultyEnemy`, area 1). An event area
    /// draws from list 6 at its own rank, unless that is 255.
    pub fn enemy_rank(&self) -> (usize, i32) {
        let by_words = (self.area_level - 1) * 25 + 10 + self.enemy_ofs;
        match self.event_enemy {
            Some(e) if self.event_area != 0 => (6, if e == 255 { by_words } else { e }.max(0)),
            _ => (self.attribute(), by_words),
        }
    }

    /// `AreaItem`'s (menu.cpp) start in a box list before `floor + 1` and its `rand() % 5`: an
    /// event area's own item rank, else the keywords' level and offset.
    pub fn item_rank(&self, t: &WorldTables) -> i32 {
        if self.event_area != 0 {
            event_area_info(t, self.event_area).map_or(0, |i| i.item)
        } else {
            (self.area_level - 1) * 25 + 10 + self.item_ofs
        }
    }

    /// `AreaItem(-1, ltype)`: what a box holds, from list `ltype` (0 `ItemBoxList`, 1
    /// `DangerItemBoxList`, 2 `SukaItemBoxList`; a breakable's 3 `areaItemList`; a statue's 4
    /// `idolItemList`, 5 `idolSubItemList`), on `floor` (-1 in a field) with `roll` in 0..5.
    /// None when the list isn't in the tables.
    pub fn box_item<'a>(&self, t: &'a WorldTables, ltype: u8, floor: i32, roll: i32) -> Option<&'a BoxItem> {
        let server = usize::try_from(self.server).ok()?;
        let list = match ltype {
            0 => t.boxes.normal.get(server * 6 + self.attribute())?,
            1 => t.boxes.danger.get(server * 6 + self.attribute())?,
            4 => t.boxes.idol.get(server * 6 + self.attribute())?,
            5 => t.boxes.idol_sub.get(server)?,
            2 => t.boxes.suka.get(server)?,
            _ => t.boxes.area.get(server * 6 + self.attribute())?,
        };
        const LAST: i32 = 129; // kItemDropListLength - 1
        let ofs = (self.item_rank(t) + floor + 1 + roll).min(LAST).max(0) as usize;
        list.get(ofs.min(list.len().checked_sub(1)?))
    }

    /// The field's three enemy kinds (`ccRegisterEnemyList`): a window of three at the rank,
    /// clamped to the list's end. Empty when the server or list isn't in the tables.
    pub fn enemy_kinds(&self, t: &WorldTables) -> Vec<i32> {
        self.enemy_kinds_at(t, 0)
    }

    /// The kinds with `bonus` on the rank: a keyword dungeon's floor F has F + 1, but a forest's
    /// (types 8, 9) none (`ccRegisterDifficultyEnemy`, area 2).
    pub fn enemy_kinds_at(&self, t: &WorldTables, bonus: i32) -> Vec<i32> {
        const RANGE: usize = 3; // ccRegisterEnemyRange
        let (attr, rank) = self.enemy_rank();
        let rank = rank + bonus;
        let Ok(server) = usize::try_from(self.server) else { return Vec::new() };
        let list: &[i32] = if matches!(self.volume, 1 | 2) && attr == 6 && server < EARLY_EVENT_LISTS.len() {
            &EARLY_EVENT_LISTS[server]
        } else {
            let Some(list) = t.enemy_lists.get(server).and_then(|lists| lists.get(attr)) else { return Vec::new() };
            list
        };
        if list.len() < RANGE {
            return list.to_vec();
        }
        let start = (rank.max(0) as usize).min(list.len() - RANGE);
        list[start..start + RANGE].to_vec()
    }
}

#[test]
fn only_early_story_areas_use_their_own_encounters() {
    let mut tables = WorldTables::default();
    tables.words = (0..3).map(|part| (part, vec![WordParam { id: part.into(), ..Default::default() }])).collect();
    tables.enemy_lists = vec![vec![vec![1, 2, 3]; 7]; 4];
    for (server, rank, expected) in [(0, 0, [130, 219, 185]), (1, 41, [38, 186, 36]), (2, 42, [192, 161, 227]), (3, 0, [1, 2, 3])] {
        for vol in 1..=4 {
            let mut field = FieldCode::generate_in(&tables, [0, 1, 2], server, StandIns { vol, ..Default::default() }).unwrap();
            assert_eq!(field.enemy_kinds(&tables), [1, 2, 3]);
            field.event_area = 14;
            field.event_enemy = Some(rank);
            assert_eq!(field.enemy_kinds(&tables), if vol <= 2 { expected } else { [1, 2, 3] });
            if server == 0 && vol <= 2 {
                assert_eq!(field.enemy_kinds_at(&tables, 200), [274, 20, 241]);
            }
        }
    }
}
