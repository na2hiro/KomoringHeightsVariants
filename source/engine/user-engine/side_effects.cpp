#include "side_effects.hpp"

#include <cstdlib>
#include <sstream>

#include "../../usi.h"
#include "variant_usi.hpp"

namespace komori::side_effects {
namespace {

using variant::Board;
using variant::Offset;
using variant::Rule;

Square Translate(Square square, Square from, Square to) {
  return Offset(square, file_of(to) - file_of(from), rank_of(to) - rank_of(from));
}

PieceType UnpromotedKind(Piece piece) {
  return type_of(piece) == KING ? KING : raw_type_of(piece);
}

// The first free square among the closest initial squares, ordered by file.
Square RebirthSquare(const Board& board, Piece piece, Square capture) {
  const auto owner = color_of(piece);
  const auto home = owner == BLACK ? RANK_9 : RANK_1;
  Bitboard homes = ZERO;
  switch (UnpromotedKind(piece)) {
    case PAWN:
      homes |= rank_bb(owner == BLACK ? RANK_7 : RANK_3);
      break;
    case LANCE:
      homes |= FILE_1 | home;
      homes |= FILE_9 | home;
      break;
    case KNIGHT:
      homes |= FILE_2 | home;
      homes |= FILE_8 | home;
      break;
    case SILVER:
      homes |= FILE_3 | home;
      homes |= FILE_7 | home;
      break;
    case GOLD:
      homes |= FILE_4 | home;
      homes |= FILE_6 | home;
      break;
    case KING:
      homes |= FILE_5 | home;
      break;
    case BISHOP:
      homes |= owner == BLACK ? SQ_88 : SQ_22;
      break;
    case ROOK:
      homes |= owner == BLACK ? SQ_28 : SQ_82;
      break;
    default:
      return SQ_NB;
  }
  auto best = SQ_NB;
  int distance = 2 * FILE_NB;
  for (const auto square : homes) {
    const int delta = std::abs(file_of(square) - file_of(capture));
    if (delta < distance) {
      best = SQ_NB;
      distance = delta;
    }
    if (delta == distance && best == SQ_NB && board.At(square) == NO_PIECE) {
      best = square;
    }
  }
  return best;
}

void Fall(Board& board) {
  for (Rank rank = RANK_1; rank <= RANK_9; ++rank) {
    auto to = FILE_1;
    for (File file = FILE_1; file <= FILE_9; ++file) {
      const auto square = file | rank;
      if (board.At(square) != NO_PIECE) {
        if (to != file) {
          board.Place(to | rank, board.Remove(square));
        }
        ++to;
      }
    }
  }
}

void FlipNipped(Board& board, Color us, Square to) {
  const auto enemy = board.Pieces(~us);
  for (const int df : {-1, 0, 1}) {
    for (const int dr : {-1, 0, 1}) {
      if (df == 0 && dr == 0) {
        continue;
      }
      auto square = Offset(to, df, dr);
      Bitboard nipped = ZERO;
      while (square != SQ_NB && (enemy & square)) {
        nipped |= square;
        square = Offset(square, df, dr);
      }
      if (square != SQ_NB && (board.Pieces(us) & square)) {
        for (const auto victim : nipped) {
          const auto kind = type_of(board.Remove(victim));
          // Losing a king to a change of allegiance is a royal threat.
          if (kind != KING) {
            board.Place(victim, make_piece(us, kind));
          }
        }
      }
    }
  }
}

void SwapFacing(Board& board, Color us, Square to) {
  const auto facing = Offset(to, 0, us == BLACK ? -1 : 1);
  const auto other = board.At(facing);
  if (other == NO_PIECE || color_of(other) == us) {
    return;
  }
  const auto piece = board.At(to);
  if (type_of(other) == type_of(piece)) {
    return;
  }
  board.Remove(to);
  board.Remove(facing);
  if (type_of(other) != KING) {
    board.Place(to, make_piece(us, type_of(other)));
  }
  if (type_of(piece) != KING) {
    board.Place(facing, make_piece(~us, type_of(piece)));
  }
}

const Bitboard& Edge() {
  static const Bitboard edge = file_bb(FILE_1) | file_bb(FILE_9) | rank_bb(RANK_1) | rank_bb(RANK_9);
  return edge;
}

void SinkDetached(Board& board, Bitboard changed) {
  // Only components bordering the departure square or containing the arrival can have detached.
  while (changed) {
    const auto start = changed.pop();
    if (board.At(start) == NO_PIECE) {
      continue;
    }
    Bitboard pending{start};
    auto group = pending;
    while (pending && !(group & Edge())) {
      const auto neighbors = cross00StepEffect(pending.pop()) & board.Occupied() & ~group;
      pending |= neighbors;
      group |= neighbors;
    }
    if (!(group & Edge())) {
      for (const auto square : group) {
        board.Remove(square);
      }
    }
    changed &= ~group;
  }
}

void FlipPromotion(Board& board, Color us, Square to) {
  const auto effects = effects_from(board.At(to), to, board.Occupied());
  for (const auto square : effects & board.Pieces(~us)) {
    const auto victim = board.At(square);
    if (PAWN <= raw_type_of(victim) && raw_type_of(victim) <= ROOK) {
      board.Remove(square);
      board.Place(square, static_cast<Piece>(victim ^ PIECE_PROMOTE));
    }
  }
}

Bitboard GluedPieces(const Board& board, Square from) {
  Bitboard cluster{from};
  auto pending = cluster;
  while (pending) {
    const auto square = pending.pop();
    const auto neighbors = cross00StepEffect(square) & board.Pieces(~color_of(board.At(square))) & ~cluster;
    cluster |= neighbors;
    pending |= neighbors;
  }
  return cluster ^ from;
}

bool HasNifu(const Board& board) {
  for (const auto owner : COLOR) {
    Bitboard files = ZERO;
    for (const auto square : board.Pieces(owner)) {
      if (board.At(square) != make_piece(owner, PAWN)) {
        continue;
      }
      if (files & square) {
        return true;
      }
      files |= file_bb(file_of(square));
    }
  }
  return false;
}

bool DeadSquare(Rule rule, PieceType kind, Color us, Square to) {
  return rule != Rule::donden && variant::DeadSquare<Rule::queen_king>(kind, us, to);
}

// Movement, promotion, and the primary destination have already been validated.
// Royal loss is represented on the temporary board for check detection.
std::optional<State> Apply(Rule rule, const State& state, Move move, Bitboard glued) {
  auto next = state;
  auto& board = next.board;
  const auto us = state.side;
  next.side = ~us;
  const auto to = to_sq(move);
  const auto drop = is_drop(move);
  const auto from = drop ? SQ_NB : from_sq(move);
  bool capture = false;

  if (drop) {
    board.Play(us, move, CaptureEffect::normal);
  } else {
    for (const auto square : glued) {
      board.Remove(square);
    }
    board.Remove(from);
    const auto victim = board.At(to);
    capture = victim != NO_PIECE;
    if (capture) {
      const bool can_rebirth = rule == Rule::kiruke && type_of(victim) != KING;
      const auto rebirth = can_rebirth ? RebirthSquare(board, victim, to) : SQ_NB;
      if (rebirth != SQ_NB) {
        board.Remove(to);
        board.Place(rebirth, make_piece(color_of(victim), UnpromotedKind(victim)));
      } else {
        board.Capture(us, to);
      }
    }
    board.Place(to, static_cast<Piece>(move >> 16));
    for (const auto square : glued) {
      const auto destination = Translate(square, from, to);
      if (destination == SQ_NB || board.At(destination) != NO_PIECE) {
        return std::nullopt;
      }
      board.Place(destination, state.board.At(square));
    }
  }

  switch (rule) {
    case Rule::gravity:
      Fall(board);
      break;
    case Rule::coin:
      if (!drop && next.coin != SQ_NB) {
        next.coin = Translate(next.coin, from, to);
        if (next.coin == SQ_NB || board.At(next.coin) != NO_PIECE) {
          return std::nullopt;
        }
      }
      break;
    case Rule::reversi:
      FlipNipped(board, us, to);
      break;
    case Rule::antikiruke:
      if (capture) {
        const auto rebirth = RebirthSquare(board, board.At(to), to);
        if (rebirth != SQ_NB) {
          board.Place(rebirth, board.Remove(to));
        }
      }
      break;
    case Rule::donden:
      if (!drop) {
        SwapFacing(board, us, to);
      }
      break;
    case Rule::underwater: {
      Bitboard changed{to};
      if (!drop) {
        changed |= cross00StepEffect(from);
      }
      SinkDetached(board, changed);
      break;
    }
    case Rule::nuclear:
      FlipPromotion(board, us, to);
      break;
    case Rule::atomic:
      if (capture) {
        board.Remove(to);
        for (const auto square : kingEffect(to) & board.Occupied()) {
          if (type_of(board.At(square)) != PAWN) {
            if (color_of(board.At(square)) == us) {
              board.Remove(square);
            } else {
              board.Capture(us, square);
            }
          }
        }
      }
      break;
    default:
      break;
  }

  if (state.board.King(us) != SQ_NB && board.King(us) == SQ_NB) {
    return std::nullopt;
  }
  if (rule == Rule::donden || rule == Rule::epoxy || rule == Rule::nuclear || rule == Rule::reversi) {
    if (HasNifu(board)) {
      return std::nullopt;
    }
  } else if (rule != Rule::gravity && type_of(board.At(to)) == PAWN &&
             variant::HasPawnOnFile(board, us, to, to)) {
    return std::nullopt;
  }
  return next;
}

template <typename F>
bool GenerateCandidates(Rule rule, const State& state, Bitboard targets, bool threat, const F& visit) {
  const auto us = state.side;
  const auto& board = state.board;
  const auto accept = [&](Move move, Bitboard glued) {
    const auto next = Apply(rule, state, move, glued);
    return next && visit(Turn{move}, *next);
  };
  for (const auto from : board.Pieces(us)) {
    const auto glued = rule == Rule::epoxy ? GluedPieces(board, from) : ZERO;
    const auto occupied = board.Occupied() & ~glued;
    const auto piece = board.At(from);
    const auto kind = type_of(piece);
    for (const auto to : effects_from(piece, from, occupied) & targets & ~(board.Pieces(us) & ~glued)) {
      if ((rule == Rule::no_promotion || !DeadSquare(rule, kind, us, to)) &&
          accept(make_move(from, to, piece), glued)) {
        return true;
      }
      if (rule != Rule::no_promotion && kind >= PAWN && kind <= ROOK && canPromote(us, from, to) &&
          accept(make_move_promote(from, to, piece), glued)) {
        return true;
      }
    }
  }
  for (PieceType kind = PAWN; kind <= GOLD; ++kind) {
    // A drop that would immediately remove the king cannot be a pawn drop.
    if (!hand_count(board.HandOf(us), kind) || (threat && kind == PAWN)) {
      continue;
    }
    for (const auto to : targets & ~(board.Occupied() | Bitboard(state.coin))) {
      if (!DeadSquare(rule, kind, us, to) && accept(make_move_drop(kind, to, us), ZERO)) {
        return true;
      }
    }
  }
  return false;
}

bool InCheck(Rule rule, const State& state, Color defender) {
  const auto king = state.board.King(defender);
  if (king == SQ_NB) {
    return false;
  }
  const bool indirect = rule == Rule::reversi || rule == Rule::donden ||
                        (rule == Rule::underwater && !(Edge() & king));
  Bitboard targets = indirect ? ~Bitboard(ZERO) : Bitboard(king);
  if (rule == Rule::atomic) {
    targets |= kingEffect(king) & state.board.Pieces(defender);
  }
  auto attack = state;
  attack.side = ~defender;
  // Like ordinary square attacks, this is a threat test rather than a recursive
  // check-evasion test. Captures or side effects that destroy both kings fail Apply.
  return GenerateCandidates(rule, attack, targets, true,
                            [&](Turn, const State& next) { return next.board.King(defender) == SQ_NB; });
}

bool HasReply(Rule rule, const State& state);

template <typename F>
bool Generate(Rule rule, const State& state, bool checks_only, const F& visit) {
  return GenerateCandidates(rule, state, ~Bitboard(ZERO), false, [&](Turn turn, const State& next) {
    if (state.board.King(next.side) != SQ_NB && next.board.King(next.side) == SQ_NB) {
      return false;
    }
    if (InCheck(rule, next, state.side)) {
      return false;
    }
    const bool pawn_drop = is_drop(turn.move) && move_dropped_piece(turn.move) == PAWN;
    if (checks_only || pawn_drop) {
      const bool checking = InCheck(rule, next, next.side);
      if ((checks_only && !checking) || (pawn_drop && checking && !HasReply(rule, next))) {
        return false;
      }
    }
    return visit(turn, next);
  });
}

bool HasReply(Rule rule, const State& state) {
  return Generate(rule, state, false, [](Turn, const State&) { return true; });
}

}  // namespace

bool Game::IsDraw() const { return std::count(history.begin(), history.end(), Current()) >= 4; }

bool Game::IsMated() const {
  return !IsDraw() && InCheck(rule, Current(), Current().side) && !HasReply(rule, Current());
}

bool Game::Play(const std::string& token) {
  if (IsDraw() || (token.size() != 4 && (token.size() != 5 || token[4] != '+' || token[1] == '*'))) {
    return false;
  }
  const auto parsed = USI::to_move16(token);
  if (parsed == MOVE_NONE) {
    return false;
  }
  const auto state = Current();
  return Generate(rule, state, false, [&](Turn turn, const State& next) {
    if (Move16(turn.move) != parsed) {
      return false;
    }
    history.push_back(next);
    return true;
  });
}

std::vector<Turn> Game::LegalTurns() const {
  std::vector<Turn> moves;
  if (!IsDraw()) {
    Generate(rule, Current(), false, [&](Turn turn, const State&) {
      moves.push_back(turn);
      return false;
    });
  }
  return moves;
}

std::string Game::Sfen() const {
  const auto& state = Current();
  std::ostringstream out;
  for (Rank rank = RANK_1; rank <= RANK_9; ++rank) {
    int empty = 0;
    for (File file = FILE_9; file >= FILE_1; --file) {
      const auto square = file | rank;
      const auto piece = state.board.At(square);
      if (piece == NO_PIECE && square != state.coin) {
        ++empty;
        continue;
      }
      if (empty) {
        out << empty;
        empty = 0;
      }
      if (square == state.coin) {
        out << 'C';
      } else {
        out << piece;
      }
    }
    if (empty) {
      out << empty;
    }
    if (rank != RANK_9) {
      out << '/';
    }
  }
  out << (state.side == BLACK ? " b " : " w ");
  bool has_hand = false;
  for (const auto owner : COLOR) {
    for (const auto kind : {ROOK, BISHOP, GOLD, SILVER, KNIGHT, LANCE, PAWN}) {
      const auto count = hand_count(state.board.HandOf(owner), kind);
      if (count) {
        if (count > 1) {
          out << count;
        }
        out << make_piece(owner, kind);
        has_hand = true;
      }
    }
  }
  if (!has_hand) {
    out << '-';
  }
  out << ' ' << initial_ply + history.size() - 1;
  return out.str();
}

std::optional<Game> ReadGame(Rule rule, const std::string& sfen) {
  std::istringstream in{sfen};
  std::string board, side, hand, ply, extra;
  if (!(in >> board >> side >> hand >> ply) || (in >> extra)) {
    return std::nullopt;
  }
  auto coin = SQ_NB;
  if (const auto marker = board.find('C'); marker != std::string::npos) {
    if (rule != Rule::coin || (marker && board[marker - 1] == '+') || board.find('C', marker + 1) != std::string::npos) {
      return std::nullopt;
    }
    int file = FILE_9;
    int rank = RANK_1;
    for (std::size_t i = 0; i < marker; ++i) {
      const auto ch = board[i];
      if (ch == '/') {
        ++rank;
        file = FILE_9;
      } else if (ch != '+') {
        file -= '1' <= ch && ch <= '9' ? ch - '0' : 1;
      }
    }
    if (file < FILE_1 || rank >= RANK_NB) {
      return std::nullopt;
    }
    coin = static_cast<File>(file) | static_cast<Rank>(rank);
    board[marker] = '1';
  }
  if (rule == Rule::no_promotion && board.find('+') != std::string::npos) {
    return std::nullopt;
  }
  const auto physical = board + ' ' + side + ' ' + hand + ' ' + ply;
  if (!variant::IsValidSfen(physical)) {
    return std::nullopt;
  }
  Position pos;
  StateInfo state;
  pos.set(physical, &state, nullptr, true);
  return Game{rule, {State{Board{pos}, pos.side_to_move(), coin}}, pos.game_ply()};
}

std::string ToUsi(Turn turn) { return USI::move(turn.move); }

variant_mate::Result<Turn> Solve(Game game, const variant_mate::Limits& limits, const std::atomic_bool& stop) {
  if (game.Current().board.King(~game.Current().side) == SQ_NB) {
    return {variant_mate::Outcome::no_win, {}};
  }
  const auto generate = [](const Game& path, const State& state, bool attack, const auto& visit) {
    return Generate(path.rule, state, attack, visit);
  };
  return variant_mate::Solver<Game, Turn, decltype(generate)>{std::move(game), limits, stop, generate}.Run();
}

}  // namespace komori::side_effects
