#ifndef KOMORI_VARIANT_RULES_HPP_
#define KOMORI_VARIANT_RULES_HPP_

#include <array>
#include <optional>
#include <string_view>
#include <type_traits>
#include <vector>

#include "../../position.h"

namespace komori::variant {

// Use corresponding rule IDs where available. The 1000 range is local to KomoringHeights.
enum class Rule {
  standard = 0,
  annan = 26,
  anhoku = 55,
  antouzai = 95,
  taimen = 72,
  haimen = 74,
  anki = 94,
  tenjiku = 56,  // Kanan keeps the legacy Haitaka ruleset name.
  neko = 130,
  nekoneko = 131,
  yokoneko = 132,
  yokonekoneko = 133,
  tenkyo = 151,
  tenjiku_mate = 176,
  patrol = 112,
  lortap = 113,
  madrasi = 1000,
  pwc = 1001,
  rifle = 1002,
  andernach = 1003,
  queen_king = 147,
  shogi_vs_go = 104,
  shogi_vs_chess = 167,
  duck = 171,
  mini_3d = 170,
  gravity = 18,
  coin = 23,
  reversi = 42,
  kiruke = 36,
  antikiruke = 69,
  donden = 73,
  underwater = 77,
  nuclear = 78,
  atomic = 139,
  epoxy = 106,
  no_promotion = 111,
};

inline constexpr bool IsSideEffectRule(Rule rule) {
  switch (rule) {
    case Rule::gravity:
    case Rule::coin:
    case Rule::reversi:
    case Rule::kiruke:
    case Rule::antikiruke:
    case Rule::donden:
    case Rule::underwater:
    case Rule::nuclear:
    case Rule::atomic:
    case Rule::epoxy:
    case Rule::no_promotion:
      return true;
    default:
      return false;
  }
}

inline constexpr bool UsesOwnBoard(Rule rule) {
  return rule == Rule::duck || rule == Rule::mini_3d || rule == Rule::shogi_vs_chess ||
         rule == Rule::shogi_vs_go || IsSideEffectRule(rule);
}

struct RuleInfo {
  Rule rule;
  std::string_view name;
};

inline constexpr std::array kRules{
    RuleInfo{Rule::standard, "standard"}, RuleInfo{Rule::annan, "annan"},
    RuleInfo{Rule::anhoku, "anhoku"},     RuleInfo{Rule::antouzai, "antouzai"},
    RuleInfo{Rule::taimen, "taimen"},     RuleInfo{Rule::haimen, "haimen"},
    RuleInfo{Rule::anki, "anki"},         RuleInfo{Rule::tenjiku, "tenjiku"},
    RuleInfo{Rule::neko, "neko"},         RuleInfo{Rule::nekoneko, "nekoneko"},
    RuleInfo{Rule::yokoneko, "yokoneko"}, RuleInfo{Rule::yokonekoneko, "yokonekoneko"},
    RuleInfo{Rule::tenkyo, "tenkyo"},     RuleInfo{Rule::tenjiku_mate, "tenjiku-mate"},
    RuleInfo{Rule::patrol, "patrol"},     RuleInfo{Rule::lortap, "lortap"},
    RuleInfo{Rule::madrasi, "madrasi"},   RuleInfo{Rule::pwc, "pwc"},
    RuleInfo{Rule::rifle, "rifle"},       RuleInfo{Rule::andernach, "andernach"},
    RuleInfo{Rule::queen_king, "queen-king"},
    RuleInfo{Rule::duck, "duck"},
    RuleInfo{Rule::mini_3d, "mini-3d"},
    RuleInfo{Rule::shogi_vs_chess, "shogi-vs-chess"},
    RuleInfo{Rule::shogi_vs_go, "shogi-vs-go"},
    RuleInfo{Rule::gravity, "gravity"},       RuleInfo{Rule::coin, "coin"},
    RuleInfo{Rule::reversi, "reversi"},       RuleInfo{Rule::kiruke, "kiruke"},
    RuleInfo{Rule::antikiruke, "antikiruke"}, RuleInfo{Rule::donden, "donden"},
    RuleInfo{Rule::underwater, "underwater"}, RuleInfo{Rule::nuclear, "nuclear"},
    RuleInfo{Rule::atomic, "atomic"},        RuleInfo{Rule::epoxy, "epoxy"},
    RuleInfo{Rule::no_promotion, "no-promotion"},
};

inline constexpr char kAnnanStartpos[] = "lnsgkgsnl/1r5b1/p1ppppp1p/1p5p1/9/1P5P1/P1PPPPP1P/1B5R1/LNSGKGSNL b - 1";

inline constexpr char kMini3dStartpos[] =
    "1n1l1/1p1p1/5/1P1P1/1L1N1:g3s/p3p/5/P3P/G3S:1rkb1/2p2/5/2P2/1BKR1:"
    "s3g/p3p/5/P3P/S3G:1n1l1/1p1p1/5/1P1P1/1L1N1 b - 1";

inline constexpr char kShogiVsChessStartpos[] =
    "tjequejt1/cccccccc1/9/9/9/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1";

inline constexpr char kShogiVsGoStartpos[] =
    "ooookoooo/1o5o1/ooooooooo/9/9/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1";

#ifdef KOMORI_FIXED_RULE
inline constexpr Rule kDefaultRule = Rule::KOMORI_FIXED_RULE;
#else
inline constexpr Rule kDefaultRule = Rule::standard;
#endif

inline const char* Startpos(Rule rule) {
  if (rule == Rule::gravity) {
    return "lnsgkgsnl/7rb/ppppppppp/9/9/9/PPPPPPPPP/7BR/LNSGKGSNL b - 1";
  }
  if (rule == Rule::coin) {
    return "lnsgkgsnl/1r5b1/ppppppppp/9/4C4/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1";
  }
  if (rule == Rule::mini_3d) {
    return kMini3dStartpos;
  }
  if (rule == Rule::shogi_vs_chess) {
    return kShogiVsChessStartpos;
  }
  if (rule == Rule::shogi_vs_go) {
    return kShogiVsGoStartpos;
  }
  return rule == Rule::annan ? kAnnanStartpos : SFEN_HIRATE.c_str();
}

namespace detail {
template <std::size_t I, typename F>
decltype(auto) DispatchRule(Rule rule, const F& f) {
  constexpr Rule candidate = kRules[I].rule;
  if constexpr (I + 1 == kRules.size()) {
    return f(std::integral_constant<Rule, candidate>{});
  } else {
    if (rule == candidate) {
      return f(std::integral_constant<Rule, candidate>{});
    }
    return DispatchRule<I + 1>(rule, f);
  }
}
}  // namespace detail

template <typename F>
decltype(auto) Dispatch(Rule rule, const F& f) {
#ifdef KOMORI_FIXED_RULE
  (void)rule;
  return f(std::integral_constant<Rule, kDefaultRule>{});
#else
  return detail::DispatchRule<0>(rule, f);
#endif
}

// Compact physical board for testing candidate moves and for variants with their own state.
class Board {
 public:
  explicit Board(const Position& pos)
      : pieces_{pos.pieces(BLACK), pos.pieces(WHITE)},
        kings_{pos.king_square(BLACK), pos.king_square(WHITE)},
        hands_{pos.hand_of(BLACK), pos.hand_of(WHITE)} {
    for (const auto sq : Occupied()) {
      board_[sq] = pos.piece_on(sq);
    }
  }

  Piece At(Square sq) const { return sq == SQ_NB ? NO_PIECE : board_[sq]; }
  Square King(Color c) const { return kings_[c]; }
  Hand HandOf(Color c) const { return hands_[c]; }
  Bitboard Pieces(Color c) const { return pieces_[c]; }
  Bitboard Occupied() const { return pieces_[BLACK] | pieces_[WHITE]; }
  bool operator==(const Board& other) const { return board_ == other.board_ && hands_ == other.hands_; }

  void Capture(Color us, Square sq) {
    const auto captured = Remove(sq);
    if (type_of(captured) != KING) {
      add_hand(hands_[us], raw_type_of(captured));
    }
  }

  void Play(Color us, Move move, CaptureEffect effect) {
    const auto to = to_sq(move);
    const auto mover = static_cast<Piece>(move >> 16);
    if (is_drop(move)) {
      sub_hand(hands_[us], move_dropped_piece(move));
      Place(to, mover);
      return;
    }
    const auto from = from_sq(move);
    const auto captured = board_[to];
    Remove(from);
    if (captured != NO_PIECE) {
      if (effect == CaptureEffect::rebirth) {
        Remove(to);
      } else {
        Capture(us, to);
      }
    }
    const auto placement = capture_placement(effect, mover, captured);
    Place(from, placement.from);
    Place(to, placement.to);
  }

  // Board transformations remove occupied squares and place pieces on empty squares.
  Piece Remove(Square sq) {
    const auto pc = board_[sq];
    const auto owner = color_of(pc);
    pieces_[owner] ^= sq;
    if (type_of(pc) == KING) {
      kings_[owner] = SQ_NB;
    }
    board_[sq] = NO_PIECE;
    return pc;
  }

  void Place(Square sq, Piece pc) {
    board_[sq] = pc;
    if (pc != NO_PIECE) {
      const auto color = color_of(pc);
      pieces_[color] |= sq;
      if (type_of(pc) == KING) {
        kings_[color] = sq;
      }
    }
  }

 private:
  std::array<Piece, SQ_NB> board_{};
  std::array<Bitboard, COLOR_NB> pieces_;
  std::array<Square, COLOR_NB> kings_;
  std::array<Hand, COLOR_NB> hands_;
};

inline Square Offset(Square sq, int df, int dr) {
  const int file = file_of(sq) + df;
  const int rank = rank_of(sq) + dr;
  if (file < 0 || file >= FILE_NB || rank < 0 || rank >= RANK_NB) {
    return SQ_NB;
  }
  return static_cast<File>(file) | static_cast<Rank>(rank);
}

template <Rule R>
Bitboard Checkers(const Board& board, Color defender);

template <Rule R>
unsigned MovementTypes(const Board& board, Color us, Square from) {
  constexpr bool reflects_run =
      R == Rule::neko || R == Rule::nekoneko || R == Rule::yokoneko || R == Rule::yokonekoneko;
  const unsigned native = 1u << type_of(board.At(from));
  unsigned borrowed = 0;
  const auto borrow = [&](Square sq, Color color) {
    const auto donor = board.At(sq);
    if (donor != NO_PIECE && color_of(donor) == color) {
      borrowed |= 1u << type_of(donor);
    }
  };

  if constexpr (R == Rule::annan || R == Rule::anhoku || R == Rule::taimen || R == Rule::haimen || R == Rule::tenjiku) {
    constexpr bool behind = R == Rule::annan || R == Rule::haimen || R == Rule::tenjiku;
    constexpr bool enemy = R == Rule::taimen || R == Rule::haimen;
    const int forward = us == BLACK ? -1 : 1;
    borrow(Offset(from, 0, behind ? -forward : forward), enemy ? ~us : us);
  } else if constexpr (R == Rule::tenjiku_mate) {
    if (from == board.King(us)) {
      // Only native attacks lend movement, so the kings' effects never depend on each other.
      for (const auto checker : Checkers<Rule::standard>(board, us)) {
        borrowed |= 1u << type_of(board.At(checker));
      }
    }
  } else if constexpr (R == Rule::antouzai) {
    borrow(Offset(from, -1, 0), us);
    borrow(Offset(from, 1, 0), us);
  } else if constexpr (R == Rule::anki) {
    for (const int sign_file : {-1, 1}) {
      for (const int sign_rank : {-1, 1}) {
        borrow(Offset(from, sign_file, 2 * sign_rank), us);
        borrow(Offset(from, 2 * sign_file, sign_rank), us);
      }
    }
  } else if constexpr (R == Rule::tenkyo) {
    const auto donor = board.At(Inv(from));
    if (donor != NO_PIECE) {
      borrowed = 1u << type_of(donor);
    }
  } else if constexpr (reflects_run) {
    constexpr bool horizontal = R == Rule::yokoneko || R == Rule::yokonekoneko;
    constexpr bool mixed = R == Rule::nekoneko || R == Rule::yokonekoneko;
    const auto along = [&](int step) { return horizontal ? Offset(from, step, 0) : Offset(from, 0, step); };
    const auto in_run = [&](int step) {
      const auto pc = board.At(along(step));
      return pc != NO_PIECE && (mixed || color_of(pc) == us);
    };
    int left = 0;
    int right = 0;
    while (in_run(left - 1)) {
      --left;
    }
    while (in_run(right + 1)) {
      ++right;
    }
    borrowed = 1u << type_of(board.At(along(left + right)));
  }
  if constexpr (R == Rule::tenjiku || R == Rule::tenjiku_mate) {
    return native | borrowed;
  }
  return borrowed ? borrowed : native;
}

inline Bitboard PotentialAttackers(const Board& board, Color us, Square to, const Bitboard& occupied) {
  return (rookEffect(to, occupied) | bishopEffect(to, occupied) | knightEffect(~us, to)) & board.Pieces(us);
}

template <Rule R>
Bitboard Effects(const Board& board, Color us, Square from, const Bitboard& occupied) {
  if constexpr (R == Rule::queen_king) {
    const auto pc = board.At(from);
    if (type_of(pc) == KING) {
      return rookEffect(from, occupied) | bishopEffect(from, occupied);
    }
    return effects_from(pc, from, occupied);
  }
  if constexpr (R == Rule::madrasi) {
    const auto pc = board.At(from);
    const auto enemy = make_piece(~us, type_of(pc));
    if (type_of(pc) != KING) {
      for (const auto attacker : PotentialAttackers(board, ~us, from, occupied)) {
        if (board.At(attacker) == enemy && (effects_from(enemy, attacker, occupied) & from)) {
          return ZERO;
        }
      }
    }
    return effects_from(pc, from, occupied);
  }
  unsigned types = MovementTypes<R>(board, us, from);
  Bitboard effects = ZERO;
  while (types) {
    const auto pt = static_cast<PieceType>(pop_lsb(types));
    effects |= effects_from(make_piece(us, pt), from, occupied);
  }
  return effects;
}

template <Rule R>
inline constexpr bool kRestrictsCapture = R == Rule::patrol || R == Rule::lortap;

template <Rule R>
inline constexpr bool kChangesCaptures = R == Rule::pwc || R == Rule::rifle || R == Rule::andernach;

template <Rule R>
bool CanCapture(const Board& board, Color us, Square from, const Bitboard& occupied) {
  if constexpr (kRestrictsCapture<R>) {
    // Support is ordinary geometric reach on the current board, even from a piece that cannot capture.
    for (const auto supporter : PotentialAttackers(board, us, from, occupied)) {
      if (effects_from(board.At(supporter), supporter, occupied) & from) {
        return R == Rule::patrol;
      }
    }
    return R == Rule::lortap;
  }
  return true;
}

template <Rule R>
Bitboard MoveEffects(const Board& board, Color us, Square from, const Bitboard& occupied) {
  auto effects = Effects<R>(board, us, from, occupied);
  if constexpr (kRestrictsCapture<R>) {
    const auto captures = effects & board.Pieces(~us);
    if (captures && !CanCapture<R>(board, us, from, occupied)) {
      effects ^= captures;
    }
  }
  return effects;
}

template <Rule R>
Bitboard Checkers(const Board& board, Color defender) {
  const auto king = board.King(defender);
  if (king == SQ_NB) {
    return ZERO;
  }
  const auto occupied = board.Occupied();
  Bitboard checkers = ZERO;
  for (const auto from : PotentialAttackers(board, ~defender, king, occupied)) {
    if ((Effects<R>(board, ~defender, from, occupied) & king) && CanCapture<R>(board, ~defender, from, occupied)) {
      checkers |= from;
    }
  }
  return checkers;
}

template <Rule R>
bool DeadSquare(PieceType pt, Color us, Square to) {
  if constexpr (R == Rule::anhoku || R == Rule::taimen) {
    // There is no square in front of the last rank to provide new movement.
    return pt >= PAWN && pt <= KNIGHT && relative_rank(us, rank_of(to)) == RANK_1;
  } else if constexpr (R == Rule::tenjiku_mate || R == Rule::queen_king || R == Rule::madrasi || R == Rule::duck ||
                       R == Rule::shogi_vs_chess || R == Rule::shogi_vs_go || kRestrictsCapture<R> ||
                       kChangesCaptures<R>) {
    const auto rank = relative_rank(us, rank_of(to));
    return (pt == PAWN || pt == LANCE) ? rank == RANK_1 : pt == KNIGHT && rank <= RANK_2;
  }
  return false;
}

inline bool HasPawnOnFile(const Board& board, Color us, Square to, Square except = SQ_NB) {
  const auto pawn = make_piece(us, PAWN);
  for (const auto sq : board.Pieces(us) & file_bb(file_of(to))) {
    if (sq != except && board.At(sq) == pawn) {
      return true;
    }
  }
  return false;
}

template <Rule R>
CaptureEffect CaptureEffectFor(const Board& board, Move move) {
  if constexpr (kChangesCaptures<R>) {
    const auto to = to_sq(move);
    const auto victim = board.At(to);
    if (is_drop(move) || victim == NO_PIECE) {
      return CaptureEffect::normal;
    }
    if constexpr (R == Rule::rifle) {
      return CaptureEffect::rifle;
    } else if constexpr (R == Rule::pwc) {
      const auto from = from_sq(move);
      const auto pt = type_of(victim);
      const auto owner = color_of(victim);
      if (!DeadSquare<R>(pt, owner, from) && (pt != PAWN || !HasPawnOnFile(board, owner, from, to))) {
        return CaptureEffect::rebirth;
      }
    } else if constexpr (R == Rule::andernach) {
      const auto pt = type_of(static_cast<Piece>(move >> 16));
      const auto owner = color_of(victim);
      if (pt != KING && (pt != PAWN || !HasPawnOnFile(board, owner, to, to))) {
        return CaptureEffect::flip;
      }
    }
  }
  return CaptureEffect::normal;
}

template <Rule R>
CaptureEffect CaptureEffectFor(const Position& pos, Move move) {
  if constexpr (kChangesCaptures<R>) {
    if (!is_drop(move) && pos.piece_on(to_sq(move)) != NO_PIECE) {
      return CaptureEffectFor<R>(Board{pos}, move);
    }
  }
  return CaptureEffect::normal;
}

template <Rule R>
bool CanLand(const Board& board, Color us, Move move, CaptureEffect effect) {
  const auto from = from_sq(move);
  const auto to = to_sq(move);
  const auto pt = type_of(board.At(from));
  if (is_promote(move)) {
    return PAWN <= pt && pt <= ROOK && canPromote(us, from, to);
  }
  // The capture destination determines promotion eligibility. Mandatory promotion
  // depends on where the unpromoted piece ends up and which way it faces.
  if (effect == CaptureEffect::rifle) {
    return !DeadSquare<R>(pt, us, from) && (pt != PAWN || !HasPawnOnFile(board, us, from, from));
  }
  if (effect == CaptureEffect::flip) {
    return !DeadSquare<R>(pt, ~us, to);
  }
  return !DeadSquare<R>(pt, us, to) && (pt != PAWN || !HasPawnOnFile(board, us, to, from));
}

template <Rule R>
bool HasLegalMove(const Board& board, Color us);

template <Rule R>
std::optional<Bitboard> LegalAfter(const Board& board, Color us, Move move, CaptureEffect effect) {
  auto after = board;
  after.Play(us, move, effect);
  if (Checkers<R>(after, us)) {
    return std::nullopt;
  }
  const auto checkers = Checkers<R>(after, ~us);
  // A pawn drop can also give check by changing another piece's movement or ability to capture.
  if (checkers && is_drop(move) && move_dropped_piece(move) == PAWN && !HasLegalMove<R>(after, ~us)) {
    return std::nullopt;
  }
  return checkers;
}

template <Rule R>
std::optional<Bitboard> TryMove(const Position& pos, Move move) {
  const auto to = to_sq(move);
  if (!is_ok(move) || !is_ok(to)) {
    return std::nullopt;
  }
  const auto us = pos.side_to_move();
  const Board board{pos};
  auto effect = CaptureEffect::normal;
  if (is_drop(move)) {
    const auto pt = move_dropped_piece(move);
    if (pt < PAWN || pt > GOLD || !hand_count(board.HandOf(us), pt) || board.At(to) != NO_PIECE ||
        DeadSquare<R>(pt, us, to) || (pt == PAWN && HasPawnOnFile(board, us, to))) {
      return std::nullopt;
    }
  } else {
    const auto from = from_sq(move);
    if (!is_ok(from) || !(board.Pieces(us) & from) || (board.Pieces(us) & to) || to == board.King(~us) ||
        !(MoveEffects<R>(board, us, from, board.Occupied()) & to)) {
      return std::nullopt;
    }
    effect = CaptureEffectFor<R>(board, move);
    if (!CanLand<R>(board, us, move, effect)) {
      return std::nullopt;
    }
  }
  return LegalAfter<R>(board, us, move, effect);
}

// Generate the piece part of a turn. The caller supplies extra blockers and validates the final position.
template <Rule R, typename F>
bool GeneratePieceMoves(const Board& board, Color us, Bitboard occupied, Bitboard targets, const F& accept) {
  for (const auto from : board.Pieces(us)) {
    const auto pc = board.At(from);
    for (const auto to : MoveEffects<R>(board, us, from, occupied) & targets) {
      if (accept(make_move(from, to, pc))) {
        return true;
      }
      if (accept(make_move_promote(from, to, pc))) {
        return true;
      }
    }
  }
  for (PieceType pt = PAWN; pt <= GOLD; ++pt) {
    if (!hand_count(board.HandOf(us), pt)) {
      continue;
    }
    for (const auto to : ~occupied) {
      if (!DeadSquare<R>(pt, us, to) && (pt != PAWN || !HasPawnOnFile(board, us, to)) &&
          accept(make_move_drop(pt, to, us))) {
        return true;
      }
    }
  }
  return false;
}

// Callback returns true to terminate enumeration early.
template <Rule R, typename F>
bool Generate(const Board& board, Color us, const F& visit) {
  const auto targets = ~(board.Pieces(us) | Bitboard(board.King(~us)));
  return GeneratePieceMoves<R>(board, us, board.Occupied(), targets, [&](Move move) {
    const auto effect = CaptureEffectFor<R>(board, move);
    if (!is_drop(move) && !CanLand<R>(board, us, move, effect)) {
      return false;
    }
    const auto checkers = LegalAfter<R>(board, us, move, effect);
    return checkers && visit(move, *checkers);
  });
}

template <Rule R>
bool HasLegalMove(const Board& board, Color us) {
  return Generate<R>(board, us, [](Move, Bitboard) { return true; });
}

template <Rule R>
void DoMove(Position& pos, Move move, StateInfo& state) {
  if constexpr (R == Rule::standard) {
    pos.do_move(move, state);
  } else {
    const auto us = pos.side_to_move();
    Board after{pos};
    const auto effect = CaptureEffectFor<R>(after, move);
    after.Play(us, move, effect);
    pos.do_move_with_checkers(move, state, Checkers<R>(after, ~us), effect);
  }
}

template <Rule R>
bool VerifyMate(const Position& pos, bool root_is_attacker, const std::vector<Move>& moves) {
  Board board{pos};
  auto us = pos.side_to_move();
  const auto attacker = root_is_attacker ? us : ~us;
  for (const auto move : moves) {
    if (!Generate<R>(board, us,
                     [&](Move legal, Bitboard checkers) { return legal == move && (us != attacker || checkers); })) {
      return false;
    }
    board.Play(us, move, CaptureEffectFor<R>(board, move));
    us = ~us;
  }
  return us != attacker && Checkers<R>(board, us) && !HasLegalMove<R>(board, us);
}

}  // namespace komori::variant

#endif  // KOMORI_VARIANT_RULES_HPP_
