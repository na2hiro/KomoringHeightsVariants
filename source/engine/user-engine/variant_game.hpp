#ifndef KOMORI_VARIANT_GAME_HPP_
#define KOMORI_VARIANT_GAME_HPP_

#include <variant>

#include "duck.hpp"
#include "mini3d.hpp"
#include "shogi_vs_chess.hpp"

namespace komori::variant {

using Game = std::variant<duck::Game, mini3d::Game, shogi_vs_chess::Game>;

void StartSearch(const Game& game, const variant_mate::Limits& limits);

}  // namespace komori::variant

#endif  // KOMORI_VARIANT_GAME_HPP_
