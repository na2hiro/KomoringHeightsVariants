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

template <typename F>
bool Generate(const State& state, const F& visit) {
  const auto us = state.side;
  const auto duck_square = Bitboard(state.duck);
  const auto occupied = state.board.Occupied() | duck_square;
  const auto targets = ~(state.board.Pieces(us) | duck_square);
  return variant::GeneratePieceMoves<kRule>(state.board, us, occupied, targets, [&](Move move) {
    if (!is_drop(move) && !variant::CanLand<kRule>(state.board, us, move, CaptureEffect::normal)) {
      return false;
    }
    auto next = state;
    next.side = ~us;
    next.king_captured = to_sq(move) == state.board.King(~us);
    next.board.Play(us, move, CaptureEffect::normal);
    if (next.king_captured) {
      return visit(Turn{move, SQ_NB}, next);
    }
    for (const auto to : ~(next.board.Occupied() | duck_square)) {
      next.duck = to;
      if (visit(Turn{move, to}, next)) {
        return true;
      }
    }
    return false;
  });
}

Move KingCapture(const State& state) {
  const auto us = state.side;
  const auto to = state.board.King(~us);
  if (to == SQ_NB) {
    return MOVE_NONE;
  }
  const auto occupied = state.board.Occupied() | Bitboard(state.duck);
  for (const auto from : variant::PotentialAttackers(state.board, us, to, occupied)) {
    const auto pc = state.board.At(from);
    if (!(effects_from(pc, from, occupied) & to)) {
      continue;
    }
    const auto move = make_move(from, to, pc);
    if (variant::CanLand<kRule>(state.board, us, move, CaptureEffect::normal)) {
      return move;
    }
    const auto promotion = make_move_promote(from, to, pc);
    if (variant::CanLand<kRule>(state.board, us, promotion, CaptureEffect::normal)) {
      return promotion;
    }
  }
  return MOVE_NONE;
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
    if (game_.Current().king_captured) {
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
    if (game_.IsDraw() || state.board.King(~attacker_) == SQ_NB) {
      return {Outcome::no_win, {}};
    }
    // A capture ends the game before any duck placement or reply.
    if (const auto capture = KingCapture(state); capture != MOVE_NONE) {
      if (!attack) {
        return {Outcome::no_win, {}};
      }
      return {Outcome::win, {{capture, SQ_NB}}};
    }

    if (depth == 1) {
      const bool has_turn = Generate(state, [](Turn, const State&) { return true; });
      return {has_turn ? Outcome::unknown : Outcome::no_win, {}};
    }

    bool unknown = false;
    Result result{Outcome::no_win, {}};
    const bool decided = Generate(state, [&](Turn turn, const State& next) {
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
      if (child.line.size() >= result.line.size()) {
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
  if (Current().king_captured || history.size() < 7) {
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

bool Game::Play(const std::string& token) {
  if (Current().king_captured || IsDraw()) {
    return false;
  }
  const auto at = token.find('@');
  const auto piece = token.substr(0, at);
  if (piece.size() != 4 && (piece.size() != 5 || piece[4] != '+' || piece[1] == '*')) {
    return false;
  }
  Square duck_to = SQ_NB;
  if (at != std::string::npos) {
    if (token.size() != at + 3 || token[at + 1] < '1' || token[at + 1] > '9' ||
        token[at + 2] < 'a' || token[at + 2] > 'i') {
      return false;
    }
    duck_to = static_cast<File>(token[at + 1] - '1') | static_cast<Rank>(token[at + 2] - 'a');
  }
  const auto move = USI::to_move16(piece);
  const auto state = Current();
  return Generate(state, [&](Turn turn, const State& next) {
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
  if (!Current().king_captured && !IsDraw()) {
    Generate(Current(), [&](Turn turn, const State&) {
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
  return Game{{{variant::Board{pos}, pos.side_to_move(), duck_square}}, pos.game_ply()};
}

std::string ToUsi(Turn turn) {
  if (turn.duck_to == SQ_NB) {
    return USI::move(turn.piece_move);
  }
  std::ostringstream out;
  out << turn.piece_move << '@' << turn.duck_to;
  return out.str();
}

Result Solve(Game game, const Limits& limits, const std::atomic_bool& stop) {
  return Solver{std::move(game), limits, stop}.Run();
}

}  // namespace komori::duck
