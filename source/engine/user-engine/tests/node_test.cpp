#include <gtest/gtest.h>

#include "test_lib.hpp"

TEST(NodeTest, PositionValues) {
  TestNode n{"ln1gkg1nl/6+P2/2sppps1p/2p3p2/p8/P1P1P3P/2NP1PP2/3s1KSR1/L1+b2G1NL w R2Pbgp 1", true};
  Position& p = n->Pos();

  EXPECT_EQ(&n->Pos(), &p);
  EXPECT_EQ(n->Us(), WHITE);
  EXPECT_EQ(n->OrColor(), WHITE);
  EXPECT_EQ(n->AndColor(), BLACK);
  EXPECT_TRUE(n->IsOrNode());
  EXPECT_EQ(n->OrHand(), p.hand_of(WHITE));
  EXPECT_EQ(n->AndHand(), p.hand_of(BLACK));
  EXPECT_TRUE(n->IsRootOrNode());
  EXPECT_EQ(n->KingSquare(), SQ_48);
  EXPECT_EQ(n->GetDepth(), 4);
  EXPECT_EQ(n->GetKey(), p.key());
  EXPECT_EQ(n->BoardKey(), p.state()->board_key());
  EXPECT_EQ(n->GetPathKey(), 33);
  EXPECT_EQ(n->GetBoardKeyHandPair(), (komori::BoardKeyHandPair{p.state()->board_key(), p.hand_of(WHITE)}));

  const Move m = make_move_drop(BISHOP, SQ_57, WHITE);
  EXPECT_EQ(n->KeyAfter(m), p.key_after(m));
  EXPECT_EQ(n->BoardKeyAfter(m), p.board_key_after(m));
  EXPECT_EQ(n->PathKeyAfter(m), komori::PathKeyAfter(33, m, 4));
  EXPECT_EQ(n->OrHandAfter(m), komori::AfterHand(p, m, p.hand_of(WHITE)));
  EXPECT_EQ(n->BoardKeyHandPairAfter(m),
            (komori::BoardKeyHandPair{p.board_key_after(m), komori::AfterHand(p, m, p.hand_of(WHITE))}));
}

template <komori::variant::Rule R>
void CheckVariantCapture(const std::string& before, Move move, const std::string& after) {
  Position pos;
  StateInfo root;
  pos.set(before, &root, Threads[0], true);
  komori::NodeFor<R> node{pos, true};
  const auto original_key = node.BoardKey();
  const auto original_hand = node.OrHand();
  const auto expected = node.BoardKeyHandPairAfter(move);
  ASSERT_TRUE(komori::variant::TryMove<R>(pos, move).has_value());

  node.DoMove(move);
  EXPECT_EQ(pos.sfen(), after);
  EXPECT_EQ(node.GetBoardKeyHandPair(), expected);
  EXPECT_EQ(node.ContainsInPath(original_key, original_hand), std::optional<Depth>{0});
  Position rebuilt;
  StateInfo rebuilt_state;
  rebuilt.set(after, &rebuilt_state, Threads[0], true);
  EXPECT_EQ(pos.key(), rebuilt.key());
  EXPECT_EQ(pos.king_square(BLACK), rebuilt.king_square(BLACK));
  EXPECT_EQ(pos.king_square(WHITE), rebuilt.king_square(WHITE));

  node.UndoMove();
  EXPECT_EQ(pos.state(), &root);
  EXPECT_EQ(pos.sfen(), before);
  EXPECT_EQ(node.BoardKey(), original_key);
  EXPECT_EQ(node.OrHand(), original_hand);
}

TEST(NodeTest, CaptureEffectsPreserveKeysAndUndo) {
  using komori::variant::Rule;
  CheckVariantCapture<Rule::pwc>("8k/9/9/4+p4/4R4/9/9/9/K8 b - 1", make_move(SQ_55, SQ_54, B_ROOK),
                                 "8k/9/9/4R4/4+p4/9/9/9/K8 w - 2");
  CheckVariantCapture<Rule::pwc>("8k/9/5p3/4pR3/9/9/9/9/K8 b - 1", make_move(SQ_44, SQ_54, B_ROOK),
                                 "8k/9/5p3/4R4/9/9/9/9/K8 w P 2");
  CheckVariantCapture<Rule::pwc>("8k/9/9/9/9/9/4n4/9/K3R4 b - 1", make_move(SQ_59, SQ_57, B_ROOK),
                                 "8k/9/9/9/9/9/4R4/9/K8 w N 2");
  CheckVariantCapture<Rule::rifle>("8k/9/9/4p4/4K4/9/9/9/9 b - 1", make_move(SQ_55, SQ_54, B_KING),
                                   "8k/9/9/9/4K4/9/9/9/9 w P 2");
  CheckVariantCapture<Rule::rifle>("4g3k/4P4/9/9/9/9/9/9/K8 b - 1", make_move(SQ_52, SQ_51, B_PAWN),
                                   "8k/4P4/9/9/9/9/9/9/K8 w G 2");
  CheckVariantCapture<Rule::andernach>("4g3k/4P4/9/9/9/9/9/9/K8 b - 1", make_move_promote(SQ_52, SQ_51, B_PAWN),
                                       "4+p3k/9/9/9/9/9/9/9/K8 w G 2");
  CheckVariantCapture<Rule::andernach>("8k/9/4p4/4g4/4P4/9/9/9/K8 b - 1", make_move(SQ_55, SQ_54, B_PAWN),
                                       "8k/9/4p4/4P4/9/9/9/9/K8 w G 2");
}

TEST(NodeTest, IsRootOrNode) {
  TestNode n{"9/4k4/4S4/4+P4/9/9/9/9/9 w G2r2b3g3s4n4l17p 1", false};

  EXPECT_FALSE(n->IsRootOrNode());

  const Move m = make_move(SQ_52, SQ_61, W_KING);
  n->DoMove(m);
  EXPECT_FALSE(n->IsRootOrNode());
}

TEST(NodeTest, RootMove) {
  TestNode n{"ln1gkg1nl/6+P2/2sppps1p/2p3p2/p8/P1P1P3P/2NP1PP2/3s1KSR1/L1+b2G1NL w R2Pbgp 1", true};
  EXPECT_FALSE(n->RootMove());

  const auto m = make_move(SQ_68, SQ_57, W_SILVER);
  n->DoMove(m);
  EXPECT_EQ(n->RootMove(), std::optional<Move>(m));
  n->UndoMove();
  EXPECT_FALSE(n->RootMove());
}

TEST(NodeTest, MovesFromStart) {
  TestNode n{"ln1gkg1nl/6+P2/2sppps1p/2p3p2/p8/P1P1P3P/2NP1PP2/3s1KSR1/L1+b2G1NL w R2Pbgp 1", true};

  const auto m1 = make_move(SQ_68, SQ_57, W_SILVER);
  const auto m2 = make_move(SQ_48, SQ_59, B_KING);
  const auto m3 = make_move(SQ_57, SQ_68, W_SILVER);
  n->DoMove(m1);
  n->DoMove(m2);
  n->DoMove(m3);

  const auto& moves_from_start = n->MovesFromStart();
  const auto vec = std::vector<Move>(moves_from_start.begin(), moves_from_start.end());
  EXPECT_EQ(vec, (std::vector<Move>{m1, m2, m3}));
}

TEST(NodeTest, Repetitions) {
  TestNode n{"ln1gkg1nl/6+P2/2sppps1p/2p3p2/p8/P1P1P3P/2NP1PP2/3s1KSR1/L1+b2G1NL w R2Pbgp 1", true};

  const auto m = make_move(SQ_59, SQ_48, B_KING);

  EXPECT_EQ(n->ContainsInPath(n->BoardKey(), n->OrHand()), std::optional<Depth>{4});
  EXPECT_FALSE(n->IsRepetition());
  EXPECT_FALSE(n->IsRepetitionAfter(m));
  EXPECT_FALSE(n->ContainsInPath(n->BoardKeyAfter(m), n->OrHandAfter(m)));

  n->DoMove(make_move(SQ_68, SQ_57, W_SILVER));
  n->DoMove(make_move(SQ_48, SQ_59, B_KING));
  n->DoMove(make_move(SQ_57, SQ_68, W_SILVER));

  EXPECT_EQ(n->IsRepetitionAfter(m), std::optional<Depth>{4});
  EXPECT_EQ(n->ContainsInPath(n->BoardKeyAfter(m), n->OrHandAfter(m)), std::optional<Depth>{4});

  n->DoMove(m);

  EXPECT_EQ(n->IsRepetition(), std::optional<Depth>{4});
}

TEST(NodeTest, InferiorLoop) {
  TestNode n{"ln1gkg1nl/6+P2/2sppps1p/2p3p2/p8/P1P1P3P/2NP1PP2/3s1KSR1/L1+b2G1NL w R2Pbgp 1", true};

  const auto m = make_move(SQ_39, SQ_48, B_KING);

  EXPECT_FALSE(n->IsRepetitionOrInferior());
  EXPECT_FALSE(n->IsRepetitionOrInferiorAfter(m));

  n->DoMove(make_move_drop(BISHOP, SQ_39, WHITE));
  n->DoMove(make_move(SQ_48, SQ_39, B_KING));
  n->DoMove(make_move_drop(GOLD, SQ_48, WHITE));

  EXPECT_EQ(n->IsRepetitionOrInferiorAfter(m), std::optional<Depth>{4});

  n->DoMove(m);

  EXPECT_EQ(n->IsRepetitionOrInferior(), std::optional<Depth>{4});
}

TEST(NodeTest, SuperiorLoop) {
  TestNode n{"4k4/3p1R3/2B3B2/9/9/9/9/9/9 b r4g4s4n4l17p 1", true};

  const auto m = make_move_drop(PAWN, SQ_62, WHITE);

  EXPECT_FALSE(n->IsRepetitionOrSuperior());
  EXPECT_FALSE(n->IsRepetitionOrSuperiorAfter(m));

  n->DoMove(make_move(SQ_42, SQ_62, B_ROOK));
  n->DoMove(make_move_drop(PAWN, SQ_42, WHITE));
  n->DoMove(make_move(SQ_62, SQ_42, B_ROOK));

  EXPECT_EQ(n->IsRepetitionOrSuperiorAfter(m), std::optional<Depth>{4});

  n->DoMove(m);

  EXPECT_EQ(n->IsRepetitionOrSuperior(), std::optional<Depth>{4});
}

TEST(NodeTest, RollForward) {
  TestNode n{"ln1gkg1nl/6+P2/2sppps1p/2p3p2/p8/P1P1P3P/2NP1PP2/3s1KSR1/L1+b2G1NL w R2Pbgp 1", true};

  const auto board_key = n->BoardKey();

  RollForward(*n, {make_move_drop(BISHOP, SQ_39, WHITE), make_move(SQ_48, SQ_39, B_KING),
                   make_move_drop(GOLD, SQ_48, WHITE), make_move(SQ_39, SQ_48, B_KING)});

  EXPECT_EQ(n->BoardKey(), board_key);
  EXPECT_TRUE(n->IsRepetitionOrInferior());

  RollBack(*n, {make_move_drop(BISHOP, SQ_39, WHITE), make_move(SQ_48, SQ_39, B_KING),
                make_move_drop(GOLD, SQ_48, WHITE), make_move(SQ_39, SQ_48, B_KING)});

  EXPECT_EQ(n->BoardKey(), board_key);
  EXPECT_FALSE(n->IsRepetitionOrInferior());
}

TEST(CheckMate1PlyTest, Mate) {
  TestNode n{"4k4/9/4P4/9/9/9/9/9/9 b 2R2B4G4S4N4L17P 1", true};

  const auto [best_move, proof_hand] = komori::CheckMate1Ply(*n);
  EXPECT_EQ(best_move, make_move_drop(GOLD, SQ_52, BLACK));
  EXPECT_EQ(proof_hand, (MakeHand<GOLD>()));
}

TEST(CheckMate1PlyTest, InCheck) {
  TestNode n{"4k4/9/4P4/9/9/9/9/9/9 b S2r2b4g3s4n4l17p 1", true};

  const auto [best_move, proof_hand] = komori::CheckMate1Ply(*n);
  EXPECT_EQ(best_move, MOVE_NONE);
  EXPECT_EQ(proof_hand, komori::kNullHand);
}

TEST(CheckMate1PlyTest, NoCheckmate) {
  TestNode n{"4k4/9/4P4/9/9/9/9/4p4/4K4 b G2r2b3g4s4n4l16p 1", true};

  const auto [best_move, proof_hand] = komori::CheckMate1Ply(*n);
  EXPECT_EQ(best_move, MOVE_NONE);
  EXPECT_EQ(proof_hand, komori::kNullHand);
}
