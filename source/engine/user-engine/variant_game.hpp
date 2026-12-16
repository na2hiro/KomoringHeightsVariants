#ifndef KOMORI_VARIANT_GAME_HPP_
#define KOMORI_VARIANT_GAME_HPP_

#include <variant>

#include "duck.hpp"
#include "mini3d.hpp"
#include "shogi_vs_chess.hpp"
#include "shogi_vs_go.hpp"
#include "side_effects.hpp"

namespace komori::variant {

using Game = std::variant<duck::Game, mini3d::Game, shogi_vs_chess::Game, shogi_vs_go::Game, side_effects::Game>;

void StartSearch(const Game& game, const variant_mate::Limits& limits);

}  // namespace komori::variant

#endif  // KOMORI_VARIANT_GAME_HPP_
