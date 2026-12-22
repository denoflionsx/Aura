//! An enemy, as the game runs one (docs/mmo-server.md, milestone 4e): `ccEnemy::main`'s tick
//! (game/src/source/enemy.cpp: routineEnemy, checkEnemy, defaultThink, interruptThink), race 1's
//! action (`ccEnemy1::action`, enemy1.cpp), its step (motion.rs: moveEnemy) and its animation
//! (`animEnemy`: an attack lands on its animation's hit note).
//!
//! Names follow the game's. Angles are the game's (`ccGetDirc`: 0 along -y); `yaw()` gives the
//! server's (0 along +x). The acts:
//!   0 stand (face the target)   1 back off (inside atkRangeA)   2 wander   3 chase
//!   4 go home (past `area`)     5 slow to a stop                6 attack   7 flinch (hit)
//!   8 down                      9 fading
//!
//! Every race's think and action (4f: enemy/r*.rs) and its conditions (4g1: cond.rs's timers run
//! down in `CalcReal`; paralysis and sleep stop it, charm and confusion make it fight its own side
//! or anyone, `speedValue` paces it). Not yet: spells as the game's systems (4g2: a spell lands on
//! its start note).
//!
//! Listed changes: `selectTarget` weighs every player in the zone, not a party's first six; no
//! enemy freezes (`ccCheckActiveEnemy` counts the zone's).

use crate::motion::{dirc, from_short, pi_limit, to_short};
use crate::cond;
use crate::rng::CcRand;
use crate::{EnemyId, PlayerId};
use imoq_data::anims::{KindAnims, Note, NOTE_HIT, NOTE_START};
use imoq_data::stats;
use imoq_data::{Element, Skill};
use imoq_rules::damage::{Attacker, Conditions, Table, Target};
use std::f32::consts::{FRAC_PI_2, FRAC_PI_4, PI, TAU};
use std::sync::Arc;

/// Who a skill is aimed at: a player, or one of the enemies (a spell on its own side).
mod r1;
mod r2;
mod r3;
mod r4;
mod ra;
mod rb;
mod rc;
mod rd;
mod re;
mod rf;
mod rg;
mod rh;
mod ri;
mod rk;
mod rl;
mod rp;
mod rs;
mod rt;
mod ru;
mod rv;
mod rw;
mod rz;

/// The races ported as the game's (`ccEntryRaceTbl` indices); the others act as race 1 (enemy1.cpp).
pub const PORTED_RACES: &[i32] = &[0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Mark {
    Player(PlayerId),
    Enemy(EnemyId),
}

/// What an enemy did this frame, for the zone to work out.
#[derive(Clone, Debug, PartialEq)]
pub enum Deed {
    /// An attack or skill's hit note, its target in reach (`affectSkill`).
    Hit { target: Mark, skill: Skill },
    /// A spell's start note (`startSkill`: ccSkillRequest).
    Cast { target: Mark, skill_id: i32, skill: Skill },
}

/// A player as an enemy sees them (cmndPcRoot's).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pc {
    pub id: PlayerId,
    pub pos: [f32; 3],
    pub dead: bool,
    pub hp: i32,
    pub level: i32,
    /// Their body's width (`base->width`).
    pub width: f32,
    /// Their real tolerance, body plus spirit (the weakest is a condition spell's choice).
    pub tolerance: i32,
    /// Its parts, which resist condition spells (`ccCheckConditionSkillSuccess`).
    pub body: i32,
    pub spirit: i32,
    /// Whether they already hold the condition of the thinker's mag0 (bit 0) or mag1 (bit 1)
    /// (none on the server until players' conditions, 4g).
    pub has: u8,
}

/// One of the zone's enemies as another sees it (cmndEneRoot's), itself included.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Ally {
    pub id: EnemyId,
    pub pos: [f32; 3],
    /// `condition.dead`: 0 alive, 2 down, 3 gone.
    pub dead: i32,
    pub life_rate: f32,
    pub width: f32,
    /// Whether it already holds the condition of the thinker's mag0 (bit 0) or mag1 (bit 1):
    /// `ccCheckTargetConditionBySkill` (none on the server until enemies' conditions, 4g).
    pub has: u8,
}

/// What an enemy's tick reads of the zone.
#[derive(Clone, Copy, Debug, Default)]
pub struct View<'a> {
    pub pcs: &'a [Pc],
    pub allies: &'a [Ally],
    /// `ccCheckActiveEnemy`.
    pub active: i32,
    /// The game's frame count (`ccSys->count`): SP comes back on every 60th.
    pub frame: u32,
}

/// `ccEnemySkill`: one of the attacks, spells and skills its model can play.
#[derive(Clone, Debug, PartialEq)]
pub struct SkillEntry {
    pub atk_id: u8,
    pub ski_id: i32,
    pub param: Skill,
    pub percentage: f32,
    pub atk_flag: bool,
    pub int_flag: bool,
    pub range_flag: bool,
    pub cost_flag: bool,
    pub target: Option<Mark>,
}

/// Where an animation stands (`ccAnm::frameNow`, `frameCnt`: 1/256 frames).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct AnimPos {
    pub now: u32,
    pub cnt: u32,
}

impl AnimPos {
    /// `_AnimateForward(add)` at a fixed tick: true when it has finished (an end mark reached,
    /// or resting on its last frame), with the notes it passed, in the order the game processes
    /// them (its note list is a stack: the last decoded first).
    ///
    /// The reader stands at the data's start after SetAnm or a loop's rewind (frame 0), and
    /// otherwise just past frame `now + 1`'s mark: a step from `now` decodes frames `now + 1` up to
    /// the new frame (from frame 0 at the start).
    pub fn forward<'a>(&mut self, a: &'a imoq_data::anims::Anim, add: u32) -> (bool, Vec<&'a Note>) {
        let fnow = self.now;
        let mut fdec = add + ((fnow << 8) + self.cnt);
        let fmax = (a.frames - 1) << 8;
        let mut flg = false;
        if fdec > fmax {
            fdec = fmax;
            flg = true;
        }
        self.cnt = fdec & 0xFF;
        self.now = fdec >> 8;
        let mut notes = Vec::new();
        if fnow != self.now {
            flg = false;
            let first = if fnow == 0 { 0 } else { fnow + 1 };
            notes.extend(a.notes.iter().filter(|n| n.frame >= first && n.frame <= self.now));
            notes.reverse();
            if self.now == a.frames - 1 {
                if a.looped {
                    self.now = 0;
                    self.cnt = 0;
                } else {
                    flg = true;
                }
            }
        }
        (flg, notes)
    }
}

/// How long a player's hold lasts past its last message (`Enemy::hold`).
pub const HOLD_TICKS: u8 = 10;

#[derive(Clone, Debug)]
pub struct Enemy {
    pub id: u32,
    pub kind: i32,
    pub table: imoq_data::Enemy,
    pub anims: Arc<KindAnims>,
    /// Its race (`ccEntryRaceTbl`: 0 is enemy1.cpp's, 1 enemy2.cpp's, ... 21 enemyz.cpp's).
    pub race: i32,
    /// `raceId`: its place in its race (the first kind of a race thinks more simply).
    pub race_id: i32,
    /// `enePart`: its place in its group (0 alone).
    pub part: i32,
    pub ene_type: i32,
    pub pos: [f32; 3],
    /// Its places in the last `TRAIL_FRAMES`, oldest first (`Zone::trail_dist`).
    pub trail: std::collections::VecDeque<[f32; 3]>,
    /// Where it came in (`bpos`): its territory's centre.
    pub home: [f32; 3],
    /// The way it moves (`mdirc[2]`) and faces (`dirc[2]`).
    pub mdirc: f32,
    pub dirc: f32,
    pub speed: f32,
    pub max_spd: f32,
    /// How high above the ground it moves (`zoffs`: fliers and hoverers, set by their race).
    pub zoffs: f32,
    /// A race's swaying count (`radCnt`).
    pub rad_cnt: f32,
    /// Race C's drift (`driftAngle`, `driftBrake`).
    pub drift_angle: f32,
    pub drift_brake: f32,
    /// Race G's gold carriers.
    pub(crate) gold: rg::Gold,
    /// How much its walls and bodies slow it (`hitSpd`: 0.8 to 1, from its steps).
    pub hit_spd: f32,
    pub hp: i32,
    pub max_hp: i32,
    pub sp: i32,
    pub real: Element,
    pub conditions: Conditions,
    /// Its conditions' timers and its raised or lowered stats (`condition`, `temp`, `time`).
    pub ct: cond::State,
    /// Charmed or confused, fighting whoever is near (`madFlag`).
    pub mad_flag: bool,
    pub pp: i32,
    pub pp_count: i32,
    pub act: i32,
    pub act_cnt: i32,
    pub atk_delay: i32,
    pub target_flag: bool,
    /// Who it's after (`targetPtr`): a player, or, mad, one of its own side or itself.
    pub target_ptr: Option<Mark>,
    pub target_dist: f32,
    pub target_dirc: f32,
    pub base_dist: f32,
    pub base_dirc: f32,
    pub crisis_rate: f32,
    pub life_rate: f32,
    pub damage_cnt: i32,
    /// How many steps in a row met something (`hitCnt`: it turns harder the longer it slides).
    pub hit_cnt: i32,
    pub action_flag: bool,
    pub atk_cnt: i32,
    pub opt_flag0: i32,
    pub opt_flag1: i32,
    pub ene_rand: i32,
    pub anm_num: i32,
    pub anm_num_old: i32,
    pub anm_flag: bool,
    pub move_flag: i32,
    pub anim_pos: AnimPos,
    pub skills: Vec<SkillEntry>,
    pub atk_num: i32,
    pub skill_id: i32,
    pub skill: Option<Skill>,
    pub skill_target: Option<Mark>,
    /// What last touched it since its last tick (`affectFlag`, `affectType`, `affectParam[0]`).
    pub affect: Option<(i32, i32)>,
    /// `condition.dead`: 1 just drained (held, untouchable), 2 down, 3 gone.
    pub dead: i32,
    /// A drained one's frames left at `dead` 1 (`drainCnt`: 60 for a race's first kind, else 30).
    pub drain_cnt: i32,
    /// Ticks still held by a player's skill (`hold`: the game's hold each frame, which reaches
    /// the server in batches)
    pub hold_ticks: u8,
    /// That hold is a scene's (a puppet show in the holder's game: `Enemy::hold`).
    pub scene_hold: bool,
    /// `ccCheckDrainEnemy`: a race's first kind (no protection, no Data Drain).
    pub drained_kind: bool,
}

/// `ccRandF(sc)`: -sc up to sc.
pub fn rand_f(r: &mut impl CcRand, sc: f32) -> f32 {
    (sc as f64 * (r.cc_rand() as f64 / 2147483648.0)) as f32
}

/// `ccSetDist` at a fixed tick.
fn set_dist(v: &mut f32, to: f32, param: f32) {
    let d = to - *v;
    if d != 0.0 {
        *v += d * param;
    }
}

/// `ccSetRad` at a fixed tick: `*nd` turned toward `td` by a share `param` of the gap (a
/// negative share: toward the opposite of `td`).
pub fn set_rad(ndp: &mut f32, mut td: f32, mut param: f32) {
    let (hd, fd, ld, rd) = (PI, TAU, -PI, PI);
    let mut nd = *ndp;
    param = param.clamp(-1.0, 1.0);
    if param < 0.0 {
        td += PI;
        if td > rd {
            td -= TAU;
        }
        if td < ld {
            td += TAU;
        }
        param = -param;
        let mut d = td - nd;
        let flg;
        if d > hd {
            d = fd - d;
            flg = true;
        } else if d < -hd {
            d += fd;
            flg = false;
        } else {
            flg = false;
        }
        d *= param;
        if flg {
            d = -d;
        }
        td = nd + d;
        if td > rd {
            td -= TAU;
        }
        if td < ld {
            td += TAU;
        }
        param = 1.0;
    }
    if nd < 0.0 {
        nd += TAU;
    }
    if td < 0.0 {
        td += TAU;
    }
    let mut d = td - nd;
    if d != 0.0 {
        let flg;
        if d > hd {
            d = fd - d;
            flg = true;
        } else if d < -hd {
            d += fd;
            flg = false;
        } else {
            flg = false;
        }
        d *= param;
        if flg {
            d = -d;
        }
        let mut n = *ndp + d;
        if n > rd {
            n -= TAU;
        }
        if n < ld {
            n += TAU;
        }
        *ndp = n;
    }
}

/// `ccSetRadDisperse`.
fn set_rad_disperse(nr: &mut f32, dsp: f32, rng: &mut impl CcRand) {
    let mut n = *nr + rand_f(rng, dsp);
    if n > PI {
        n -= TAU;
    }
    if n < -PI {
        n += TAU;
    }
    *nr = n;
}

/// `ccGetDist`: on the ground.
fn dist(a: [f32; 3], b: [f32; 3]) -> f32 {
    let (x, y) = (b[0] - a[0], b[1] - a[1]);
    (x * x + y * y).sqrt()
}

impl Enemy {
    /// `initEnemy` and `ccEnemy1::ccEnemy1`; `yaw` is the server's facing.
    #[allow(clippy::too_many_arguments)]
    pub fn new(id: u32, kind: i32, table: imoq_data::Enemy, tables: &imoq_data::Tables, anims: Arc<KindAnims>, pos: [f32; 3], yaw: f32, part: i32, rng: &mut impl CcRand) -> Enemy {
        let max_hp = table.param.max_hp;
        let real = stats::monster_real(&table.param.elm, &Element::default());
        let conditions = stats::monster_conditions(&table.param.beff);
        let (race, race_id) = tables.enemy_race(kind);
        let d = pi_limit(yaw + FRAC_PI_2);
        let mut e = Enemy {
            id,
            kind,
            anims,
            race,
            race_id,
            part,
            ene_type: 0,
            pos,
            trail: Default::default(),
            home: pos,
            mdirc: d,
            dirc: d,
            speed: 0.0,
            max_spd: 0.0,
            hit_spd: 1.0,
            zoffs: 0.0,
            rad_cnt: 0.0,
            drift_angle: 0.0,
            drift_brake: 0.0,
            gold: rg::Gold::default(),
            hp: max_hp,
            max_hp,
            sp: table.param.max_sp,
            real,
            conditions,
            ct: cond::State::default(),
            mad_flag: false,
            pp: 0,
            pp_count: 0,
            act: 0,
            act_cnt: 0,
            atk_delay: 0,
            target_flag: false,
            target_ptr: None,
            target_dist: 0.0,
            target_dirc: 0.0,
            base_dist: 0.0,
            base_dirc: 0.0,
            crisis_rate: 0.0,
            life_rate: 1.0,
            damage_cnt: 0,
            hit_cnt: 0,
            action_flag: false,
            atk_cnt: 0,
            opt_flag0: 0,
            opt_flag1: 0,
            ene_rand: 0,
            anm_num: 6,
            anm_num_old: -1,
            anm_flag: true,
            move_flag: 0,
            anim_pos: AnimPos::default(),
            skills: Vec::new(),
            atk_num: 0,
            skill_id: 0,
            skill: None,
            skill_target: None,
            affect: None,
            dead: 0,
            drain_cnt: 0,
            hold_ticks: 0,
            scene_hold: false,
            drained_kind: tables.drained_kind(kind),
            table,
        };
        e.clear_target();
        e.atk_delay = (e_rand(rng) & 0x3F) + 32;
        e.init_skill_list(tables);
        e.init_race(tables, rng);
        e.ene_rand = e_rand(rng) as i16 as i32; // (a short)
        e
    }

    pub fn alive(&self) -> bool {
        self.hp > 0
    }

    /// The server's facing (0 along +x).
    pub fn yaw(&self) -> f32 {
        pi_limit(self.dirc - FRAC_PI_2)
    }

    /// The player it's after, if any.
    pub fn target(&self) -> Option<PlayerId> {
        match self.target_ptr {
            Some(Mark::Player(p)) if self.target_flag => Some(p),
            _ => None,
        }
    }

    pub fn forget(&mut self, player: PlayerId) {
        if self.target_ptr == Some(Mark::Player(player)) {
            self.target_flag = false;
            self.target_ptr = None;
        }
        if self.skill_target == Some(Mark::Player(player)) {
            self.skill_target = None;
        }
    }

    /// The animation the game plays now (`anmNum`), one its model has.
    pub fn anim(&self) -> u8 {
        let a = self.anm_num.clamp(0, 15) as u8;
        if self.anims.mask() & (1 << a) != 0 {
            a
        } else {
            6
        }
    }

    /// Hit (`EntryAffect` 1): `dmg` (-1 a miss).
    pub fn struck(&mut self, dmg: i32, view: &View) {
        self.entry_affect(1, dmg, view);
    }

    /// `virusFlag` (enemy.cpp): a Data Bug (a middle boss whose protection can be broken). A hit
    /// takes a tenth of its damage from it, and never brings it below half its HP: only a Data
    /// Drain ends it.
    pub(crate) fn virus(&self) -> bool {
        self.table.param.base.ty == 0x40 && self.table.param.max_pp != -1
    }

    /// `EntryAffect` and `affectEnemy`: 1 and 3 hurt by `p0` (below 0: no harm) and make it look
    /// for its target again, 7 and 9 heal, 4 takes SP, 10 gives it, 20 raises it if down; the
    /// rest (a condition told: 0x11, 0x12) only mark it touched. Its next tick reacts
    /// (`interruptThink`).
    pub fn entry_affect(&mut self, t: i32, p0: i32, view: &View) {
        let max_sp = self.table.param.max_sp;
        match t {
            7 | 9 => self.hp = short((self.hp + p0).min(self.max_hp)),
            1 | 3 => {
                if p0 >= 0 && self.virus() {
                    self.hp = short((self.hp - p0 / 10).max(self.max_hp / 2));
                } else if p0 >= 0 {
                    self.hp = short((self.hp - p0).max(0));
                }
                self.select_target(view);
            }
            10 => self.sp = short((self.sp + p0).min(max_sp)),
            4 => self.sp = short((self.sp - p0).max(0)),
            20 => {
                if self.dead == 2 {
                    self.hp = self.max_hp;
                    self.sp = 0;
                }
            }
            _ => {}
        }
        self.affect = Some((t, p0));
    }

    /// Its conditions as the snapshots carry them (`cond_bits`, net_enemies.cpp): bit k for
    /// `ccCondition` field k held (hold 1 .. speed 15), bit 0 a faster speed, and per battle
    /// ability k bit 16 + 2k raised, 17 + 2k lowered.
    pub fn cond_bits(&self) -> u32 {
        let c = &self.ct;
        let b = &self.conditions;
        let held = [0, c.hold as i32, b.drain_hp, b.drain_sp, b.critical, b.dying, b.invincible, c.regene_sp as i32, c.curse as i32, c.sleep as i32, c.confusion as i32, c.charm as i32, c.regene_hp as i32, c.poison as i32, c.paralysis as i32, c.speed as i32];
        let mut bits = 0u32;
        for (k, &v) in held.iter().enumerate().skip(1) {
            if v != 0 {
                bits |= 1 << k;
            }
        }
        if c.speed != 0 && c.speed_value > 1.0 {
            bits |= 1;
        }
        let (t, m) = (&c.temp.battle_ability, &c.time.battle_ability);
        let pairs = [(t.p_atk, m.p_atk), (t.p_def, m.p_def), (t.p_hit, m.p_hit), (t.p_eva, m.p_eva), (t.m_atk, m.m_atk), (t.m_def, m.m_def), (t.m_hit, m.m_hit), (t.m_eva, m.m_eva)];
        for (k, (temp, time)) in pairs.into_iter().enumerate() {
            if time != 0 && temp != 0 {
                bits |= 1 << (16 + k * 2 + usize::from(temp <= 0));
            }
        }
        bits
    }

    /// A condition skill took on it (`_ccSkillModifyCondition`): what it told, as its hit.
    pub fn modify_condition(&mut self, id: i32, sk: &Skill, view: &View) -> cond::Took {
        if self.dead != 0 {
            return cond::Took::Nothing;
        }
        let took = cond::modify(&mut self.ct, id, sk, true);
        if let Some((t, p0)) = took.affect() {
            self.entry_affect(t, p0, view);
        }
        took
    }

    // ---- the frame ----

    /// Held in place (`condition.hold`: a player's skill, `EntryAffect` 5, which the game sets
    /// each frame and clears after each tick): for the next `HOLD_TICKS`, as its messages come in
    /// batches over the network.
    ///
    /// `scene`: the holder's game plays a scene (its event's hold, `ccThEvHold`: Orca's lesson on
    /// the tutorial's Goblin). The game's thinks keep a held enemy still only in a puppet show
    /// (`mycon->hold && eventMng->puppetShow`), and otherwise let one struck while held hit back:
    /// the server has no show of its own, so the hold says (`stilled`).
    pub fn hold(&mut self, scene: bool) {
        self.hold_ticks = HOLD_TICKS;
        self.scene_hold = scene;
    }

    /// `mycon->paralysis || mycon->sleep || (mycon->hold && eventMng->puppetShow)`: still, with a
    /// scene's hold standing for the puppet show (`hold`).
    pub(crate) fn stilled(&self) -> bool {
        self.ct.still() || (self.ct.hold != 0 && self.scene_hold && self.hold_ticks > 0)
    }

    /// One frame: the tick, the step and the animation.
    pub fn step(&mut self, view: &View, rng: &mut impl CcRand, world: &crate::motion::Surroundings) -> Vec<Deed> {
        // (main: a drained one is held until its count runs out)
        if self.drain_cnt > 0 {
            self.drain_cnt -= 1;
            if self.drain_cnt > 0 {
                self.ct.hold = 1;
            } else {
                self.dead = 0;
            }
        }
        if self.dead == 3 {
            return Vec::new();
        }
        if self.hold_ticks > 0 {
            self.ct.hold = 1;
        }
        self.tick(view, rng);
        if self.hold_ticks > 0 {
            self.hold_ticks -= 1;
            self.scene_hold &= self.hold_ticks > 0;
        }
        self.step_move(world, rng);
        self.animate(view)
    }

    /// `main`'s fixed tick: routineEnemy, checkEnemy, think, interruptThink, action.
    pub fn tick(&mut self, view: &View, rng: &mut impl CcRand) {
        self.routine(view);
        self.check_enemy(view);
        self.think(view, rng);
        self.interrupt_think(view, rng);
        self.action(view, rng);
        self.ct.hold = 0;
    }

    fn routine(&mut self, view: &View) {
        self.calc_real(view);
        self.life_rate = self.hp as f32 / self.max_hp as f32;
        self.max_spd = self.ct.speed_value * (self.table.think.max_spd * self.hit_spd);
        if self.atk_delay > 0 {
            self.atk_delay -= 1;
        }
        if self.act != 7 && self.damage_cnt > 0 {
            self.damage_cnt -= 1;
        }
    }

    /// `CalcReal` for an enemy: its conditions run down (`ConditionTimeCount`: the ticks are hits
    /// on itself), its stats with what's raised or lowered, its broken protection mending.
    fn calc_real(&mut self, view: &View) {
        let max_sp = self.table.param.max_sp;
        for t in self.ct.time_count(cond::Who::Enemy, self.max_hp, max_sp, view.frame) {
            match t {
                cond::Tick::Affect { t, p0 } => self.entry_affect(t, p0, view),
                cond::Tick::Sp(n) => self.sp = short((self.sp + n).min(max_sp)),
            }
        }
        self.real = stats::monster_real(&self.table.param.elm, &self.ct.temp);
        if self.pp_count > 0 {
            self.pp_count -= 1;
            if self.pp_count <= 0 {
                self.pp_count = 0;
                self.pp = self.table.param.max_pp / 2;
            }
        }
    }

    fn pc<'a>(view: &'a View, id: PlayerId) -> Option<&'a Pc> {
        view.pcs.iter().find(|p| p.id == id)
    }

    /// `checkSkillTarget`: there and alive (a revival's target down): where, and how wide.
    fn mark_ok(&self, view: &View, m: Mark) -> Option<([f32; 3], f32)> {
        match m {
            Mark::Player(id) => Self::pc(view, id).filter(|p| self.skill_id == 180 || !p.dead).map(|p| (p.pos, p.width)),
            Mark::Enemy(id) => view.allies.iter().find(|a| a.id == id && a.dead != 3).filter(|a| self.skill_id == 180 || a.dead == 0).map(|a| (a.pos, a.width)),
        }
    }

    fn check_crisis_rate(&mut self) {
        let a = self.table.think.atk_range_a;
        if a != 0.0 {
            let mut c = (self.target_dist / a).clamp(0.0, 1.0);
            c = 1.0 - c;
            if c < 0.1 {
                c = 0.1;
            }
            if c > 1.0 {
                c = 0.99;
            }
            self.crisis_rate = c;
        }
    }

    /// `checkEnemy`: its territory's way and distance, and its target's.
    fn check_enemy(&mut self, view: &View) {
        let width = self.table.param.base.width;
        self.base_dirc = dirc(self.pos, self.home);
        self.base_dist = dist(self.pos, self.home) - width;
        if self.target_flag {
            let ltg = match self.skill_target {
                Some(m) if self.act == 6 && m != Mark::Enemy(self.id) => Some(m),
                _ => self.target_ptr,
            };
            let Some((tp, tw)) = ltg.and_then(|m| self.mark_ok(view, m)) else {
                self.clear_target();
                return;
            };
            self.target_dirc = dirc(self.pos, tp);
            self.target_dist = dist(self.pos, tp);
            self.target_dist -= width + tw;
            self.check_crisis_rate();
        }
    }

    fn clear_target(&mut self) {
        self.target_flag = false;
        self.mdirc = self.dirc;
        self.target_dirc = self.dirc;
    }

    /// `selectTarget(lttype)`: 0 the nearest in view, 1 the lowest HP, 2 the lowest level (any
    /// other: the first in view). It keeps its target when none is found.
    fn select_target_by(&mut self, view: &View, lttype: i32) -> bool {
        let alive = view.pcs.iter().filter(|p| !p.dead).count();
        if (alive == 0 || view.pcs.is_empty()) && self.act == 0 {
            self.clear_target();
            self.clear_condition();
            self.act_cnt = 1;
            return false;
        }
        let range = self.table.think.view_range;
        // (charmed: the nearest of its own side; confused: the nearest of anyone; else itself)
        if self.ct.mad() {
            if self.ct.charm != 0 {
                if let Some(m) = self.search_near(view, false, range) {
                    self.target_flag = true;
                    self.target_ptr = Some(m);
                    return true;
                }
            }
            if self.ct.confusion != 0 {
                if let Some(m) = self.search_near(view, true, range) {
                    self.target_flag = true;
                    self.target_ptr = Some(m);
                    return true;
                }
            }
        }
        let dists: Vec<f32> = view
            .pcs
            .iter()
            .map(|p| {
                let d = dist(self.pos, p.pos);
                if !p.dead && d < range {
                    d
                } else {
                    0.0
                }
            })
            .collect();
        let mut min_index = None;
        if lttype == 0 {
            let mut fmin = range;
            for (i, &d) in dists.iter().enumerate() {
                if d != 0.0 && d < fmin {
                    fmin = d;
                    min_index = Some(i);
                }
            }
        } else {
            let mut min: i16 = 0x7FFF;
            let mut art: i16 = 0;
            for (i, &d) in dists.iter().enumerate() {
                if d != 0.0 {
                    match lttype {
                        1 => art = view.pcs[i].hp as i16,
                        2 => art = view.pcs[i].level as i16,
                        _ => {}
                    }
                    if art < min {
                        min = art;
                        min_index = Some(i);
                    }
                }
            }
        }
        if let Some(i) = min_index {
            self.target_flag = true;
            self.target_ptr = Some(Mark::Player(view.pcs[i].id));
        }
        if self.target_flag {
            self.check_enemy(view);
            return true;
        }
        false
    }

    fn select_target(&mut self, view: &View) -> bool {
        self.select_target_by(view, self.table.think.target_type)
    }

    /// `ccSearchNearPerson(this, 0x60 or 0x63, 0, lim)`: the nearest alive of its own side (and,
    /// `anyone`, the players first) within `lim` on the ground, a later one winning a tie; mad
    /// with none, itself.
    fn search_near(&self, view: &View, anyone: bool, lim: f32) -> Option<Mark> {
        let mut best: Option<(Mark, f32)> = None;
        let mut take = |m: Mark, d: f32| {
            if d < lim && best.is_none_or(|(_, b)| b >= d) {
                best = Some((m, d));
            }
        };
        if anyone {
            for p in view.pcs.iter().filter(|p| !p.dead) {
                take(Mark::Player(p.id), dist(self.pos, p.pos));
            }
        }
        for a in view.allies.iter().filter(|a| a.dead == 0 && a.id != self.id) {
            take(Mark::Enemy(a.id), dist(self.pos, a.pos));
        }
        match best {
            Some((m, _)) => Some(m),
            None if self.ct.mad() => Some(Mark::Enemy(self.id)),
            None => None,
        }
    }

    /// `clearConditionEnemy`: conditions, raised and lowered stats and protection gone.
    fn clear_condition(&mut self) {
        self.ct.clear();
        self.pp = 0;
        self.pp_count = 0;
    }

    fn set_interval(&mut self, view: &View) {
        self.atk_delay = self.table.think.attack_delay + view.active * 8;
    }

    /// `setAct` for 6 (an attack if one is ready) and 1 (or an attack, past a race's first kind).
    fn set_act(&mut self, act: i32, view: &View, rng: &mut impl CcRand) {
        let old = self.act;
        match act {
            6 => {
                self.act = if self.select_attack(view, rng) {
                    6
                } else if self.target_dist > self.table.think.atk_range_b {
                    3
                } else {
                    0
                };
            }
            1 => {
                self.act = if self.race_id > 0 && self.atk_delay == 0 && self.select_attack(view, rng) { 6 } else { 1 };
            }
            _ => self.act = act,
        }
        if self.act != old {
            self.act_cnt = 0;
        }
    }

    /// `setAct` for the other acts (which choose nothing).
    fn set_plain(&mut self, act: i32) {
        if self.act != act {
            self.act_cnt = 0;
        }
        self.act = act;
    }

    // ---- skills ----

    fn init_skill_list(&mut self, tables: &imoq_data::Tables) {
        self.skills.clear();
        let s = self.table.skill.clone();
        for num in 0..6u8 {
            let aflag = self.anims.get(num as usize).is_some();
            let (sid, spp, sflag) = match num {
                0 => (-1, s.atc0.clone(), s.atc0.ty != -1),
                1 => (-1, s.atc1.clone(), s.atc1.ty != -1),
                4 => (-1, s.ski0.clone(), s.ski0.ty != -1),
                5 => (-1, s.ski1.clone(), s.ski1.ty != -1),
                _ => {
                    let sid = if num == 2 { s.mag0 } else { s.mag1 };
                    let spp = tables.skill(sid).cloned();
                    (sid, spp.clone().unwrap_or_default(), sid != 0 && spp.is_some())
                }
            };
            if aflag && sflag {
                self.skills.push(SkillEntry {
                    atk_id: num,
                    ski_id: sid,
                    param: spp,
                    percentage: 0.0,
                    atk_flag: false,
                    int_flag: false,
                    range_flag: false,
                    cost_flag: false,
                    target: None,
                });
            }
        }
        self.set_skill_rate();
    }

    /// `setSkillRate`: even shares; some spells likelier, some never.
    fn set_skill_rate(&mut self) {
        let n = self.skills.len();
        let mut lrate = [0.0f32; 6];
        let mut total = 0.0f32;
        for (i, l) in self.skills.iter().enumerate() {
            lrate[i] = 1.0 / n as f32;
            match l.ski_id {
                0x9C..=0xA2 => lrate[i] *= 1.3,
                0xAF..=0xB1 => lrate[i] *= 1.5,
                0x96..=0x9B | 0xB4 => lrate[i] *= 0.0,
                _ => {}
            }
            total += lrate[i];
        }
        for (i, l) in self.skills.iter_mut().enumerate() {
            l.percentage = lrate[i] / total;
        }
    }

    /// `checkSkillRange`: alive, and itself or within range.
    fn in_skill_range(&self, pos: [f32; 3], dead: bool, me: bool, range: f32) -> bool {
        !dead && (me || dist(self.pos, pos) < range)
    }

    /// `selectSkillTarget`: an ally under half life (the weakest), an ally without the spell's
    /// condition (the first), or the player whose tolerance is least.
    fn select_skill_target(&self, view: &View, sid: i32, spp: &Skill, rng: &mut impl CcRand) -> Option<Mark> {
        if sid == -1 {
            return None;
        }
        let r = spp.trigger_range;
        if spp.ty & 0x40000 != 0 {
            let mut best = None;
            let mut per_min = -1.0f32;
            for a in view.allies {
                if self.in_skill_range(a.pos, a.dead != 0, a.id == self.id, r) {
                    let per = a.life_rate;
                    if per < 0.5 && (per_min > per || per_min == -1.0) {
                        best = Some(Mark::Enemy(a.id));
                        per_min = per;
                    }
                }
            }
            best
        } else if spp.ty & 0x10000 != 0 {
            let bit = if sid == self.table.skill.mag0 { 1 } else if sid == self.table.skill.mag1 { 2 } else { 0 };
            view.allies.iter().find(|a| self.in_skill_range(a.pos, a.dead != 0, a.id == self.id, r) && a.has & bit == 0).map(|a| Mark::Enemy(a.id))
        } else if spp.ty & 0x20000 != 0 {
            let bit = if sid == self.table.skill.mag0 { 1 } else if sid == self.table.skill.mag1 { 2 } else { 0 };
            let mut best = None;
            let mut per_min = -1.0f32;
            for p in view.pcs {
                if self.in_skill_range(p.pos, p.dead, false, r) && p.has & bit == 0 && rng.cond_success(sid, p.body, p.spirit) {
                    let per = p.tolerance as f32;
                    if per_min > per || per_min == -1.0 {
                        best = Some(Mark::Player(p.id));
                        per_min = per;
                    }
                }
            }
            best
        } else {
            None
        }
    }

    /// `checkSkillList`: which can be used now (in reach, SP enough); how many.
    fn check_skill_list(&mut self, view: &View, rng: &mut impl CcRand) -> usize {
        let mut n = 0;
        for i in 0..self.skills.len() {
            let l = &self.skills[i];
            let (sid, spp) = match l.atk_id {
                2 | 3 => (l.ski_id, l.param.clone()),
                _ => (-1, l.param.clone()),
            };
            let (int_flag, ltg) = if sid == 180 {
                // the nearest ally down
                let mut best: Option<(EnemyId, f32)> = None;
                for a in view.allies.iter().filter(|a| a.id != self.id && a.dead == 2) {
                    let d = dist(self.pos, a.pos);
                    if d < spp.trigger_range && best.is_none_or(|(_, bd)| bd >= d) {
                        best = Some((a.id, d));
                    }
                }
                (true, best.map(|(id, _)| Mark::Enemy(id)))
            } else if spp.ty & 0x40000 != 0 {
                (true, self.select_skill_target(view, sid, &spp, rng))
            } else if spp.ty & 0x30000 != 0 {
                (false, self.select_skill_target(view, sid, &spp, rng))
            } else {
                (false, None)
            };
            let (ltg, range) = if sid == 180 || spp.ty & 0x70000 != 0 {
                (ltg, ltg.is_some())
            } else {
                (self.target_ptr, self.target_dist <= spp.trigger_range)
            };
            let cost = self.sp >= spp.cost;
            let l = &mut self.skills[i];
            l.int_flag = int_flag;
            l.range_flag = range;
            l.cost_flag = cost;
            if range && cost {
                l.atk_flag = true;
                l.ski_id = sid;
                l.param = spp;
                l.target = ltg;
                n += 1;
            } else {
                l.atk_flag = false;
            }
        }
        n
    }

    fn choose(&mut self, i: usize) {
        let l = &self.skills[i];
        self.skill_id = l.ski_id;
        self.skill = Some(l.param.clone());
        self.skill_target = l.target;
        self.atk_num = l.atk_id as i32;
        self.anm_num = l.atk_id as i32;
    }

    /// `selectAttack`: a spell for an ally first, else a weighed draw from 0.5.
    fn select_attack(&mut self, view: &View, rng: &mut impl CcRand) -> bool {
        if self.ct.still() {
            return false;
        }
        let n = self.check_skill_list(view, rng);
        if self.ct.mad() {
            if self.skills.first().is_some_and(|l| l.atk_flag) {
                self.choose(0);
                self.skill_id = -1;
                self.skill_target = self.target_ptr;
                return true;
            }
            return false;
        }
        if n == 0 {
            return false;
        }
        if let Some(i) = self.skills.iter().position(|l| l.int_flag && l.atk_flag) {
            self.choose(i);
            return true;
        }
        let mut lpt = 0.0f32;
        for l in &self.skills {
            if l.atk_flag {
                lpt += l.percentage;
            }
        }
        let lsp: Vec<f32> = self.skills.iter().map(|l| if l.atk_flag { l.percentage / lpt } else { 0.0 }).collect();
        let lper = 0.5 + rand_f(rng, 0.5);
        let mut lpt = 0.0f32;
        for (i, &p) in lsp.iter().enumerate() {
            if p != 0.0 {
                lpt += p;
                if lper < lpt {
                    if self.skills[i].atk_flag {
                        self.choose(i);
                        return true;
                    }
                    return false;
                }
            }
        }
        false
    }

    // ---- think ----

    /// `defaultThink`.
    fn default_think(&mut self, view: &View, rng: &mut impl CcRand) {
        let t = self.table.think;
        if t.atk_range_a != 0.0 && (self.act_cnt & 3) == 1 && self.act != 6 {
            self.select_target_by(view, 0);
            if self.target_dist > t.atk_range_a {
                self.select_target(view);
            }
        }
        match self.act {
            0 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.stilled() {
                    return;
                }
                if self.ct.hold != 0 {
                    if self.damage_cnt != 0 && self.atk_delay == 0 && self.target_flag && self.target_dist < t.atk_range_c && self.race_id != 0 {
                        self.set_act(6, view, rng);
                    }
                    return;
                }
                if self.target_flag {
                    if self.target_dist > t.atk_range_c {
                        if self.act_cnt > 30 {
                            self.set_plain(3);
                        }
                    } else if t.atk_range_a != 0.0 && self.target_dist < t.atk_range_a {
                        self.set_act(1, view, rng);
                    } else if self.atk_delay == 0 {
                        self.set_act(6, view, rng);
                    }
                } else if self.select_target(view) {
                    self.set_plain(3);
                } else if (self.act_cnt & 0x3F) == 0x3F && e_rand(rng) & 1 != 0 {
                    self.set_plain(2);
                }
            }
            1 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.target_flag {
                    if self.target_dist > t.atk_range_b && self.act_cnt > 16 {
                        if self.race_id == 0 || self.atk_delay == 0 || self.life_rate < 0.5 || e_rand(rng) & 1 != 0 {
                            self.set_act(6, view, rng);
                        } else {
                            self.atk_delay >>= 1;
                            self.set_plain(5);
                        }
                    }
                    if self.act_cnt > 240 || (self.act_cnt > 90 && self.hit_cnt > 90) {
                        self.set_act(6, view, rng);
                        if self.act == 6 {
                            self.hit_cnt = 0;
                        }
                    }
                    if self.atk_delay == 0 && self.race_id != 0 && self.act_cnt > 16 {
                        if self.ct.hold == 0 {
                            if self.select_attack(view, rng) {
                                self.set_act(6, view, rng);
                            }
                        } else if self.damage_cnt != 0 {
                            self.set_act(6, view, rng);
                        }
                    }
                } else {
                    self.set_plain(5);
                }
            }
            2 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.act_cnt & 0xFF == 0 && e_rand(rng) & 3 != 0 {
                    self.set_plain(5);
                }
                if self.select_target(view) {
                    self.set_plain(3);
                }
            }
            3 => {
                self.act_cnt = short(self.act_cnt + 1);
                if !self.target_flag || self.target_dist < t.atk_range_b {
                    self.set_plain(5);
                }
                if self.act_cnt > 240 && e_rand(rng) & 7 == 0 {
                    self.set_plain(5);
                }
            }
            4 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.base_dist > t.territory {
                    if self.act_cnt > 240 && self.act_cnt & 0x1F == 0 && e_rand(rng) & 1 != 0 {
                        self.set_plain(5);
                    }
                } else {
                    self.set_plain(5);
                }
            }
            5 => {
                self.act_cnt = short(self.act_cnt + 1);
                if self.speed < 1.0 {
                    self.speed = 0.0;
                    self.set_plain(0);
                }
            }
            6 => {
                if self.act_cnt == 0 {
                    self.action_flag = false;
                }
                self.act_cnt = short(self.act_cnt + 1);
                // (a skill in reach holds its target in place, EntryAffect 5: the player's game's
                // to keep)
                if self.action_flag || self.act_cnt > 240 {
                    self.set_plain(0);
                    self.action_flag = false;
                    self.set_interval(view);
                }
            }
            7 => {
                if self.act_cnt == 0 {
                    self.action_flag = false;
                }
                self.act_cnt = short(self.act_cnt + 1);
                self.damage_cnt = short(self.damage_cnt + 1);
                if self.action_flag {
                    if self.stilled() {
                        self.set_plain(0);
                    } else if t.atk_range_a != 0.0 {
                        if self.race_id == 0 || self.life_rate < 0.5 || e_rand(rng) & 3 == 0 {
                            let lt = e_rand(rng) % 3;
                            self.select_target_by(view, lt);
                            self.set_act(1, view, rng);
                        } else {
                            self.set_plain(0);
                        }
                    } else if self.atk_delay == 0 && self.select_target(view) {
                        self.set_act(6, view, rng);
                    } else {
                        self.set_plain(0);
                    }
                    self.action_flag = false;
                } else if self.act_cnt > 240 {
                    self.set_plain(0);
                }
            }
            8 | 9 => self.act_cnt = short(self.act_cnt + 1),
            _ => {}
        }
    }

    /// `interruptThink`: out of view, too far from home, hit, down.
    fn interrupt_think(&mut self, view: &View, rng: &mut impl CcRand) {
        let t = self.table.think;
        if self.target_flag && self.act != 6 && self.target_dist > t.view_range {
            self.clear_target();
            self.speed = 0.0;
            self.set_plain(0);
        }
        if self.base_dist > t.area && (0..=3).contains(&self.act) {
            self.clear_target();
            self.set_plain(4);
        }
        if !self.mad_flag {
            if self.ct.mad() {
                self.mad_flag = true;
            }
        } else if !self.ct.mad() {
            self.mad_flag = false;
            self.select_target(view);
            self.set_plain(0);
        }
        if self.mad_flag {
            self.select_target(view);
            if self.target_ptr == Some(Mark::Enemy(self.id)) {
                if self.atk_delay > 0 {
                    self.atk_delay -= 1;
                }
                if (self.act == 1 || self.act == 3) && self.atk_delay == 0 {
                    self.set_act(6, view, rng);
                }
            }
        }
        if self.ct.hold != 0 || self.ct.still() {
            self.speed = 0.0;
        }
        if self.stilled() && !(6..=9).contains(&self.act) {
            self.clear_target();
            self.set_plain(0);
        }
        match self.affect.take() {
            Some((1, p0)) => {
                if self.hp > 0 {
                    if self.table.param.base.level > 30 {
                        if self.damage_cnt == 0 && p0 > 0 && self.act != 6 && self.act != 7 {
                            self.set_plain(7);
                        }
                    } else if p0 > 0 && self.act != 6 && self.act != 7 {
                        self.set_plain(7);
                    }
                } else {
                    self.set_plain(8);
                }
            }
            Some((3, _)) if self.hp <= 0 => self.set_plain(8),
            Some((20, _)) if self.dead == 2 => {
                self.dead = 0;
                self.set_plain(0);
            }
            _ => {}
        }
        if self.hp <= 0 && self.act < 8 {
            self.set_plain(8);
        }
        match self.act {
            8 => {
                if self.act_cnt == 0 {
                    self.dead = 2;
                    self.clear_condition();
                }
                if self.act_cnt > 90 {
                    self.set_plain(9);
                    self.clear_condition();
                }
            }
            9 => {
                if self.act_cnt > 30 {
                    self.dead = 3;
                }
            }
            _ => {}
        }
    }

    // ---- race 1's action ----

    #[allow(clippy::too_many_arguments)]
    fn act_move(&mut self, target_md: f32, param_md: f32, target_dd: f32, param_dd: f32, mut target_spd: f32, param_spd: f32, param_reduce: f32) {
        if param_reduce != 0.0 {
            let rad0 = self.mdirc;
            let mut rad1 = self.mdirc;
            set_rad(&mut rad1, target_md, if param_md < 0.0 { -0.3 } else { 0.3 });
            let mut rad_s = rad1 - rad0;
            if rad_s > PI {
                rad_s -= TAU;
            }
            if rad_s < -PI {
                rad_s += TAU;
            }
            if rad_s < 0.0 {
                rad_s = -rad_s;
            }
            target_spd -= target_spd * (rad_s / (PI * param_reduce));
            if target_spd < 0.0 {
                target_spd = 0.0;
            }
        }
        if param_spd != 0.0 {
            set_dist(&mut self.speed, target_spd, param_spd);
        }
        if param_md != 0.0 {
            set_rad(&mut self.mdirc, target_md, param_md);
        }
        if param_dd != 0.0 {
            set_rad(&mut self.dirc, target_dd, param_dd);
        }
    }

    fn act_follow(&mut self, t_md: f32, p_md: f32, t_spd: f32, p_spd: f32, p_red: f32) {
        self.act_move(t_md, p_md, t_md, p_md, t_spd, p_spd, p_red);
    }

    fn act_slide(&mut self, t_md: f32, p_md: f32, t_spd: f32, p_spd: f32, p_red: f32) {
        self.act_move(self.dirc, p_md, t_md, p_md, t_spd, p_spd, p_red);
    }

    /// The way out (`actEscape`'s and `actEscapeX`'s): away, swung aside the less pressed it is.
    fn crisis_dirc(&mut self, rng: &mut impl CcRand) -> f32 {
        let crisis = pi_limit(PI + self.target_dirc);
        let c = self.crisis_rate;
        let lp = if c < 0.4 {
            let mut lp = 1.256_637_1 * (1.0 - c) + rand_f(rng, 0.314_159_27);
            if (self.ene_rand >> 1) & 1 != 0 {
                lp *= -1.0;
            }
            lp
        } else if c < 0.8 {
            let mut lp = 1.256_637_1 * c;
            if (self.ene_rand >> 1) & 1 == 0 {
                lp *= -1.0;
            }
            lp
        } else {
            0.0
        };
        pi_limit(crisis + lp)
    }

    /// `actEscape()`: one of three ways, chosen when it starts.
    #[allow(dead_code)]
    fn act_escape_any(&mut self, view: &View, rng: &mut impl CcRand) {
        if self.race_id == 0 {
            self.act_escape_x(view, rng);
            return;
        }
        let esc_reduce = match self.table.entry.esize {
            4 => 1.0,
            3 => 0.8,
            _ => 0.4,
        };
        if self.act_cnt == 0 {
            self.opt_flag0 = e_rand(rng) & 1;
            self.opt_flag1 = e_rand(rng) & 1;
        }
        let esc_type = if self.opt_flag0 == 0 { 0 } else if self.opt_flag1 == 0 { 1 } else { 2 };
        self.act_escape(esc_type, esc_reduce, view, rng);
    }

    /// `actEscape(escType, escReduce)`.
    fn act_escape(&mut self, esc_type: i32, mut esc_reduce: f32, view: &View, rng: &mut impl CcRand) {
        if self.table.think.atk_range_a < 100.0 {
            self.crisis_rate = 0.8;
        }
        if self.race_id == 0 {
            self.act_escape_x(view, rng);
            return;
        }
        if self.ct.hold != 0 {
            esc_reduce /= 1.5;
        }
        let crisis_raise = 1.0f32;
        let mut escape_param = 10.0 * self.crisis_rate;
        escape_param = crisis_raise * (escape_param * escape_param) / 100.0;
        let crisis_speed = self.max_spd + self.max_spd * escape_param;
        let crisis = self.crisis_dirc(rng);
        let c = self.crisis_rate;
        match esc_type {
            1 => self.act_move(crisis, c / 5.0 * esc_reduce, self.target_dirc, 0.05 * esc_reduce, crisis_speed, c / 10.0 * esc_reduce, esc_reduce),
            2 => self.act_slide(crisis, 0.05 * esc_reduce, crisis_speed, c / 10.0 * esc_reduce, esc_reduce),
            _ => self.act_move(crisis, c / 5.0 * esc_reduce, crisis, 0.1 * esc_reduce, crisis_speed, c / 10.0 * esc_reduce, esc_reduce),
        }
    }

    /// `actEscapeX`: a race's first kind backs off a second, then swings.
    fn act_escape_x(&mut self, view: &View, rng: &mut impl CcRand) {
        if self.act_cnt > 60 {
            if self.select_attack(view, rng) {
                self.set_act(6, view, rng);
                self.act_follow(self.target_dirc, 0.3, 0.0, 0.3, 0.0);
            } else {
                self.set_plain(5);
            }
            return;
        }
        let escape_param = 1.1 + rand_f(rng, 0.2);
        let mut crisis_param = 10.0 * self.crisis_rate;
        crisis_param = escape_param * (crisis_param * crisis_param) / 100.0;
        let crisis_speed = self.max_spd + self.max_spd * crisis_param;
        let crisis = self.crisis_dirc(rng);
        self.act_move(crisis, 0.2, crisis, 0.5, crisis_speed, self.crisis_rate, 2.0);
    }

    // ---- the races ----

    /// While it walks (`moveFlag` 1), a sharp turn slows it and turns its body after (the races'
    /// `action` ends).
    fn slow_to_turn(&mut self) {
        if self.move_flag == 1 {
            let mut dd = pi_limit(self.mdirc - self.dirc).abs();
            if dd > FRAC_PI_4 {
                dd = 0.1 * (dd / 1.413_716_7);
                set_dist(&mut self.speed, 0.0, dd);
                set_rad(&mut self.dirc, self.mdirc, dd);
            }
        }
    }

    /// The race's `exclusive`, once a frame after the step and the animation: what of it isn't
    /// the players' games' to show.
    pub fn exclusive(&mut self, tables: &imoq_data::Tables, rng: &mut impl CcRand) {
        if self.dead == 3 {
            return;
        }
        match self.race {
            7 => self.exclusive_d(),
            14 => self.exclusive_l(tables, rng),
            _ => {}
        }
    }

    /// The race's own state as the game's oracle records it (`pcOracleState`).
    pub fn race_state(&self) -> Vec<f32> {
        match self.race {
            6 => vec![self.drift_angle, self.drift_brake],
            10 => self.race_state_g(),
            _ => Vec::new(),
        }
    }

    pub fn set_race_state(&mut self, v: &[f32]) {
        let g = |k: usize| v.get(k).copied().unwrap_or(0.0);
        if self.race == 6 {
            self.drift_angle = g(0);
            self.drift_brake = g(1);
        }
        if self.race == 10 {
            self.set_race_state_g(v);
        }
    }

    /// The race's constructor, after `initEnemy`: its model type, its own skill weights.
    fn init_race(&mut self, tables: &imoq_data::Tables, rng: &mut impl CcRand) {
        match self.race {
            14 => self.init_l(tables),
            10 => self.init_g(rng),
            1 => self.init_2(),
            2 => self.init_3(),
            3 => self.init_4(),
            4 => self.init_a(),
            5 => self.init_b(),
            6 => self.init_c(),
            7 => self.init_d(),
            8 => self.init_e(),
            9 => self.init_f(),
            11 => self.init_h(),
            12 => self.init_i(),
            13 => self.init_k(),
            15 => self.init_p(),
            16 => self.init_s(),
            17 => self.init_t(),
            18 => self.init_u(),
            19 => self.init_v(),
            20 => self.init_w(),
            21 => self.init_z(),
            _ => self.init_1(),
        }
    }

    /// The race's `think`.
    fn think(&mut self, view: &View, rng: &mut impl CcRand) {
        match self.race {
            10 => self.think_g(view, rng),
            _ => self.default_think(view, rng),
        }
    }

    /// The race's `action`: how each act moves, and its animation.
    fn action(&mut self, view: &View, rng: &mut impl CcRand) {
        match self.race {
            1 => self.action_2(view, rng),
            2 => self.action_3(view, rng),
            3 => self.action_4(view, rng),
            4 => self.action_a(view, rng),
            5 => self.action_b(view, rng),
            6 => self.action_c(view, rng),
            7 => self.action_d(view, rng),
            8 => self.action_e(view, rng),
            9 => self.action_f(view, rng),
            10 => self.action_g(view, rng),
            11 => self.action_h(view, rng),
            12 => self.action_i(view, rng),
            13 => self.action_k(view, rng),
            14 => self.action_l(view, rng),
            15 => self.action_p(view, rng),
            16 => self.action_s(view, rng),
            17 => self.action_t(view, rng),
            18 => self.action_u(view, rng),
            19 => self.action_v(view, rng),
            20 => self.action_w(view, rng),
            21 => self.action_z(view, rng),
            _ => self.action_1(view, rng),
        }
    }

    // ---- the animation ----

    /// `animEnemy`: its animation steps on (faster the more pressed it is, or as fast as it
    /// moves), and the notes it passes start and land its attack.
    pub fn animate(&mut self, view: &View) -> Vec<Deed> {
        if self.anm_num_old != self.anm_num {
            self.anim_pos = AnimPos::default();
        }
        let mut lspd: u16 = 256;
        let lcr = self.table.think.anm_spd;
        if lcr != 1.0 {
            match self.move_flag {
                1 => lspd = (lcr * (256.0 * (self.speed / self.max_spd))) as i32 as u16,
                2 => {
                    let lact = self.act;
                    self.act = 0;
                    self.select_target_by(view, 0);
                    let c = 1.0 - (self.target_dist / 400.0).clamp(0.0, 1.0);
                    lspd = (256.0 + 512.0 * c) as i32 as u16;
                    self.act = lact;
                    self.select_target(view);
                }
                _ => {
                    if self.dead == 0 && self.act != 6 {
                        lspd = (256.0 * (1.0 + self.crisis_rate)) as i32 as u16;
                    }
                }
            }
        }
        if lspd < 64 {
            lspd = 64;
        }
        let anims = self.anims.clone();
        let slot = self.anm_num.clamp(0, 12) as usize; // (13 in races G and T's longest tables)
        let fallback;
        let a = match anims.get(slot) {
            Some(a) => a,
            None => {
                fallback = imoq_data::anims::Anim::fallback(slot);
                &fallback
            }
        };
        let (flag, notes) = self.anim_pos.forward(a, lspd as u32);
        self.anm_flag = flag;
        let mut deeds = Vec::new();
        for n in notes {
            match n.event {
                NOTE_START => self.start_skill(&mut deeds),
                NOTE_HIT => self.affect_skill(view, &mut deeds),
                _ => {}
            }
        }
        self.anm_num_old = self.anm_num;
        deeds
    }

    /// `startSkill`: a spell is cast, a skill's SP paid.
    fn start_skill(&mut self, deeds: &mut Vec<Deed>) {
        let Some(skill) = self.skill.clone() else { return };
        match self.atk_num {
            2 | 3 => {
                // (`ccSkillRequest` pays for it, even below its cost: not a spell for its own
                // side, 0x50000, nor 178-180)
                let id = self.skill_id;
                if id > 1 && skill.ty & 0x50000 == 0 && !(178..=180).contains(&id) {
                    self.sp -= skill.cost;
                }
                if let Some(target) = self.skill_target {
                    deeds.push(Deed::Cast { target, skill_id: id, skill });
                }
            }
            4 | 5 => {
                if skill.cost <= self.sp {
                    self.sp -= skill.cost;
                }
            }
            _ => {}
        }
    }

    /// `affectSkill`: its target, there and in reach, is hit.
    fn affect_skill(&mut self, view: &View, deeds: &mut Vec<Deed>) {
        let (Some(target), Some(skill)) = (self.skill_target, self.skill.clone()) else { return };
        if self.mark_ok(view, target).is_some() && self.target_dist <= skill.trigger_range {
            deeds.push(Deed::Hit { target, skill });
        }
    }

    // ---- for the damage rule ----

    pub fn attacker(&self) -> Attacker {
        Attacker {
            ty: self.table.param.base.ty,
            abilities: Some((self.real.battle_ability.into(), self.real.attribute.into())),
            conditions: self.conditions,
            no_death: false,
        }
    }

    pub fn as_target(&self) -> Target {
        let p = &self.table.param;
        Target {
            ty: p.base.ty,
            hp: self.hp,
            sp: 0,
            abilities: self.real.battle_ability.into(),
            attributes: self.real.attribute.into(),
            invincible: 0,
            ent: true,
            table: Some(Table {
                abilities: p.elm.battle_ability.into(),
                attributes: p.elm.attribute.into(),
                exdefense: p.exdefense,
                max_pp: p.max_pp,
                p_def_pp: p.p_def_pp,
                m_def_pp: p.m_def_pp,
                drain_check: self.drained_kind,
            }),
            pp: self.pp,
            pp_count: self.pp_count,
        }
    }
}

/// The game's counters are shorts: they wrap.
fn short(n: i32) -> i32 {
    n as i16 as i32
}

/// `ccRand()`.
fn e_rand(rng: &mut impl CcRand) -> i32 {
    rng.cc_rand()
}

#[cfg(test)]
mod tests {
    use super::*;
    use imoq_data::anims::Anim;

    fn anim(frames: u32, looped: bool, notes: &[(u32, u32)]) -> Anim {
        Anim { frames, looped, notes: notes.iter().map(|&(frame, event)| Note { frame, event, param: 0 }).collect() }
    }

    #[test]
    fn an_animation_plays_as_the_games() {
        // 26 frames, a hit on 13: at full speed the first step passes frames 0-1, each next one
        // frame; the 13th step lands it; the 25th reaches the end (finished from then on)
        let a = anim(26, false, &[(13, NOTE_HIT), (0, 1)]);
        let mut p = AnimPos::default();
        let (f, n) = p.forward(&a, 256);
        assert_eq!((f, p.now, n.len()), (false, 1, 1), "frame 0's note on the first step");
        let mut landed = None;
        for step in 2..=30 {
            let (f, n) = p.forward(&a, 256);
            if n.iter().any(|n| n.event == NOTE_HIT) {
                landed = Some(step);
            }
            assert_eq!(f, step >= 25, "step {step}");
        }
        assert_eq!(landed, Some(13));
        // half speed: frame 13 reached on the 26th step
        let mut p = AnimPos::default();
        let at = (1..60).find(|_| p.forward(&a, 128).1.iter().any(|n| n.event == NOTE_HIT));
        assert_eq!(at, Some(26));
        // a loop goes round, its end never finishing it
        let l = anim(4, true, &[(0, 1)]);
        let mut p = AnimPos::default();
        let notes: Vec<usize> = (0..8).map(|_| p.forward(&l, 256).1.len()).collect();
        assert_eq!(notes, [1, 0, 0, 1, 0, 0, 1, 0]);
    }

    #[test]
    fn set_rad_turns_the_short_way() {
        let mut a = 3.0f32;
        set_rad(&mut a, -3.0, 0.5);
        assert!(a > 3.1 || a < -3.1, "{a}");
        let mut b = 0.0f32;
        set_rad(&mut b, 1.0, 0.25);
        assert!((b - 0.25).abs() < 1e-6);
        let mut c = 0.0f32;
        set_rad(&mut c, 1.0, -1.0); // toward the opposite of 1.0: 1.0 - pi
        assert!((c - (1.0 - PI)).abs() < 1e-5, "{c}");
    }
}
