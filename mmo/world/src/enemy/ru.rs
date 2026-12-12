//! Race 18 (enemyU.cpp: kinds 245-266). Kind 245 hovers: its zoffs and radCnt are set in
//! moveEU (its exclusive only drives the weapon and dust: visual).

use super::*;

impl Enemy {
    /// `ccEnemyU::ccEnemyU`: its model type by kind.
    pub(super) fn init_u(&mut self) {
        self.ene_type = match self.kind {
            246..=248 => 1,
            249..=251 => 2,
            252..=257 => 3,
            258..=261 => 4,
            262 => 5,
            263..=266 => 6,
            _ => 0,
        };
    }

    /// `ccEnemyU::action`.
    pub(super) fn action_u(&mut self, view: &View, rng: &mut impl CcRand) {
        match self.act {
            0 => {
                if self.act_cnt == 0 {
                    self.anm_num = 6;
                }
            }
            1..=4 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
            }
            6 => {
                if self.act_cnt == 0 {
                    self.atk_cnt = 0;
                } else {
                    self.atk_cnt = short(self.atk_cnt + 1);
                    if self.anm_flag {
                        self.action_flag = true;
                    }
                }
            }
            7 => {
                if self.act_cnt == 0 {
                    self.anm_num = (e_rand(rng) & 1) + 8;
                }
                if self.anm_flag {
                    self.action_flag = true;
                }
            }
            8 => {
                if self.act_cnt == 0 {
                    self.anm_num = 10;
                    self.speed = 0.0;
                }
            }
            _ => {}
        }
        self.move_eu(view, rng);
        self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
    }

    /// `ccEnemyU::moveEU`.
    fn move_eu(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        // (it chases in coarse steps: the float's low 18 to 21 bits cleared)
        let lrnd = (e_rand(rng) & 3) as u32;
        let mut ldirc = self.target_dirc.to_bits() as i32;
        ldirc >>= lrnd + 18;
        ldirc <<= lrnd + 18;
        self.target_dirc = f32::from_bits(ldirc as u32);

        match self.act {
            0 | 5 => {
                if self.target_flag {
                    let red = if self.act == 0 { 0.0 } else { 1.0 };
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, red);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                match self.ene_type {
                    0 | 1 => self.act_follow(self.target_dirc, 0.05, 0.5 * max, 0.03, 1.0),
                    2 | 3 => self.act_follow(self.target_dirc, 0.02, 0.5 * max, 0.03, 0.8),
                    4..=6 => self.act_follow(self.target_dirc, 0.005, 0.5 * max, 0.03, 0.6),
                    _ => {}
                }
                set_rad(&mut self.dirc, self.mdirc, 0.05);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.0);
                }
            }
            1 => match self.ene_type {
                0..=2 => self.act_escape_any(view, rng),
                3..=6 => {
                    if self.act_cnt == 0 {
                        self.opt_flag0 = e_rand(rng) & 1;
                        self.opt_flag1 = e_rand(rng) & 1;
                    }
                    let le;
                    let ls = 0.8;
                    if self.opt_flag0 == 0 {
                        le = 2;
                        if self.act_cnt == 0 {
                            let lmd = self.mdirc;
                            let ldd = self.dirc;
                            let lsp = self.speed;
                            self.act_escape(le, ls, view, rng);
                            let lrd = if self.mdirc > lmd { 1.0 } else { -1.0 };
                            self.mdirc = lmd;
                            self.dirc = ldd;
                            self.speed = lsp;
                            let mut ldo = rand_f(rng, 2.356_194_5);
                            if ldo < 0.0 {
                                ldo *= -1.0;
                            }
                            ldo *= lrd;
                            self.mdirc = pi_limit(self.mdirc + ldo);
                        }
                    } else {
                        le = 1;
                    }
                    self.act_escape(le, ls, view, rng);
                }
                _ => {}
            },
            4 => self.act_follow(self.base_dirc, 0.06, 0.5 * max, 0.1, 1.0),
            6 => {
                if self.target_flag {
                    if self.kind == 245 {
                        if self.atk_cnt == 0 {
                            self.mdirc = self.target_dirc;
                            self.dirc = self.target_dirc;
                        }
                        if self.atk_cnt < 32 && self.target_dist > self.table.think.atk_range_a {
                            self.act_follow(self.target_dirc, 0.08, 1.5 * max, 0.3, 0.0);
                        } else {
                            self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                        }
                    } else {
                        self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                    }
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }

        if self.kind == 245 {
            match self.act {
                6 => {
                    if self.atk_num == 0 || self.atk_num == 1 {
                        self.rad_cnt = from_short(to_short(self.rad_cnt).wrapping_add(0x123));
                    }
                }
                8 | 9 => set_dist(&mut self.zoffs, 0.0, 0.08),
                _ => {
                    self.rad_cnt = from_short(to_short(self.rad_cnt).wrapping_add(0x248));
                    self.zoffs = 80.0 + 30.0 * self.rad_cnt.sin();
                }
            }
        }
    }
}
