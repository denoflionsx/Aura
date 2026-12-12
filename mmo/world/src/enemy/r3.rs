//! Race 2 (enemy3.cpp: kinds 22-34).

use super::*;

impl Enemy {
    /// `ccEnemy3::ccEnemy3`: its model type by kind; types 1 and 2 weigh their spells and
    /// skills (list entries 2-3) over their attacks (0-1).
    pub(super) fn init_3(&mut self) {
        self.ene_type = match self.kind {
            23..=28 => 1,
            29..=34 => 2,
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

    /// `ccEnemy3::action`.
    pub(super) fn action_3(&mut self, view: &View, rng: &mut impl CcRand) {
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
        self.move_e3(view, rng);
        self.move_flag = if self.anm_num == 7 {
            1
        } else if self.anm_num == 2 || self.anm_num == 3 {
            2
        } else {
            0
        };
    }

    /// `ccEnemy3::moveE3`.
    fn move_e3(&mut self, view: &View, rng: &mut impl CcRand) {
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
            1 => self.act_escape_any(view, rng),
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
