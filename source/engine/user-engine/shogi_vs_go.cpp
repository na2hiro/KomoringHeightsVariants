#include "shogi_vs_go.hpp"

#include <charconv>
#include <climits>
#include <sstream>

#include "../../usi.h"
#include "variant_usi.hpp"

namespace komori::shogi_vs_go {
namespace {

constexpr auto kRule = variant::Rule::shogi_vs_go;

struct Group {
  Bitboard members;
  Bitboard liberties;
};

Group FindGroup(const State& state, Square start, Color owner) {
  const auto friendly = state.Pieces(owner);
  const auto empty = ~state.Occupied();
  Bitboard pending{start};
  Group group{pending, ZERO};
  while (pending) {
    const auto neighbors = cross00StepEffect(pending.pop());
    const auto discovered = neighbors & friendly & ~group.members;
    group.members |= discovered;
    group.liberties |= neighbors & empty;
    pending |= discovered;
  }
  return group;
}

void SurroundCapture(State& next, Square to) {
  auto neighbors = cross00StepEffect(to) & next.board.Pieces(BLACK);
  while (neighbors) {
    const auto group = FindGroup(next, neighbors.pop(), BLACK);
    neighbors &= ~group.members;
    if (!group.liberties) {
      for (const auto square : group.members) {
        next.board.Capture(WHITE, square);
      }
    }
  }
}

// The generator has already verified the piece movement, drop and destination.
std::optional<State> Apply(const State& state, Color us, Turn turn) {
  const bool stone_drop = turn.stone_to != SQ_NB;
  const auto to = stone_drop ? turn.stone_to : to_sq(turn.piece_move);
  auto next = state;
  next.side = ~us;
  if (stone_drop) {
    next.stones |= to;
    if (us == BLACK) {
      --next.stone_hand;
    }
  } else {
    if (next.stones & to) {
      next.stones ^= to;
      ++next.stone_hand;
    }
    next.board.Play(us, turn.piece_move, CaptureEffect::normal);
  }
  if (us == WHITE) {
    SurroundCapture(next, to);
  } else if (!FindGroup(next, to, stone_drop ? WHITE : BLACK).liberties) {
    return std::nullopt;
  }
  next.king_captured = state.board.King(~us) != SQ_NB && next.board.King(~us) == SQ_NB;
  return next;
}

template <typename F>
bool GenerateCandidates(const State& state, const F& visit) {
  if (state.king_captured) {
    return false;
  }
  const auto us = state.side;
  const auto occupied = state.Occupied();
  const auto accept = [&](Turn turn) {
    const auto next = Apply(state, us, turn);
    return next && visit(turn, *next);
  };
  if (variant::GeneratePieceMoves<kRule>(state.board, us, occupied, ~state.Pieces(us), [&](Move move) {
        return (is_drop(move) || variant::CanLand<kRule>(state.board, us, move, CaptureEffect::normal)) &&
               accept(Turn{move});
      })) {
    return true;
  }
  if (us == WHITE || state.stone_hand) {
    for (const auto to : ~occupied) {
      if (accept(Turn{MOVE_NONE, to})) {
        return true;
      }
    }
  }
  return false;
}

bool CanCaptureKing(const State& state, Color us) {
  const auto king = state.board.King(~us);
  if (king == SQ_NB) {
    return false;
  }
  Bitboard targets{king};
  if (us == WHITE) {
    const auto group = FindGroup(state, king, BLACK);
    if (group.liberties && !group.liberties.more_than_one()) {
      return true;  // An unlimited stone can always fill the last liberty.
    }
    // A direct capture within the group can split it and surround the king.
    targets = group.members;
  }
  const auto occupied = state.Occupied();
  for (const auto to : targets) {
    for (const auto from : variant::PotentialAttackers(state.board, us, to, occupied)) {
      const auto piece = state.board.At(from);
      if (!(effects_from(piece, from, occupied) & to)) {
        continue;
      }
      for (const auto move : {make_move(from, to, piece), make_move_promote(from, to, piece)}) {
        if (variant::CanLand<kRule>(state.board, us, move, CaptureEffect::normal)) {
          const auto next = Apply(state, us, Turn{move});
          if (next && next->king_captured) {
            return true;
          }
        }
      }
    }
  }
  return false;
}

bool SamePosition(const State& lhs, const State& rhs) {
  if (lhs.side != rhs.side || lhs.stone_hand != rhs.stone_hand || (lhs.stones ^ rhs.stones)) {
    return false;
  }
  for (const auto side : COLOR) {
    if (lhs.board.HandOf(side) != rhs.board.HandOf(side) || (lhs.board.Pieces(side) ^ rhs.board.Pieces(side))) {
      return false;
    }
  }
  for (const auto square : lhs.board.Occupied()) {
    if (lhs.board.At(square) != rhs.board.At(square)) {
      return false;
    }
  }
  return true;
}

struct PendingPosition {
  const State& state;
  const PendingPosition* previous;
};

bool Repeats(const Game& game, const State& state, int count, const PendingPosition* pending = nullptr) {
  if (!pending && game.history.size() < 6) {
    return false;
  }
  for (auto position = pending; position; position = position->previous) {
    if (SamePosition(position->state, state) && --count == 0) {
      return true;
    }
  }
  for (const auto& previous : game.history) {
    if (SamePosition(previous, state) && --count == 0) {
      return true;
    }
  }
  return false;
}

bool IsEvasion(const Game& game, const State& next, const PendingPosition* pending = nullptr) {
  return next.king_captured || !CanCaptureKing(next, next.side) || Repeats(game, next, 3, pending);
}

bool HasEvasion(const Game& game, const State& state, const PendingPosition* pending = nullptr);

bool IsPawnDropMate(const Game& game, Turn turn, const State& next, const PendingPosition* pending = nullptr) {
  const auto move = turn.piece_move;
  if (!is_drop(move) || move_dropped_piece(move) != PAWN) {
    return false;
  }
  if (next.king_captured) {
    return true;
  }
  if (!CanCaptureKing(next, ~next.side) || Repeats(game, next, 3, pending)) {
    return false;
  }
  const PendingPosition after_drop{next, pending};
  return !HasEvasion(game, next, &after_drop);
}

bool HasEvasion(const Game& game, const State& state, const PendingPosition* pending) {
  // Only a reply that saves the king, wins by countercapture or draws by repetition counts.
  return GenerateCandidates(state, [&](Turn turn, const State& next) {
    return IsEvasion(game, next, pending) && !IsPawnDropMate(game, turn, next, pending);
  });
}

template <typename F>
bool Generate(const Game& game, const State& state, const F& visit) {
  return GenerateCandidates(
      state, [&](Turn turn, const State& next) { return !IsPawnDropMate(game, turn, next) && visit(turn, next); });
}

// Remove the finite stone count before passing the remaining hand to the SFEN validator.
bool ReadStoneHand(std::string& hand, std::uint64_t& count) {
  const auto stone = hand.find('O');
  if (stone == std::string::npos) {
    return true;
  }
  if (hand.find('O', stone + 1) != std::string::npos || hand.find('-') != std::string::npos) {
    return false;
  }
  auto first = stone;
  while (first && '0' <= hand[first - 1] && hand[first - 1] <= '9') {
    --first;
  }
  count = 1;
  if (first != stone) {
    const auto end = hand.data() + stone;
    const auto parsed = std::from_chars(hand.data() + first, end, count);
    if (parsed.ec != std::errc{} || parsed.ptr != end || hand[first] == '0' || count > INT_MAX) {
      return false;
    }
  }
  hand.erase(first, stone - first + 1);
  if (hand.empty()) {
    hand = "-";
  }
  return true;
}

}  // namespace

bool Game::IsDraw() const {
  return !Current().king_captured && Repeats(*this, Current(), 4);
}

bool Game::IsMated() const {
  const auto& state = Current();
  if (state.king_captured) {
    return true;
  }
  return !IsDraw() && CanCaptureKing(state, ~state.side) && !HasEvasion(*this, state);
}

bool Game::Play(const std::string& token) {
  if (IsDraw() || (token.size() != 4 && (token.size() != 5 || token[4] != '+' || token[1] == '*'))) {
    return false;
  }
  auto piece_token = token;
  const bool stone = token[0] == 'O' && token[1] == '*';
  if (stone) {
    piece_token[0] = 'P';  // Use the ordinary USI square parser.
  }
  const auto parsed = USI::to_move16(piece_token);
  if (parsed == MOVE_NONE) {
    return false;
  }
  const auto state = Current();
  return Generate(*this, state, [&](Turn turn, const State& next) {
    if (stone ? turn.stone_to == to_sq(parsed) : Move16(turn.piece_move) == parsed) {
      history.push_back(next);
      return true;
    }
    return false;
  });
}

std::string Game::Sfen() const {
  const auto& state = Current();
  std::ostringstream out;
  for (Rank rank = RANK_1; rank <= RANK_9; ++rank) {
    int empty = 0;
    for (File file = FILE_9; file >= FILE_1; --file) {
      const auto square = file | rank;
      const auto piece = state.board.At(square);
      const bool stone = state.stones & square;
      if (!stone && piece == NO_PIECE) {
        ++empty;
        continue;
      }
      if (empty) {
        out << empty;
        empty = 0;
      }
      if (stone) {
        out << 'o';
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
    if (owner == BLACK && state.stone_hand) {
      if (state.stone_hand > 1) {
        out << state.stone_hand;
      }
      out << 'O';
      has_hand = true;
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
    Generate(*this, Current(), [&](Turn turn, const State&) {
      moves.push_back(turn);
      return false;
    });
  }
  return moves;
}

std::optional<Game> ReadGame(const std::string& sfen) {
  std::istringstream in{sfen};
  std::string board, side, hand, ply, extra;
  std::uint64_t stone_hand = 0;
  if (!(in >> board >> side >> hand >> ply) || (in >> extra) || !ReadStoneHand(hand, stone_hand)) {
    return std::nullopt;
  }
  auto piece_board = board;
  std::replace(piece_board.begin(), piece_board.end(), 'o', '1');
  const auto physical = piece_board + ' ' + side + ' ' + hand + ' ' + ply;
  if (!variant::IsValidSfen(physical)) {
    return std::nullopt;
  }
  Bitboard stones = ZERO;
  File file = FILE_9;
  Rank rank = RANK_1;
  for (const char ch : board) {
    if (ch == '/') {
      file = FILE_9;
      ++rank;
    } else if (ch >= '1' && ch <= '9') {
      file -= File(ch - '0');
    } else if (ch != '+') {
      if (ch == 'o') {
        stones |= file | rank;
      }
      --file;
    }
  }
  Position pos;
  StateInfo state;
  pos.set(physical, &state, nullptr, true);
  return Game{{State{variant::Board{pos}, pos.side_to_move(), stones, stone_hand}}, pos.game_ply()};
}

std::string ToUsi(Turn turn) {
  std::ostringstream out;
  if (turn.stone_to != SQ_NB) {
    out << "O*" << turn.stone_to;
  } else {
    out << turn.piece_move;
  }
  return out.str();
}

variant_mate::Result<Turn> Solve(Game game, const variant_mate::Limits& limits, const std::atomic_bool& stop) {
  if (game.Current().board.King(~game.Current().side) == SQ_NB) {
    return {variant_mate::Outcome::no_win, {}};
  }
  const auto generate = [](const Game& path, const State& state, bool attack, const auto& visit) {
    return Generate(path, state, [&](Turn turn, const State& next) {
      const bool relevant = attack ? next.king_captured || CanCaptureKing(next, state.side) : IsEvasion(path, next);
      return relevant && visit(turn, next);
    });
  };
  return variant_mate::Solver<Game, Turn, decltype(generate)>{std::move(game), limits, stop, generate}.Run();
}

}  // namespace komori::shogi_vs_go
