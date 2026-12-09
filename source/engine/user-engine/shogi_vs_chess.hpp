#ifndef KOMORI_SHOGI_VS_CHESS_HPP_
#define KOMORI_SHOGI_VS_CHESS_HPP_

#include <array>
#include <optional>

#include "variant_mate.hpp"

namespace komori::shogi_vs_chess {

using Kind = std::uint8_t;

struct Cell {
  Kind kind = NO_PIECE_TYPE;
  Color owner = BLACK;
};

struct Turn {
  Square from;
  Square to;
  Kind drop = NO_PIECE_TYPE;
  Kind promotion = NO_PIECE_TYPE;
  Square capture_at = SQ_NB;  // For en passant, the victim is not on the destination.
  Square rook_from = SQ_NB;   // For castling.
};

struct State {
  std::array<Cell, SQ_NB> board{};
  std::array<Bitboard, COLOR_NB> pieces{ZERO, ZERO};
  std::array<Square, COLOR_NB> kings{SQ_NB, SQ_NB};
  // Seven shogi and five chess kinds, indexed from one.
  std::array<std::array<std::uint8_t, 13>, COLOR_NB> hands{};
  Bitboard fresh_pawns = ZERO;
  unsigned castling = 0;
  Square en_passant = SQ_NB;
  Color side = BLACK;

  Bitboard Occupied() const { return pieces[BLACK] | pieces[WHITE]; }
  void Place(Square square, Cell cell);
};

struct Game {
  std::vector<State> history;
  int initial_ply;

  const State& Current() const { return history.back(); }
  bool IsDraw() const;
  bool IsMated() const;
  bool Play(const std::string& token);
  std::string Sfen() const;
  std::vector<Turn> LegalTurns() const;
};

std::optional<Game> ReadGame(const std::string& sfen);
std::string ToUsi(Turn turn);
variant_mate::Result<Turn> Solve(Game game, const variant_mate::Limits& limits, const std::atomic_bool& stop);

}  // namespace komori::shogi_vs_chess

#endif  // KOMORI_SHOGI_VS_CHESS_HPP_
