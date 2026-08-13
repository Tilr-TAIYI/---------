#!/usr/bin/env python3
"""Extract reproducible aggregate behavior metrics from archived NDJSON logs."""

from __future__ import annotations

import json
import math
import statistics
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[1]
GAMES = ROOT / "opponent_games"
SELF_USER_ID = 319


def load_game(path: Path) -> tuple[dict[str, Any], list[Any], list[dict[str, Any]]]:
    records = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines() if line]
    return records[0], records[1], [item for item in records[2:] if "round" in item]


def center_round(rounds: list[dict[str, Any]], side: int, unit_index: int) -> int | None:
    for record in rounds:
        players = record.get("start", {}).get("players", [])
        player = next((value for value in players if value.get("id") == side), None)
        units = player.get("units", []) if player else []
        if unit_index < len(units):
            pos = units[unit_index].get("position")
            if isinstance(pos, list) and len(pos) == 2 and 4 <= pos[0] <= 12 and 4 <= pos[1] <= 12:
                return int(record["round"])
    return None


def partition_games(games: list[dict[str, Any]], self_user_id: int
                    ) -> tuple[list[dict[str, Any]], list[dict[str, Any]]]:
    external = []
    self_play = []
    for game in games:
        self_count = sum(player.get("user_id") == self_user_id for player in game["players"])
        (self_play if self_count == 2 else external).append(game)
    return external, self_play


def action_policy_is_visible(rounds: list[dict[str, Any]], side: int) -> bool:
    if not rounds:
        return False
    for record in rounds:
        start_player = next((player for player in record.get("start", {}).get("players", [])
                             if player.get("id") == side), None)
        end_player = next((player for player in record.get("end", {}).get("players", [])
                           if player.get("id") == side), None)
        if not start_player or not end_player:
            return False
        start_units = start_player.get("units", [])[:2]
        end_units = end_player.get("units", [])[:2]
        if len(start_units) != 2 or len(end_units) != 2:
            return False
        if any(not isinstance(unit.get("position"), list) for unit in (*start_units, *end_units)):
            return False
    return True


def _round_burn_attribution(record: dict[str, Any]) -> tuple[dict[int, int], int]:
    end = record.get("end", {})
    burned = int(end.get("burned", 0) or 0)
    if burned <= 0:
        return {}, 0

    start_players = record.get("start", {}).get("players", [])
    end_players = end.get("players", [])
    if len(start_players) != 2 or len(end_players) != 2:
        return {}, burned

    penalties = Counter()
    for event in end.get("trample_events", []) or []:
        owner = event.get("unit_owner")
        if isinstance(owner, int):
            penalties[owner] += int(event.get("penalty", 0) or 0)

    residuals: dict[int, int] = {}
    for start_player in start_players:
        side = start_player.get("id")
        end_player = next((player for player in end_players if player.get("id") == side), None)
        units = end_player.get("units", []) if end_player else []
        if (not isinstance(side, int) or not isinstance(start_player.get("gold"), int)
                or not isinstance(end_player.get("gold") if end_player else None, int)
                or len(units) != 2
                or any(not isinstance(unit.get("pickup"), int) for unit in units)):
            return {}, burned
        pickup = sum(unit["pickup"] for unit in units)
        residual = start_player["gold"] + pickup - penalties[side] - end_player["gold"]
        if residual < 0:
            return {}, burned
        residuals[side] = residual

    possible_owners = [(side, loss) for side, loss in residuals.items() if loss]
    if sum(residuals.values()) != burned or len(possible_owners) != 1:
        return {}, burned
    side, loss = possible_owners[0]
    return {side: loss}, 0


def summarize_game_events(rounds: list[dict[str, Any]]) -> dict[str, int]:
    attributed = Counter()
    unattributed = 0
    for record in rounds:
        round_attributed, round_unattributed = _round_burn_attribution(record)
        attributed.update(round_attributed)
        unattributed += round_unattributed
    return {
        "bomb_loss_attributed_total": sum(attributed.values()),
        "global_burned_unattributed": unattributed,
    }


def summarize_player(rounds: list[dict[str, Any]], side: int,
                     action_policy_visible: bool = True) -> dict[str, Any]:
    steps = [0, 0]
    pickups = [0, 0]
    stays = 0
    visible_rounds = 0
    order = Counter()
    paths = Counter()
    costs = []
    vision = 0
    final_gold = 0
    npc_contacts = 0
    overlap_loss = 0
    pickup_rounds = 0
    early_steps = [0, 0]
    late_steps = [0, 0]
    late_pickups = [0, 0]
    external_first = 0
    external_compared = 0
    early_action_counts = [0, 0, 0, 0, 0]
    bomb_loss_attributed = 0
    for record in rounds:
        start = record.get("start", {})
        player = next((p for p in start.get("players", []) if p.get("id") == side), None)
        end = record.get("end", {})
        end_player = next((p for p in end.get("players", []) if p.get("id") == side), None)
        if not player:
            continue
        observed = end_player or player
        if isinstance(observed.get("cost"), int):
            costs.append(observed["cost"])
        vision = max(vision, int(observed.get("vision_spent", 0) or 0))
        final_gold = int(observed.get("gold", 0) or 0)
        if "order" in observed:
            order[int(observed.get("order", 0) or 0)] += 1
        all_costs = [value for value in end.get("players", []) if isinstance(value.get("cost"), int)]
        if len(all_costs) == 2 and all_costs[0]["cost"] != all_costs[1]["cost"]:
            external_compared += 1
            external_first += observed["cost"] < next(
                value["cost"] for value in all_costs if value.get("id") != side
            )
        policy_units = end_player.get("units", []) if action_policy_visible and end_player else []
        for unit_index, unit in enumerate(policy_units[:2]):
            actions = unit.get("actions") or []
            steps[unit_index] += len(actions)
            pickups[unit_index] += int(unit.get("pickup", 0) or 0)
            pickup_rounds += int((unit.get("pickup", 0) or 0) > 0)
            if record.get("round", 0) < 25:
                early_steps[unit_index] += len(actions)
            if record.get("round", 0) < 12:
                for action in actions:
                    if 0 <= action <= 4:
                        early_action_counts[action] += 1
            if record.get("round", 0) >= 450:
                late_steps[unit_index] += len(actions)
                late_pickups[unit_index] += int(unit.get("pickup", 0) or 0)
            stays += sum(action == 4 for action in actions)
            if actions and record.get("round", 0) < 12:
                paths[(unit_index, "".join(map(str, actions)))] += 1
        for unit in player.get("units", [])[:2]:
            visible_rounds += int(unit.get("position") is not None)
        for event in record.get("end", {}).get("trample_events", []) or []:
            if event.get("unit_owner") == side:
                npc_contacts += 1
                penalty = int(event.get("penalty", 0) or 0)
                overlap_loss += penalty
        round_attributed, _ = _round_burn_attribution(record)
        bomb_loss_attributed += round_attributed.get(side, 0)

    p90 = None
    if costs:
        p90 = sorted(costs)[math.ceil(0.9 * len(costs)) - 1]
    summary = {
        "observed_unit_rounds": visible_rounds,
        "order_counts": dict(order),
        "external_first_share": external_first / external_compared if external_compared else None,
        "vision_spent": vision,
        "final_gross_gold_observed": final_gold,
        "npc_contact_events": npc_contacts,
        "npc_penalty": overlap_loss,
        "bomb_loss_attributed": bomb_loss_attributed,
        "p90_ns": p90,
        "median_ns": int(statistics.median(costs)) if costs else None,
        "center_rounds": [center_round(rounds, side, index) for index in (0, 1)],
    }
    if action_policy_visible:
        summary.update({
            "attempted_steps": steps,
            "attempted_step_share_unit0": steps[0] / max(1, sum(steps)),
            "pickups": pickups,
            "stay_attempts": stays,
            "pickup_rounds": pickup_rounds,
            "early_attempted_steps": early_steps,
            "early_action_counts": early_action_counts,
            "late_attempted_steps": late_steps,
            "late_pickups": late_pickups,
            "opening_attempts": [{"unit": key[0], "actions": key[1], "count": count}
                                 for key, count in paths.most_common(5)],
        })
    return summary


def main() -> None:
    index = json.loads((GAMES / "index.json").read_text(encoding="utf-8"))
    by_id = {entry["game_id"]: entry for entry in index["games"]}
    output: dict[str, Any] = {"schema_version": 2, "games": [], "map_summary": {}}
    map_games: dict[int, list[dict[str, Any]]] = defaultdict(list)
    for path in sorted(GAMES.glob("map_*/game_*.ndjson")):
        game_id = int(path.stem.split("_")[1])
        metadata = by_id[game_id]
        _, _, rounds = load_game(path)
        players = []
        for player in metadata["players"]:
            players.append({
                **player,
                **summarize_player(
                    rounds, player["side"],
                    action_policy_visible=action_policy_is_visible(rounds, player["side"]),
                ),
            })
        item = {
            "game_id": game_id,
            "map_id": metadata["map_id"],
            "players": players,
            **summarize_game_events(rounds),
        }
        output["games"].append(item)
        map_games[metadata["map_id"]].append(item)

    for map_id, games in sorted(map_games.items()):
        external_games, self_play_games = partition_games(games, SELF_USER_ID)
        opponent_players = [player for game in external_games for player in game["players"]
                            if player.get("user_id") != SELF_USER_ID]
        center = [value for player in opponent_players for value in player["center_rounds"]
                  if value is not None]
        output["map_summary"][f"map_{map_id}"] = {
            "games": len(games),
            "external_games": len(external_games),
            "self_play_games": len(self_play_games),
            "opponent_samples": len(opponent_players),
            "opponent_win_rate": sum(p["is_win"] for p in opponent_players) / max(1, len(opponent_players)),
            "median_center_arrival_observed": statistics.median(center) if center else None,
            "vision_purchase_rate": sum(p["vision_spent"] > 0 for p in opponent_players) / max(1, len(opponent_players)),
            "median_p90_ns": statistics.median(p["p90_ns"] for p in opponent_players if p["p90_ns"]),
            "mean_external_first_share": statistics.mean(
                p["external_first_share"] for p in opponent_players
                if p["external_first_share"] is not None
            ),
            "npc_contact_games": sum(p["npc_contact_events"] > 0 for p in opponent_players),
            "mean_npc_penalty": statistics.mean(p["npc_penalty"] for p in opponent_players),
            "mean_global_burned_unattributed": statistics.mean(
                game["global_burned_unattributed"] for game in external_games
            ),
        }

    external_games, self_play_games = partition_games(output["games"], SELF_USER_ID)
    self_players = [next(player for player in game["players"]
                         if player.get("user_id") == SELF_USER_ID)
                    for game in external_games]
    output["dataset_summary"] = {
        "external_games": len(external_games),
        "self_play_games": len(self_play_games),
        "self_external_wins": sum(player["is_win"] for player in self_players),
        "self_external_losses": sum(not player["is_win"] for player in self_players),
        "self_play_game_ids": [game["game_id"] for game in self_play_games],
    }

    profiles: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for game in output["games"]:
        for player in game["players"]:
            if player.get("user_id") != SELF_USER_ID:
                profiles[player.get("user") or player.get("model") or "unknown"].append(
                    {**player, "map_id": game["map_id"]}
                )
    output["opponent_profiles"] = []
    for name, players in sorted(profiles.items(), key=lambda item: (-len(item[1]), item[0])):
        centers = [value for player in players for value in player["center_rounds"] if value is not None]
        output["opponent_profiles"].append({
            "name": name,
            "games": len(players),
            "maps": dict(Counter(str(player["map_id"]) for player in players)),
            "models": sorted({player.get("model") for player in players}),
            "win_rate": sum(player["is_win"] for player in players) / len(players),
            "mean_score": statistics.mean(player.get("score", 0) or 0 for player in players),
            "median_center_arrival_observed": statistics.median(centers) if centers else None,
            "vision_purchase_rate": sum(player["vision_spent"] > 0 for player in players) / len(players),
            "median_p90_ns": statistics.median(player["p90_ns"] for player in players if player["p90_ns"]),
        })

    (GAMES / "analysis.json").write_text(
        json.dumps(output, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )

    public_index_path = GAMES / "public" / "index.json"
    if public_index_path.exists():
        public_index = json.loads(public_index_path.read_text(encoding="utf-8"))
        public_output: dict[str, Any] = {"schema_version": 2, "source": public_index["source"], "games": []}
        for entry in public_index["games"]:
            path = ROOT / entry["file"]
            _, _, rounds = load_game(path)
            # Published user logs expose full action details for player 1 and deliberately
            # hide the opposing perspective. Analyze only the observable side.
            summary = summarize_player(rounds, 1, action_policy_visible=True)
            public_output["games"].append({
                "file": entry["file"], "map": entry["map"],
                "player": entry["players"][0], **summary, **summarize_game_events(rounds),
            })
        samples = public_output["games"]
        centers = [value for sample in samples for value in sample["center_rounds"] if value is not None]
        public_output["summary"] = {
            "games": len(samples),
            "maps": dict(Counter(sample["map"] for sample in samples)),
            "median_center_arrival_observed": statistics.median(centers) if centers else None,
            "mean_attempted_step_share_unit0": statistics.mean(
                sample["attempted_step_share_unit0"] for sample in samples
            ),
            "vision_purchase_rate": sum(sample["vision_spent"] > 0 for sample in samples) / max(1, len(samples)),
            "median_p90_ns": statistics.median(sample["p90_ns"] for sample in samples if sample["p90_ns"]),
            "mean_late_pickups": statistics.mean(sum(sample["late_pickups"]) for sample in samples),
        }
        (GAMES / "public" / "analysis.json").write_text(
            json.dumps(public_output, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )
        print(f"analyzed {len(output['games'])} UI games and {len(samples)} public games")
    else:
        print(f"analyzed {len(output['games'])} UI games")


if __name__ == "__main__":
    main()
