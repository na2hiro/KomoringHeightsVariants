#include "variant_usi.hpp"

#include <charconv>
#include <climits>

#include "typedefs.hpp"

namespace komori::variant {

bool IsValidSfen(const std::string& sfen) {
  std::istringstream input{sfen};
  std::string board, turn, hands, ply, extra;
  if (!(input >> board >> turn >> hands >> ply) || (input >> extra) || (turn != "b" && turn != "w")) {
    return false;
  }
  unsigned move_number = 0;
  const auto parsed = std::from_chars(ply.data(), ply.data() + ply.size(), move_number);
  if (parsed.ec != std::errc{} || parsed.ptr != ply.data() + ply.size() || move_number == 0 ||
      move_number > INT_MAX - MAX_PLY - komori::kDepthMax) {
    return false;
  }

  constexpr int inventory[] = {0, 18, 4, 4, 4, 2, 2, 4};
  int pieces[PIECE_HAND_NB]{};
  int kings[COLOR_NB]{};
  int files = 0;
  int ranks = 1;
  bool promoted = false;
  for (const char ch : board) {
    if (ch == '/' && !promoted && files == FILE_NB && ranks < RANK_NB) {
      files = 0;
      ++ranks;
    } else if (ch >= '1' && ch <= '9' && !promoted) {
      files += ch - '0';
    } else if (ch == '+' && !promoted) {
      promoted = true;
    } else {
      const auto index = PieceToCharBW.find(ch);
      if (index == std::string::npos) {
        return false;
      }
      const auto pc = static_cast<Piece>(index);
      const auto pt = type_of(pc);
      if (pt < PAWN || pt > KING || (promoted && pt > ROOK)) {
        return false;
      }
      if (pt == KING) {
        if (++kings[color_of(pc)] > 1) {
          return false;
        }
      } else if (++pieces[pt] > inventory[pt]) {
        return false;
      }
      ++files;
      promoted = false;
    }
    if (files > FILE_NB) {
      return false;
    }
  }
  if (files != FILE_NB || ranks != RANK_NB || promoted || kings[BLACK] + kings[WHITE] == 0) {
    return false;
  }
  if (hands == "-") {
    return true;
  }
  int count = 0;
  for (const char ch : hands) {
    if (ch >= '0' && ch <= '9') {
      count = 10 * count + ch - '0';
      if (count == 0 || count > 18) {
        return false;
      }
      continue;
    }
    const auto index = PieceToCharBW.find(ch);
    if (index == std::string::npos) {
      return false;
    }
    const auto pt = type_of(static_cast<Piece>(index));
    if (pt < PAWN || pt >= PIECE_HAND_NB) {
      return false;
    }
    pieces[pt] += std::max(1, count);
    if (pieces[pt] > inventory[pt]) {
      return false;
    }
    count = 0;
  }
  return count == 0;
}

}  // namespace komori::variant
