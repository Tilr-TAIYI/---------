#!/usr/bin/env python3
"""Feed archived UI-visible inputs to a compiled strategy through the official ABI."""

from __future__ import annotations

import argparse
import ctypes
import json
from pathlib import Path


GRID_SIZE = 17
MAX_NPCS = 7
REGION_COUNT = 5


class Position(ctypes.Structure):
    _fields_ = [("row", ctypes.c_int), ("col", ctypes.c_int)]


class NpcInfo(ctypes.Structure):
    _fields_ = [("id", ctypes.c_int), ("pos", Position)]


class RegionStat(ctypes.Structure):
    _fields_ = [(name, ctypes.c_int) for name in (
        "id", "enter", "leave", "gold_generated", "gold_collected",
        "gold_remaining", "occupants",
    )]


class Snapshot(ctypes.Structure):
    _fields_ = [
        ("window_begin", ctypes.c_int),
        ("window_end", ctypes.c_int),
        ("regions", RegionStat * REGION_COUNT),
    ]


GridRow = ctypes.c_int * GRID_SIZE


class GameInput(ctypes.Structure):
    _fields_ = [
        ("round", ctypes.c_int),
        ("grid", GridRow * GRID_SIZE),
        ("my_units", Position * 2),
        ("my_units_gold", ctypes.c_int * 2),
        ("gold_opp", ctypes.c_int),
        ("visible_enemies", Position * 2),
        ("num_visible_npcs", ctypes.c_int),
        ("visible_npcs", NpcInfo * MAX_NPCS),
        ("snapshot_valid", ctypes.c_int),
        ("snapshot", Snapshot),
    ]


class GameOutput(ctypes.Structure):
    _fields_ = [
        ("actions", ctypes.c_int * 6),
        ("k", ctypes.c_int),
        ("order", ctypes.c_int),
        ("vp", ctypes.c_int),
    ]


def records(path: Path) -> list[dict]:
    return [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()[2:] if line]


def select_self_side(players: list[dict], self_user_id: int) -> int:
    sides = [int(player["side"]) for player in players
             if player.get("user_id") == self_user_id]
    if len(sides) != 1:
        raise ValueError(
            f"expected exactly one side for account {self_user_id}, found {len(sides)}"
        )
    return sides[0]


def make_input(record: dict, side: int) -> GameInput:
    start = record["start"]
    own = next(player for player in start["players"] if player["id"] == side)
    other = next(player for player in start["players"] if player["id"] != side)
    value = GameInput()
    value.round = record["round"]
    for row in range(GRID_SIZE):
        for col in range(GRID_SIZE):
            value.grid[row][col] = start["grid"][row][col]
    for index, unit in enumerate(own.get("units", [])[:2]):
        position = unit.get("position")
        if position is None:
            raise ValueError(f"round {record['round']}: own unit {index} is hidden")
        value.my_units[index] = Position(*position)
        value.my_units_gold[index] = int(unit.get("gold", 0) or 0)
    value.gold_opp = int(other.get("gold", 0) or 0)
    enemies = [unit["position"] for unit in other.get("units", []) if unit.get("position") is not None]
    for index in range(2):
        value.visible_enemies[index] = Position(*enemies[index]) if index < len(enemies) else Position(-1, -1)
    npcs = [npc for npc in start.get("npcs", []) if npc.get("position") is not None][:MAX_NPCS]
    value.num_visible_npcs = len(npcs)
    for index in range(MAX_NPCS):
        value.visible_npcs[index] = (
            NpcInfo(int(npcs[index].get("id", 0)), Position(*npcs[index]["position"]))
            if index < len(npcs) else NpcInfo(0, Position(-1, -1))
        )
    snapshot = record.get("snapshot")
    value.snapshot_valid = int(isinstance(snapshot, dict))
    value.snapshot.window_begin = -1
    value.snapshot.window_end = -1
    if isinstance(snapshot, dict):
        window = snapshot.get("window", [-1, -1])
        value.snapshot.window_begin = int(window[0])
        value.snapshot.window_end = int(window[1])
        for index, region in enumerate(snapshot.get("regions", [])[:REGION_COUNT]):
            value.snapshot.regions[index] = RegionStat(*(
                int(region.get(name, 0) or 0) for name in (
                    "id", "enter", "leave", "gold_generated", "gold_collected",
                    "gold_remaining", "occupants",
                )
            ))
    return value


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("library", type=Path)
    parser.add_argument("games", nargs="+", type=Path)
    parser.add_argument("--self-user-id", type=int, default=319)
    args = parser.parse_args()
    library = ctypes.CDLL(str(args.library.resolve()))
    move = library.moveDecision
    move.argtypes = [ctypes.POINTER(GameInput)]
    move.restype = GameOutput
    assert ctypes.sizeof(GameInput) == 1444
    assert ctypes.sizeof(GameOutput) == 36

    index_path = args.games[0].resolve().parents[1] / "index.json"
    index = json.loads(index_path.read_text(encoding="utf-8"))
    metadata = {entry["game_id"]: entry for entry in index["games"]}
    calls = 0
    vp = 0
    snapshot_calls = 0
    for path in args.games:
        game_id = int(path.stem.split("_")[1])
        players = metadata[game_id]["players"]
        side = select_self_side(players, args.self_user_id)
        game_snapshot_calls = 0
        for record in records(path):
            game_input = make_input(record, side)
            output = move(ctypes.byref(game_input))
            assert all(0 <= action <= 4 for action in output.actions)
            assert 0 <= output.k <= 6
            assert output.order in (0, 1)
            assert output.vp in (0, 1, 2)
            calls += 1
            vp += output.vp > 0
            game_snapshot_calls += game_input.snapshot_valid
        if game_snapshot_calls == 0:
            raise AssertionError(f"{path}: replay did not exercise a snapshot input")
        snapshot_calls += game_snapshot_calls
        print(f"{path}: OK side={side} snapshots={game_snapshot_calls}")
    print(f"calls={calls} snapshot_calls={snapshot_calls} vision_purchases={vp}")


if __name__ == "__main__":
    main()
