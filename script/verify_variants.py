"""Check KomoringHeights through USI, optionally against Haitaka's rule_oracle."""

import argparse
from collections import defaultdict
from pathlib import Path
import re
import subprocess
from tempfile import NamedTemporaryFile


MOVEMENT_RULES = (
    "annan", "anhoku", "antouzai", "taimen", "haimen", "anki", "tenjiku",
    "neko", "nekoneko", "yokoneko", "yokonekoneko", "tenkyo", "tenjiku-mate",
)
CAPTURE_RULES = ("patrol", "lortap")
SIDE_EFFECT_RULES = (
    "gravity", "coin", "reversi", "kiruke", "antikiruke", "donden",
    "underwater", "nuclear", "atomic", "epoxy", "no-promotion",
)
RULES = (
    *MOVEMENT_RULES, *CAPTURE_RULES, "madrasi", "pwc", "rifle", "andernach",
    "queen-king", "duck", "mini-3d", "shogi-vs-chess", "shogi-vs-go",
    *SIDE_EFFECT_RULES,
)

ANNAN_START = "lnsgkgsnl/1r5b1/p1ppppp1p/1p5p1/9/1P5P1/P1PPPPP1P/1B5R1/LNSGKGSNL b - 1"
STANDARD_START = "lnsgkgsnl/1r5b1/ppppppppp/9/9/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1"
MINI_3D_START = (
    "1n1l1/1p1p1/5/1P1P1/1L1N1:g3s/p3p/5/P3P/G3S:1rkb1/2p2/5/2P2/1BKR1:"
    "s3g/p3p/5/P3P/S3G:1n1l1/1p1p1/5/1P1P1/1L1N1 b - 1"
)
SHOGI_VS_GO_START = "ooookoooo/1o5o1/ooooooooo/9/9/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1"
MATE = "8k/9/9/6B2/9/9/9/9/9 b G 1"
LORTAP_MATE = "7gk/9/7P1/9/9/9/9/9/9 b G 1"
LORTAP_MATING_MOVES = {"G*1b", "2c2b+"}
CAPTURE_MATE = "7lk/7l1/9/8p/8R/9/9/9/9 b - 1"
NO_MATE = "8k/9/9/9/9/9/9/9/K8 b - 1"
CHU_START = (
    "lfcsgekgscfl/a1b1txot1b1a/mvrhdqndhrvm/pppppppppppp/3i4i3/12/12/"
    "3I4I3/PPPPPPPPPPPP/MVRHDNQDHRVM/A1B1TOXT1B1A/LFCSGKEGSCFL b - 1"
)


class Engine:
    def __init__(self, binary):
        self.process = subprocess.Popen(
            [str(binary.resolve())],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            text=True,
        )

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        if self.process.poll() is None:
            self.send("quit")
        self.process.communicate(timeout=10)

    def send(self, *commands):
        self.process.stdin.write("\n".join(commands) + "\n")
        self.process.stdin.flush()

    def read_until(self, expected):
        lines = []
        for line in self.process.stdout:
            line = line.strip()
            if expected(line):
                return line, lines
            lines.append(line)
        raise RuntimeError(f"Engine exited with {self.process.wait()} while reading {lines!r}")

    def query(self, *commands):
        self.send(*commands, "side")
        _, lines = self.read_until(lambda line: line in ("black", "white"))
        return lines

    def set_rule(self, rule, threads=1):
        self.send(
            f"setoption name Threads value {threads}",
            "setoption name USI_Hash value 16",
            "setoption name PvInterval value 0",
            f"setoption name RuleSet value {rule}",
            "isready",
        )
        self.read_until(lambda line: line == "readyok")

    def moves(self, sfen):
        lines = self.query(f"position sfen {sfen}", "moves")
        assert len(lines) == 1, (sfen, lines)
        moves = lines[0].split()
        assert len(set(moves)) == len(moves), (sfen, moves)
        return set(moves)

    def sfen(self, position):
        lines = self.query(position, "d")
        return next(line[5:] for line in lines if line.startswith("sfen "))

    def mate(self, sfen):
        self.send(f"position sfen {sfen}", "go mate 5000")
        result, _ = self.read_until(lambda line: line.startswith("checkmate"))
        return result.split()[1:]


def protocol_tests(engine):
    engine.send("usi")
    _, options = engine.read_until(lambda line: line == "usiok")
    rule_option = next(line for line in options if line.startswith("option name RuleSet"))
    assert rule_option.split(" var ")[1:] == ["standard", *RULES], rule_option

    for rule in (*RULES, "standard", "annan"):
        engine.set_rule(rule)
        if rule in ("mini-3d", "shogi-vs-chess", "shogi-vs-go", *SIDE_EFFECT_RULES):
            continue
        start = ANNAN_START if rule == "annan" else STANDARD_START
        assert engine.sfen("position startpos") == start, rule
        if rule in ("queen-king", "duck"):
            continue
        if rule == "lortap":
            move, = engine.mate(LORTAP_MATE)
            assert move in LORTAP_MATING_MOVES, move
        elif rule in ("pwc", "rifle"):
            assert engine.mate(CAPTURE_MATE) == ["1e1d"], rule
            engine.send(f"position sfen {CAPTURE_MATE}", "go")
            result, _ = engine.read_until(lambda line: line.startswith("bestmove"))
            assert result == "bestmove 1e1d", (rule, result)
        else:
            assert engine.mate(MATE) == ["G*1b"], rule
        assert engine.mate(NO_MATE) == ["nomate"], rule
        engine.send("go mate 5000")
        result, _ = engine.read_until(lambda line: line.startswith("checkmate"))
        assert result == "checkmate nomate", (rule, result)

    position = "8k/9/9/9/9/9/9/9/K8 b PLN 1"
    assert {"P*5a", "L*5a", "N*5a"} <= engine.moves(position)
    for rule in ("anhoku", "taimen"):
        engine.set_rule(rule)
        moves = engine.moves(position)
        assert not {"P*5a", "L*5a", "N*5a"} & moves
        assert "N*5b" in moves

    engine.set_rule("taimen")
    assert "R*5f" not in engine.moves("4K4/9/9/9/4p4/9/9/9/8k b R 1")
    assert "G*5f" in engine.moves("4K4/9/9/9/4r4/9/9/9/8k b G 1")

    engine.set_rule("annan")
    side_pawn = engine.moves("8k/9/4P4/4G4/5P3/9/9/9/K8 b - 1")
    assert "5c4c+" in side_pawn and "5c4c" not in side_pawn
    king_moves = engine.moves("8k/9/9/9/5K3/5R3/9/9/9 b - 1")
    assert "4e4b" in king_moves and "4e4b+" not in king_moves

    # The pawn gives the knight on 1b its check. With a lance on 2a there is no reply.
    pawn_drop_mate = "7lk/7nN/9/9/9/9/9/9/9 b P 1"
    assert "P*1c" not in engine.moves(pawn_drop_mate)
    assert engine.query(f"position sfen {pawn_drop_mate} moves P*1c") == ["info string Illegal Input Move: P*1c"]
    assert engine.mate(pawn_drop_mate) == ["nomate"]
    # A knight on 2a can capture the pawn and remove the borrowed movement.
    pawn_drop_with_reply = "7nk/7nN/9/9/9/9/9/9/9 b P 1"
    assert "P*1c" in engine.moves(pawn_drop_with_reply)
    assert engine.query(f"position sfen {pawn_drop_with_reply} moves P*1c", "moves") == ["2a1c"]
    # A mate delivered directly by the dropped pawn is also illegal.
    assert "P*1b" not in engine.moves("8k/9/5B1S1/9/9/9/9/9/9 b P 1")
    # Five-ply problem from Haitaka's Annan dfpn_corpus, with both hands explicit.
    assert len(engine.mate("7nk/6+r2/7Bp/9/9/9/9/9/9 b GNrb3g4s2n4l17p 1")) == 5
    cycle = "8k/9/8R/9/9/9/9/9/9 w -"
    assert engine.sfen(f"position sfen {cycle} 1 moves 1a2a 1c2c 2a1a 2c1c") == f"{cycle} 5"
    assert engine.mate(f"{cycle} 1") == ["nomate"]

    engine.set_rule("antouzai")
    assert {"5e5a", "5e1a"} <= engine.moves("9/k8/9/9/3RGB3/9/9/9/8K b - 1")
    assert "7b8d" in engine.moves("2k6/2gn5/9/1RG6/9/9/9/9/K8 w - 1")

    for rule in ("neko", "nekoneko"):
        engine.set_rule(rule, threads=2)
        # Extending the run makes the bishop on 1c borrow the rook's movement.
        sfen = "8k/9/5B1SB/8G/9/9/9/9/9 b R 1"
        assert engine.query(f"position sfen {sfen} moves R*1e", "mated") == ["1"], rule
        assert engine.mate(sfen) not in (["nomate"], ["timeout"], []), rule

    tenjiku_mate_tests(engine)
    capture_rule_tests(engine)
    madrasi_tests(engine)
    capture_effect_tests(engine)
    queen_king_tests(engine)
    duck_tests(engine)
    mini_3d_tests(engine)
    engine.set_rule("shogi-vs-chess")
    shogi_vs_chess_tests(engine)
    engine.set_rule("shogi-vs-go")
    shogi_vs_go_tests(engine)
    side_effect_tests(engine)

    engine.send("setoption name RuleSet value tenkyo", "go mate 1000")
    result, _ = engine.read_until(lambda line: line.startswith("checkmate"))
    assert result == "checkmate timeout", result
    engine.set_rule("tenkyo", threads=2)
    engine.send("position sfen invalid", "go mate 1000")
    result, diagnostics = engine.read_until(lambda line: line.startswith("checkmate"))
    assert result == "checkmate timeout" and "info string Invalid SFEN for RuleSet" in diagnostics
    hard = "9/9/3+p1+p3/2+p1+p1L2/4P3k/3+B5/1G7/B5S2/5RR2 b 2S3gs4n3l13p 1"
    engine.send(f"position sfen {hard}", "go mate infinite", "stop")
    result, _ = engine.read_until(lambda line: line.startswith("checkmate"))
    assert result == "checkmate timeout", result
    assert engine.mate(MATE) == ["G*1b"]
    engine.send(f"position sfen {MATE}", "go")
    result, _ = engine.read_until(lambda line: line.startswith("bestmove"))
    assert result == "bestmove G*1b", result
    print("USI cases passed", flush=True)


def queen_king_tests(engine):
    engine.set_rule("queen-king")
    # A friendly pawn blocks the rank. An enemy pawn can be captured but blocks the rest of its diagonal.
    sfen = "9/9/2p6/9/2P1K4/9/9/9/9 b - 1"
    moves = engine.moves(sfen)
    assert {"5e5a", "5e1e", "5e1i", "5e9i", "5e7c"} <= moves
    assert not {"5e7e", "5e8e", "5e8b", "5e7c+", "5e4c"} & moves
    assert engine.sfen(f"position sfen {sfen} moves 5e7c") == "9/9/2K6/9/2P6/9/9/9/9 w P 2"

    # The opposing queen controls distant squares, and moving a blocker can expose our own queen.
    sfen = "4k4/9/9/9/9/9/9/5K3/9 b - 1"
    moves = engine.moves(sfen)
    assert "4h4c" in moves and not {"4h4a", "4h4b", "4h5g"} & moves
    sfen = "4k4/9/9/9/4G4/9/9/4K4/9 b - 1"
    moves = engine.moves(sfen)
    assert "5e5d" in moves and "5e4e" not in moves
    assert engine.query(f"position sfen {sfen} moves 5e4e") == ["info string Illegal Input Move: 5e4e"]

    # A queen can evade a standard mate by sliding beyond the attacked squares.
    moves, mated = engine.query(f"position sfen {MATE} moves G*1b", "moves", "mated")
    assert "1a4a" in moves.split() and mated == "0"
    assert engine.mate("8k/9/9/9/9/9/9/9/1K7 b - 1") == ["nomate"]
    # With both other rays blocked, the defended gold drop really mates.
    mate = "7lk/7p1/9/6B2/9/9/9/9/9 b G 1"
    assert engine.mate(mate) == ["G*1b"]
    assert engine.query(f"position sfen {mate} moves G*1b", "mated") == ["1"]
    engine.send(f"position sfen {mate}", "go")
    result, _ = engine.read_until(lambda line: line.startswith("bestmove"))
    assert result == "bestmove G*1b", result

    # Only kings have changed, so compulsory promotion and dead-square drops still apply.
    moves = engine.moves("9/4P4/6N2/9/9/9/9/9/K8 b PLN 1")
    assert {"5b5a+", "3c2a+"} <= moves
    assert not {"5b5a", "3c2a", "P*5c", "P*4a", "L*4a", "N*4a", "N*4b"} & moves


def duck_tests(engine):
    engine.set_rule("duck")
    # Shogitter rule 171 has 30 first piece moves and 41 possible placements after each.
    initial = engine.moves(STANDARD_START)
    assert len(initial) == 1230 and "7g7f@7g" in initial
    after_first = engine.sfen("position startpos moves 7g7f@5e")
    assert after_first == "lnsgkgsnl/1r5b1/ppppppppp/9/4D4/2P6/PP1PPPPPP/1B5R1/LNSGKGSNL w - 2"
    assert engine.query("position startpos moves 7g7f") == ["info string Illegal Input Move: 7g7f"]
    assert engine.query("position startpos moves 7g7f@5e 3c3d@5e") == ["info string Illegal Input Move: 3c3d@5e"]

    # The duck blocks sliders and drops. Its old square is unavailable for the new placement.
    blocked = "8k/9/9/9/4D4/4R4/9/9/K8 b P 1"
    moves = engine.moves(blocked)
    assert {"5f5g@5f", "P*4e@4d"} <= moves
    assert not any(move.startswith(("5f5e", "5f5d", "P*5e")) or move.endswith("@5e") for move in moves)
    for invalid in ("8k/9/9/9/4DD3/9/9/9/K8 b - 1", "8k/9/9/9/4+D4/9/9/9/K8 b - 1"):
        assert engine.query(f"position sfen {invalid}") == ["info string Invalid SFEN for RuleSet"]

    # The piece move may leave the king attacked or move it onto an attacked square.
    # The duck must finish on a square that stops the attack.
    in_check = "4r3k/9/9/9/9/4K4/9/9/P8 b - 1"
    moves = engine.moves(in_check)
    assert {turn for turn in moves if turn.startswith("9i9h")} == {f"9i9h@5{rank}" for rank in "bcde"}
    assert engine.query(f"position sfen {in_check} moves 9i9h@4d") == ["info string Illegal Input Move: 9i9h@4d"]
    king_move = "4r3k/9/9/9/9/5K3/9/9/9 b - 1"
    moves = engine.moves(king_move)
    assert "4f5f@5e" in moves and "4f5f@4e" not in moves

    # The old duck cannot be left in place to keep a rook line blocked.
    old_duck = "4r3k/9/9/4D4/9/4K4/9/9/P8 b - 1"
    assert {turn for turn in engine.moves(old_duck) if turn.startswith("9i9h")} == {
        f"9i9h@5{rank}" for rank in "bce"
    }
    assert engine.mate("8k/9/9/9/4D4/9/9/9/9 b - 1") == ["nomate"]

    # Jump check cannot be blocked, and the duck covers the only king escape.
    one = "7lk/7n1/9/9/6N2/9/9/9/9 b - 1"
    assert engine.mate(one) == ["3e2c@1b"]
    assert engine.query(f"position sfen {one} moves 3e2c@1b", "moves", "mated") == ["", "1"]
    assert engine.sfen(f"position sfen {one} moves 3e2c@1b") == "7lk/7nD/7N1/9/9/9/9/9/9 w - 2"
    assert engine.query(f"position sfen {one} moves 3e2c@1b 2b1d@5e") == ["info string Illegal Input Move: 2b1d@5e"]
    assert engine.query(f"position sfen {one} moves 3e2c@1b 2c1a+") == ["info string Illegal Input Move: 2c1a+"]
    assert engine.query(f"position sfen {one} moves 3e2c@5e", "mated") == ["0"]
    engine.send(f"position sfen {one}", "go mate 5000 nodes 1")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate timeout"
    engine.send(f"position sfen {one}", "go movetime 5000")
    assert engine.read_until(lambda line: line.startswith("bestmove"))[0] == "bestmove 3e2c@1b"

    # Putting the duck between rook and king leaves a stalemate, not checkmate.
    rook = "7lk/7n1/5R3/9/9/9/9/9/9 b - 1"
    assert engine.query(f"position sfen {rook} moves 4c1c@1b", "moves", "mated") == ["", "0"]
    moves, mated = engine.query(f"position sfen {rook} moves 4c1c@5e", "moves", "mated")
    assert "2b1d@1b" in moves.split() and mated == "0"

    # A pawn drop is legal if the king can capture it and screen the supporting bishop with the duck.
    assert "P*1b@5e" not in engine.moves("7lk/7n1/7G1/9/9/9/9/9/9 b P 1")
    pawn = "7lk/7n1/9/6B2/9/9/9/9/9 b P 1"
    assert engine.query(f"position sfen {pawn} moves P*1b@5e", "moves", "mated") == ["1a1b@2c", "0"]

    # The defender screens the rook with the duck. The final move lifts that screen for discovered mate.
    three = "8k/7lp/9/4D2S1/6R2/9/9/9/9 b G 1"
    engine.send(f"position sfen {three}", "go mate 5000 depth 1")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate timeout"
    mate = engine.mate(three)
    assert mate == ["3e3a@2c", "1b1c@2a", "2d1c@2c"], mate
    assert engine.query(f"position sfen {three} moves {mate[0]}", "moves", "mated") == [mate[1], "0"]
    assert engine.query(f"position sfen {three} moves {' '.join(mate)}", "moves", "mated") == ["", "1"]

    cycle = "9i8i@4e 1a2a@5e 8i9i@4e 2a1a@5e"
    position = f"position sfen 8k/9/9/9/4D4/9/9/9/K8 b - 1 moves {' '.join([cycle] * 3)}"
    assert engine.query(position, "moves", "mated") == ["", "0"]
    engine.send("go mate 5000")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate nomate"
    engine.send(f"position sfen {three}", "go mate infinite", "stop")
    result, _ = engine.read_until(lambda line: line.startswith("checkmate"))
    assert result in ("checkmate timeout", f"checkmate {' '.join(mate)}"), result


def shogi_vs_chess_tests(engine):
    start = "tjequejt1/cccccccc1/9/9/9/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1 29 - 2b3b4b5b6b7b8b9b"
    assert engine.sfen("position startpos") == start
    opening = engine.moves(start)
    assert len(opening) == 30
    assert sum(len(engine.moves(f"{start} moves {move}")) for move in opening) == 660

    # Shogi and chess pawns retain their own drop, movement and promotion rules.
    drops = "4u4/9/9/9/6PC1/9/9/9/K8 b PC 1"
    moves = engine.moves(drops)
    assert {"C*2d", "P*2d", "2e2d", "2e2c"} <= moves
    assert not {"C*2a", "P*3a", "P*3d", "2e1d", "2e3d"} & moves
    dropped = engine.sfen(f"position sfen {drops} moves C*7g 5a5b")
    assert "7g7f" in engine.moves(dropped) and "7g7e" not in engine.moves(dropped)
    promotion = "4u4/6C2/9/2P6/9/9/9/9/K8 b - 1"
    moves = engine.moves(promotion)
    assert {"3b3aQ", "3b3aT", "3b3aE", "3b3aJ", "7d7c", "7d7c+"} <= moves
    assert not {"3b3a", "3b3a+"} & moves
    captured = "4u4/9/9/9/9/9/6c2/6R2/K8 w - 1"
    assert "3g3iQ" not in engine.moves(captured)  # A pawn cannot jump a blocker.
    revert = "4u4/9/9/9/9/9/9/5Rc2/K8 w - 1"
    promoted = engine.sfen(f"position sfen {revert} moves 3h3iQ")
    assert promoted == "4u4/9/9/9/9/9/9/5R3/K5+q2 b - 2 - - -"
    assert engine.sfen(f"position sfen {promoted} moves 4h4i 5a5b 4i3i").split()[2] == "C"
    assert engine.sfen(
        "position sfen 4u4/9/6C2/9/5tc2/5PR2/9/9/K8 b - 1 moves 3f3e 4e4f C*3d P*4d"
    ).split()[:3] == ["4u4/9/6C2/5pC2/6R2/5t3/9/9/K8", "b", "-"]

    # The two wings use different rook squares, and a moved or dropped rook has no rights.
    castle = "t3u2t1/9/9/9/9/9/9/9/4K4 w - 1"
    assert {"5a3a", "5a7a"} <= engine.moves(castle)
    for move, row in (("5a3a", "t4tu2"), ("5a7a", "2ut3t1")):
        after = engine.sfen(f"position sfen {castle} moves {move}")
        assert after.split("/")[0] == row and after.endswith(" - - -")
    returned = engine.sfen(f"position sfen {castle} moves 2a2b 5i5h 2b2a 5h5i")
    assert returned.endswith(" 9 - -")
    assert "5a7a" in engine.moves(returned) and "5a3a" not in engine.moves(returned)
    redropped = engine.sfen(f"position sfen {castle.replace('2t1', '4').replace('w -', 'w t')} moves T*2a 5i5h")
    assert "5a3a" not in engine.moves(redropped)
    attacked = castle.replace("/9/", "/6C2/", 1)
    assert "5a3a" not in engine.moves(attacked) and "5a7a" in engine.moves(attacked)

    # En passant is the only escape from check in this position.
    ep = "9/9/4ccc2/4cuc2/4cc3/9/6C2/9/K5T2 b - 1"
    checked = engine.sfen(f"position sfen {ep} moves 3g3e")
    assert checked.endswith(" - 3f 3c3d4c4e5c5d5e")
    assert engine.moves(checked) == {"4e3f"}
    assert engine.query(f"position sfen {checked}", "mated") == ["0"]
    taken = engine.sfen(f"position sfen {checked} moves 4e3f")
    assert taken.split()[:3] == ["9/9/4ccc2/4cuc2/4c4/6c2/9/9/K5T2", "b", "c"]
    assert engine.moves(checked.replace(" 3f ", " - ")) == set()
    # En passant may also open a slider line through both vacated squares.
    unpinned = "4u4/9/9/9/1T3cC2/9/9/9/K8 w - 2 - 3f -"
    assert "4e3f" in engine.moves(unpinned)
    pinned = "9/9/9/9/u4cC1T/9/9/9/K8 w - 2 - 3f -"
    assert "4e3f" not in engine.moves(pinned)
    ep_expires = "4u4/9/9/9/5c3/9/6C2/9/K8 b - 1 moves 3g3e"
    assert "4e3f" in engine.moves(ep_expires)
    assert "4e3f" not in engine.moves(f"{ep_expires} 5a5b 9i9h")

    # A shogi pawn drop mate is illegal, while a chess pawn may deliver mate.
    mate = "8u/6G2/8G/9/9/9/9/9/9 b PC 1"
    assert "P*1b" not in engine.moves(mate)
    assert engine.query(f"position sfen {mate} moves C*2b", "mated") == ["1"]
    unique_mate = MATE.replace("k", "u")
    assert engine.mate(unique_mate) == ["G*1b"]
    engine.send(f"position sfen {unique_mate}", "go depth 1")
    assert engine.read_until(lambda line: line.startswith("bestmove"))[0] == "bestmove G*1b"
    assert engine.mate("9/9/9/9/9/6b2/9/9/8K w g 1") == ["G*1h"]
    assert engine.mate("8u/9/9/9/9/9/9/9/9 b - 1") == ["nomate"]
    repetition = "4u4/9/9/9/9/9/9/9/K8 b - 1 moves" + " 9i9h 5a5b 9h9i 5b5a" * 3
    assert engine.moves(repetition) == set()
    for invalid in (start + " extra", start.replace("29", "22"), start.replace("2b3b", "2b2b")):
        assert engine.query(f"position sfen {invalid}") == ["info string Invalid SFEN for RuleSet"]


def shogi_vs_go_tests(engine):
    assert engine.sfen("position startpos") == SHOGI_VS_GO_START
    opening = engine.moves(SHOGI_VS_GO_START)
    assert len(opening) == 30
    assert sum(len(engine.query(f"position startpos moves {move}", "moves")[0].split()) for move in opening) == 1320

    # Replay Shogitter's opening example and round-trip both kinds of hand pieces.
    replay = "position startpos moves 7g7f O*8d 7f7e O*6d 7e7d O*7e"
    assert engine.sfen(replay) == "ooookoooo/1o5o1/ooooooooo/1o1o5/2o6/9/PP1PPPPPP/1B5R1/LNSGKGSNL b p 7"
    after_capture = "ooookoooo/1o5o1/oooooo+Boo/1o1o5/2o6/9/PP1PPPPPP/7R1/LNSGKGSNL w Op 8"
    assert engine.sfen(f"{replay} 8h3c+") == after_capture
    assert engine.sfen(f"position sfen {after_capture} moves P*4b O*6b") == (
        "ooookoooo/1o1o1p1o1/oooooo+Boo/1o1o5/2o6/9/PP1PPPPPP/7R1/LNSGKGSNL w - 10"
    )

    # A stone can take two different groups at once, including at the edge.
    groups = "5+Po2/3oBo3/4o4/9/9/9/9/9/K8 w - 1"
    assert engine.sfen(f"position sfen {groups} moves O*5a") == "4o1o2/3o1o3/4o4/9/9/9/9/9/K8 b bp 2"
    # Shogitter applies suicide control to the shogi side, including returned stones.
    suicide = "k8/9/9/4o4/3o1o3/4oK3/9/9/9 b G 1"
    for move in ("4f5e", "G*5e"):
        assert move not in engine.moves(suicide)
        assert engine.query(f"position sfen {suicide} moves {move}") == [f"info string Illegal Input Move: {move}"]
    connected = suicide.replace("4oK3", "4GK3")
    assert {"4f5e", "G*5e"} <= engine.moves(connected)

    closed = "k8/9/9/4G4/3G1G3/4Gs3/9/9/K8 b O 1"
    assert "O*5e" not in engine.moves(closed)
    assert engine.query(f"position sfen {closed} moves O*5e") == ["info string Illegal Input Move: O*5e"]
    assert "O*5e" in engine.moves(closed.replace("4G4", "4o4", 1))
    assert {"4f5e", "S*5e", "O*5e"} <= engine.moves(closed.replace(" b O ", " w Os "))

    # A knight cannot take the king if the knight would have no liberty on arrival.
    knight_suicide = "7ok/7oo/7N1/9/9/9/9/9/K8 b - 1"
    assert "2c1a+" not in engine.moves(knight_suicide)
    assert engine.query(f"position sfen {knight_suicide.replace(' b ', ' w ')}", "mated") == ["0"]

    assert engine.mate(MATE) == ["G*1b"]
    assert engine.query(f"position sfen {MATE} moves G*1b", "mated") == ["1"]
    # Play can continue through an ignored check to the actual capture.
    assert engine.query(f"position sfen {MATE} moves G*1b O*9i 1b1a", "mated", "moves") == ["1", ""]

    # Checkmate by a pawn drop is illegal for either side. A stone that surrounds the king is still legal.
    black_pawn_mate = "7ok/9/6S2/6B2/9/9/9/9/9 b P 1"
    white_pawn_mate = "9/9/9/9/9/9/7g1/6b2/8K w p 1"
    white_pawn_capture = "9/9/9/9/9/9/9/9/7oK w p 1"
    for sfen, drop in ((black_pawn_mate, "P*1b"), (white_pawn_mate, "P*1h"), (white_pawn_capture, "P*1h")):
        assert drop not in engine.moves(sfen)
        assert engine.query(f"position sfen {sfen} moves {drop}") == [f"info string Illegal Input Move: {drop}"]
    assert engine.mate(black_pawn_mate) == ["nomate"]
    assert engine.mate(white_pawn_mate) == ["O*1h"]
    assert engine.mate(white_pawn_capture) == ["O*1h"]

    # A checking pawn drop is legal when an opponent can take the pawn by surrounding it.
    stone_reply = black_pawn_mate.replace("/9/6S2/", "/7o1/6S2/")
    assert "P*1b" in engine.moves(stone_reply)
    checked = f"position sfen {stone_reply} moves P*1b"
    assert engine.query(checked, "mated") == ["0"]
    assert engine.sfen(f"{checked} O*1c") == "7ok/7o1/6S1o/6B2/9/9/9/9/9 b p 3"

    # A stone can deliver mate without taking the king. A countercapture escapes check.
    go_mate = "9/9/9/9/9/9/7g1/6b2/8K w - 1"
    assert engine.mate(go_mate) == ["O*1h"]
    assert engine.query(f"position sfen {go_mate} moves O*1h", "mated") == ["1"]
    assert engine.query(f"position sfen {go_mate.replace('6b2', '9')} moves O*1h", "mated") == ["0"]
    countercapture = "8k/9/9/6B2/9/9/9/9/7oK b G 1"
    assert engine.query(f"position sfen {countercapture} moves G*1b", "mated") == ["0"]
    three = "9/9/9/9/9/7b1/8g/9/8K w - 1"
    engine.send(f"position sfen {three}", "go mate 5000 depth 1")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate timeout"
    mate = engine.mate(three)
    assert len(mate) == 3 and engine.query(f"position sfen {three} moves {' '.join(mate)}", "mated") == ["1"]

    atari = "9/9/9/9/9/9/9/9/7oK w - 1"
    assert engine.mate(atari) == ["O*1h"]
    assert engine.query(f"position sfen {atari} moves O*1h", "mated") == ["1"]
    engine.send(f"position sfen {atari}", "go")
    assert engine.read_until(lambda line: line.startswith("bestmove"))[0] == "bestmove O*1h"

    cycle = "position sfen 8k/9/9/9/9/9/9/9/K8 b - 1 moves"
    assert engine.query(cycle + " 9i8i 1a2a 8i9i 2a1a" * 3, "moves", "mated") == ["", "0"]
    assert engine.mate(NO_MATE) == ["nomate"]
    invalid = SHOGI_VS_GO_START.replace("o", "+o", 1)
    assert engine.query(f"position sfen {invalid}") == ["info string Invalid SFEN for RuleSet"]
    assert engine.query("position startpos moves O*5e") == ["info string Illegal Input Move: O*5e"]


def side_effect_tests(engine):
    def replay(before, move, after):
        assert move in engine.moves(before), (before, move)
        assert engine.sfen(f"position sfen {before} moves {move}") == after, (before, move)

    def illegal(before, move):
        assert move not in engine.moves(before), (before, move)
        assert engine.query(f"position sfen {before} moves {move}") == [f"info string Illegal Input Move: {move}"]

    starts = {
        "gravity": "lnsgkgsnl/7rb/ppppppppp/9/9/9/PPPPPPPPP/7BR/LNSGKGSNL b - 1",
        "coin": STANDARD_START.replace("/9/9/9/", "/9/4C4/9/"),
    }
    mates = {
        "gravity": ("8k/9/8L/9/9/9/9/9/9 b G 1", "G*1b"),
        "coin": ("8k/9/9/6B2/4C4/9/9/9/9 b G 1", "G*1b"),
        "reversi": (MATE, "G*1b"),
        "kiruke": (MATE, "G*1b"),  # The king cannot return to the empty 5a square.
        "antikiruke": (MATE.replace("8k", "4G3k"), "G*1b"),
        "donden": ("7lk/9/9/9/9/9/9/9/9 b G 1", "G*1c"),
        "underwater": ("8k/9/8L/9/9/9/9/9/9 b G 1", "G*1b"),
        "nuclear": (MATE, "G*1b"),
        "atomic": ("7sk/9/9/9/9/9/9/9/9 b R 1", "R*1b"),
        "epoxy": ("4G1BSk/9/6p2/7L1/9/9/9/9/9 b R 1", "2d2b+"),
        "no-promotion": (MATE, "G*1b"),
    }
    for rule in SIDE_EFFECT_RULES:
        engine.set_rule(rule)
        assert engine.sfen("position startpos") == starts.get(rule, STANDARD_START), rule
        before, move = mates[rule]
        assert engine.mate(before) == [move], rule
        position = f"position sfen {before} moves {move}"
        assert engine.query(position, "moves", "mated") == ["", "1"], rule
        assert "k" in engine.sfen(position).split()[0], rule
        assert engine.mate(NO_MATE) == ["nomate"], rule

    engine.set_rule("gravity")
    replay("8k/9/9/9/5P1P1/9/9/9/K8 b P 1", "P*2f", "8k/9/9/9/7PP/8P/9/9/8K w - 2")
    # Even a pawn dropped on another file is an illegal pawn-drop mate after it falls.
    illegal("8k/9/8G/9/9/9/9/9/9 b P 1", "P*5b")
    assert engine.query("position sfen 8k/8P/8G/9/9/9/9/9/9 w - 2", "mated") == ["1"]

    engine.set_rule("coin")
    before = "9/9/9/4CG3/4R4/9/9/9/k8 b - 1"
    replay(before, "5e5b", "4C4/4R4/9/5G3/9/9/9/9/k8 w - 2")
    illegal(before, "5e5a")  # The coin would leave the board.
    illegal(before, "5e4e")  # The coin would land on the gold.
    # The rook's apparent attack on the king would send the coin off the board.
    replay("C7k/8R/9/9/9/9/4g4/9/9 w - 1", "5g4g", "1C6k/8R/9/9/9/9/5g3/9/9 b - 2")
    invalid = before.replace("4CG3", "4CC3")
    assert engine.query(f"position sfen {invalid}") == ["info string Invalid SFEN for RuleSet"]

    engine.set_rule("reversi")
    replay("k8/9/9/9/3Gss3/9/9/9/9 b S 1", "S*3e", "k8/9/9/9/3GSSS2/9/9/9/9 w - 2")
    illegal("k8/9/9/9/3Gps3/9/4P4/9/9 b S 1", "S*3e")

    engine.set_rule("kiruke")
    before = "8k/9/2R6/9/2+p6/9/9/9/9 b - 1"
    replay(before, "7c7e", "8k/9/2p6/9/2R6/9/9/9/9 w - 2")
    illegal("8k/8G/9/9/9/9/9/9/9 b - 1", "1b1a")
    checked = "8k/9/8R/9/9/9/9/9/g8 w - 1"
    illegal(checked, "9i8i")
    assert "1a2a" in engine.moves(checked)
    engine.set_rule("antikiruke")
    replay(before, "7c7e+", "8k/9/9/9/9/9/9/7+R1/9 w P 2")
    replay("8k/8G/9/9/9/9/9/9/9 w - 1", "1a1b", "4k4/9/9/9/9/9/9/9/9 b g 2")

    engine.set_rule("donden")
    replay("k8/9/9/4s4/9/4G4/9/9/9 b - 1", "5f5e", "k8/9/9/4g4/4S4/9/9/9/9 w - 2")
    illegal("k8/9/9/4p4/9/4G4/4P4/9/9 b - 1", "5f5e")
    # The threatened swap with the king is enough to mate. Playing it would remove the king.
    illegal("7lk/9/8G/9/9/9/9/9/9 b - 1", "1c1b")

    engine.set_rule("underwater")
    replay("8k/9/7SL/7G1/9/9/9/9/9 b - 1", "1c1b", "8k/8L/9/9/9/9/9/9/9 w - 2")
    illegal("k8/9/7KG/9/9/9/9/9/9 b - 1", "1c1d")

    engine.set_rule("nuclear")
    replay("k8/9/9/4p4/1R7/4+p4/9/9/9 b - 1", "8e5e", "k8/9/9/4+p4/4R4/4p4/9/9/9 w - 2")
    illegal("k8/9/9/4p4/1R7/4+p4/4p4/9/9 b - 1", "8e5e")

    engine.set_rule("atomic")
    replay("k8/9/9/3s1P3/4p4/3N1+b3/4R4/9/9 b - 1", "5g5e", "k8/9/9/5P3/9/9/9/9/9 w BSP 2")
    illegal("k8/9/9/9/4p4/3K5/4R4/9/9 b - 1", "5g5e")
    # The rook checks through the explosion of the silver on 2a.
    assert engine.query("position sfen 7sk/9/9/9/9/9/9/9/9 b R 1 moves R*3a", "mated") == ["1"]
    illegal("6Rsk/9/9/9/9/9/9/9/9 b - 1", "3a2a")

    engine.set_rule("epoxy")
    replay("k8/9/9/9/3pR4/3G5/9/9/9 b - 1", "5e5d", "k8/9/9/3pR4/3G5/9/9/9/9 w - 2")
    illegal("k8/9/9/3s5/3pR4/3G5/9/9/9 b - 1", "5e5d")

    engine.set_rule("no-promotion")
    before = "k8/8P/9/9/9/9/9/9/9 b N 1"
    replay(before, "1b1a", "k7P/9/9/9/9/9/9/9/9 w N 2")
    illegal(before, "1b1a+")
    illegal(before, "N*4a")
    illegal("7lk/9/7S1/9/9/9/9/9/9 b P 1", "P*1b")
    illegal("8k/8R/9/9/9/9/9/9/9 b - 1", "1b1a")
    cycle = "position sfen 8k/9/9/9/9/9/9/9/K8 b - 1 moves"
    assert engine.query(cycle + " 9i8i 1a2a 8i9i 2a1a" * 3, "moves", "mated") == ["", "0"]
    engine.send(f"position sfen {MATE}", "go")
    assert engine.read_until(lambda line: line.startswith("bestmove"))[0] == "bestmove G*1b"
    three = "8k/9/9/7B1/7R1/9/9/9/9 b R 1"
    engine.send(f"position sfen {three}", "go mate 5000 depth 1")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate timeout"
    assert engine.mate(three) == ["2d3c", "1a1b", "R*1a"]
    assert engine.query(f"position sfen {three} moves 2d3c 1a1b R*1a", "mated") == ["1"]


def mini_3d_sfen(pieces, side="b", hands="-", ply=1):
    layers = []
    for layer in "12345":
        ranks = []
        for rank in "abcde":
            row = "".join(pieces.get(file + rank + layer, "_") for file in "54321")
            ranks.append(re.sub(r"_+", lambda empty: str(len(empty[0])), row))
        layers.append("/".join(ranks))
    return f"{':'.join(layers)} {side} {hands} {ply}"


def mini_3d_tests(engine):
    engine.set_rule("mini-3d")
    assert engine.sfen("position startpos") == MINI_3D_START
    opening = engine.moves(MINI_3D_START)
    assert len(opening) == 72
    assert sum(
        len(engine.query(f"position startpos moves {move}", "moves")[0].split()) for move in opening
    ) == 4889

    # The bishop's blocking faces depend on the direction of travel.
    pieces = {"5e5": "K", "1a1": "B", "2b3": "P"}
    assert "1a14d3" in engine.moves(mini_3d_sfen(pieces))
    assert "4d31a1" not in engine.moves(mini_3d_sfen({"5e5": "K", "4d3": "B", "2b3": "P"}))
    pieces["2b2"] = pieces.pop("2b3")
    assert "1a14d3" not in engine.moves(mini_3d_sfen(pieces))

    pieces = {"5e5": "K", "1a1": "R", "1b1": "P"}
    assert "1a12b1" not in engine.moves(mini_3d_sfen(pieces))
    pieces["1a1"] = "+R"
    assert "1a12b1" in engine.moves(mini_3d_sfen(pieces))

    # Promotion uses the local rank, and the knight's jump changes both file and layer.
    sfen = mini_3d_sfen({"5e5": "K", "3c3": "N", "3d3": "P"}, hands="PN")
    moves = engine.moves(sfen)
    assert {"3c34a4+", "3c32a2+", "P*3b2", "N*5c4"} <= moves
    assert not {"3c34a4", "3c34a3+", "P*3b3", "P*1a1", "N*5b4"} & moves
    assert engine.query(f"position sfen {sfen} moves 3c34a4") == ["info string Illegal Input Move: 3c34a4"]
    sfen = mini_3d_sfen({"5e5": "K", "2c2": "R", "2c4": "+s"})
    assert engine.sfen(f"position sfen {sfen} moves 2c22c4") == mini_3d_sfen(
        {"5e5": "K", "2c4": "R"}, "w", "S", 2
    )

    pieces = {"1a1": "k", "2c2": "B"}
    sfen = mini_3d_sfen(pieces, hands="G")
    mate = engine.mate(sfen)
    assert len(mate) == 1, mate
    assert engine.query(f"position sfen {sfen} moves {mate[0]}", "mated") == ["1"]
    engine.send(f"position sfen {sfen}", "go")
    assert engine.read_until(lambda line: line.startswith("bestmove"))[0] == f"bestmove {mate[0]}"
    three = mini_3d_sfen({"1a1": "k", "2d2": "G", "2d1": "B", "3a1": "n", "3d3": "p"}, hands="G")
    engine.send(f"position sfen {three}", "go mate 5000 depth 1")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate timeout"
    mate = engine.mate(three)
    assert len(mate) == 3 and engine.query(f"position sfen {three} moves {' '.join(mate)}", "mated") == ["1"]
    assert engine.mate(mini_3d_sfen({"1a1": "k", "5e5": "K"})) == ["nomate"]
    pieces.update({"2c2": "+B", "1a2": "n", "2a1": "n", "2a2": "n", "1b2": "p", "2b1": "p", "2b2": "p"})
    assert "P*1b1" not in engine.moves(mini_3d_sfen(pieces, hands="P"))
    del pieces["2a1"]
    assert "P*1b1" in engine.moves(mini_3d_sfen(pieces, hands="P"))

    assert engine.query(f"position sfen {MINI_3D_START.replace(':', '/', 1)}") == [
        "info string Invalid SFEN for RuleSet"
    ]
    assert engine.query("position startpos moves 7g7f") == ["info string Illegal Input Move: 7g7f"]


def tenjiku_mate_tests(engine):
    engine.set_rule("tenjiku-mate")
    # The king can capture the checking rook at range, but cannot promote or remain in check.
    rook_check = "8k/4r4/9/9/9/9/9/4K4/9 b G 1"
    moves = engine.moves(rook_check)
    assert {"5h5b", "5h4g", "G*5e"} <= moves
    assert not {"5h5b+", "5h5f", "G*4e"} & moves
    assert engine.sfen(f"position sfen {rook_check} moves 5h5b 1a1b") == "9/4K3k/9/9/9/9/9/9/9 b RG 3"
    assert engine.query(f"position sfen {rook_check} moves 5h5b 1a1b 5b5f") == ["info string Illegal Input Move: 5b5f"]

    # Multiple checkers, promotion, and the borrowing king's orientation.
    assert {"5h7f", "5h7h"} <= engine.moves("8k/4r4/9/9/7b1/9/9/4K4/9 b - 1")
    assert "5h8h" in engine.moves("8k/9/9/9/9/9/5+r3/4K4/9 b - 1")
    assert "5h6f" in engine.moves("8k/9/9/9/9/5n3/9/4K4/9 b - 1")
    assert "5b6d" in engine.moves("8K/4k4/9/5N3/9/9/9/9/9 w - 1")
    assert "5h7h" not in engine.moves("8k/4r4/9/9/4P4/9/9/4KG3/9 b - 1")

    # Checking the enemy king can grant it an attack on our own king.
    exposed_king = "4k4/6R2/9/9/9/9/9/9/4K4 b R 1"
    moves = engine.moves(exposed_king)
    assert "3b3c" in moves and not {"3b3a", "3b3a+", "R*3a"} & moves
    assert engine.query(f"position sfen {exposed_king} moves R*3a") == ["info string Illegal Input Move: R*3a"]

    # An apparent mate has a distant king evasion.
    position = "position sfen k6r1/6r2/9/9/9/9/9/9/8K w - 1 moves 3b1b"
    moves, mated = engine.query(position, "moves", "mated")
    assert "1i3i" in moves.split() and mated == "0"

    pawn_drops = engine.moves("8k/6G2/7K1/9/9/9/9/9/9 b P 1")
    assert "P*1b" not in pawn_drops and "P*2b" in pawn_drops
    moves = engine.moves("8k/4P4/6N2/9/9/9/9/9/K8 b PLN 1")
    assert {"5b5a+", "3c2a+"} <= moves
    assert not {"5b5a", "3c2a", "P*5c", "P*4a", "L*4a", "N*4a", "N*4b"} & moves

    sfen = "8k/6R2/9/9/4K2G1/9/9/9/9 b B 1"
    mate = engine.mate(sfen)
    assert len(mate) == 3, mate
    assert engine.query(f"position sfen {sfen} moves {' '.join(mate)}", "mated") == ["1"]
    engine.send(f"position sfen {sfen}", "go")
    result, _ = engine.read_until(lambda line: line.startswith("bestmove"))
    assert result == f"bestmove {mate[0]}", result


def capture_rule_tests(engine):
    # Shogitter's opening examples: 2a3c captures the horse if the knight has the right support.
    unsupported = "7g7f 3c3d 8h3c+"
    supported = "7g7f 3c3d 9g9f 3a3b 8h3c+"
    for rule in CAPTURE_RULES:
        engine.set_rule(rule)
        for moves, has_support in ((unsupported, False), (supported, True)):
            position = f"position startpos moves {moves}"
            allowed = has_support == (rule == "patrol")
            assert ("2a3c" in engine.query(position, "moves")[0].split()) == allowed, (rule, position)
            assert engine.query(f"{position} 2a3c") == (
                [] if allowed else ["info string Illegal Input Move: 2a3c"]
            ), (rule, position)

        # The gold supports the capture destination, while the rook's starting square is unsupported.
        moves = engine.moves("8k/9/9/4pG3/4R4/9/9/9/K8 b - 1")
        assert ("5e5d" in moves) == (rule == "lortap")
        assert "5e5f" in moves
        moves = engine.moves("8k/4P4/6N2/9/9/9/9/9/K8 b PLN 1")
        assert {"5b5a+", "3c2a+"} <= moves
        assert not {"5b5a", "3c2a", "P*5c", "P*4a", "L*4a", "N*4a", "N*4b"} & moves

        sfen = LORTAP_MATE if rule == "lortap" else MATE
        assert engine.query(f"position sfen {sfen} moves G*1b", "mated") == ["1"]
        engine.send(f"position sfen {sfen}", "go")
        result, _ = engine.read_until(lambda line: line.startswith("bestmove"))
        move = result.split()[1]
        assert move in (LORTAP_MATING_MOVES if rule == "lortap" else {"G*1b"}), (rule, result)
        assert engine.query(f"position sfen {sfen} moves {move}", "mated") == ["1"]

    engine.set_rule("patrol")
    # An unsupported bishop can support the checking rook. Capturing that bishop removes check.
    sfen = "8k/7p1/7nR/9/6B2/9/9/9/9 w - 1"
    assert "2c3e" in engine.moves(sfen)
    assert "2c1e" not in engine.moves(sfen)
    # Dropping a pawn to support the rook gives check and can be an illegal pawn-drop mate.
    sfen = "7lk/7nR/9/9/9/9/9/9/9 b P 1"
    assert "P*1c" not in engine.moves(sfen)
    sfen = "7nk/7pR/9/9/9/9/9/9/9 b P 1"
    assert engine.query(f"position sfen {sfen} moves P*1c", "moves") == ["2a1c"]

    # Moving the pawn opens a line of support to the rook, reversing its ability to give check.
    sfen = "8k/9/8R/7p1/6B2/9/9/9/9 w - 1"
    assert "2d2e" not in engine.moves(sfen)
    engine.set_rule("lortap")
    assert "2d2e" in engine.moves(sfen)
    # Blocking a line of support with a pawn drop can also deliver an illegal pawn-drop mate.
    sfen = "7gk/8R/9/6B2/9/9/9/9/9 b P 1"
    assert "P*2c" not in engine.moves(sfen)


def madrasi_tests(engine):
    engine.set_rule("madrasi")
    assert engine.query("position startpos moves 7g7f 3c3d 8h2b+") == ["info string Illegal Input Move: 8h2b+"]
    frozen = "8k/9/4r4/9/9/9/4R4/9/K8 b G 1"
    assert not any(move.startswith("5g") for move in engine.moves(frozen))
    assert engine.query(f"position sfen {frozen} moves 5g4g") == ["info string Illegal Input Move: 5g4g"]
    assert "5g5f" in engine.query(f"position sfen {frozen} moves G*5e 1a1b", "moves")[0].split()
    assert "5g5c" in engine.moves(frozen.replace("4r4", "4+r4"))

    # A drop away from the checking line can paralyze the checker.
    checked = "8k/9/4r4/9/9/9/9/9/4K4 b RG 1"
    moves = engine.moves(checked)
    assert "R*1c" in moves and "G*1c" not in moves


def capture_effect_tests(engine):
    def assert_transition(before, move, after):
        position = f"position sfen {before} moves {move}"
        assert move in engine.moves(before), (before, move)
        assert engine.sfen(position) == after, (before, move, after)
        assert engine.query(position, "key", "moves") == engine.query(f"position sfen {after}", "key", "moves")

    engine.set_rule("pwc")
    # Rebirth preserves the captured piece's owner and promotion.
    assert_transition("8k/9/9/4+p4/4R4/9/9/9/K8 b - 1", "5e5d", "8k/9/9/4R4/4+p4/9/9/9/K8 w - 2")
    # A victim with nifu or no future move at the rebirth square goes to hand.
    assert_transition("8k/9/5p3/4pR3/9/9/9/9/K8 b - 1", "4d5d", "8k/9/5p3/4R4/9/9/9/9/K8 w P 2")
    assert_transition("8k/9/9/9/9/9/4n4/9/K3R4 b - 1", "5i5g", "8k/9/9/9/9/9/4R4/9/K8 w N 2")
    assert_transition(CAPTURE_MATE, "1e1d", "7lk/7l1/9/8R/8p/9/9/9/9 w - 2")
    cycle = "8k/9/9/4R4/4r4/9/9/9/K8 b -"
    assert engine.sfen(f"position sfen {cycle} 1 moves 5d5e 5d5e") == f"{cycle} 3"
    # The defending king captures the gold, which reappears on the king's former square.
    pwc_three_ply = "7pk/8s/6R2/5S3/5L3/9/9/9/9 b G 1"
    mate = engine.mate(pwc_three_ply)
    assert len(mate) == 3, mate
    assert engine.query(f"position sfen {pwc_three_ply} moves {' '.join(mate)}", "mated") == ["1"]
    # Without a pawn on 8i, the bishop exposes its king to the rook (PWC No. 2).
    pinned = "8k/8p/9/9/9/9/9/9/KBr6 b rb4g4s4n4l17p 1"
    assert not {"8i1b", "8i1b+"} & engine.moves(pinned)
    assert engine.query(f"position sfen {pinned} moves 8i1b+") == ["info string Illegal Input Move: 8i1b+"]
    # The final capture still mates and adds a pawn to the attacker's hand (PWC No. 3).
    pwc_nifu_mate = "kp7/p8/2S6/9/9/9/9/9/9 b 2r2b4g3s4n4l16p 1"
    sequence = "7c8b 8a8b 8a9b+"
    assert engine.mate(pwc_nifu_mate) == sequence.split()
    position = f"position sfen {pwc_nifu_mate} moves {sequence}"
    assert engine.sfen(position) == "k8/+Sp7/9/9/9/9/9/9/9 w P2r2b4g3s4n4l16p 4"
    assert engine.query(position, "mated") == ["1"]

    engine.set_rule("rifle")
    corner_capture = "4g3k/4P4/9/9/9/9/9/9/K8 b - 1"
    assert_transition(corner_capture, "5b5a", "8k/4P4/9/9/9/9/9/9/K8 w G 2")
    assert_transition(corner_capture, "5b5a+", "8k/4+P4/9/9/9/9/9/9/K8 w G 2")
    rifle_reply = "7l1/9/9/9/9/8p/6K1k/8l/7N1 w N2r2b4g4s2n2l17p 2"
    assert engine.moves(rifle_reply) == {"2a2i", "2a2i+"}
    assert_transition(rifle_reply, "2a2i", "7l1/9/9/9/9/8p/6K1k/8l/9 b N2r2b4g4s3n2l17p 3")
    assert "5b5a" not in engine.moves("8k/4P4/9/9/9/9/9/9/K8 b - 1")
    assert_transition("8k/9/9/4p4/4K4/9/9/9/9 b - 1", "5e5d", "8k/9/9/9/4K4/9/9/9/9 w P 2")
    assert "5e5d" not in engine.moves("4r3k/9/9/4p4/4K4/9/9/9/9 b - 1")
    assert_transition(CAPTURE_MATE, "1e1d", "7lk/7l1/9/9/8R/9/9/9/9 w P 2")

    engine.set_rule("andernach")
    assert_transition(corner_capture, "5b5a", "4p3k/9/9/9/9/9/9/9/K8 w G 2")
    assert_transition(corner_capture, "5b5a+", "4+p3k/9/9/9/9/9/9/9/K8 w G 2")
    corner_nifu = "4g3k/4P4/9/9/4p4/9/9/9/K8 b - 1"
    assert "5b5a" not in engine.moves(corner_nifu)
    assert_transition(corner_nifu, "5b5a+", "4+p3k/9/9/9/4p4/9/9/9/K8 w G 2")
    assert_transition("8k/9/9/4p4/4K4/9/9/9/9 b - 1", "5e5d", "8k/9/9/4K4/9/9/9/9/9 w P 2")
    nifu = "8k/9/4p4/4g4/4P4/9/9/9/K8 b - 1"
    assert_transition(nifu, "5e5d", "8k/9/4p4/4P4/9/9/9/9/K8 w G 2")
    can_promote = "8k/4g4/4P4/9/4p4/9/9/9/K8 b - 1"
    assert_transition(can_promote, "5c5b", "8k/4P4/9/9/4p4/9/9/9/K8 w G 2")
    assert_transition(can_promote, "5c5b+", "8k/4+p4/9/9/4p4/9/9/9/K8 w G 2")
    assert_transition("8k/9/9/4p4/4P4/9/9/9/K8 b - 1", "5e5d", "8k/9/9/4p4/9/9/9/9/K8 w P 2")
    # The flipped rook would give check to the capturing side's king.
    assert "5e5d" not in engine.moves("8k/9/9/4p4/4R4/9/9/9/4K4 b - 1")
    # The defending pawn keeps its owner when taking the checking knight (Andernach No. 3).
    andernach_reply = "p1p6/kP7/np+P6/1N7/9/9/9/9/9 w 2r2b4g4s2n4l13p 4"
    assert engine.moves(andernach_reply) == {"8c8d"}
    assert_transition(andernach_reply, "8c8d", "p1p6/kP7/n1+P6/1p7/9/9/9/9/9 b 2r2b4g4s3n4l13p 5")
    # A defending bishop that takes the checking gold flips and guards the final drop.
    andernach_three_ply = "7pk/5N3/6G2/9/4B3b/9/9/9/9 b G 1"
    mate = engine.mate(andernach_three_ply)
    assert len(mate) == 3, mate
    assert engine.query(f"position sfen {andernach_three_ply} moves {' '.join(mate)}", "mated") == ["1"]


def antouzai_false_pin(sfen, move):
    # Haitaka 87a106b rejects these pinned captures before applying the move.
    # Each capture takes the piece that supplies the slider movement.
    patterns = {
        "7b8d": {"7a": "k", "7b": "g", "6b": "n", "8d": "R", "7d": "G"},
        "3d3e": {"6a": "k", "3d": "g", "3e": "B", "2e": "P"},
    }
    if move not in patterns:
        return False
    pieces = {}
    for rank, row in zip("abcdefghi", sfen.split()[0].split("/")):
        file = 9
        for token in re.findall(r"\+?[A-Za-z]|[1-9]", row):
            if token.isdigit():
                file -= int(token)
            else:
                pieces[f"{file}{rank}"] = token
                file -= 1
    return all(pieces.get(square) == piece for square, piece in patterns[move].items())


def check_oracle(engine, rule, binary, count):
    engine.set_rule(rule)
    positions = defaultdict(dict)
    winning_pawn_drops = defaultdict(set)
    transitions = subprocess.check_output([str(binary), str(count)], text=True)
    for row in transitions.splitlines():
        sfen, move, child, status = row.split("\t")
        moves = positions[sfen]
        if move != "=":
            moves[move] = child
        if move.startswith("P*") and status == "Won":
            winning_pawn_drops[sfen].add(move)

    false_pins = []
    pawn_drop_mates = 0
    for sfen, expected in positions.items():
        legal = engine.moves(sfen)
        extra = legal - expected.keys()
        missing = expected.keys() - legal
        # Haitaka 87a106b allows pawn-drop mates when another piece gives check.
        excluded = {
            move for move in missing & winning_pawn_drops.get(sfen, set())
            if engine.query(f"position sfen {expected[move]}", "mated") == ["1"]
        }
        pawn_drop_mates += len(excluded)
        missing -= excluded
        assert not missing and all(rule == "antouzai" and antouzai_false_pin(sfen, m) for m in extra), (
            rule, sfen, f"extra {sorted(legal - expected.keys())}",
            f"missing {sorted(missing)}",
        )
        for move in extra:
            false_pins.append(engine.sfen(f"position sfen {sfen} moves {move}"))
        for move in expected.keys() - excluded:
            actual = engine.sfen(f"position sfen {sfen} moves {move}")
            assert actual == expected[move], (rule, sfen, move, actual, expected[move])
    if false_pins:
        # Parsing the resulting positions also checks the previous mover's king in Haitaka.
        with NamedTemporaryFile(mode="w") as positions_file:
            positions_file.write("\n".join(false_pins) + "\n")
            positions_file.flush()
            replay = subprocess.check_output([str(binary), "0", positions_file.name], text=True)
        parsed = {row.split("\t", 1)[0] for row in replay.splitlines() if "\t=\t" in row}
        assert parsed == set(false_pins)
    notes = f", {len(false_pins)} false-pin captures verified separately" if false_pins else ""
    if pawn_drop_mates:
        notes += f", {pawn_drop_mates} illegal pawn-drop mates verified separately"
    matched = sum(map(len, positions.values())) - pawn_drop_mates
    print(f"{rule}: {len(positions)} positions, {matched} transitions{notes}", flush=True)


def chushogi_tests(engine):
    engine.send("usi")
    _, options = engine.read_until(lambda line: line == "usiok")
    assert "option name USI_Variant type combo default chushogi var chushogi" in options
    engine.send("setoption name USI_Variant value chushogi", "isready")
    engine.read_until(lambda line: line == "readyok")
    assert engine.sfen("position startpos") == CHU_START
    assert len(engine.moves(CHU_START)) == 36
    assert engine.sfen("position startpos moves 12i12h") == (
        "lfcsgekgscfl/a1b1txot1b1a/mvrhdqndhrvm/pppppppppppp/3i4i3/12/12/"
        "P2I4I3/1PPPPPPPPPPP/MVRHDNQDHRVM/A1B1TOXT1B1A/LFCSGKEGSCFL w - 2"
    )
    for invalid in (CHU_START.replace("12/12", "13/12"), CHU_START.replace(" - ", " P ")):
        assert engine.query(f"position sfen {invalid}")[0].startswith("info string invalid chushogi position")

    # Empty lion routes are equivalent to direct jumps, but the given route still has to be legal.
    lion = "12/12/12/12/12/6+O5/12/12/12/12/12/12 b - 1"
    assert engine.sfen(f"position sfen {lion} moves 6f5e6d") == engine.sfen(f"position sfen {lion} moves 6f6d")
    assert engine.sfen(f"position sfen {lion} moves 6f6g6f") == lion.replace("b - 1", "w - 2")
    for token in ("6f6f", "6f12l6d", "6f5e6d+", "P*10f"):
        assert engine.query(f"position sfen {lion} moves {token}")[0].startswith(
            "info string invalid chushogi position"
        )

    # An igui by a falcon captures the lion on the intermediate square, which stays empty.
    falcon = "11k/12/12/12/5n6/5+H6/12/12/12/12/12/K11 b - 1"
    capture = "11k/12/12/12/12/5+H6/12/12/12/12/12/K11 w 7e 2"
    assert engine.sfen(f"position sfen {falcon} moves 7f7e7f") == capture
    assert engine.sfen(f"position sfen {capture}") == capture
    senjishi = "11k/12/5r6/12/12/5N6/12/12/12/12/12/K11 w 7e 2"
    assert "7c7f" not in engine.moves(senjishi)
    assert "7c7f" in engine.moves(senjishi.replace("w 7e", "w -"))

    # Lishogi records can contain a two-royal capture, but it is not a tsume solution.
    royals = "12/5+ek5/5N6/12/12/12/12/12/12/12/12/K11 b - 1"
    assert engine.query(f"position sfen {royals} moves 7c6b", "mated") == ["0"]
    assert engine.query(f"position sfen {royals} moves 7c6b7b", "mated") == ["0"]
    engine.send(f"position sfen {royals}", "go mate 5000 searchmoves 7c6b7b")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate nomate"
    both_mated = "9p+ek/9pN+O/12/12/12/12/12/12/12/12/12/12 w - 2"
    assert engine.query(f"position sfen {both_mated}", "mated") == ["1"]

    mate_in_one = "10lk/10i1/11G/9B2/12/12/12/12/12/12/12/12 b - 1"
    assert engine.mate(mate_in_one) == ["1c1b"]
    mated = f"position sfen {mate_in_one} moves 1c1b"
    assert engine.query(mated, "mated") == ["1"]
    assert engine.sfen(mated) == "10lk/10iG/12/9B2/12/12/12/12/12/12/12/12 w - 2"
    assert engine.query(f"{mated} 2b2c 1b1a", "mated") == ["0"]
    engine.send(f"{mated} 2b2c", "go mate 5000 searchmoves 1b1a")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate nomate"

    # Capturing one royal can still mate the remaining one.
    prince_capture = mate_in_one.replace("10i1/", "10i+e/")
    engine.send(f"position sfen {prince_capture}", "go mate 5000 searchmoves 1c1b")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate 1c1b"
    assert engine.query(f"position sfen {prince_capture} moves 1c1b", "mated") == ["1"]

    # A distant prince can be created even though the king cannot escape on its own.
    prince_escape = mate_in_one.replace("9B2/12/12/12/12/", "9B2/12/12/12/e11/")
    checked = f"position sfen {prince_escape} moves 1c1b"
    assert engine.query(checked, "mated") == ["0"]
    assert "/+e11/" in engine.sfen(f"{checked} 12h12i+")
    engine.send(f"position sfen {prince_escape}", "go mate 5000 depth 1 searchmoves 1c1b")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate timeout"
    mate_in_three = "7P3k/12/12/7B2G1/9R2/11i/12/12/12/12/12/12 b - 1"
    engine.send(f"position sfen {mate_in_three}", "go mate 5000 depth 1")
    assert engine.read_until(lambda line: line.startswith("checkmate"))[0] == "checkmate timeout"
    line = engine.mate(mate_in_three)
    assert len(line) == 3
    assert engine.query(f"position sfen {mate_in_three} moves {' '.join(line)}", "mated") == ["1"]
    engine.send(f"position sfen {mate_in_one}", "go depth 1")
    assert engine.read_until(lambda line: line.startswith("bestmove"))[0] == "bestmove 1c1b"
    assert engine.mate(CHU_START) == ["nomate"]
    engine.send(f"position sfen {mate_in_one}", "go infinite", "stop")
    assert engine.read_until(lambda line: line.startswith("bestmove"))[0] in ("bestmove resign", "bestmove 1c1b")
    print("Chushogi USI cases passed", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    parser.add_argument("--oracle-dir", type=Path, help="directory of rule_oracle binaries named after each rule")
    parser.add_argument("--positions", type=int, default=256)
    parser.add_argument("--chushogi", action="store_true", help="test the dedicated chushogi build")
    args = parser.parse_args()
    with Engine(args.engine) as engine:
        if args.chushogi:
            chushogi_tests(engine)
            return
        protocol_tests(engine)
        if args.oracle_dir:
            for rule in MOVEMENT_RULES:
                check_oracle(engine, rule, (args.oracle_dir / rule).resolve(), args.positions)


if __name__ == "__main__":
    main()
