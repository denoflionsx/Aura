//! Keyword dungeons' layout (milestone 6a): dungeon.cpp's `Generate` for a dungeon its keywords
//! make (not an event area's hand-made one). Every floor at once, as `WORLD_MAN::GO` does: each
//! floor's rooms grown on an 80 x 80 grid of 750-unit cells from a centre room (`MakeFloor`,
//! `FOOT`), each room's model picked by its doors (`MakeRoom`, the `ROOM_INFO` tables), and the
//! objects its model places that the floor keeps (`SetAllGim`: boxes, circles, the statue, forest
//! spots), all from `fieldrand` seeded with the dungeon's seed.
//!
//! What `Generate` then draws for the first room it shows (`SetRoom`'s lights and objects) and
//! what `EntryGimmick` places after are 6d's.

use crate::dungeon_rooms::*;
use crate::edit_dungeons::{EditDungeon, EditRoom, EDIT_DUNGEONS};
use crate::fieldgen::{FieldCode, FieldRand};
use imoq_data::world::{Marker, RoomModel, WorldTables};

/// Cells per side of a floor's grid (`kDungeonLayoutCells`) and world units per cell.
pub const CELLS: i32 = 80;
pub const CELL_UNITS: f32 = 750.0;
/// Rooms a floor has room for (`kDungeonRoomsPerFloor`); a cell with no room holds this.
pub const ROOMS_PER_FLOOR: usize = 15;
pub const NO_ROOM: u16 = ROOMS_PER_FLOOR as u16;

/// `dungeonData[size]`: {floors, rooms per floor}.
const DUNGEON_DATA: [(i32, i32); 11] = [(2, 5), (2, 5), (2, 7), (3, 7), (3, 9), (4, 7), (4, 9), (4, 11), (5, 7), (5, 9), (5, 11)];

/// One cell of a floor's grid (`MAP_INFO`): a door's side (NSWE 1/2/4/8) on a room's edge, the
/// room through that door, and the room covering it.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Cell {
    pub d: u8,
    pub next: u16,
    pub here: u16,
}

/// What a room's model places that the floor keeps (`StoreGimmickPosition`'s types).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum GimKind {
    /// 0: a box's place (`OBJ_0ppi*`, 4 in 5 kept).
    Box,
    /// 1: a magic circle (`OBJ_0ppm*`).
    Circle,
    /// 2: the statue (`OBJ_0ppg`, `OBJ_o_fountain_l0_`).
    Statue,
    /// 3-6: a forest's spots (`OBJ_0ps0*`-`OBJ_0ps3*`, 7 in 10 kept).
    Forest(u8),
}

/// One of them, on the floor: where (world units) and which way it faces about Z, as `SetAllGim`
/// works each kind's out.
#[derive(Clone, Debug, PartialEq)]
pub struct Gim {
    pub kind: GimKind,
    pub floor: usize,
    pub room: usize,
    pub pos: [f32; 3],
    pub dir: f32,
    /// An event dungeon's own item (`param[1]`): a box's (`SetItemBox`: its edit gimmick's flag)
    /// or a statue's third (`SetIDOL`: its room's `itemID`), as an edit code, four characters
    /// packed as `ccGetItemEditCode` takes them (`E054`: a key item); 0 rolled.
    pub item: u32,
}

/// `ItemCodeFromEditID`: an edit room's `itemID` (category letter << 16, then three digits).
pub fn room_item_code(id: i32) -> u32 {
    let (ty, num) = (id >> 16, id & 0xFFFF);
    let d = |n: i32| (n + b'0' as i32) as u32 & 0xFF;
    ((ty as u32) << 24) | (d(num / 100) << 16) | (d(num % 100 / 10) << 8) | d(num % 10)
}

/// `SetItemBox`'s edit box: its flag (the category letter << 16; the low byte three digits, as
/// the game takes them).
pub fn gim_item_code(flag: i32) -> u32 {
    let (ty, v) = (flag >> 16, flag & 0xFF);
    let d = |n: i32| (n + b'0' as i32) as u32 & 0xFF;
    ((ty as u32) << 24) | (d(v / 100) << 16) | (d(v / 10) << 8) | d(v % 10)
}

/// A room: its model, place and turn, its doors (NSWE 1/2/4/8, 16 the way up, 32 the way down),
/// its size (0 small, 1 medium, 2 large) and its corner cell.
#[derive(Clone, Debug, PartialEq)]
pub struct Room {
    pub model: String,
    pub pos: [f32; 2],
    pub rot: f32,
    pub doors: u8,
    pub size: u8,
    pub cell: [i32; 2],
}

/// One floor: its rooms (room 0 the way in), the way down (None on the last floor), its grid
/// (`cells[x * CELLS + y]`), and where the stairs leave a player (up, down: position and facing).
#[derive(Clone, Debug, PartialEq)]
pub struct Floor {
    pub rooms: Vec<Option<Room>>,
    pub up: usize,
    pub down: Option<usize>,
    pub cells: Vec<Cell>,
    pub start: [Option<([f32; 3], f32)>; 2],
}

impl Floor {
    pub fn cell(&self, x: i32, y: i32) -> Option<&Cell> {
        (0..CELLS).contains(&x).then_some(()).and((0..CELLS).contains(&y).then(|| &self.cells[(x * CELLS + y) as usize]))
    }
}

/// A keyword dungeon's layout.
#[derive(Clone, Debug, PartialEq)]
pub struct Dungeon {
    /// The dungeon type (`SetDungeonTypeFromField`): 0-3 the four looks, 8 a forest.
    pub ty: u8,
    /// What it was made for: which of the field's dungeons, and the player's volume.
    pub index: usize,
    pub volume: i32,
    pub floors: Vec<Floor>,
    /// The statue's room (the last floor's, or a forest's lake), if one was made.
    pub statue: Option<(usize, usize)>,
    pub gims: Vec<Gim>,
    /// The breakables' spots (`EntryBreakObject`: barrels, pots, bodies and eggs at each room's
    /// `OBJ_0pr2*`, `OBJ_0pr4*`-`OBJ_0pr7*`), which each player's game puts there on every
    /// entry into the room; none in a forest. Their kind is `Box` (no kind of their own).
    pub breaks: Vec<Gim>,
    /// `fieldrand` after it (what `SetRoom` and `EntryGimmick` go on drawing from).
    pub rand: FieldRand,
}

/// The dungeon type a keyword field's dungeon `index` has (0; field type 4 also has a 1):
/// `SetDungeonTypeFromField` for no event area.
pub fn dungeon_type(field_type: i32, index: usize) -> Option<u8> {
    Some(match (field_type, index) {
        (0, 0) | (9, 0) => 2,
        (1, 0) | (5, 0) | (6, 0) => 1,
        (2, 0) | (3, 0) | (8, 0) => 3,
        (4, 0) => 8,
        (4, 1) => 2,
        (_, 0) => 0,
        _ => return None,
    })
}

const ROOM_SIZE: [i32; 3] = [4, 8, 16];
const DOOR: [i32; 3] = [1, 3, 7];
const DIREC: [u8; 4] = [1, 2, 4, 8];
const R_DIREC: [u8; 4] = [2, 1, 8, 4];
const UNUSED: u8 = 0x80;

struct Ctx<'a> {
    rand: FieldRand,
    /// `volumeNum == 1 && server 0 or 1`: the bigger rooms' odds and tables.
    big: bool,
    /// `volumeNum != 1 && server >= 2`: large rooms mostly made medium.
    small: bool,
    /// `dungeonLevelNum`.
    levels: i32,
    t: &'a WorldTables,
}

impl Ctx<'_> {
    /// `ChooseRoomSize`.
    fn room_size(&mut self) -> u8 {
        let s = self.rand.next(100);
        if self.big {
            if s < 20 {
                0
            } else if s < 50 {
                2
            } else {
                1
            }
        } else if s < 20 {
            0
        } else if s < 40 {
            2
        } else {
            1
        }
    }
}

struct Grid {
    cells: Vec<Cell>,
}

impl Grid {
    fn new() -> Grid {
        Grid { cells: vec![Cell { d: 0, next: NO_ROOM, here: NO_ROOM }; (CELLS * CELLS) as usize] }
    }
    fn contains(x: i32, y: i32) -> bool {
        (0..CELLS).contains(&x) && (0..CELLS).contains(&y)
    }
    fn at(&mut self, x: i32, y: i32) -> &mut Cell {
        &mut self.cells[(x * CELLS + y) as usize]
    }
    fn get(&self, x: i32, y: i32) -> Cell {
        self.cells[(x * CELLS + y) as usize]
    }
    /// The two cells of a room's door on side `d` (NSWE 1/2/4/8) take `mark`.
    fn mark_door(&mut self, x: i32, y: i32, size: u8, d: u8, mark: u8) {
        let (door, rs) = (DOOR[size as usize], ROOM_SIZE[size as usize]);
        let cells = match d {
            1 => [(x + door, y), (x + door + 1, y)],
            2 => [(x + door, y + rs - 1), (x + door + 1, y + rs - 1)],
            4 => [(x, y + door), (x, y + door + 1)],
            _ => [(x + rs - 1, y + door), (x + rs - 1, y + door + 1)],
        };
        for (cx, cy) in cells {
            self.at(cx, cy).d = mark;
        }
    }
}

/// A room growing (`FOOT`).
struct Foot {
    x: i32,
    y: i32,
    size: u8,
    live: bool,
    direc: u8,
    exit_num: u32,
    exit_size: [u8; 4],
    next: [(i32, i32); 4],
    pos: [f32; 2],
}

impl Foot {
    /// The first room, at the grid's centre.
    fn first(c: &mut Ctx, g: &mut Grid) -> Foot {
        c.rand.next(1000); // (unused: keeps the sequence)
        let mut size = c.room_size();
        if c.small && size == 2 && c.rand.next(100) > 30 {
            size = 1;
        }
        let rs = ROOM_SIZE[size as usize];
        let (x, y) = (CELLS / 2 - rs / 2, CELLS / 2 - rs / 2);
        let mut f = Foot { x, y, size, live: true, direc: 2, exit_num: 1, exit_size: [UNUSED; 4], next: [(0, 0); 4], pos: [CELL_UNITS * (x + rs / 2) as f32, CELL_UNITS * (y + rs / 2) as f32] };
        f.exit_size[1] = c.room_size();
        for j in y..y + rs {
            for i in x..x + rs {
                g.at(i, j).here = 0;
            }
        }
        g.mark_door(x, y, size, 2, 2);
        f
    }

    /// A room grown from another's exit, entered through its side `from`.
    fn grown(c: &mut Ctx, g: &mut Grid, level: i32, n: u16, x: i32, y: i32, size: u8, from: u8) -> Foot {
        let rs = ROOM_SIZE[size as usize];
        for j in y..y + rs {
            for i in x..x + rs {
                g.at(i, j).here = n;
            }
        }
        let mut f = Foot { x, y, size, live: true, direc: 0, exit_num: 0, exit_size: [UNUSED; 4], next: [(0, 0); 4], pos: [CELL_UNITS * (x + rs / 2) as f32, CELL_UNITS * (y + rs / 2) as f32] };
        loop {
            f.exit_num = (c.rand.next(4000) / 1000).max(1);
            f.exit_size = [UNUSED; 4];
            let mut i = f.exit_num;
            while i > 0 {
                let k = c.rand.next(400) / 4; // (only 0-3 take; the rest draw again)
                if k < 4 && f.direc & DIREC[k as usize] == 0 {
                    f.direc |= DIREC[k as usize];
                    f.exit_size[k as usize] = c.room_size();
                    i -= 1;
                }
            }
            if f.direc & from != 0 {
                f.exit_size[DIREC.iter().position(|&b| b == from).unwrap()] = UNUSED;
                f.direc -= from;
                f.exit_num -= 1;
                if f.exit_num == 0 {
                    continue;
                }
            }
            break;
        }
        if level == c.levels - 1 {
            for e in f.exit_size.iter_mut().filter(|e| **e != UNUSED) {
                *e = 1;
            }
        }
        if [1, 2, 4, 8].contains(&from) {
            g.mark_door(x, y, size, from, from);
        }
        f
    }

    /// `FOOT::Move`: whether a room fits beyond exit `d` (0-3); with `mark`, its door is marked.
    fn fits(&mut self, g: &mut Grid, d: usize, mark: bool) -> bool {
        if self.exit_size[d] == UNUSED {
            return false;
        }
        let rs = ROOM_SIZE[self.size as usize];
        let loop_size = ROOM_SIZE[self.exit_size[d] as usize];
        let ofs = match (self.exit_size[d], self.size) {
            (0, 0) => 0,
            (0, 1) => 2,
            (0, _) => 6,
            (1, 0) => -2,
            (1, 1) => 0,
            (1, _) => 4,
            (_, 0) => -6,
            (_, 1) => -4,
            _ => 0,
        };
        let (nx, ny) = match d {
            0 => (self.x + ofs, self.y - loop_size),
            1 => (self.x + ofs, self.y + rs),
            2 => (self.x - loop_size, self.y + ofs),
            _ => (self.x + rs, self.y + ofs),
        };
        self.next[d] = (nx, ny);
        if !Grid::contains(nx, ny) {
            return false;
        }
        for j in ny..ny + loop_size {
            for i in nx..nx + loop_size {
                if !Grid::contains(i, j) || g.get(i, j).here != NO_ROOM {
                    return false;
                }
            }
        }
        if mark {
            g.mark_door(self.x, self.y, self.size, DIREC[d], DIREC[d]);
        }
        true
    }

    /// `FOOT::CheckDirection`: the doors that meet a neighbour's (each door's cells learn the
    /// room beyond).
    fn doors(&self, g: &mut Grid) -> u8 {
        let (rs, door) = (ROOM_SIZE[self.size as usize], DOOR[self.size as usize]);
        let (x, y) = (self.x, self.y);
        let mut d = 0;
        if y - 1 > 0 && g.get(x + door, y).d != 0 && g.get(x + door, y - 1).d != 0 && g.get(x + door + 1, y - 1).d != 0 {
            let h = g.get(x + door, y - 1).here;
            g.at(x + door, y).next = h;
            g.at(x + door + 1, y).next = h;
            d |= 1;
        }
        if y + rs < CELLS && g.get(x + door, y + rs - 1).d != 0 && g.get(x + door, y + rs).d != 0 && g.get(x + door + 1, y + rs).d != 0 {
            g.at(x + door, y + rs - 1).next = g.get(x + door, y + rs).here;
            g.at(x + door + 1, y + rs - 1).next = g.get(x + door + 1, y + rs).here;
            d |= 2;
        }
        if x - 1 > 0 && g.get(x, y + door).d != 0 && g.get(x - 1, y + door).d != 0 && g.get(x - 1, y + door + 1).d != 0 {
            g.at(x, y + door).next = g.get(x - 1, y + door).here;
            g.at(x, y + door + 1).next = g.get(x - 1, y + door + 1).here;
            d |= 4;
        }
        if x + rs < CELLS && g.get(x + rs - 1, y + door).d != 0 && g.get(x + rs, y + door).d != 0 && g.get(x + rs, y + door + 1).d != 0 {
            g.at(x + rs - 1, y + door).next = g.get(x + rs, y + door).here;
            g.at(x + rs - 1, y + door + 1).next = g.get(x + rs, y + door + 1).here;
            d |= 8;
        }
        d
    }
}

/// The `ROOM_INFO` table `MakeFloor` takes for a room of `size` in a dungeon of type `ty`.
fn room_table(ty: u8, size: u8, big: bool) -> Option<&'static [RoomInfo]> {
    Some(match (size, ty) {
        (0, 0) => &SROOM_INFOA,
        (0, 4) => &SROOM_INFOE0,
        (0, 1) => &SROOM_INFOB,
        (0, 5) => &SROOM_INFOE1,
        (0, 2) => &SROOM_INFOC,
        (0, 6) => &SROOM_INFOE2,
        (0, 3) => &SROOM_INFO4,
        (0, 7) => &SROOM_INFOE4,
        (0, 8) | (0, 9) => &SROOM_INFOX,
        (1, 0) => &MROOM_INFOA,
        (1, 4) => &MROOM_INFOE0,
        (1, 1) => &MROOM_INFOB,
        (1, 5) => &MROOM_INFOE1,
        (1, 2) => &MROOM_INFOC,
        (1, 6) => &MROOM_INFOE2,
        (1, 3) => &MROOM_INFO4,
        (1, 7) => &MROOM_INFOE4,
        (1, 8) | (1, 9) => &MROOM_INFOX,
        (2, 0) if big => &LROOM_INFOA,
        (2, 0) => &LROOM_INFOA_2,
        (2, 4) => &LROOM_INFOE0,
        (2, 1) if big => &LROOM_INFOB,
        (2, 1) => &LROOM_INFOB_2,
        (2, 5) => &LROOM_INFOE1,
        (2, 2) if big => &LROOM_INFOC,
        (2, 2) => &LROOM_INFOC_2,
        (2, 6) => &LROOM_INFOE2,
        (2, 3) if big => &LROOM_INFO4,
        (2, 3) => &LROOM_INFO4_2,
        (2, 7) => &LROOM_INFOE4,
        (2, 8) | (2, 9) => &LROOM_INFOX,
        _ => return None,
    })
}

/// The statue room's model by dungeon type (`symroom`).
const SYM_ROOM: [&str; 10] = ["ANM_sd1m0n90", "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd1m0n90", "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd4m0n80", "ANM_sd4m0n80"];

/// A marker's matrix in the room's space: scale, then the rotation (X, Y, Z in degrees, applied
/// X first), then the position (rows are the axes, as the game's `lwMatrix`).
fn marker_matrix(m: &Marker) -> [[f32; 3]; 4] {
    let r = m.rot.map(|d| d.to_radians());
    let (sx, cx, sy, cy, sz, cz) = (r[0].sin(), r[0].cos(), r[1].sin(), r[1].cos(), r[2].sin(), r[2].cos());
    // sceVu0RotMatrix post-multiplies Z, then Y, then X onto the scale: v * S * Rz * Ry * Rx
    let rx = [[1.0, 0.0, 0.0], [0.0, cx, sx], [0.0, -sx, cx]];
    let ry = [[cy, 0.0, -sy], [0.0, 1.0, 0.0], [sy, 0.0, cy]];
    let rz = [[cz, sz, 0.0], [-sz, cz, 0.0], [0.0, 0.0, 1.0]];
    let mul = |a: [[f32; 3]; 3], b: [[f32; 3]; 3]| {
        let mut o = [[0.0f32; 3]; 3];
        for i in 0..3 {
            for j in 0..3 {
                o[i][j] = (0..3).map(|k| a[i][k] * b[k][j]).sum();
            }
        }
        o
    };
    let rot = mul(mul(rz, ry), rx);
    [[rot[0][0] * m.scale[0], rot[0][1] * m.scale[0], rot[0][2] * m.scale[0]], [rot[1][0] * m.scale[1], rot[1][1] * m.scale[1], rot[1][2] * m.scale[1]], [rot[2][0] * m.scale[2], rot[2][1] * m.scale[2], rot[2][2] * m.scale[2]], m.pos]
}

/// A point in a marker's space (`v * lwMatrix`) to the floor: through the marker, then the room
/// (turned by `rot` about Z, at `at`).
fn to_floor(m: &[[f32; 3]; 4], v: [f32; 3], at: [f32; 2], rot: f32) -> [f32; 3] {
    let local = [0, 1, 2].map(|j| v[0] * m[0][j] + v[1] * m[1][j] + v[2] * m[2][j] + m[3][j]);
    let (s, c) = rot.sin_cos();
    [at[0] + local[0] * c - local[1] * s, at[1] + local[0] * s + local[1] * c, local[2]]
}

/// The door each doorway (`OBJ_0pae0_*`) of a type's rooms gets (`DUNGEON` door setup).
const DOOR_ANIM: [&str; 10] = ["ANM_sd1ae0_a", "ANM_sd2ae0_a", "ANM_sd3ae0_a", "ANM_sd5ae0_a", "ANM_sd1ae0_a", "ANM_sd2ae0_a", "ANM_sd3ae0_a", "ANM_sd5ae0_a", "ANM_sd4ae0_a", "ANM_sd4ae0_a"];

fn det3(m: &[[f32; 3]; 4]) -> f32 {
    m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])
}

/// A point through a marker's matrix (`v * lwMatrix`).
fn through(m: &[[f32; 3]; 4], v: [f32; 3]) -> [f32; 3] {
    [0, 1, 2].map(|j| v[0] * m[0][j] + v[1] * m[1][j] + v[2] * m[2][j] + m[3][j])
}

impl Dungeon {
    /// `Generate` for keyword field `code`'s dungeon `index` (0, or 1 for field type 4's second),
    /// for a player on volume `volume` (1-4: the room-size odds). None for an event area's (they
    /// are hand-made), or when the tables lack the room lists.
    pub fn generate(t: &WorldTables, code: &FieldCode, index: usize, volume: i32) -> Option<Dungeon> {
        if code.event_area != 0 {
            return None;
        }
        Dungeon::generate_typed(t, code, index, volume, dungeon_type(code.field_type, index)?)
    }

    /// Any field's dungeon `index` (7e2c): an event area's hand-made one (`EditDungeon`), or the
    /// one its keywords make (a keyword field's; an event forest's first). `unhacked` is event
    /// flag 314.62 of the story the games there follow (event areas' dungeons in their usual look).
    pub fn of_field(t: &WorldTables, code: &FieldCode, index: usize, volume: i32, unhacked: bool) -> Option<Dungeon> {
        if code.event_area == 0 {
            return Dungeon::generate(t, code, index, volume);
        }
        let ty = event_dungeon_type(t, code, index, unhacked)?;
        match edit_dungeon(code.event_area, index).filter(|_| !(code.field_type == 4 && index == 0)) {
            Some(e) => Some(Dungeon::event(t, e, index, volume, ty)),
            None => Dungeon::generate_typed(t, code, index, volume, ty),
        }
    }

    fn generate_typed(t: &WorldTables, code: &FieldCode, index: usize, volume: i32, ty: u8) -> Option<Dungeon> {
        if t.room_lists.is_empty() {
            return None;
        }
        let size = if code.dungeon_size > 10 { 1 } else { code.dungeon_size.max(0) } as usize;
        let (mut levels, room_num) = DUNGEON_DATA[size];
        if code.words[0] == 131 && ty != 8 && ty != 9 {
            levels = 4;
        }
        let floors_made = if ty == 8 || ty == 9 { 1 } else { levels };
        let server = code.server;
        let mut c = Ctx { rand: FieldRand::new(code.dungeon_seeds[index.min(2)]), big: volume == 1 && (server == 0 || server == 1), small: volume != 1 && server >= 2, levels, t };
        let mut d = Dungeon { ty, index, volume, floors: Vec::new(), statue: None, gims: Vec::new(), breaks: Vec::new(), rand: FieldRand::new(0) };
        let mut sym = false;
        for level in 0..floors_made {
            let mut rooms = (room_num + c.rand.next(5) as i32) as usize;
            if rooms >= ROOMS_PER_FLOOR {
                rooms = ROOMS_PER_FLOOR - 3;
            }
            let f = make_floor(&mut c, &mut d, level, rooms, &mut sym);
            d.floors.push(f);
        }
        d.rand = c.rand;
        Some(d)
    }
}

/// The event dungeon (`FindEditDungeon`) of event area `ev`'s dungeon `index`.
pub fn edit_dungeon(ev: i32, index: usize) -> Option<&'static EditDungeon> {
    EDIT_DUNGEONS.iter().find(|e| e.ev == ev && e.index == index as i32)
}

/// `SetDungeonTypeFromField` for an event area's dungeon `index`; `unhacked` is event flag 314.62.
pub fn event_dungeon_type(t: &WorldTables, code: &FieldCode, index: usize, unhacked: bool) -> Option<u8> {
    let ev = code.event_area;
    let special = |hacked: bool| {
        Some(match ev {
            21 => [2, 6][hacked as usize],
            18 => [0, 4][hacked as usize],
            16 | 91 => [3, 7][hacked as usize],
            66 => [1, 5][hacked as usize],
            120 => 3,
            _ => return None,
        })
    };
    if let Some(ty) = special(!unhacked) {
        return (index == 0).then_some(ty);
    }
    if unhacked {
        return dungeon_type(code.field_type, index);
    }
    let three = crate::fieldgen::event_area_info(t, ev).is_some_and(|i| i.flag == 3);
    let pick = |usual: u8, other: u8| if three { other } else { usual };
    Some(match (code.field_type, index) {
        (0, 0) | (9, 0) => pick(2, 6),
        (1, 0) | (5, 0) | (6, 0) => pick(1, 5),
        (2, 0) | (3, 0) | (8, 0) => pick(3, 7),
        (4, 0) => pick(8, 9),
        (4, 1) => pick(2, 6),
        (7, 0) | (10, 0) => pick(0, 4),
        (_, 0) => 4,
        _ => return None,
    })
}

/// A room's model: the dungeon type's archive's, else a special room's (an event archive's).
fn room_model<'a>(t: &'a WorldTables, ty: u8, name: &str) -> Option<&'a RoomModel> {
    t.dungeon_rooms.get(ty as usize).and_then(|a| a.get(name)).or_else(|| t.event_rooms.get(name))
}

/// A special room's model (`MakeRoom` for an edit room of type 25-35), for event area `ev`.
fn special_room(ty: i32, ev: i32) -> Option<&'static str> {
    Some(match ty {
        25 if ev == 23 => "ANM_se1_3_1a",
        25 if ev == 25 => "ANM_se1_4_1a",
        28 => "ANM_se1_4_1a",
        26 => "ANM_se1_7sh2a",
        35 => "ANM_se3_5_2a",
        29 => "ANM_se2_2_1a",
        30 => "ANM_se3_1_1a",
        31 => "ANM_se3_3_1a",
        32 => "ANM_se4_2_1a",
        33 => "ANM_se4_6_1a",
        _ => return None,
    })
}

/// Whether an edit room's type has no model (`MakeRoom` leaves it to the event: 16-24, 34).
fn modelless(ty: i32) -> bool {
    (16..=24).contains(&ty) || ty == 34
}

impl Dungeon {
    /// An event area's dungeon from its edit data: `MakeRealMap` for each floor's grid, then
    /// `MakeFloor`'s event branch (`MakeRoom(ROOMDATA*)` with the event room tables), then the
    /// edit gimmicks' boxes and circles (`SetItemBox`, `SetMagicCircle`). Nothing is drawn: a
    /// room's model is its type's (`ROOMDATA.type`), and its markers' boxes and forest spots are
    /// all kept (the game's draws aren't known here, so a box it shows is always one the server
    /// has).
    pub fn event(t: &WorldTables, e: &EditDungeon, index: usize, volume: i32, ty: u8) -> Dungeon {
        let mut d = Dungeon { ty, index, volume, floors: Vec::new(), statue: None, gims: Vec::new(), breaks: Vec::new(), rand: FieldRand::new(0) };
        let floors = e.rooms.iter().map(|r| r.floor + 1).max().unwrap_or(0).max(0) as usize;
        for level in 0..floors {
            let here: Vec<&EditRoom> = e.rooms.iter().filter(|r| r.floor == level as i32).collect();
            let n = here.iter().map(|r| r.index as usize + 1).max().unwrap_or(0);
            let down = if level + 1 != floors { here.iter().filter(|r| r.dirc & 32 != 0).map(|r| r.index as usize).last() } else { None };
            let mut g = Grid::new();
            for r in &here {
                real_map(&mut g, r);
            }
            let mut floor = Floor { rooms: vec![None; n], up: 0, down, cells: Vec::new(), start: [None, None] };
            for r in &here {
                event_room(t, &mut d, &mut floor, e, level, r);
            }
            floor.cells = g.cells;
            d.floors.push(floor);
        }
        // `SetItemBox` and `SetMagicCircle`: the edit gimmicks' boxes (type 0) and circles (1)
        for gm in e.gims {
            let (Ok(floor), Ok(room)) = (usize::try_from(gm.floor), usize::try_from(gm.index)) else { continue };
            let dir = [0.0, std::f32::consts::PI, std::f32::consts::FRAC_PI_2, -std::f32::consts::FRAC_PI_2].get(gm.direc as usize).copied().unwrap_or(0.0);
            let (x, y) = (gm.x as f32, gm.y as f32);
            match gm.ty {
                0 => d.gims.push(Gim { kind: GimKind::Box, floor, room, pos: [x, y, 250.0], dir, item: if gm.flag != 0 { gim_item_code(gm.flag) } else { 0 } }),
                1 => d.gims.push(Gim { kind: GimKind::Circle, floor, room, pos: [x, y, 0.0], dir: 0.0, item: 0 }),
                _ => {}
            }
        }
        d
    }
}

/// `MakeRealMap` for one edit room: its cells, and its doors' cells with the room through each.
fn real_map(g: &mut Grid, r: &EditRoom) {
    let (door, size) = match r.size {
        0 => (1, 4),
        1 => (3, 8),
        2 => (7, 16),
        _ => (0, 0),
    };
    for j in 0..size {
        for k in 0..size {
            if Grid::contains(r.x + j, r.y + k) {
                g.at(r.x + j, r.y + k).here = r.index as u16;
            }
        }
    }
    let doors = [(1, r.x + door, r.y, (1, 0)), (2, r.x + door, r.y + size - 1, (1, 0)), (4, r.x, r.y + door, (0, 1)), (8, r.x + size - 1, r.y + door, (0, 1))];
    for (i, (bit, x, y, (dx, dy))) in doors.into_iter().enumerate() {
        if r.dirc & bit != 0 {
            for s in 0..2 {
                if Grid::contains(x + dx * s, y + dy * s) {
                    let c = g.at(x + dx * s, y + dy * s);
                    c.d = bit as u8;
                    c.next = r.next[i] as u16;
                }
            }
        }
    }
}

/// `MakeRoom(ROOMDATA*)`: an edit room's model (by its type), place and turn, its stairs' starts,
/// and `SetAllGim`.
fn event_room(t: &WorldTables, d: &mut Dungeon, floor: &mut Floor, e: &EditDungeon, level: usize, r: &EditRoom) {
    let ev = e.ev;
    let idx = r.index as usize;
    let size = if r.ty >= 16 { 16 } else { [4, 8, 16].get(r.size as usize).copied().unwrap_or(0) };
    let pos = [CELL_UNITS * (r.x + size / 2) as f32, CELL_UNITS * (r.y + size / 2) as f32];
    let info: &[RoomInfo] = match (d.ty % 4, r.size) {
        (0, 0) => &SROOM_INFOE0,
        (0, 1) => &MROOM_INFOE0,
        (0, _) => &LROOM_INFOE0,
        (1, 0) => &SROOM_INFOE1,
        (1, 1) => &MROOM_INFOE1,
        (1, _) => &LROOM_INFOE1,
        (2, 0) => &SROOM_INFOE2,
        (2, 1) => &MROOM_INFOE2,
        (2, _) => &LROOM_INFOE2,
        (_, 0) => &SROOM_INFOE4,
        (_, 1) => &MROOM_INFOE4,
        _ => &LROOM_INFOE4,
    };
    if d.ty >= 8 || !(0..=2).contains(&r.size) {
        return; // (`MakeFloor`'s event branch has no tables for a forest)
    }
    let doors = r.dirc as u8;
    let Some(row) = info.iter().find(|row| row.exit == doors) else { return };
    let listed = |i: usize| t.room_lists.get(row.list).and_then(|l| l.get(i)).cloned().unwrap_or_default();
    let model = match r.ty {
        0..=5 => listed(r.ty as usize),
        12 | 13 => listed(0),
        14 => {
            d.statue = Some((level, idx));
            SYM_ROOM[d.ty as usize].to_string()
        }
        ty if modelless(ty) => String::new(),
        ty if ty >= 25 => special_room(ty, ev).unwrap_or_default().to_string(),
        _ => listed(0),
    };
    let room = Room { model, pos, rot: row.r, doors, size: r.size as u8, cell: [r.x, r.y] };
    if modelless(r.ty) {
        // (the event's own: no model, nothing placed; its place kept)
        floor.rooms[idx] = Some(Room { rot: 0.0, ..room });
        return;
    }
    let empty = RoomModel::default();
    let m = room_model(t, d.ty, &room.model).unwrap_or(&empty);
    let face = |r: f32| if r == 0.0 { std::f32::consts::PI } else if r == std::f32::consts::PI { 0.0 } else { -r };
    for (bit, k) in [(16u8, 0usize), (32, 1)] {
        if doors & bit != 0 {
            if let Some(p) = m.markers("OBJ_0ppp", true).next() {
                floor.start[k] = Some((to_floor(&marker_matrix(p), [0.0; 3], room.pos, room.rot), face(room.rot)));
            }
        }
    }
    // `CheckEntryItemBox` and `CheckEntryCircle` with edit data: none in a room with an event
    // point or an edit gimmick (a circle where the only ones are boxes); else a box is drawn
    // (not known here: kept) and a circle kept
    let event_point = r.event_flag != 0;
    let gims: Vec<i32> = e.gims.iter().filter(|g| g.floor == level as i32 && g.index == r.index).map(|g| g.ty).collect();
    let before = d.gims.len();
    set_all_gim(d, m, &room, level, idx, &mut |kind| match kind {
        GimKind::Box => !event_point && !gims.iter().any(|t| (0..=4).contains(t)),
        GimKind::Circle => !event_point && !gims.iter().any(|t| (1..=4).contains(t)),
        _ => true,
    });
    // (`SetIDOL` in an event area: a statue gives its room's item as its third, S61's Spiral Edge)
    if r.item_id != 0 {
        for g in d.gims[before..].iter_mut().filter(|g| g.kind == GimKind::Statue) {
            g.item = room_item_code(r.item_id);
        }
    }
    floor.rooms[idx] = Some(room);
}

/// `MakeFloor` for a keyword dungeon.
fn make_floor(c: &mut Ctx, d: &mut Dungeon, level: i32, rooms: usize, sym: &mut bool) -> Floor {
    let (mut g, mut feet) = 'retry: loop {
        let mut g = Grid::new();
        let mut feet: Vec<Foot> = vec![Foot::first(c, &mut g)];
        let mut cnt = 0;
        'grow: loop {
            cnt += 1;
            if rooms * 2 < cnt {
                continue 'retry;
            }
            let mut i = 0;
            while i < feet.len() {
                if feet[i].live {
                    for j in 0..4 {
                        if feet[i].exit_size[j] != UNUSED && !feet[i].fits(&mut g, j, false) {
                            feet[i].exit_size[j] = UNUSED;
                            feet[i].direc = feet[i].direc.wrapping_sub(DIREC[j]);
                        }
                    }
                    for k in 0..4 {
                        if feet[i].exit_size[k] == UNUSED {
                            continue;
                        }
                        if feet[i].fits(&mut g, k, true) {
                            feet[i].live = false;
                            let n = feet.len() as u16;
                            let (nx, ny) = feet[i].next[k];
                            let s = feet[i].exit_size[k];
                            let f = Foot::grown(c, &mut g, level, n, nx, ny, s, R_DIREC[k]);
                            feet.push(f);
                        }
                        if feet.len() == rooms {
                            break 'grow;
                        }
                    }
                }
                i += 1;
            }
        }
        if feet.iter().take(rooms).filter(|f| f.exit_num == 1).count() < 2 {
            continue 'retry;
        }
        break (g, feet);
    };
    let up = 0;
    let mut down = None;
    if level != c.levels - 1 {
        while down.is_none() {
            for (i, f) in feet.iter().enumerate().take(rooms) {
                let doors = f.doors(&mut g);
                if [1, 2, 4, 8].contains(&doors) && c.rand.next(100) > 90 && i != up {
                    down = Some(i);
                }
            }
        }
    }
    let mut floor = Floor { rooms: vec![None; rooms], up, down, cells: Vec::new(), start: [None, None] };
    for i in 0..rooms {
        let Some(info) = room_table(d.ty, feet[i].size, c.big) else { continue };
        make_room(c, d, &mut floor, &mut g, &mut feet[i], level as usize, i, info, sym);
    }
    floor.cells = g.cells;
    floor
}

/// `MakeRoom` and `SetAllGim` for a keyword dungeon's room.
#[allow(clippy::too_many_arguments)]
fn make_room(c: &mut Ctx, d: &mut Dungeon, floor: &mut Floor, g: &mut Grid, foot: &mut Foot, level: usize, idx: usize, info: &[RoomInfo], sym: &mut bool) {
    let mut doors = foot.doors(g);
    if idx == floor.up {
        doors |= 16;
    }
    if Some(idx) == floor.down {
        doors |= 32;
    }
    let t = c.t;
    let Some(row) = info.iter().find(|r| r.exit == doors) else { return };
    let r = c.rand.next(row.num) as usize;
    let exits = (doors & 15).count_ones();
    let forest = d.ty == 8 || d.ty == 9;
    let statue = doors & 48 == 0 && exits == 1 && foot.size == 1 && !*sym && (forest || level as i32 == c.levels - 1);
    let model = if statue {
        *sym = true;
        d.statue = Some((level, idx));
        SYM_ROOM[d.ty as usize].to_string()
    } else {
        t.room_lists.get(row.list).and_then(|l| l.get(r)).cloned().unwrap_or_default()
    };
    let room = Room { model, pos: foot.pos, rot: row.r, doors, size: foot.size, cell: [foot.x, foot.y] };
    let empty = RoomModel::default();
    let m = t.dungeon_rooms.get(d.ty as usize).and_then(|a| a.get(&room.model)).unwrap_or(&empty);
    // the stairs' starts (`OBJ_0ppp`), facing into the room
    let face = |r: f32| if r == 0.0 { std::f32::consts::PI } else if r == std::f32::consts::PI { 0.0 } else { -r };
    for (bit, k) in [(16u8, 0usize), (32, 1)] {
        if doors & bit != 0 {
            if forest && bit == 16 {
                floor.start[0] = Some(([room.pos[0], room.pos[1], 0.0], face(room.rot)));
            } else if let Some(p) = m.markers("OBJ_0ppp", true).next() {
                floor.start[k] = Some((to_floor(&marker_matrix(p), [0.0; 3], room.pos, room.rot), face(room.rot)));
            }
        }
    }
    set_all_gim(d, m, &room, level, idx, &mut |kind| match kind {
        GimKind::Box => c.rand.next(100) >= 20,
        GimKind::Circle => true,
        _ => c.rand.next(100) > 30,
    });
    floor.rooms[idx] = Some(room);
}

/// `SetAllGim` for a room: the boxes, circles, statue and forest spots its model's markers place
/// (`keep(kind)`: whether one is kept, `CheckEntryItemBox` and `CheckEntryCircle`, drawing as they
/// do), and its breakables.
fn set_all_gim(d: &mut Dungeon, m: &RoomModel, room: &Room, level: usize, idx: usize, keep: &mut dyn FnMut(GimKind) -> bool) {
    let mut put = |kind: GimKind, mk: &Marker, ofs: [f32; 3], kept: bool| {
        let mx = marker_matrix(mk);
        let pos = to_floor(&mx, ofs, room.pos, room.rot);
        let ahead = to_floor(&mx, [0.0, -150.0, 0.0], room.pos, room.rot);
        let dir = match kind {
            // atan2(dx, -dy) of the point 150 ahead
            GimKind::Box => (ahead[0] - pos[0]).atan2(-(ahead[1] - pos[1])),
            // the game's atan2 of the absolute point (as retail, though it looks like a slip)
            GimKind::Circle => ahead[0].atan2(ahead[1]),
            // `MatrixZDirection`: where the marker's X axis points
            _ => {
                let (o, x) = (to_floor(&mx, [0.0; 3], room.pos, room.rot), to_floor(&mx, [1.0, 0.0, 0.0], room.pos, room.rot));
                (x[1] - o[1]).atan2(x[0] - o[0])
            }
        };
        if kept {
            d.gims.push(Gim { kind, floor: level, room: idx, pos, dir, item: 0 });
        }
    };
    for mk in m.markers("OBJ_0ppi", false) {
        let k = keep(GimKind::Box);
        put(GimKind::Box, mk, [0.0; 3], k);
    }
    for mk in m.markers("OBJ_0ppm", false) {
        let k = keep(GimKind::Circle);
        put(GimKind::Circle, mk, [0.0; 3], k);
    }
    for mk in m.markers("OBJ_0ppg", true).chain(m.markers("OBJ_o_fountain_l0_", true)) {
        put(GimKind::Statue, mk, [0.0; 3], true);
    }
    for (k, (prefix, ofs)) in [("OBJ_0ps0", [0.0, -400.0, 0.0]), ("OBJ_0ps1", [-200.0, -100.0, 150.0]), ("OBJ_0ps2", [0.0, 0.0, 150.0]), ("OBJ_0ps3", [0.0, -150.0, 0.0])].into_iter().enumerate() {
        for mk in m.markers(prefix, false) {
            let kept = keep(GimKind::Forest(3 + k as u8));
            put(GimKind::Forest(3 + k as u8), mk, ofs, kept);
        }
    }
    // `EntryBreakObject` (on each entry, not here: no draw now)
    if d.ty != 8 && d.ty != 9 {
        for prefix in ["OBJ_0pr2", "OBJ_0pr4", "OBJ_0pr5", "OBJ_0pr6", "OBJ_0pr7"] {
            for mk in m.markers(prefix, false) {
                let pos = to_floor(&marker_matrix(mk), [0.0; 3], room.pos, room.rot);
                d.breaks.push(Gim { kind: GimKind::Box, floor: level, room: idx, pos, dir: 0.0, item: 0 });
            }
        }
    }
}

impl Dungeon {
    /// Floor `floor`'s walls and floors (milestone 6c): each room's objects' hit meshes, turned
    /// by the object's matrix and the room's turn and place (`SetHitMatrix`), baked into floor
    /// coordinates. An object mirrored (a scale of -1 on one axis or three) has its triangles'
    /// order swapped, so each still faces the way the game's test (in the object's own space)
    /// has it.
    pub fn floor_terrain(&self, t: &WorldTables, floor: usize) -> crate::collide::Terrain {
        use crate::collide::{Mesh, Model, Terrain};
        use std::sync::Arc;
        let mut models = Vec::new();
        let Some(fl) = self.floors.get(floor) else { return Terrain::floor(models) };
        let empty = RoomModel::default();
        let models_of = t.dungeon_rooms.get(self.ty as usize);
        let door = models_of.and_then(|a| a.get(DOOR_ANIM[self.ty as usize % 10])).unwrap_or(&empty);
        // one mesh: the triangles through `inner` (a door's object, or none), then the marker,
        // then the room; turned back round where the two mirror
        let mut bake = |name: String, hit: &imoq_data::world::HitMesh, inner: Option<&[[f32; 3]; 4]>, mx: &[[f32; 3]; 4], room: &Room| {
            let mirrored = (det3(mx) < 0.0) != inner.is_some_and(|m| det3(m) < 0.0);
            let tris = hit
                .tris
                .iter()
                .map(|(v, a)| {
                    let w = v.map(|p| to_floor(mx, inner.map_or(p, |m| through(m, p)), room.pos, room.rot));
                    (if mirrored { [w[0], w[2], w[1]] } else { w }, *a)
                })
                .collect();
            let baked = imoq_data::world::HitMesh { name, tris };
            models.push(Model { mesh: Arc::new(Mesh::new(&baked)), pos: [0.0; 3] });
        };
        for room in fl.rooms.iter().flatten() {
            let m = room_model(t, self.ty, &room.model).unwrap_or(&empty);
            for (i, hit) in &m.hits {
                let Some(mk) = m.markers.get(*i) else { continue };
                bake(format!("{} {}", room.model, hit.name), hit, None, &marker_matrix(mk), room);
            }
            // Its doors, shut, as on their first frame: the game's enemies never leave the room
            // they're in (the next is not loaded), and a served floor's must not either.
            for way in m.markers("OBJ_0pae0_", false) {
                let mx = marker_matrix(way);
                for (i, hit) in &door.hits {
                    let Some(dk) = door.markers.get(*i) else { continue };
                    bake(format!("{} {} {}", room.model, way.name, hit.name), hit, Some(&marker_matrix(dk)), &mx, room);
                }
            }
        }
        Terrain::floor(models)
    }

    /// The room floor `floor`'s grid has at `pos`, if any.
    pub fn room_at(&self, floor: usize, pos: [f32; 3]) -> Option<usize> {
        let fl = self.floors.get(floor)?;
        let (x, y) = ((pos[0] / CELL_UNITS).floor() as i32, (pos[1] / CELL_UNITS).floor() as i32);
        if !(0..CELLS).contains(&x) || !(0..CELLS).contains(&y) {
            return None;
        }
        let here = fl.cells.get((x * CELLS + y) as usize)?.here as usize;
        (here < fl.rooms.len() && fl.rooms[here].is_some()).then_some(here)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::HashMap;

    // A box marker as room ANM_sd1m0n30 places one (OBJ_0ppi01).
    fn box_marker() -> Marker {
        Marker { name: "OBJ_0ppi01".into(), pos: [-450.0, -1800.0, 80.0], rot: [-180.0, 0.0, -89.99999], scale: [-1.0, -1.0, -1.0] }
    }

    /// Made-up tables: every type-0 room list with its models, each model with one box place.
    fn tables() -> WorldTables {
        let mut t = WorldTables::default();
        let mut models = HashMap::new();
        for table in [&SROOM_INFOA[..], &MROOM_INFOA[..], &LROOM_INFOA[..], &LROOM_INFOA_2[..]] {
            for row in table {
                let names: Vec<String> = (0..row.num).map(|i| format!("{}_{i}", row.list)).collect();
                for n in &names {
                    models.insert(n.clone(), RoomModel { markers: vec![box_marker()], ..Default::default() });
                }
                t.room_lists.insert(row.list.to_string(), names);
            }
        }
        t.dungeon_rooms = vec![models];
        t
    }

    fn code(size: i32, seed: u32) -> FieldCode {
        FieldCode {
            words: [1, 14, 28],
            server: 3,
            volume: 4,
            field_type: 7,
            dungeon_size: size,
            weather: 0,
            ground: 0,
            object: 0,
            area_level: 1,
            enemy_ofs: 0,
            item_ofs: 0,
            circle_ofs: 0,
            event_area: 0,
            event_enemy: None,
            field_seed: 1,
            dungeon_seeds: [seed, 0, 0],
        }
    }

    #[test]
    fn box_marker_faces_as_the_game_has_it() {
        let mx = marker_matrix(&box_marker());
        let local = to_floor(&mx, [0.0, -150.0, 0.0], [0.0, 0.0], 0.0);
        assert!((local[0] - (-450.0 + 150.0)).abs() < 0.01 && (local[1] + 1800.0).abs() < 0.01, "{local:?}");
        let t = tables();
        for seed in 1..40 {
            let d = Dungeon::generate(&t, &code(3, seed), 0, 4).unwrap();
            for g in d.gims.iter().filter(|g| g.kind == GimKind::Box) {
                let rot = d.floors[g.floor].rooms[g.room].as_ref().unwrap().rot;
                let want = rot + std::f32::consts::FRAC_PI_2; // -pi/2 in the game's room turned by pi
                let diff = (g.dir - want + 3.0 * std::f32::consts::PI).rem_euclid(2.0 * std::f32::consts::PI) - std::f32::consts::PI;
                assert!(diff.abs() < 0.01, "room turned {rot}: box faces {} not {want}", g.dir);
            }
        }
    }

    #[test]
    fn baked_walls_face_as_in_their_objects_space_mirrored_or_not() {
        use crate::collide::{ENEMIES, WALL};
        use imoq_data::world::HitMesh;
        use std::sync::Arc;
        // a wall at y 100 of its object's space, facing back toward the object's origin (-y)
        let quad = |y: f32| {
            let (a, b, c, d) = ([-200.0, y, 0.0], [200.0, y, 0.0], [200.0, y, 200.0], [-200.0, y, 200.0]);
            vec![([a, b, c], 2u32), ([a, c, d], 2u32)]
        };
        let wall = Arc::new(HitMesh { name: "HIT_w".into(), tris: quad(100.0) });
        let plain = Marker { name: "OBJ_w_".into(), pos: [300.0, 0.0, 0.0], rot: [0.0, 0.0, 30.0], scale: [1.0; 3] };
        let mirrored = Marker { name: "OBJ_w_01".into(), ..box_marker() };
        let mut t = tables();
        for models in t.dungeon_rooms.iter_mut() {
            for m in models.values_mut() {
                m.markers = vec![plain.clone(), mirrored.clone()];
                m.hits = vec![(0, wall.clone()), (1, wall.clone())];
            }
        }
        let d = Dungeon::generate(&t, &code(3, 7), 0, 4).unwrap();
        let terr = d.floor_terrain(&t, 0);
        let room = d.floors[0].rooms[0].as_ref().unwrap();
        for mk in [&plain, &mirrored] {
            let mx = marker_matrix(mk);
            let from = to_floor(&mx, [0.0, 0.0, 50.0], room.pos, room.rot);
            let to = to_floor(&mx, [0.0, 200.0, 50.0], room.pos, room.rot);
            assert!(terr.line(from, to, ENEMIES | WALL).is_some(), "{}: the wall stops a step out from its object", mk.name);
            assert!(terr.line(to, from, ENEMIES | WALL).is_none(), "{}: but not one from behind it", mk.name);
        }
    }

    #[test]
    fn a_doorway_is_shut_by_its_door_through_both_matrices() {
        use crate::collide::{ENEMIES, WALL};
        use imoq_data::world::HitMesh;
        use std::sync::Arc;
        // the door's frame object sits 50 along the door's y, its wall 100 further, facing back
        let (a, b, c, d) = ([-200.0, 100.0, 0.0], [200.0, 100.0, 0.0], [200.0, 100.0, 200.0], [-200.0, 100.0, 200.0]);
        let wall = Arc::new(HitMesh { name: "HIT_w_9g10_hit".into(), tris: vec![([a, b, c], 2u32), ([a, c, d], 2u32)] });
        let door = RoomModel { markers: vec![Marker { name: "OBJ_w_9g10_".into(), pos: [0.0, 50.0, 0.0], rot: [0.0; 3], scale: [1.0; 3] }], hits: vec![(0, wall)] };
        // a doorway at x 600 of the room, turned -90 degrees: the door's +y is the room's +x
        let way = Marker { name: "OBJ_0pae0_01".into(), pos: [600.0, 0.0, 0.0], rot: [0.0, 0.0, -90.0], scale: [1.0; 3] };
        let mut t = tables();
        for models in t.dungeon_rooms.iter_mut() {
            for m in models.values_mut() {
                m.markers = vec![way.clone()];
                m.hits.clear();
            }
            for name in DOOR_ANIM {
                models.insert(name.to_string(), door.clone());
            }
        }
        let d = Dungeon::generate(&t, &code(3, 7), 0, 4).unwrap();
        let terr = d.floor_terrain(&t, 0);
        let room = d.floors[0].rooms[0].as_ref().unwrap();
        let origin = marker_matrix(&Marker { name: String::new(), pos: [0.0; 3], rot: [0.0; 3], scale: [1.0; 3] });
        let at = |x: f32| to_floor(&origin, [x, 0.0, 50.0], room.pos, room.rot);
        assert!(terr.line(at(600.0), at(900.0), ENEMIES | WALL).is_some(), "the door's wall at x 750 stops a step out through the doorway");
        assert!(terr.line(at(0.0), at(700.0), ENEMIES | WALL).is_none(), "and nothing short of it");
    }

    #[test]
    fn floors_hold_together() {
        let t = tables();
        for size in 0..=10 {
            for seed in [1u32, 7, 12345, 0xDEAD_BEEF] {
                let c = code(size, seed);
                let d = Dungeon::generate(&t, &c, 0, 4).unwrap();
                assert_eq!(d, Dungeon::generate(&t, &c, 0, 4).unwrap(), "the same seed makes the same dungeon");
                assert_eq!(d.floors.len() as i32, DUNGEON_DATA[if size > 10 { 1 } else { size as usize }].0);
                for (f, fl) in d.floors.iter().enumerate() {
                    let last = f + 1 == d.floors.len();
                    assert_eq!(fl.down.is_none(), last, "size {size} seed {seed} floor {f}");
                    let up = fl.rooms[fl.up].as_ref().expect("the way up is a room");
                    assert!(up.doors & 16 != 0);
                    if let Some(down) = fl.down {
                        assert!(fl.rooms[down].as_ref().expect("the way down is a room").doors & 32 != 0);
                    }
                    for (r, room) in fl.rooms.iter().enumerate() {
                        let Some(room) = room else { continue };
                        assert!(!room.model.is_empty(), "room {r} has a model");
                        // a door's cell names the room it leads to, and that room exists
                        for cell in fl.cells.iter().filter(|c| c.here == r as u16 && c.d != 0) {
                            assert!(fl.rooms.get(cell.next as usize).is_some_and(|n| n.is_some()), "a door into nothing");
                        }
                    }
                }
                if let Some((f, _)) = d.statue {
                    assert_eq!(f + 1, d.floors.len(), "the statue is on the last floor");
                }
            }
        }
    }
}
