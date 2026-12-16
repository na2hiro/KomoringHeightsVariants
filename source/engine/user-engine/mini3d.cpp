#include "mini3d.hpp"

#include <charconv>
#include <cstdlib>
#include <sstream>

namespace komori::mini3d {
namespace {

constexpr int kWidth = 5;
constexpr int kLayer = kWidth * kWidth;
using Mask = std::bitset<kSquares>;

struct Coordinates {
  int file;
  int rank;
  int layer;
};

constexpr int SquareAt(int file, int rank, int layer) {
  return file + rank * kWidth + layer * kLayer;
}

constexpr Coordinates CoordinateOf(int square) {
  return {square % kWidth, square / kWidth % kWidth, square / kLayer};
}

std::string SquareName(int square) {
  const auto [file, rank, layer] = CoordinateOf(square);
  return {static_cast<char>('1' + file), static_cast<char>('a' + rank), static_cast<char>('1' + layer)};
}

struct SliderPaths {
  Mask rook;
  Mask bishop;
};

bool Between(int val, int a, int b) {
  return std::min(a, b) <= val && val <= std::max(a, b);
}

bool BishopDirection(int dx, int dy, int dz) {
  const int max = std::max({dx, dy, dz});
  return (dx == max) + (dy == max) + (dz == max) >= 2;
}

const auto& Paths() {
  // A rook's blockers fill the endpoint rectangle. A bishop's blockers are
  // the portions of the source's diagonal faces inside the endpoint cuboid.
  // In particular the bishop's blocker mask is directional.
  static const auto paths = [] {
    std::array<std::array<SliderPaths, kSquares>, kSquares> result{};
    for (int from = 0; from < kSquares; ++from) {
      const auto [x, y, z] = CoordinateOf(from);
      for (int to = 0; to < kSquares; ++to) {
        if (to == from) {
          continue;
        }
        const auto [tx, ty, tz] = CoordinateOf(to);
        const int dx = std::abs(tx - x), dy = std::abs(ty - y), dz = std::abs(tz - z);
        const bool rook = dx == 0 || dy == 0 || dz == 0;
        const bool bishop = BishopDirection(dx, dy, dz);
        if (!rook && !bishop) {
          continue;
        }
        auto& path = result[from][to];
        for (int cell = 0; cell < kSquares; ++cell) {
          if (cell == from || cell == to) {
            continue;
          }
          const auto [cx, cy, cz] = CoordinateOf(cell);
          if (!Between(cx, x, tx) || !Between(cy, y, ty) || !Between(cz, z, tz)) {
            continue;
          }
          if (rook) {
            path.rook.set(cell);
          }
          if (bishop) {
            const int a = std::abs(cx - x), b = std::abs(cy - y), c = std::abs(cz - z);
            const int max = std::max({dx, dy, dz});
            if ((dx == max && dy == max && a == b && a >= c) || (dx == max && dz == max && a == c && a >= b) ||
                (dy == max && dz == max && b == c && b >= a)) {
              path.bishop.set(cell);
            }
          }
        }
      }
    }
    return result;
  }();
  return paths;
}

bool Reaches(Piece piece, int from, int to, const Mask& occupied) {
  if (from == to) {
    return false;
  }
  const auto [x, y, z] = CoordinateOf(from);
  const auto [tx, ty, tz] = CoordinateOf(to);
  const int dx = std::abs(tx - x), dz = std::abs(tz - z);
  const int forward = color_of(piece) == BLACK ? y - ty : ty - y;
  const int dy = std::abs(forward);
  const bool adjacent = dx <= 1 && dy <= 1 && dz <= 1;
  switch (type_of(piece)) {
    case PAWN:
      return dx == 0 && dz == 0 && forward == 1;
    case LANCE:
      return dx == 0 && dz == 0 && forward > 0 && (Paths()[from][to].rook & occupied).none();
    case KNIGHT:
      return dx == 1 && dz == 1 && forward == 2;
    case SILVER:
      return adjacent && (forward == 1 || (forward == -1 && dx == 1 && dz == 1));
    case GOLD:
    case PRO_PAWN:
    case PRO_LANCE:
    case PRO_KNIGHT:
    case PRO_SILVER:
      return adjacent && (forward >= 0 || (dx == 0 && dz == 0));
    case KING:
      return adjacent;
    case DRAGON:
      if (adjacent) {
        return true;
      }
      [[fallthrough]];
    case ROOK:
      return (dx == 0 || dy == 0 || dz == 0) && (Paths()[from][to].rook & occupied).none();
    case HORSE:
      if (adjacent) {
        return true;
      }
      [[fallthrough]];
    case BISHOP:
      return BishopDirection(dx, dy, dz) && (Paths()[from][to].bishop & occupied).none();
    default:
      return false;
  }
}

bool InCheck(const State& state, Color defender) {
  const int king = state.kings[defender];
  if (king == kSquares) {
    return false;
  }
  for (int from = 0; from < kSquares; ++from) {
    const auto piece = state.board[from];
    if (piece != NO_PIECE && color_of(piece) != defender && Reaches(piece, from, king, state.occupied)) {
      return true;
    }
  }
  return false;
}

int EnemyDistance(int square, Color side) {
  const auto rank = CoordinateOf(square).rank;
  return side == BLACK ? rank : kWidth - 1 - rank;
}

bool DeadSquare(PieceType type, Color side, int square) {
  const int distance = EnemyDistance(square, side);
  return (type == PAWN || type == LANCE) ? distance == 0 : type == KNIGHT && distance <= 1;
}

bool HasPawnOnFile(const State& state, int square) {
  const auto [file, rank, layer] = CoordinateOf(square);
  const auto pawn = make_piece(state.side, PAWN);
  for (int y = 0; y < kWidth; ++y) {
    if (state.board[SquareAt(file, y, layer)] == pawn) {
      return true;
    }
  }
  return false;
}

bool HasLegalTurn(const State& state);

template <typename F>
bool Generate(const State& state, bool checks_only, const F& visit) {
  const auto us = state.side;
  const auto legal_after = [&](Turn turn, Piece moved) {
    auto next = state;
    next.side = ~us;
    if (turn.drop != NO_PIECE_TYPE) {
      sub_hand(next.hands[us], turn.drop);
    } else {
      if (const auto victim = next.board[turn.to]; victim != NO_PIECE) {
        add_hand(next.hands[us], raw_type_of(victim));
      }
      next.board[turn.from] = NO_PIECE;
      next.occupied.reset(turn.from);
    }
    next.board[turn.to] = moved;
    next.occupied.set(turn.to);
    if (type_of(moved) == KING) {
      next.kings[us] = turn.to;
    }
    if (InCheck(next, us)) {
      return false;
    }
    const bool pawn_drop = turn.drop == PAWN;
    const bool gives_check = (checks_only || pawn_drop) && InCheck(next, ~us);
    return (!checks_only || gives_check) && (!pawn_drop || !gives_check || HasLegalTurn(next)) && visit(turn, next);
  };

  for (int from = 0; from < kSquares; ++from) {
    const auto piece = state.board[from];
    if (piece == NO_PIECE || color_of(piece) != us) {
      continue;
    }
    const auto type = type_of(piece);
    for (int to = 0; to < kSquares; ++to) {
      const auto target = state.board[to];
      if ((target != NO_PIECE && (color_of(target) == us || type_of(target) == KING)) ||
          !Reaches(piece, from, to, state.occupied)) {
        continue;
      }
      if (!DeadSquare(type, us, to) && legal_after(Turn{from, to}, piece)) {
        return true;
      }
      if (PAWN <= type && type <= ROOK && (EnemyDistance(from, us) == 0 || EnemyDistance(to, us) == 0) &&
          legal_after(Turn{from, to, NO_PIECE_TYPE, true}, static_cast<Piece>(piece | PIECE_PROMOTE))) {
        return true;
      }
    }
  }
  for (PieceType pt = PAWN; pt <= GOLD; ++pt) {
    if (!hand_count(state.hands[us], pt)) {
      continue;
    }
    const auto piece = make_piece(us, pt);
    for (int to = 0; to < kSquares; ++to) {
      if (state.board[to] == NO_PIECE && !DeadSquare(pt, us, to) && (pt != PAWN || !HasPawnOnFile(state, to)) &&
          legal_after(Turn{kSquares, to, pt}, piece)) {
        return true;
      }
    }
  }
  return false;
}

bool HasLegalTurn(const State& state) {
  return Generate(state, false, [](Turn, const State&) { return true; });
}

}  // namespace

bool Game::IsDraw() const {
  if (history.size() < 7) {
    return false;
  }
  const auto& current = Current();
  int count = 0;
  for (const auto& previous : history) {
    if (previous.side == current.side && previous.hands == current.hands && previous.occupied == current.occupied &&
        previous.board == current.board && ++count == 4) {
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
  const auto state = Current();
  return Generate(state, false, [&](Turn turn, const State& next) {
    if (ToUsi(turn) != token) {
      return false;
    }
    history.push_back(next);
    return true;
  });
}

std::string Game::Sfen() const {
  const auto& state = Current();
  std::ostringstream out;
  for (int z = 0; z < kWidth; ++z) {
    if (z) {
      out << ':';
    }
    for (int y = 0; y < kWidth; ++y) {
      if (y) {
        out << '/';
      }
      int empty = 0;
      for (int x = kWidth - 1; x >= 0; --x) {
        const auto piece = state.board[SquareAt(x, y, z)];
        if (piece == NO_PIECE) {
          ++empty;
        } else {
          if (empty) {
            out << empty;
            empty = 0;
          }
          out << piece;
        }
      }
      if (empty) {
        out << empty;
      }
    }
  }
  out << (state.side == BLACK ? " b " : " w ");
  if (state.hands[BLACK] == Hand{} && state.hands[WHITE] == Hand{}) {
    out << '-';
  }
  for (const auto side : COLOR) {
    for (const auto type : {ROOK, BISHOP, GOLD, SILVER, KNIGHT, LANCE, PAWN}) {
      const int count = hand_count(state.hands[side], type);
      if (count > 1) {
        out << count;
      }
      if (count) {
        out << make_piece(side, type);
      }
    }
  }
  out << ' ' << initial_ply + history.size() - 1;
  return out.str();
}

std::vector<Turn> Game::LegalTurns() const {
  std::vector<Turn> turns;
  if (!IsDraw()) {
    Generate(Current(), false, [&](Turn turn, const State&) {
      turns.push_back(turn);
      return false;
    });
  }
  return turns;
}

std::optional<Game> ReadGame(const std::string& sfen) {
  // Initialise geometry on the USI thread before it can also be used in search.
  (void)Paths();
  std::istringstream in{sfen};
  std::string board, side, hands, ply, extra;
  if (!(in >> board >> side >> hands >> ply) || (in >> extra) || (side != "b" && side != "w")) {
    return std::nullopt;
  }
  int initial_ply = 0;
  const auto parsed = std::from_chars(ply.data(), ply.data() + ply.size(), initial_ply);
  if (parsed.ec != std::errc{} || parsed.ptr != ply.data() + ply.size() || initial_ply < 1) {
    return std::nullopt;
  }

  constexpr int inventory[] = {0, 18, 4, 4, 4, 2, 2, 4};
  std::array<int, PIECE_HAND_NB> used{};
  State state;
  state.side = side == "b" ? BLACK : WHITE;
  int file = 0, rank = 0, layer = 0;
  bool promoted = false;
  for (const char ch : board) {
    if (ch == '/' || ch == ':') {
      if (file != kWidth || promoted || (ch == ':' ? rank != kWidth - 1 : rank == kWidth - 1)) {
        return std::nullopt;
      }
      file = 0;
      if (ch == ':') {
        if (++layer == kWidth) {
          return std::nullopt;
        }
        rank = 0;
      } else {
        ++rank;
      }
    } else if (ch >= '1' && ch <= '5' && !promoted) {
      file += ch - '0';
    } else if (ch == '+' && !promoted) {
      promoted = true;
    } else {
      const auto index = PieceToCharBW.find(ch);
      if (index == std::string::npos || file >= kWidth) {
        return std::nullopt;
      }
      const auto base = static_cast<Piece>(index);
      const auto pt = type_of(base);
      if (pt < PAWN || pt > KING || (promoted && pt > ROOK)) {
        return std::nullopt;
      }
      const int sq = SquareAt(kWidth - 1 - file++, rank, layer);
      if (pt == KING) {
        auto& king = state.kings[color_of(base)];
        if (king != kSquares) {
          return std::nullopt;
        }
        king = sq;
      } else if (++used[pt] > inventory[pt]) {
        return std::nullopt;
      }
      state.board[sq] = promoted ? static_cast<Piece>(base | PIECE_PROMOTE) : base;
      state.occupied.set(sq);
      promoted = false;
    }
    if (file > kWidth) {
      return std::nullopt;
    }
  }
  if (layer != kWidth - 1 || rank != kWidth - 1 || file != kWidth || promoted ||
      (state.kings[BLACK] == kSquares && state.kings[WHITE] == kSquares) || InCheck(state, ~state.side)) {
    return std::nullopt;
  }
  if (hands != "-") {
    int count = 0;
    for (const char ch : hands) {
      if (ch >= '0' && ch <= '9') {
        count = count * 10 + ch - '0';
        if (count < 1 || count > inventory[PAWN]) {
          return std::nullopt;
        }
        continue;
      }
      const auto index = PieceToCharBW.find(ch);
      if (index == std::string::npos) {
        return std::nullopt;
      }
      const auto piece = static_cast<Piece>(index);
      const auto type = type_of(piece);
      count = std::max(count, 1);
      if (type < PAWN || type >= PIECE_HAND_NB || (used[type] += count) > inventory[type]) {
        return std::nullopt;
      }
      add_hand(state.hands[color_of(piece)], type, count);
      count = 0;
    }
    if (count) {
      return std::nullopt;
    }
  }
  return Game{{state}, initial_ply};
}

std::string ToUsi(Turn turn) {
  if (turn.drop != NO_PIECE_TYPE) {
    return std::string{PieceToCharBW[turn.drop], '*'} + SquareName(turn.to);
  }
  return SquareName(turn.from) + SquareName(turn.to) + (turn.promote ? "+" : "");
}

variant_mate::Result<Turn> Solve(Game game, const variant_mate::Limits& limits, const std::atomic_bool& stop) {
  if (game.Current().kings[~game.Current().side] == kSquares) {
    return {variant_mate::Outcome::no_win, {}};
  }
  const auto generate = [](const Game&, const State& state, bool checks, const auto& visit) {
    return Generate(state, checks, visit);
  };
  return variant_mate::Solver<Game, Turn, decltype(generate)>{std::move(game), limits, stop, generate}.Run();
}

}  // namespace komori::mini3d
