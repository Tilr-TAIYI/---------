#!/usr/bin/env python3
"""Normalize observable per-round replay facts without inventing hidden path details."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any, TextIO


def players_by_id(state: dict[str, Any]) -> dict[int, dict[str, Any]]:
    return {int(player["id"]): player for player in state.get("players", [])}


def normalize_round(record: dict[str, Any]) -> dict[str, Any]:
    start = record.get("start", {})
    end = record.get("end", {})
    start_players = players_by_id(start)
    end_players = players_by_id(end)
    sides = []
    for side in sorted(start_players.keys() | end_players.keys()):
        before = start_players.get(side, {})
        after = end_players.get(side, {})
        before_units = before.get("units", [])
        after_units = after.get("units", [])
        units = []
        for index in range(max(len(before_units), len(after_units), 2)):
            old = before_units[index] if index < len(before_units) else {}
            new = after_units[index] if index < len(after_units) else {}
            start_pos = old.get("position")
            end_pos = new.get("position")
            displacement = None
            if isinstance(start_pos, list) and isinstance(end_pos, list):
                displacement = [end_pos[0] - start_pos[0], end_pos[1] - start_pos[1]]
            units.append({
                "unit": index,
                "start_position": start_pos,
                "end_position": end_pos,
                "attempted_actions": new.get("actions", []),
                "observed_net_displacement": displacement,
                "pickup": int(new.get("pickup", 0) or 0),
                "start_gold": int(old.get("gold", 0) or 0),
                "end_gold": int(new.get("gold", 0) or 0),
            })
        tramples = [event for event in end.get("trample_events", []) or []
                    if event.get("unit_owner") == side]
        sides.append({
            "side": side,
            "decision_ns": after.get("cost"),
            "unit_order": after.get("order"),
            "start_gold": int(before.get("gold", 0) or 0),
            "end_gold": int(after.get("gold", 0) or 0),
            "vision_spent": int(after.get("vision_spent", 0) or 0),
            "units": units,
            "trample_events": tramples,
        })
    return {
        "round": int(record["round"]),
        "dispatch_order": end.get("dispatch_order"),
        "bomb_loss_unattributed": int(end.get("burned", 0) or 0),
        "visible_npcs_start": start.get("npcs", []),
        "sides": sides,
    }


def extract(input_path: Path, output: TextIO) -> int:
    count = 0
    with input_path.open("r", encoding="utf-8") as handle:
        next(handle, None)
        next(handle, None)
        for line in handle:
            if not line.strip():
                continue
            output.write(json.dumps(normalize_round(json.loads(line)), ensure_ascii=False) + "\n")
            count += 1
    return count


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("input", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with args.output.open("w", encoding="utf-8", newline="\n") as output:
            count = extract(args.input, output)
    else:
        count = extract(args.input, sys.stdout)
    print(f"normalized {count} rounds", file=sys.stderr)


if __name__ == "__main__":
    main()
