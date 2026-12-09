#ifndef KOMORI_DUCK_HPP_
#define KOMORI_DUCK_HPP_

#include "variant_mate.hpp"
#include "variant_rules.hpp"

namespace komori::duck {

struct Turn {
  Move piece_move;
  Square duck_to;
};

struct State {
  variant::Board board;
  Color side;
  Square duck;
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

}  // namespace komori::duck

#endif  // KOMORI_DUCK_HPP_
