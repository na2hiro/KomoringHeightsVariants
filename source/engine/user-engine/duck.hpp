#ifndef KOMORI_DUCK_HPP_
#define KOMORI_DUCK_HPP_

#include <atomic>
#include <cstdint>

#include "variant_rules.hpp"

namespace komori::duck {

// Capturing the king ends the turn immediately, with duck_to == SQ_NB.
struct Turn {
  Move piece_move;
  Square duck_to;
};

struct State {
  variant::Board board;
  Color side;
  Square duck;
  bool king_captured = false;
};

struct Game {
  std::vector<State> history;
  int initial_ply;

  const State& Current() const { return history.back(); }
  bool IsDraw() const;
  bool Play(const std::string& token);
  std::string Sfen() const;
  std::vector<Turn> LegalTurns() const;
};

std::optional<Game> ReadGame(const std::string& sfen);
std::string ToUsi(Turn turn);

struct Limits {
  bool mate = false;
  int time_ms = 0;
  int depth = 0;
  std::uint64_t nodes = 0;
};

enum class Outcome { win, no_win, unknown };

struct Result {
  Outcome outcome;
  std::vector<Turn> line;
};

Result Solve(Game game, const Limits& limits, const std::atomic_bool& stop);
void StartSearch(const Game& game, const Limits& limits);

}  // namespace komori::duck

#endif  // KOMORI_DUCK_HPP_
