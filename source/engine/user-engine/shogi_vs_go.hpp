#ifndef KOMORI_SHOGI_VS_GO_HPP_
#define KOMORI_SHOGI_VS_GO_HPP_

#include "variant_mate.hpp"
#include "variant_rules.hpp"

namespace komori::shogi_vs_go {

struct Turn {
  Move piece_move;
  Square stone_to = SQ_NB;
};

struct State {
  variant::Board board;
  Color side;
  Bitboard stones = ZERO;
  std::uint64_t stone_hand = 0;
  bool king_captured = false;

  Bitboard Occupied() const { return board.Occupied() | stones; }
  Bitboard Pieces(Color owner) const { return board.Pieces(owner) | (owner == WHITE ? stones : ZERO); }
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

}  // namespace komori::shogi_vs_go

#endif  // KOMORI_SHOGI_VS_GO_HPP_
