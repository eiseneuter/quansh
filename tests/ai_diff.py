#!/usr/bin/env python3
"""Vergleichstest KI: Python-Original gegen C++-Port.

Spielt mit dem unveraenderten quansh_game.py viele (teils zufaellige) Partien, fragt vor jedem
Zug die Original-KI und schreibt Stellung + Antwort in eine Datei. tests/aitest (C++) rechnet
dieselben Stellungen nach und meldet jede Abweichung in Zug, Score, Malus oder Edge-Zustand.

Aufruf:  python3 tests/ai_diff.py <pfad/zu/linux> <ausgabe.txt> [spiele] [seed]
Zufall in der KI (randint/random/shuffle) wird fuer die Abfrage auf feste Werte gesetzt, damit
beide Seiten dieselbe Stellung deterministisch bewerten (C++: Rng::fixed).
"""
import os
import random
import sys

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

src_dir = os.path.abspath(sys.argv[1])
out_path = os.path.abspath(sys.argv[2])
n_games = int(sys.argv[3]) if len(sys.argv) > 3 else 40
seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1

os.chdir(src_dir)
sys.path.insert(0, src_dir)
import quansh_game as qg  # noqa: E402

R = random.Random(seed)
g = qg.QuanshGame()
try:
    import pygame
    pygame.mixer.music.stop()
except Exception:
    pass

BEH = ["Offensiv", "Defensiv"]
TAC = ["Chaos", "Front", "LOS", "Edge", "Harass"]
out = open(out_path, "w")
count = 0


def node_list():
    return list(g.nodes.values())


def index_of():
    return {n: i for i, n in enumerate(g.nodes.values())}


def enc(v):
    return -2 if v is None else v


def ai_state(idx):
    b = [idx[g.ai_edge_builder_node[i]] if i in g.ai_edge_builder_node else -1 for i in range(4)]
    d = [g.ai_edge_direction.get(i) for i in range(4)]
    return (
        [1 if g.ai_edge_failed.get(i) else 0 for i in range(4)]
        + b
        + [1 if x else 0 for x in d]
        + [x[0] if x else 0 for x in d]
        + [x[1] if x else 0 for x in d]
    )


def query(placement):
    """Stellung + Antwort der Original-KI schreiben, Antwort zurueckgeben."""
    global count
    idx = index_of()
    nodes = node_list()
    p = g.turn
    head = [1 if placement else 0, p, 1 if g.two_player_start else 0, len(g.active_players)] + list(g.active_players)
    head += list(g.rings_removed) + list(g.rings_to_place)
    head += [BEH.index(g.ai_behavior[i]) for i in range(4)]
    head += [TAC.index(g.ai_placement_tactic[i]) for i in range(4)]
    head += [g.ai_edge_target.get(i, 1) for i in range(4)]
    head += ai_state(idx)
    out.write("S " + " ".join(map(str, head)) + "\n")
    out.write("B " + " ".join("%d %d" % (enc(n.ring), enc(n.disk)) for n in nodes) + "\n")

    before = [(n.ring, n.disk) for n in nodes]
    g.state = "PLACEMENT" if placement else "MOVEMENT"
    g.ai_debug_info[p] = {"score": 0, "malus": 0, "total": 0}
    saved = (random.randint, random.random, random.shuffle)
    random.randint = lambda a, b: a
    random.random = lambda: 0.0
    random.shuffle = lambda x: None
    try:
        ring, target = g.get_ai_move()
    finally:
        random.randint, random.random, random.shuffle = saved
    assert before == [(n.ring, n.disk) for n in nodes], "Original-KI hat das Brett veraendert"
    info = g.ai_debug_info[p]
    removal = g.get_ai_ring_removal()
    exp = [idx[ring] if ring is not None else -1, idx[target] if target is not None else -1]
    exp += [repr(float(info["score"])), repr(float(info["malus"])), repr(float(info["total"]))]
    exp += ai_state(idx)
    exp += [idx[removal] if removal is not None else -1]
    out.write("E " + " ".join(map(str, exp)) + "\n")
    count += 1
    return ring, target


def apply_move(p, start, end):
    start.disk = p
    dq = 1 if end.q > start.q else -1 if end.q < start.q else 0
    dr = 1 if end.r > start.r else -1 if end.r < start.r else 0
    cq, cr = start.q + dq, start.r + dr
    while (cq, cr) != (end.q, end.r):
        n = g.nodes.get((cq, cr))
        if n and n.disk is not None:
            if n.disk == p:
                others = [o for o in g.active_players if o != p]
                n.disk = others[0] if (g.two_player_start and others) else -1
            else:
                n.disk = p
        cq += dq
        cr += dr
    end.ring = p
    start.ring = None


def resolve_lines():
    while True:
        lines = g.check_lines(5)
        if not lines:
            return
        line = lines[0]
        who = line[0].disk
        for n in line:
            n.disk = None
        rings = [n for n in g.nodes.values() if n.ring == who]
        if rings:
            R.choice(rings).ring = None
            g.rings_removed[who] += 1
            if g.rings_removed[who] >= 3:
                g.remove_player(who)
                if len(g.active_players) <= 1:
                    return


# Geometrie zum Abgleich
out.write("G " + " ".join("%d %d %d %d" % (n.q, n.r, n.pos[0], n.pos[1]) for n in node_list()) + "\n")

for game in range(n_games):
    k = R.choice([2, 3, 3, 4, 4])
    act = sorted(R.sample(range(4), k))
    g.player_modes = ["AI" if i in act else "Non" for i in range(4)]
    g.reset()
    for i in range(4):
        g.ai_behavior[i] = R.choice(BEH)
        g.ai_placement_tactic[i] = R.choice(TAC)
        g.ai_edge_target[i] = R.choice([1, 2])
    if R.random() < 0.3:
        for i in act:
            g.rings_removed[i] = R.choice([0, 0, 1, 2])
    follow = R.choice([0.3, 0.7, 1.0])  # wie oft dem KI-Vorschlag gefolgt wird

    for _ in range(4):
        for p in list(g.active_players):
            g.turn = p
            _, target = query(True)
            if target is None or R.random() > follow:
                empties = [n for n in g.nodes.values() if n.ring is None and n.disk is None]
                target = R.choice(empties)
            target.ring = p
            g.rings_to_place[p] -= 1

    for _ in range(R.randint(20, 70)):
        if len(g.active_players) <= 1:
            break
        if g.turn not in g.active_players:
            g.turn = g.active_players[0]
        p = g.turn
        ring, target = query(False)
        if target is None or R.random() > follow:
            cands = []
            for rn in [n for n in g.nodes.values() if n.ring == p]:
                for mv in g.get_valid_moves(rn):
                    cands.append((rn, mv))
            if not cands:
                ring, target = None, None
            else:
                ring, target = R.choice(cands)
        if target is not None:
            apply_move(p, ring, target)
        if R.random() < 0.15:  # Stoerung: fremde/weisse Steine streuen
            for _ in range(R.randint(1, 4)):
                empties = [n for n in g.nodes.values() if n.ring is None and n.disk is None]
                if empties:
                    R.choice(empties).disk = R.choice(list(g.active_players) + [-1])
        resolve_lines()
        if len(g.active_players) <= 1:
            break
        if g.turn in g.active_players:
            i = g.active_players.index(g.turn)
            g.turn = g.active_players[(i + 1) % len(g.active_players)]

out.close()
print("%d Stellungen aus %d Partien -> %s" % (count, n_games, out_path))
