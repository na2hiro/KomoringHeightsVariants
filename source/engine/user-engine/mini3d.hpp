#ifndef KOMORI_MINI3D_HPP_
#define KOMORI_MINI3D_HPP_

#include <array>
#include <bitset>
#include <optional>

#include "variant_mate.hpp"

namespace komori::mini3d {

inline constexpr int kSquares = 125;

struct Turn {
  int from;
  int to;
  PieceType drop = NO_PIECE_TYPE;
  bool promote = false;
};

struct State {
  std::array<Piece, kSquares> board{};
  std::bitset<kSquares> occupied;
  std::array<int, COLOR_NB> kings{kSquares, kSquares};
  std::array<Hand, COLOR_NB> hands{};
  Color side = BLACK;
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

}  // namespace komori::mini3d

#endif  // KOMORI_MINI3D_HPP_
