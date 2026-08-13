#!/usr/bin/env python3
"""Archive every parsed game exposed by the authenticated GoldRush UI."""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import statistics
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

import requests
from urllib.parse import urlparse


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "opponent_games"
BASE_URL = "https://47.103.127.219"


def percentile(values: list[int], fraction: float) -> int | None:
    if not values:
        return None
    ordered = sorted(values)
    return ordered[math.ceil(fraction * len(ordered)) - 1]


def load_ndjson(text: str) -> tuple[dict[str, Any], list[list[str]], list[dict[str, Any]]]:
    lines = [line for line in text.splitlines() if line.strip()]
    if len(lines) < 3:
        raise ValueError("log has fewer than three NDJSON records")
    header = json.loads(lines[0])
    raw_map = json.loads(lines[1])
    rounds = [json.loads(line) for line in lines[2:]]
    if not isinstance(header, dict) or not isinstance(raw_map, list):
        raise ValueError("unexpected log header")
    rounds = [item for item in rounds if isinstance(item, dict) and "round" in item]
    return header, raw_map, rounds


def game_index(item: dict[str, Any], text: str) -> dict[str, Any]:
    header, raw_map, rounds = load_ndjson(text)
    costs: dict[int, list[int]] = {1: [], 2: []}
    vision: dict[int, int] = {1: 0, 2: 0}
    for record in rounds:
        for player in record.get("end", {}).get("players", []):
            side = int(player.get("id", 0))
            if side in costs and isinstance(player.get("cost"), int):
                costs[side].append(player["cost"])
                vision[side] = max(vision[side], int(player.get("vision_spent", 0) or 0))

    players = []
    listed = item.get("players", [])
    for index, player in enumerate(listed[:2]):
        side = index + 1
        players.append({
            "side": side,
            "user_id": item.get("user_id") if side == 1 else item.get("user_id2"),
            "spawn_diagonal": "main" if side == 1 else "anti",
            "model": player.get("model_name"),
            "user": player.get("user_name_cn"),
            "score": player.get("coin_num"),
            "is_win": bool(player.get("is_win")),
            "p90_ns": percentile(costs[side], 0.90),
            "median_ns": int(statistics.median(costs[side])) if costs[side] else None,
            "vision_spent": vision[side],
        })
    return {
        "game_id": item["id"],
        "stage": item.get("stage"),
        "map_id": item.get("map_id"),
        "map_name": item.get("map_name"),
        "created_at": item.get("created_at"),
        "rounds": len(rounds),
        "raw_map_obstacles": sum(str(value) == "1" for row in raw_map for value in row),
        "players": players,
        "source": "authenticated UI: /api/user/get_game_log",
    }


def secure_base_url(base_url: str) -> str:
    parsed = urlparse(base_url)
    if parsed.scheme != "https" or not parsed.netloc:
        raise ValueError("GoldRush API base URL must use HTTPS")
    return base_url.rstrip("/")


def login(session: requests.Session, key: str, base_url: str = BASE_URL) -> int:
    base_url = secure_base_url(base_url)
    response = session.post(f"{base_url}/api/user/login", json={"key": key}, timeout=20)
    response.raise_for_status()
    payload = response.json()
    if payload.get("code") or not payload.get("data", {}).get("token"):
        raise RuntimeError(payload.get("message", "login failed"))
    session.headers["Authorization"] = payload["data"]["token"]
    return int(payload["data"]["user"]["id"])


def get_data(session: requests.Session, endpoint: str, base_url: str = BASE_URL,
             **params: Any) -> Any:
    response = session.get(f"{secure_base_url(base_url)}{endpoint}", params=params, timeout=60)
    response.raise_for_status()
    payload = response.json()
    if payload.get("code"):
        raise RuntimeError(payload.get("message", endpoint))
    return payload["data"]


def write_csv(entries: list[dict[str, Any]]) -> None:
    fields = ["game_id", "map_id", "created_at", "side", "user_id", "spawn_diagonal", "model",
              "user", "score", "is_win", "p90_ns", "median_ns", "vision_spent", "source"]
    with (OUTPUT / "index.csv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields)
        writer.writeheader()
        for entry in entries:
            for player in entry["players"]:
                writer.writerow({**{key: entry.get(key) for key in fields}, **player})


def reindex_local(index: dict[str, Any], output: Path = OUTPUT) -> list[dict[str, Any]]:
    entries = []
    for entry in index["games"]:
        path = output / f"map_{entry['map_id']}" / f"game_{entry['game_id']}.ndjson"
        listed = [{
            "model_name": player.get("model"),
            "user_name_cn": player.get("user"),
            "coin_num": player.get("score"),
            "is_win": player.get("is_win"),
        } for player in entry["players"]]
        item = {
            "id": entry["game_id"],
            "stage": entry.get("stage"),
            "map_id": entry.get("map_id"),
            "map_name": entry.get("map_name"),
            "created_at": entry.get("created_at"),
            "user_id": entry["players"][0].get("user_id"),
            "user_id2": entry["players"][1].get("user_id"),
            "players": listed,
        }
        entries.append(game_index(item, path.read_text(encoding="utf-8")))
    return sorted(entries, key=lambda value: value["game_id"])


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--key", default=os.environ.get("GOLDRUSH_KEY"), help=argparse.SUPPRESS)
    parser.add_argument("--base-url", default=os.environ.get("GOLDRUSH_BASE_URL", BASE_URL),
                        help="HTTPS API origin")
    parser.add_argument("--refresh", action="store_true", help="download files already present")
    parser.add_argument("--reindex-local", action="store_true",
                        help="recompute indexes from preserved raw logs without network access")
    args = parser.parse_args()
    if args.reindex_local:
        index_path = OUTPUT / "index.json"
        index = json.loads(index_path.read_text(encoding="utf-8"))
        entries = reindex_local(index)
        index["games"] = entries
        index["count"] = len(entries)
        index_path.write_text(
            json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )
        write_csv(entries)
        print(f"reindexed {len(entries)} preserved games")
        return
    if not args.key:
        parser.error("set GOLDRUSH_KEY or pass --key")

    base_url = secure_base_url(args.base_url)
    session = requests.Session()
    account_user_id = login(session, args.key, base_url)
    games = get_data(session, "/api/user/get_game_list_1", base_url,
                     page_size=1000)["list"]
    games = [game for game in games if game.get("is_parse_log")]
    entries = []
    for number, game in enumerate(games, 1):
        map_id = int(game.get("map_id", 0))
        folder = OUTPUT / (f"map_{map_id}" if map_id in (1, 2, 3) else "unclassified")
        folder.mkdir(parents=True, exist_ok=True)
        path = folder / f"game_{game['id']}.ndjson"
        if path.exists() and not args.refresh:
            text = path.read_text(encoding="utf-8")
        else:
            response = session.get(
                f"{base_url}/api/user/get_game_log", params={"id": game["id"]}, timeout=60
            )
            response.raise_for_status()
            text = response.text
            load_ndjson(text)
            path.write_text(text, encoding="utf-8", newline="\n")
        entries.append(game_index(game, text))
        print(f"[{number:02}/{len(games)}] {path.relative_to(ROOT)}")

    entries.sort(key=lambda item: item["game_id"])
    index = {
        "schema_version": 1,
        "fetched_at": datetime.now(timezone.utc).isoformat(),
        "count": len(entries),
        "source": "normal authenticated UI endpoints",
        "account_user_id": account_user_id,
        "games": entries,
    }
    (OUTPUT / "index.json").write_text(
        json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    write_csv(entries)
    print(f"archived {len(entries)} parsed games")


if __name__ == "__main__":
    main()
