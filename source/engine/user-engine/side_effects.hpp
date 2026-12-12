#ifndef KOMORI_SIDE_EFFECTS_HPP_
#define KOMORI_SIDE_EFFECTS_HPP_

#include "variant_mate.hpp"
#include "variant_rules.hpp"

namespace komori::side_effects {

struct Turn {
  Move move;
};

struct State {
  variant::Board board;
  Color side;
  Square coin = SQ_NB;

  bool operator==(const State& other) const {
    return side == other.side && coin == other.coin && board == other.board;
  }
};

struct Game {
  variant::Rule rule;
  std::vector<State> history;
  int initial_ply;

  const State& Current() const { return history.back(); }
  bool IsDraw() const;
  bool IsMated() const;
  bool Play(const std::string& token);
  std::string Sfen() const;
  std::vector<Turn> LegalTurns() const;
};

std::optional<Game> ReadGame(variant::Rule rule, const std::string& sfen);
std::string ToUsi(Turn turn);
variant_mate::Result<Turn> Solve(Game game, const variant_mate::Limits& limits, const std::atomic_bool& stop);

}  // namespace komori::side_effects

#endif  // KOMORI_SIDE_EFFECTS_HPP_
