#!/usr/bin/env python3
"""Classify and extract the organizer-published replay archive without modifying it."""

from __future__ import annotations

import hashlib
import json
import tarfile
from datetime import datetime, timezone
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PUBLIC = ROOT / "opponent_games" / "public"
ARCHIVE = PUBLIC / "data.tar.gz"
MAPS = ROOT / "opponent_games" / "maps.json"


def classify(raw_map: list[list[object]], maps: dict[str, list[str]]) -> str:
    walls = ["".join("1" if str(value) == "1" else "0" for value in row) for row in raw_map]
    matches = [name for name, mask in maps.items() if mask == walls]
    return matches[0] if len(matches) == 1 else "unclassified"


def main() -> None:
    data = json.loads(MAPS.read_text(encoding="utf-8"))
    entries = []
    with tarfile.open(ARCHIVE, "r:gz") as archive:
        members = sorted(
            (member for member in archive.getmembers()
             if member.isfile() and member.name.startswith("data/user/") and member.name.endswith(".txt")),
            key=lambda member: member.name,
        )
        for number, member in enumerate(members, 1):
            handle = archive.extractfile(member)
            if handle is None:
                raise RuntimeError(f"unable to read {member.name}")
            content = handle.read()
            lines = content.decode("utf-8").splitlines()
            if len(lines) < 3:
                raise ValueError(f"{member.name}: incomplete replay")
            header = json.loads(lines[0])
            raw_map = json.loads(lines[1])
            map_name = classify(raw_map, data["maps"])
            output_dir = PUBLIC / map_name
            output_dir.mkdir(parents=True, exist_ok=True)
            output = output_dir / f"public_{Path(member.name).stem}.ndjson"
            output.write_bytes(content)
            entries.append({
                "source_path": member.name,
                "file": str(output.relative_to(ROOT)).replace("\\", "/"),
                "map": map_name,
                "players": [header.get("player1"), header.get("player2")],
                "rounds": len(lines) - 2,
                "sha256": hashlib.sha256(content).hexdigest(),
            })
            print(f"[{number:03}/{len(members)}] {member.name} -> {map_name}")

    index = {
        "schema_version": 1,
        "imported_at": datetime.now(timezone.utc).isoformat(),
        "source": "/share/data.tar.gz",
        "archive_sha256": hashlib.sha256(ARCHIVE.read_bytes()).hexdigest(),
        "count": len(entries),
        "games": entries,
    }
    (PUBLIC / "index.json").write_text(
        json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    counts = {name: sum(entry["map"] == name for entry in entries)
              for name in (*data["maps"].keys(), "unclassified")}
    print(json.dumps(counts, ensure_ascii=False))


if __name__ == "__main__":
    main()
