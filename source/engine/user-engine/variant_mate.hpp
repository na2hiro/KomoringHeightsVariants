#ifndef KOMORI_VARIANT_MATE_HPP_
#define KOMORI_VARIANT_MATE_HPP_

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <utility>
#include <vector>

#include "typedefs.hpp"

namespace komori::variant_mate {

struct Limits {
  bool mate = false;
  int time_ms = 0;
  int depth = 0;
  std::uint64_t nodes = 0;
};

enum class Outcome { win, no_win, unknown };

template <typename Turn>
struct Result {
  Outcome outcome;
  std::vector<Turn> line;
};

// The generator yields checking turns on attack and evasions on defense.
// It receives the game history to recognize evasions by repetition.
template <typename Game, typename Turn, typename Generator>
class Solver {
 public:
  Solver(Game game, const Limits& limits, const std::atomic_bool& stop, Generator generate)
      : game_{std::move(game)},
        attacker_{game_.Current().side},
        limits_{limits},
        stop_{stop},
        generate_{generate},
        deadline_{std::chrono::steady_clock::now() + std::chrono::milliseconds(limits.time_ms)} {}

  Result<Turn> Run() {
    const auto max_depth = limits_.depth > 0 ? std::min(limits_.depth, static_cast<int>(kDepthMax)) : kDepthMax;
    for (int depth = 1; depth <= max_depth && !Stopped(); depth += 2) {
      auto result = Search(depth);
      if (result.outcome != Outcome::unknown) {
        return result;
      }
    }
    return {Outcome::unknown, {}};
  }

 private:
  bool Stopped() const {
    return stop_.load(std::memory_order_relaxed) || (limits_.nodes && nodes_ >= limits_.nodes) ||
           (limits_.time_ms > 0 && std::chrono::steady_clock::now() >= deadline_);
  }

  Result<Turn> Search(int depth) {
    if (Stopped()) {
      return {Outcome::unknown, {}};
    }
    ++nodes_;
    const auto state = game_.Current();
    const bool attack = state.side == attacker_;
    if (game_.IsDraw()) {
      return {Outcome::no_win, {}};
    }

    // Defender nodes always follow a completed checking turn.
    if (depth == 0) {
      const bool can_escape = generate_(game_, state, false, [](Turn, const auto&) { return true; });
      return {can_escape ? Outcome::unknown : Outcome::win, {}};
    }

    bool unknown = false;
    Result<Turn> result{attack ? Outcome::no_win : Outcome::win, {}};
    const bool decided = generate_(game_, state, attack, [&](Turn turn, const auto& next) {
      if (Stopped()) {
        result = {Outcome::unknown, {}};
        return true;
      }
      game_.history.push_back(next);
      auto child = Search(depth - 1);
      game_.history.pop_back();
      if (child.outcome == Outcome::unknown) {
        unknown = true;
        return false;
      }
      if (child.outcome == Outcome::no_win) {
        if (attack) {
          return false;
        }
        result = {Outcome::no_win, {}};
        return true;
      }
      if (child.line.size() + 1 > result.line.size()) {
        child.line.insert(child.line.begin(), turn);
        result = std::move(child);
      }
      return attack;
    });
    if (!decided && unknown) {
      return {Outcome::unknown, {}};
    }
    return result;
  }

  Game game_;
  Color attacker_;
  Limits limits_;
  const std::atomic_bool& stop_;
  Generator generate_;
  std::chrono::steady_clock::time_point deadline_;
  std::uint64_t nodes_ = 0;
};

}  // namespace komori::variant_mate

#endif  // KOMORI_VARIANT_MATE_HPP_
