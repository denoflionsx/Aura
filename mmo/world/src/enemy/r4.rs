//! Race 3 (enemy4.cpp: kinds 35-47).

use super::*;

impl Enemy {
    /// `ccEnemy4::ccEnemy4`: its model type by kind; types 1 and 2 weigh their spells and
    /// skills (list entries 2-3) over their attacks (0-1).
    pub(super) fn init_4(&mut self) {
        self.ene_type = match self.kind {
            36..=41 => 1,
            42..=47 => 2,
            _ => 0,
        };
        if matches!(self.ene_type, 1 | 2) {
            for (i, lst) in self.skills.iter_mut().enumerate() {
                match i {
                    0 | 1 => lst.percentage = 0.1,
                    2 | 3 => lst.percentage = 0.4,
                    _ => {}
                }
            }
        }
    }

    /// `ccEnemy4::action`.
    pub(super) fn action_4(&mut self, view: &View, rng: &mut impl CcRand) {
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
        self.move_e4(view, rng);
        self.move_flag = if self.anm_num == 7 {
            1
        } else if self.anm_num == 2 || self.anm_num == 3 {
            2
        } else {
            0
        };
        self.slow_to_turn();
    }

    /// `ccEnemy4::moveE4`.
    fn move_e4(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 | 6 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else if self.act == 0 {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                self.act_follow(self.target_dirc, 0.01, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.5);
                }
            }
            1 => {
                if self.act_cnt == 0 {
                    self.opt_flag0 = e_rand(rng) & 1;
                }
                let esc = if self.opt_flag0 == 0 { 0 } else { 2 };
                self.act_escape(esc, 0.8, view, rng);
            }
            4 => self.act_follow(self.base_dirc, 0.06, 0.5 * max, 0.1, 1.0),
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 1.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }
}
