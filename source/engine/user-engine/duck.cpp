#include "duck.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

#include "../../usi.h"
#include "typedefs.hpp"
#include "variant_usi.hpp"

namespace komori::duck {
namespace {

constexpr auto kRule = variant::Rule::duck;

Bitboard CheckingPieces(const variant::Board& board, Color defender, Bitboard occupied) {
  const auto king = board.King(defender);
  if (king == SQ_NB) {
    return ZERO;
  }
  Bitboard checkers = ZERO;
  for (const auto from : variant::PotentialAttackers(board, ~defender, king, occupied)) {
    if (effects_from(board.At(from), from, occupied) & king) {
      checkers |= from;
    }
  }
  return checkers;
}

Bitboard SafeDuckSquares(const variant::Board& board, Color defender) {
  // With the old duck lifted, the new duck must block every attack on this king.
  // A step or jump check has no intervening squares.
  auto safe = ~Bitboard{ZERO};
  for (const auto from : CheckingPieces(board, defender, board.Occupied())) {
    safe &= between_bb(from, board.King(defender));
  }
  return safe;
}

bool HasLegalTurn(const State& state);

template <typename F>
bool Generate(const State& state, bool checks_only, const F& visit) {
  const auto us = state.side;
  const auto duck_square = Bitboard(state.duck);
  const auto occupied = state.board.Occupied() | duck_square;
  const auto targets = ~(state.board.Pieces(us) | duck_square | Bitboard(state.board.King(~us)));
  return variant::GeneratePieceMoves<kRule>(state.board, us, occupied, targets, [&](Move move) {
    if (!is_drop(move) && !variant::CanLand<kRule>(state.board, us, move, CaptureEffect::normal)) {
      return false;
    }
    auto next = state;
    next.side = ~us;
    next.board.Play(us, move, CaptureEffect::normal);
    auto legal_squares = ~(next.board.Occupied() | duck_square) & SafeDuckSquares(next.board, us);
    if (!legal_squares) {
      return false;
    }
    const bool pawn_drop = is_drop(move) && move_dropped_piece(move) == PAWN;
    const auto checking_squares = checks_only || pawn_drop ? ~SafeDuckSquares(next.board, ~us) : ZERO;
    if (checks_only) {
      legal_squares &= checking_squares;
    }
    for (const auto to : legal_squares) {
      next.duck = to;
      if (pawn_drop && (checking_squares & to) && !HasLegalTurn(next)) {
        continue;
      }
      if (visit(Turn{move, to}, next)) {
        return true;
      }
    }
    return false;
  });
}

bool HasLegalTurn(const State& state) {
  return Generate(state, false, [](Turn, const State&) { return true; });
}

bool InCheck(const State& state, Color defender) {
  return bool(CheckingPieces(state.board, defender, state.board.Occupied() | Bitboard(state.duck)));
}

bool SamePosition(const State& lhs, const State& rhs) {
  if (lhs.side != rhs.side || lhs.duck != rhs.duck) {
    return false;
  }
  for (const auto side : COLOR) {
    if (lhs.board.HandOf(side) != rhs.board.HandOf(side) || (lhs.board.Pieces(side) ^ rhs.board.Pieces(side))) {
      return false;
    }
  }
  for (const auto sq : lhs.board.Occupied()) {
    if (lhs.board.At(sq) != rhs.board.At(sq)) {
      return false;
    }
  }
  return true;
}

class Solver {
 public:
  Solver(Game game, const Limits& limits, const std::atomic_bool& stop)
      : game_{std::move(game)},
        attacker_{game_.Current().side},
        limits_{limits},
        stop_{stop},
        deadline_{std::chrono::steady_clock::now() + std::chrono::milliseconds(limits.time_ms)} {}

  Result Run() {
    if (game_.Current().board.King(~attacker_) == SQ_NB) {
      return {Outcome::no_win, {}};
    }
    const auto max_depth = limits_.depth > 0 ? std::min(limits_.depth, static_cast<int>(kDepthMax)) : kDepthMax;
    for (int depth = 1; depth <= max_depth && !Stopped(); depth += 2) {
      auto result = Search(depth);
      if (result.outcome != Outcome::unknown) {
        return result;
      }
    }
    return {Outcome::unknown, {}};
  }

 private:
  bool Stopped() const {
    return stop_.load(std::memory_order_relaxed) || (limits_.nodes && nodes_ >= limits_.nodes) ||
           (limits_.time_ms > 0 && std::chrono::steady_clock::now() >= deadline_);
  }

  Result Search(int depth) {
    if (Stopped()) {
      return {Outcome::unknown, {}};
    }
    ++nodes_;
    const auto state = game_.Current();
    const bool attack = state.side == attacker_;
    if (game_.IsDraw()) {
      return {Outcome::no_win, {}};
    }

    // Defender nodes always follow a completed checking turn.
    if (depth == 0) {
      return {HasLegalTurn(state) ? Outcome::unknown : Outcome::win, {}};
    }

    bool unknown = false;
    Result result{attack ? Outcome::no_win : Outcome::win, {}};
    const bool decided = Generate(state, attack, [&](Turn turn, const State& next) {
      if (Stopped()) {
        result = {Outcome::unknown, {}};
        return true;
      }
      game_.history.push_back(next);
      auto child = Search(depth - 1);
      game_.history.pop_back();
      if (child.outcome == Outcome::unknown) {
        unknown = true;
        return false;
      }
      if (child.outcome == Outcome::no_win) {
        if (attack) {
          return false;
        }
        result = {Outcome::no_win, {}};
        return true;
      }
      if (child.line.size() + 1 > result.line.size()) {
        child.line.insert(child.line.begin(), turn);
        result = std::move(child);
      }
      return attack;
    });
    if (!decided && unknown) {
      return {Outcome::unknown, {}};
    }
    return result;
  }

  Game game_;
  Color attacker_;
  Limits limits_;
  const std::atomic_bool& stop_;
  std::chrono::steady_clock::time_point deadline_;
  std::uint64_t nodes_ = 0;
};

}  // namespace

bool Game::IsDraw() const {
  if (history.size() < 7) {
    return false;
  }
  int occurrences = 0;
  for (const auto& previous : history) {
    if (SamePosition(previous, Current()) && ++occurrences == 4) {
      return true;
    }
  }
  return false;
}

bool Game::IsMated() const {
  return InCheck(Current(), Current().side) && !HasLegalTurn(Current());
}

bool Game::Play(const std::string& token) {
  if (IsDraw()) {
    return false;
  }
  const auto at = token.find('@');
  const auto piece = token.substr(0, at);
  if (piece.size() != 4 && (piece.size() != 5 || piece[4] != '+' || piece[1] == '*')) {
    return false;
  }
  if (at == std::string::npos || token.size() != at + 3 || token[at + 1] < '1' || token[at + 1] > '9' ||
      token[at + 2] < 'a' || token[at + 2] > 'i') {
    return false;
  }
  const auto duck_to = static_cast<File>(token[at + 1] - '1') | static_cast<Rank>(token[at + 2] - 'a');
  const auto move = USI::to_move16(piece);
  const auto state = Current();
  return Generate(state, false, [&](Turn turn, const State& next) {
    if (Move16(turn.piece_move) != move || turn.duck_to != duck_to) {
      return false;
    }
    history.push_back(next);
    return true;
  });
}

std::string Game::Sfen() const {
  const auto& current = Current();
  std::ostringstream out;
  for (Rank rank = RANK_1; rank <= RANK_9; ++rank) {
    int empty = 0;
    for (File file = FILE_9; file >= FILE_1; --file) {
      const auto sq = file | rank;
      const auto piece = current.board.At(sq);
      if (sq != current.duck && piece == NO_PIECE) {
        ++empty;
        continue;
      }
      if (empty) {
        out << empty;
        empty = 0;
      }
      if (sq == current.duck) {
        out << 'D';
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
  out << (current.side == BLACK ? " b " : " w ");
  bool has_hand = false;
  for (const auto side : COLOR) {
    for (const auto pt : {ROOK, BISHOP, GOLD, SILVER, KNIGHT, LANCE, PAWN}) {
      const auto count = hand_count(current.board.HandOf(side), pt);
      if (count) {
        if (count > 1) {
          out << count;
        }
        out << make_piece(side, pt);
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

std::vector<Turn> Game::LegalTurns() const {
  std::vector<Turn> moves;
  if (!IsDraw()) {
    Generate(Current(), false, [&](Turn turn, const State&) {
      moves.push_back(turn);
      return false;
    });
  }
  return moves;
}

std::optional<Game> ReadGame(const std::string& sfen) {
  std::istringstream in{sfen};
  std::string board, side, hand, ply, extra;
  if (!(in >> board >> side >> hand >> ply) || (in >> extra)) {
    return std::nullopt;
  }
  const auto marker = board.find('D');
  if (marker != std::string::npos) {
    board[marker] = '1';
  }
  const auto physical = board + " " + side + " " + hand + " " + ply;
  if (!variant::IsValidSfen(physical)) {
    return std::nullopt;
  }
  Square duck_square = SQ_NB;
  if (marker != std::string::npos) {
    File file = FILE_9;
    Rank rank = RANK_1;
    for (std::size_t i = 0; i < marker; ++i) {
      const char ch = board[i];
      if (ch == '/') {
        file = FILE_9;
        ++rank;
      } else if (ch >= '1' && ch <= '9') {
        file -= File(ch - '0');
      } else if (ch != '+') {
        --file;
      }
    }
    duck_square = file | rank;
  }
  Position pos;
  StateInfo state;
  pos.set(physical, &state, nullptr, true);
  const State initial{variant::Board{pos}, pos.side_to_move(), duck_square};
  if (InCheck(initial, ~initial.side)) {
    return std::nullopt;
  }
  return Game{{initial}, pos.game_ply()};
}

std::string ToUsi(Turn turn) {
  std::ostringstream out;
  out << turn.piece_move << '@' << turn.duck_to;
  return out.str();
}

Result Solve(Game game, const Limits& limits, const std::atomic_bool& stop) {
  return Solver{std::move(game), limits, stop}.Run();
}

}  // namespace komori::duck
