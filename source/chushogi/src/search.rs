use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};

use minase_core::movegen::CheckContext;
use minase_core::notation::usi;
use minase_core::{Bitboard, Color, Move, MoveGenerator, Position};

use crate::position::{RULES, Root};

pub(crate) const MAX_DEPTH: u32 = 255;

pub(crate) struct Limits {
    pub depth: u32,
    pub nodes: Option<u64>,
    pub time: Option<Duration>,
    pub root_moves: Option<Vec<Move>>,
}

pub(crate) enum Result {
    Mate(Vec<Move>),
    NoMate,
    Unknown,
}

fn takes_royals(position: &Position, mv: Move, royals: Bitboard) -> bool {
    !royals.is_empty()
        && position
            .captured_squares(mv)
            .into_iter()
            .flatten()
            .filter(|&square| royals.contains(square))
            .count()
            == royals.popcount() as usize
}

/// True only when the side to move can take all surviving opposing royals in one turn.
fn can_take_royals(position: &Position, generator: &MoveGenerator) -> bool {
    let royals = position.royal_pieces(position.side_to_move().opposite());
    if royals.is_empty() {
        return false;
    }
    let mut captures = Vec::new();
    generator.generate_captures(position, &mut captures);
    captures
        .into_iter()
        .any(|mv| takes_royals(position, mv, royals))
}

pub(crate) fn mated(root: &Root) -> bool {
    if root.captured_last_royal {
        return true;
    }
    let mut position = root.position.clone();
    let generator = MoveGenerator::new(RULES);
    if !position.is_in_check(&generator) {
        return false;
    }
    let side = position.side_to_move();
    let royals = position.royal_pieces(side.opposite());
    let mut moves = Vec::new();
    generator.generate_moves(&position, &mut moves);
    for mv in moves {
        if takes_royals(&position, mv, royals) {
            return false;
        }
        let undo = position.make_move_unchecked(mv, RULES);
        let evades = !can_take_royals(&position, &generator);
        position.unmake_move(undo);
        if evades {
            return false;
        }
    }
    true
}

struct Solver<'a> {
    generator: MoveGenerator,
    attacker: Color,
    path: Vec<Position>,
    limits: &'a Limits,
    stop: &'a AtomicBool,
    started: Instant,
    nodes: u64,
}

impl Solver<'_> {
    fn stopped(&self) -> bool {
        self.stop.load(Ordering::Relaxed)
            || self.limits.nodes.is_some_and(|limit| self.nodes >= limit)
            || self
                .limits
                .time
                .is_some_and(|limit| self.started.elapsed() >= limit)
    }

    fn search(&mut self, position: &mut Position, depth: u32) -> Result {
        if self.stopped() {
            return Result::Unknown;
        }
        self.nodes += 1;
        if self
            .path
            .iter()
            .any(|past| past.zobrist() == position.zobrist() && past == position)
        {
            return Result::NoMate;
        }
        self.path.push(position.clone());
        let result = self.expand(position, depth);
        self.path.pop();
        result
    }

    fn expand(&mut self, position: &mut Position, depth: u32) -> Result {
        let us = position.side_to_move();
        let attack = us == self.attacker;
        let opponent_royals = position.royal_pieces(us.opposite());
        let mut moves = Vec::new();
        self.generator.generate_moves(position, &mut moves);
        if self.path.len() == 1
            && let Some(root_moves) = &self.limits.root_moves
        {
            moves.retain(|mv| root_moves.contains(mv));
        }

        let mut checks = CheckContext::default();
        let mut longest = Vec::new();
        let mut unknown = false;
        for mv in moves {
            if self.stopped() {
                return Result::Unknown;
            }
            if takes_royals(position, mv, opponent_royals) {
                return if attack {
                    Result::Mate(vec![mv])
                } else {
                    Result::NoMate
                };
            }
            if attack && !checks.gives_check(position, &self.generator, mv) {
                continue;
            }
            let undo = position.make_move_unchecked(mv, RULES);
            let child = if can_take_royals(position, &self.generator) {
                None
            } else if depth == 0 {
                Some(Result::Unknown)
            } else {
                Some(self.search(position, depth - 1))
            };
            position.unmake_move(undo);

            match child {
                None => {}
                Some(Result::Unknown) if depth == 0 => return Result::Unknown,
                Some(Result::Unknown) => unknown = true,
                Some(Result::NoMate) if !attack => return Result::NoMate,
                Some(Result::NoMate) => {}
                Some(Result::Mate(mut line)) => {
                    line.insert(0, mv);
                    if attack {
                        return Result::Mate(line);
                    }
                    if line.len() > longest.len() {
                        longest = line;
                    }
                }
            }
        }
        if unknown {
            Result::Unknown
        } else if !attack && position.is_in_check(&self.generator) {
            Result::Mate(longest)
        } else {
            Result::NoMate
        }
    }
}

pub(crate) fn solve(mut root: Root, limits: &Limits, stop: &AtomicBool) -> Result {
    let position = &mut root.position;
    let attacker = position.side_to_move();
    if root.captured_last_royal || position.royal_pieces(attacker.opposite()).is_empty() {
        return Result::NoMate;
    }
    let mut solver = Solver {
        generator: MoveGenerator::new(RULES),
        attacker,
        path: Vec::new(),
        limits,
        stop,
        started: Instant::now(),
        nodes: 0,
    };
    for depth in (1..=limits.depth).step_by(2) {
        match solver.search(position, depth) {
            Result::Unknown if !solver.stopped() => {}
            result => return result,
        }
    }
    Result::Unknown
}

pub(crate) fn format_line(mut position: Position, line: Vec<Move>) -> String {
    let mut text = Vec::with_capacity(line.len());
    for mv in line {
        text.push(usi::text_generated(&position, mv));
        position.make_move_unchecked(mv, RULES);
    }
    text.join(" ")
}
