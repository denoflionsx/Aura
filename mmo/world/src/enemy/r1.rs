//! Race 1 (enemy1.cpp: Razine .. General Armor, kinds 0-12).

use super::*;

impl Enemy {
    /// `ccEnemy1::ccEnemy1`: its model type by kind.
    pub(super) fn init_1(&mut self) {
        self.ene_type = match self.kind {
            1 | 2 => 1,
            3 | 4 => 2,
            5 | 6 => 3,
            7..=9 => 4,
            10..=12 => 5,
            _ => 0,
        };
    }

    /// `ccEnemy1::action`: how each act moves, and its animation.
    pub(super) fn action_1(&mut self, view: &View, rng: &mut impl CcRand) {
        if self.anm_num == 7 && self.ene_type != 0 {
            // (it chases in steps of 1/512 of a turn and more: the float's low bits cleared)
            self.target_dirc = f32::from_bits(self.target_dirc.to_bits() & 0xFFC0_0000);
        }
        let max = self.max_spd;
        match self.act {
            0 | 5 => {
                if self.act == 0 && self.act_cnt == 0 {
                    self.anm_num = 6;
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                self.act_follow(self.target_dirc, 0.05, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.5);
                }
            }
            1 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                    self.opt_flag0 = e_rand(rng) & 1;
                }
                let ls = if self.ene_type >= 3 { 0.5 } else { 0.8 };
                let esc = if self.opt_flag0 == 0 { 0 } else { 2 };
                self.act_escape(esc, ls, view, rng);
            }
            4 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                self.act_follow(self.base_dirc, 0.06, 0.6 * max, 0.1, 1.0);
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
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                }
            }
            7 => {
                if self.act_cnt == 0 {
                    self.anm_num = (e_rand(rng) & 1) + 8;
                }
                if self.anm_flag {
                    self.action_flag = true;
                }
                set_dist(&mut self.speed, 0.0, 0.5);
            }
            8 => {
                if self.act_cnt == 0 {
                    self.anm_num = 10;
                    self.speed = 0.0;
                }
            }
            _ => {}
        }
        if self.anm_num == 7 {
            self.move_flag = 1;
        } else {
            self.move_flag = 0;
            if (self.ene_type == 2 || self.ene_type == 3) && (self.anm_num == 2 || self.anm_num == 3) {
                self.move_flag = 2;
            }
        }
        self.slow_to_turn();
    }
}
