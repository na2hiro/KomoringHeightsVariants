#ifndef KOMORI_VARIANT_USI_HPP_
#define KOMORI_VARIANT_USI_HPP_

#include "variant_rules.hpp"

namespace komori::variant {

Rule ActiveRule();
bool RuleChangePending();
bool IsValidSfen(const std::string& sfen);
bool SetPosition(Position& pos, StateInfo& state, Thread* thread, const std::string& sfen);
Move ParseMove(const Position& pos, const std::string& token, Bitboard* checkers = nullptr);
inline void ApplyMove(Position& pos, Move move, StateInfo& state, Bitboard checkers) {
  const auto effect = Dispatch(ActiveRule(), [&](auto rule) { return CaptureEffectFor<rule()>(pos, move); });
  pos.do_move_with_checkers(move, state, checkers, effect);
}
std::vector<Move> LegalMoves(const Position& pos);

}  // namespace komori::variant

#endif  // KOMORI_VARIANT_USI_HPP_
