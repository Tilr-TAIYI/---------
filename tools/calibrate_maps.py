#!/usr/bin/env python3
"""Verify the checked-in 17x17 obstacle masks against the source PNGs."""

from __future__ import annotations

import json
from collections import deque
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
MAP_FILE = ROOT / "opponent_games" / "maps.json"
BACKGROUND_COLORS = ((101, 196, 216), (91, 185, 207), (96, 191, 212))


def is_background(pixel: tuple[int, int, int]) -> bool:
    return min(sum((pixel[i] - base[i]) ** 2 for i in range(3))
               for base in BACKGROUND_COLORS) < 900


def extract(image_path: Path, origin: list[int], cell_size: int) -> list[str]:
    image = Image.open(image_path).convert("RGB")
    ox, oy = origin
    rows = []
    for row in range(17):
        values = []
        for col in range(17):
            x = ox + col * cell_size + cell_size // 2
            y = oy + row * cell_size + cell_size // 2
            values.append("0" if is_background(image.getpixel((x, y))) else "1")
        rows.append("".join(values))
    return rows


def reachable(mask: list[str], start: tuple[int, int]) -> set[tuple[int, int]]:
    todo = deque([start])
    seen = {start}
    while todo:
        row, col = todo.popleft()
        for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            nxt = row + dr, col + dc
            if (0 <= nxt[0] < 17 and 0 <= nxt[1] < 17
                    and mask[nxt[0]][nxt[1]] == "0" and nxt not in seen):
                seen.add(nxt)
                todo.append(nxt)
    return seen


def main() -> None:
    data = json.loads(MAP_FILE.read_text(encoding="utf-8"))
    for name, expected in data["maps"].items():
        calibration = data["calibration"][name]
        actual = extract(
            (MAP_FILE.parent / calibration["image"]).resolve(),
            calibration["origin_px"],
            data["calibration"]["cell_size_px"],
        )
        assert actual == expected, f"{name}: PNG and checked-in mask differ"
        assert all(expected[r][c] == "0" for r, c in ((0, 0), (0, 16), (16, 0), (16, 16)))
        passable = sum(row.count("0") for row in expected)
        connected = reachable(expected, (0, 0))
        assert len(connected) == passable, f"{name}: passable cells are disconnected"
        assert any((r, c) in connected for r in range(4, 13) for c in range(4, 13))
        print(f"{name}: OK, obstacles={289 - passable}, passable={passable}")


if __name__ == "__main__":
    main()
