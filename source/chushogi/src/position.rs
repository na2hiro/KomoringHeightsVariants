use minase_core::notation::{sfen, usi};
use minase_core::{Color, Move, MoveGenerator, PieceKind, Position, Rules, Square};

pub(crate) const RULES: minase_core::MoveRules = Rules::LISHOGI.moves;

#[derive(Clone)]
pub(crate) struct Root {
    pub position: Position,
    pub captured_last_royal: bool,
    move_number: u32,
}

impl Root {
    pub(crate) fn start() -> Self {
        Self {
            position: Position::initial(),
            captured_last_royal: false,
            move_number: 1,
        }
    }

    pub(crate) fn from_command(mut tokens: &[&str]) -> Result<Self, String> {
        let mut root = match tokens {
            ["startpos", remaining @ ..] => {
                tokens = remaining;
                Self::start()
            }
            ["sfen", board, side, lion_capture, ply, remaining @ ..] => {
                tokens = remaining;
                let setup = sfen::parse_extended_sfen(
                    &format!("{board} {side} {lion_capture} {ply}"),
                    RULES,
                )
                .map_err(|error| error.to_string())?;
                Self {
                    position: setup
                        .restore_position()
                        .map_err(|error| error.to_string())?,
                    captured_last_royal: false,
                    move_number: setup.next_move_number(),
                }
            }
            _ => return Err("expected startpos or four-field chushogi SFEN".into()),
        };
        let moves = match tokens {
            [] => return Ok(root),
            ["moves", moves @ ..] => moves,
            _ => return Err("expected moves after the initial position".into()),
        };
        let generator = MoveGenerator::new(RULES);
        for token in moves {
            if root.captured_last_royal {
                return Err(format!(
                    "{token}: the last opposing royal has already been captured"
                ));
            }
            let position = &mut root.position;
            let mv = parse_move(position, token)?;
            let opponent = position.side_to_move().opposite();
            let had_royal = !position.royal_pieces(opponent).is_empty();
            position
                .try_make_move(mv, &generator)
                .map_err(|_| format!("illegal move {token}"))?;
            root.captured_last_royal = had_royal && position.royal_pieces(opponent).is_empty();
            root.move_number = root.move_number.saturating_add(1).min(9999);
        }
        Ok(root)
    }

    pub(crate) fn sfen(&self) -> String {
        let lion_capture = self
            .position
            .lion_capture_square()
            .map_or_else(|| "-".to_owned(), sfen::square_to_text);
        format!(
            "{} {lion_capture} {}",
            sfen::to_sfen(&self.position),
            self.move_number
        )
    }

    pub(crate) fn moves(&self) -> String {
        let mut moves = Vec::new();
        if !self.captured_last_royal {
            MoveGenerator::new(RULES).generate_moves(&self.position, &mut moves);
        }
        moves
            .into_iter()
            .map(|mv| usi::text_generated(&self.position, mv))
            .collect::<Vec<_>>()
            .join(" ")
    }
}

pub(crate) fn parse_move(position: &Position, token: &str) -> Result<Move, String> {
    let mv = usi::parse(position, token).map_err(|error| format!("{token}: {error}"))?;
    // Minase collapses an empty intermediate square into the corresponding jump.
    // Validate the supplied path before accepting that equivalent representation.
    let mut ends = token.match_indices(|c: char| ('a'..='l').contains(&c));
    if let [Some(_), Some((mid_end, _)), Some(_)] = [ends.next(), ends.next(), ends.next()]
        && mv.mid.is_none()
    {
        let mid = usi::parse(position, &token[..mid_end + 1])
            .map_err(|error| format!("{token}: {error}"))?
            .to;
        if !valid_empty_step(position, mv, mid) {
            return Err(format!("illegal intermediate square in {token}"));
        }
    }
    Ok(mv)
}

fn valid_empty_step(position: &Position, mv: Move, mid: Square) -> bool {
    if mv.promote || position.piece_at(mid).is_some() {
        return false;
    }
    let forward = match position.side_to_move() {
        Color::Black => 1,
        Color::White => -1,
    };
    let file_step = mid.file() as i8 - mv.from.file() as i8;
    let rank_step = mid.rank() as i8 - mv.from.rank() as i8;
    match position.piece_at(mv.from).and_then(|piece| piece.kind()) {
        Some(PieceKind::Lion) => {
            file_step.abs().max(rank_step.abs()) == 1
                && mid
                    .file()
                    .abs_diff(mv.to.file())
                    .max(mid.rank().abs_diff(mv.to.rank()))
                    == 1
        }
        Some(PieceKind::HornedFalcon) => {
            file_step == 0
                && rank_step == forward
                && (mv.to == mv.from || mid.offset(0, forward) == Some(mv.to))
        }
        Some(PieceKind::SoaringEagle) => {
            file_step.abs() == 1
                && rank_step == forward
                && (mv.to == mv.from || mid.offset(file_step, forward) == Some(mv.to))
        }
        _ => false,
    }
}
