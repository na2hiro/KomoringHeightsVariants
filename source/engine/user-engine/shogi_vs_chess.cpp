#include "shogi_vs_chess.hpp"

#include <charconv>
#include <cstdlib>
#include <sstream>

#include "variant_rules.hpp"

namespace komori::shogi_vs_chess {
namespace {

enum ChessKind : Kind {
  kPawn = PIECE_TYPE_NB,
  kKnight,
  kBishop,
  kRook,
  kQueen,
  kKing,
  kPromotedKnight,
  kPromotedBishop,
  kPromotedRook,
  kPromotedQueen,
};

constexpr std::string_view kShogiSymbols = " PLNSBRGK";
constexpr std::string_view kChessSymbols = "CJETQU";
constexpr std::array<Kind, 12> kHandOrder{ROOK, BISHOP, GOLD,  SILVER,  KNIGHT,  LANCE,
                                          PAWN, kQueen, kRook, kBishop, kKnight, kPawn};
constexpr std::array<Kind, 4> kPawnPromotions{kPromotedQueen, kPromotedRook, kPromotedBishop, kPromotedKnight};
constexpr std::array<Square, 2> kRookHomes{SQ_21, SQ_91};
constexpr Square kKingHome = SQ_51;
constexpr std::array<int, kKing + 1> kInventory{0, 9, 2, 2, 2, 1, 1, 2, 1, 0, 0, 0, 0, 0, 0, 0, 8, 2, 2, 2, 1, 1};

using variant::Offset;

bool IsRoyal(Kind kind) {
  return kind == KING || kind == kKing;
}

Kind Base(Kind kind) {
  if (kind >= kPromotedKnight) {
    return kPawn;
  }
  return kind >= PRO_PAWN && kind <= DRAGON ? kind - PIECE_TYPE_PROMOTE : kind;
}

std::size_t HandIndex(Kind kind) {
  // The unused royal and promoted shogi slots need no storage in hand.
  return kind >= kPawn ? kind - kPawn + KING : kind;
}

bool IsShogiPromotion(Kind kind) {
  return PRO_PAWN <= kind && kind <= DRAGON;
}
bool CanPromoteShogi(Kind kind) {
  return PAWN <= kind && kind <= ROOK;
}

char Symbol(Kind kind) {
  if (kind >= kPromotedKnight) {
    kind = kind - kPromotedKnight + kKnight;
  }
  return kind >= kPawn ? kChessSymbols[kind - kPawn] : kShogiSymbols[Base(kind)];
}

Cell ReadCell(char ch, bool promoted) {
  const bool white = ch >= 'a' && ch <= 'z';
  const char symbol = white ? ch - 'a' + 'A' : ch;
  if (const auto index = kShogiSymbols.find(symbol); index != std::string_view::npos && index != 0) {
    const auto kind = static_cast<Kind>(index);
    if (promoted && !CanPromoteShogi(kind)) {
      return {};
    }
    return {static_cast<Kind>(promoted ? kind + PIECE_TYPE_PROMOTE : kind), white ? WHITE : BLACK};
  }
  if (const auto index = kChessSymbols.find(symbol); index != std::string_view::npos) {
    const auto kind = static_cast<Kind>(kPawn + index);
    if (promoted && (kind == kPawn || kind == kKing)) {
      return {};
    }
    return {static_cast<Kind>(promoted ? kind - kKnight + kPromotedKnight : kind), white ? WHITE : BLACK};
  }
  return {};
}

std::string SquareName(Square square) {
  return {static_cast<char>('1' + file_of(square)), static_cast<char>('a' + rank_of(square))};
}

Square ReadSquare(std::string_view name) {
  if (name.size() != 2 || name[0] < '1' || name[0] > '9' || name[1] < 'a' || name[1] > 'i') {
    return SQ_NB;
  }
  return File(name[0] - '1') | Rank(name[1] - 'a');
}

bool DeadSquare(Kind kind, Color side, Square to) {
  return kind == kPawn ? relative_rank(side, rank_of(to)) == RANK_1
                       : kind < kPawn &&
                             variant::DeadSquare<variant::Rule::shogi_vs_chess>(static_cast<PieceType>(kind), side, to);
}

Bitboard ChessKnight(Square from) {
  static const auto attacks = [] {
    std::array<Bitboard, SQ_NB> result;
    for (const auto sq : SQ) {
      auto mask = knightEffect(BLACK, sq) | knightEffect(WHITE, sq);
      for (const int file : {-2, 2}) {
        for (const int rank : {-1, 1}) {
          mask |= Offset(sq, file, rank);
        }
      }
      result[sq] = mask;
    }
    return result;
  }();
  return attacks[from];
}

Bitboard Attacks(Cell cell, Square from, Bitboard occupied) {
  switch (cell.kind) {
    case kPawn: {
      const int forward = cell.owner == BLACK ? -1 : 1;
      return Bitboard(Offset(from, -1, forward)) | Offset(from, 1, forward);
    }
    case kKnight:
    case kPromotedKnight:
      return ChessKnight(from);
    case kBishop:
    case kPromotedBishop:
      return bishopEffect(from, occupied);
    case kRook:
    case kPromotedRook:
      return rookEffect(from, occupied);
    case kQueen:
    case kPromotedQueen:
      return bishopEffect(from, occupied) | rookEffect(from, occupied);
    case kKing:
      return kingEffect(from);
    default:
      return effects_from(make_piece(cell.owner, static_cast<PieceType>(cell.kind)), from, occupied);
  }
}

bool InCheck(const State& state, Color defender) {
  const auto king = state.kings[defender];
  if (king == SQ_NB) {
    return false;
  }
  const auto occupied = state.Occupied();
  const auto candidates = rookEffect(king, occupied) | bishopEffect(king, occupied) | ChessKnight(king);
  for (const auto from : candidates& state.pieces[~defender]) {
    if (Attacks(state.board[from], from, occupied) & king) {
      return true;
    }
  }
  return false;
}

bool HasHomeKing(const State& state) {
  return state.kings[WHITE] == kKingHome && state.board[kKingHome].kind == kKing;
}

bool HasHomeRook(const State& state, Square home) {
  return state.board[home].kind == kRook && state.board[home].owner == WHITE;
}

unsigned HomeRight(Square square) {
  if (square == kKingHome) {
    return 3;
  }
  return (square == kRookHomes[0] ? 1 : 0) | (square == kRookHomes[1] ? 2 : 0);
}

Square CastleDestination(const State& state, std::size_t wing) {
  const auto rook = kRookHomes[wing];
  const int step = wing == 0 ? -1 : 1;
  for (auto sq = Offset(kKingHome, step, 0); sq != rook; sq = Offset(sq, step, 0)) {
    if (state.board[sq].kind != NO_PIECE_TYPE) {
      return SQ_NB;
    }
  }
  if (InCheck(state, WHITE)) {
    return SQ_NB;
  }
  auto through = state;
  through.Place(kKingHome, {});
  through.Place(Offset(kKingHome, step, 0), {kKing, WHITE});
  return InCheck(through, WHITE) ? SQ_NB : Offset(kKingHome, 2 * step, 0);
}

Square PawnVictim(Square to, Color capturing) {
  return Offset(to, 0, capturing == BLACK ? 1 : -1);
}

State After(const State& state, Turn turn, Kind kind) {
  auto next = state;
  const auto us = state.side;
  next.side = ~us;
  next.en_passant = SQ_NB;
  next.castling &= ~(HomeRight(turn.from) | HomeRight(turn.to));
  next.fresh_pawns &= ~Bitboard(turn.to);
  if (turn.drop != NO_PIECE_TYPE) {
    --next.hands[us][HandIndex(turn.drop)];
  } else {
    const auto victim = turn.capture_at == SQ_NB ? turn.to : turn.capture_at;
    if (const auto captured = state.board[victim].kind; captured != NO_PIECE_TYPE) {
      ++next.hands[us][HandIndex(Base(captured))];
      next.Place(victim, {});
    }
    next.Place(turn.from, {});
    next.fresh_pawns &= ~Bitboard(turn.from);
    if (turn.rook_from != SQ_NB) {
      next.Place(turn.rook_from, {});
      next.Place(file_of(turn.to) < file_of(turn.from) ? SQ_41 : SQ_61, {kRook, us});
    }
    if (kind == kPawn && std::abs(rank_of(turn.from) - rank_of(turn.to)) == 2) {
      next.en_passant = PawnVictim(turn.to, us);
    }
  }
  next.Place(turn.to, {kind, us});
  return next;
}

bool HasLegalTurn(const State& state);

template <typename F>
bool Generate(const State& state, bool checks_only, const F& visit) {
  const auto us = state.side;
  const auto them = ~us;
  const auto occupied = state.Occupied();
  const auto targets = ~(state.pieces[us] | state.kings[them]);
  const auto legal_after = [&](Turn turn, Kind kind) {
    const auto next = After(state, turn, kind);
    if (InCheck(next, us)) {
      return false;
    }
    const bool pawn_drop = turn.drop == PAWN;
    const bool gives_check = (checks_only || pawn_drop) && InCheck(next, them);
    return (!checks_only || gives_check) && (!pawn_drop || !gives_check || HasLegalTurn(next)) && visit(turn, next);
  };

  Bitboard shogi_pawns = ZERO;
  for (const auto from : state.pieces[us]) {
    const auto cell = state.board[from];
    const auto kind = cell.kind;
    auto moves = Attacks(cell, from, occupied);
    if (kind == PAWN) {
      shogi_pawns |= from;
    }
    if (kind == kPawn) {
      moves &= state.pieces[them] | state.en_passant;
      const auto one = Offset(from, 0, us == BLACK ? -1 : 1);
      if (one != SQ_NB && !(occupied & one)) {
        moves |= one;
        const auto two = Offset(one, 0, us == BLACK ? -1 : 1);
        if ((state.fresh_pawns & from) && !(occupied & two)) {
          moves |= two;
        }
      }
    }
    for (const auto to : moves& targets) {
      Turn turn{from, to};
      if (kind == kPawn && to == state.en_passant && file_of(to) != file_of(from)) {
        turn.capture_at = PawnVictim(to, us);
      }
      const bool dead_square = DeadSquare(kind, us, to);
      if (!dead_square && legal_after(turn, kind)) {
        return true;
      }
      if (kind == kPawn && dead_square) {
        for (const auto promoted : kPawnPromotions) {
          turn.promotion = promoted;
          if (legal_after(turn, promoted)) {
            return true;
          }
        }
      }
      if (CanPromoteShogi(kind) && canPromote(us, from, to)) {
        turn.promotion = kind + PIECE_TYPE_PROMOTE;
        if (legal_after(turn, turn.promotion)) {
          return true;
        }
      }
    }
  }
  if (us == WHITE) {
    for (std::size_t wing = 0; wing < kRookHomes.size(); ++wing) {
      if (state.castling & (1u << wing)) {
        const auto to = CastleDestination(state, wing);
        if (to != SQ_NB && legal_after({kKingHome, to, NO_PIECE_TYPE, NO_PIECE_TYPE, SQ_NB, kRookHomes[wing]}, kKing)) {
          return true;
        }
      }
    }
  }
  const auto empty = ~occupied;
  for (const auto kind : kHandOrder) {
    if (!state.hands[us][HandIndex(kind)]) {
      continue;
    }
    for (const auto to : empty) {
      if (!DeadSquare(kind, us, to) && (kind != PAWN || !(shogi_pawns & file_bb(file_of(to)))) &&
          legal_after({SQ_NB, to, kind}, kind)) {
        return true;
      }
    }
  }
  return false;
}

bool HasLegalTurn(const State& state) {
  return Generate(state, false, [](Turn, const State&) { return true; });
}

bool SamePosition(const State& lhs, const State& rhs) {
  if (lhs.side != rhs.side || lhs.castling != rhs.castling || lhs.en_passant != rhs.en_passant ||
      lhs.hands != rhs.hands || (lhs.fresh_pawns ^ rhs.fresh_pawns) || (lhs.pieces[BLACK] ^ rhs.pieces[BLACK]) ||
      (lhs.pieces[WHITE] ^ rhs.pieces[WHITE])) {
    return false;
  }
  for (const auto sq : lhs.Occupied()) {
    if (lhs.board[sq].kind != rhs.board[sq].kind) {
      return false;
    }
  }
  return true;
}

}  // namespace

void State::Place(Square square, Cell cell) {
  const auto previous = board[square];
  if (previous.kind != NO_PIECE_TYPE) {
    pieces[previous.owner] ^= square;
    if (IsRoyal(previous.kind)) {
      kings[previous.owner] = SQ_NB;
    }
  }
  board[square] = cell;
  if (cell.kind != NO_PIECE_TYPE) {
    pieces[cell.owner] |= square;
    if (IsRoyal(cell.kind)) {
      kings[cell.owner] = square;
    }
  }
}

bool Game::IsDraw() const {
  int count = 0;
  for (std::size_t i = history.size(); i > 0; i = i >= 2 ? i - 2 : 0) {
    if (SamePosition(history[i - 1], Current()) && ++count == 4) {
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
  return Generate(Current(), false, [&](Turn turn, const State& next) {
    if (ToUsi(turn) != token) {
      return false;
    }
    history.push_back(next);
    return true;
  });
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

std::string Game::Sfen() const {
  const auto& state = Current();
  std::ostringstream out;
  const auto letter = [](Kind kind, Color owner) {
    const auto symbol = Symbol(kind);
    return owner == BLACK ? symbol : static_cast<char>(symbol - 'A' + 'a');
  };
  for (int rank = RANK_1; rank <= RANK_9; ++rank) {
    if (rank != RANK_1) {
      out << '/';
    }
    int empty = 0;
    for (int file = FILE_9; file >= FILE_1; --file) {
      const auto cell = state.board[File(file) | Rank(rank)];
      if (cell.kind == NO_PIECE_TYPE) {
        ++empty;
        continue;
      }
      if (empty) {
        out << empty;
        empty = 0;
      }
      if (IsShogiPromotion(cell.kind) || cell.kind >= kPromotedKnight) {
        out << '+';
      }
      out << letter(cell.kind, cell.owner);
    }
    if (empty) {
      out << empty;
    }
  }
  out << (state.side == BLACK ? " b " : " w ");
  bool has_hand = false;
  for (const auto side : COLOR) {
    for (const auto kind : kHandOrder) {
      const int count = state.hands[side][HandIndex(kind)];
      if (count > 1) {
        out << count;
      }
      if (count) {
        out << letter(kind, side);
        has_hand = true;
      }
    }
  }
  if (!has_hand) {
    out << '-';
  }
  out << ' ' << initial_ply + history.size() - 1 << ' ';
  if (!state.castling) {
    out << '-';
  }
  for (std::size_t wing = 0; wing < kRookHomes.size(); ++wing) {
    if (state.castling & (1u << wing)) {
      out << SquareName(kRookHomes[wing]).front();
    }
  }
  out << ' ' << (state.en_passant == SQ_NB ? "-" : SquareName(state.en_passant)) << ' ';
  if (!state.fresh_pawns) {
    out << '-';
  }
  for (const auto sq : state.fresh_pawns) {
    out << SquareName(sq);
  }
  return out.str();
}

std::optional<Game> ReadGame(const std::string& sfen) {
  std::istringstream in{sfen};
  std::string board, side, hands, ply, castling, en_passant, fresh, extra;
  if (!(in >> board >> side >> hands >> ply) || (side != "b" && side != "w")) {
    return std::nullopt;
  }
  const bool has_state = static_cast<bool>(in >> castling);
  if (has_state && (!(in >> en_passant >> fresh) || (in >> extra))) {
    return std::nullopt;
  }
  int initial_ply = 0;
  const auto parsed = std::from_chars(ply.data(), ply.data() + ply.size(), initial_ply);
  if (parsed.ec != std::errc{} || parsed.ptr != ply.data() + ply.size() || initial_ply < 1) {
    return std::nullopt;
  }

  State state;
  state.side = side == "b" ? BLACK : WHITE;
  std::array<int, kInventory.size()> used{};
  Bitboard pawns = ZERO;
  int file = 0, rank = 0;
  bool promoted = false;
  for (const char ch : board) {
    if (ch == '/') {
      if (file != FILE_NB || promoted || ++rank == RANK_NB) {
        return std::nullopt;
      }
      file = 0;
    } else if (ch >= '1' && ch <= '9' && !promoted) {
      file += ch - '0';
    } else if (ch == '+' && !promoted) {
      promoted = true;
    } else {
      const auto cell = ReadCell(ch, promoted);
      if (cell.kind == NO_PIECE_TYPE || file >= FILE_NB) {
        return std::nullopt;
      }
      const auto sq = File(FILE_9 - file++) | Rank(rank);
      const auto base = Base(cell.kind);
      if (DeadSquare(cell.kind, cell.owner, sq) || ++used[base] > kInventory[base] ||
          (IsRoyal(cell.kind) && state.kings[cell.owner] != SQ_NB)) {
        return std::nullopt;
      }
      state.Place(sq, cell);
      if (cell.kind == kPawn) {
        pawns |= sq;
      }
      promoted = false;
    }
    if (file > FILE_NB) {
      return std::nullopt;
    }
  }
  if (rank != RANK_9 || file != FILE_NB || promoted || (state.kings[BLACK] == SQ_NB && state.kings[WHITE] == SQ_NB) ||
      InCheck(state, ~state.side)) {
    return std::nullopt;
  }
  if (hands != "-") {
    int count = 0;
    for (const char ch : hands) {
      if (ch >= '0' && ch <= '9') {
        count = count * 10 + ch - '0';
        if (count < 1 || count > kInventory[PAWN]) {
          return std::nullopt;
        }
        continue;
      }
      const auto [kind, owner] = ReadCell(ch, false);
      count = std::max(count, 1);
      if (kind == NO_PIECE_TYPE || IsRoyal(kind) || (used[kind] += count) > kInventory[kind]) {
        return std::nullopt;
      }
      state.hands[owner][HandIndex(kind)] += count;
      count = 0;
    }
    if (count) {
      return std::nullopt;
    }
  }
  if (!has_state) {
    state.fresh_pawns = pawns;
    if (HasHomeKing(state)) {
      for (const auto home : kRookHomes) {
        if (HasHomeRook(state, home)) {
          state.castling |= HomeRight(home);
        }
      }
    }
  } else {
    if (castling != "-") {
      if (!HasHomeKing(state)) {
        return std::nullopt;
      }
      for (const char ch : castling) {
        if (ch != '2' && ch != '9') {
          return std::nullopt;
        }
        const auto home = ch == '2' ? kRookHomes[0] : kRookHomes[1];
        const auto right = HomeRight(home);
        if (!HasHomeRook(state, home) || (state.castling & right)) {
          return std::nullopt;
        }
        state.castling |= right;
      }
    }
    if (fresh != "-") {
      for (std::size_t i = 0; i < fresh.size(); i += 2) {
        const auto sq = ReadSquare(std::string_view(fresh).substr(i, 2));
        if (!(pawns & sq) || (state.fresh_pawns & sq)) {
          return std::nullopt;
        }
        state.fresh_pawns |= sq;
      }
    }
    if (en_passant != "-") {
      const auto target = ReadSquare(en_passant);
      if (target == SQ_NB || state.board[target].kind != NO_PIECE_TYPE) {
        return std::nullopt;
      }
      const auto victim = PawnVictim(target, state.side);
      const auto origin = PawnVictim(target, ~state.side);
      if (victim == SQ_NB || origin == SQ_NB || state.board[origin].kind != NO_PIECE_TYPE ||
          state.board[victim].kind != kPawn || state.board[victim].owner == state.side ||
          (state.fresh_pawns & victim)) {
        return std::nullopt;
      }
      state.en_passant = target;
    }
  }
  return Game{{state}, initial_ply};
}

std::string ToUsi(Turn turn) {
  if (turn.drop != NO_PIECE_TYPE) {
    return std::string{Symbol(turn.drop), '*'} + SquareName(turn.to);
  }
  auto move = SquareName(turn.from) + SquareName(turn.to);
  if (IsShogiPromotion(turn.promotion)) {
    move += '+';
  } else if (turn.promotion != NO_PIECE_TYPE) {
    move += Symbol(turn.promotion);
  }
  return move;
}

variant_mate::Result<Turn> Solve(Game game, const variant_mate::Limits& limits, const std::atomic_bool& stop) {
  if (game.Current().kings[~game.Current().side] == SQ_NB) {
    return {variant_mate::Outcome::no_win, {}};
  }
  const auto generate = [](const Game&, const State& state, bool checks, const auto& visit) {
    return Generate(state, checks, visit);
  };
  return variant_mate::Solver<Game, Turn, decltype(generate)>{std::move(game), limits, stop, generate}.Run();
}

}  // namespace komori::shogi_vs_chess
