//! The game's rules, rewritten outside the engine, for the from-scratch server
//! (docs/mmo-server.md). Each rule is checked against the engine's own decisions by the oracle
//! (`imoq_oracle`, milestone 0): the engine records a rule's inputs, random draws and outcome
//! (`IMOQ_ORACLE`), and the rule here must decide the same from the same.
//!
//! Rules take their randomness from a [`Draws`] source, so a server can use its own generator and
//! the oracle can replay the engine's draws.

pub mod damage;

/// Where a rule's random numbers come from. A draw is what the game's `rand()` returns: a
/// non-negative `int` (the rule applies its own `%`).
pub trait Draws {
    fn draw(&mut self) -> i32;
}

/// The draws of a recorded decision, in order. Running out is a mismatch the oracle reports:
/// `draw` then returns 0 and `overrun` counts the extra draws.
pub struct Recorded<'a> {
    pub draws: &'a [i32],
    pub used: usize,
    pub overrun: usize,
}

impl<'a> Recorded<'a> {
    pub fn new(draws: &'a [i32]) -> Self {
        Recorded { draws, used: 0, overrun: 0 }
    }
}

impl Draws for Recorded<'_> {
    fn draw(&mut self) -> i32 {
        match self.draws.get(self.used) {
            Some(&d) => {
                self.used += 1;
                d
            }
            None => {
                self.overrun += 1;
                0
            }
        }
    }
}
