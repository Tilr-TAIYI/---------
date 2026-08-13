import sys
import unittest
from pathlib import Path


TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

from replay_smoke import make_input, select_self_side  # noqa: E402


class ReplayInputTests(unittest.TestCase):
    def test_populates_snapshot_abi_fields(self):
        record = {
            "round": 5,
            "start": {
                "grid": [[0] * 17 for _ in range(17)],
                "players": [
                    {"id": 1, "gold": 3, "units": [
                        {"position": [1, 1], "gold": 1},
                        {"position": [2, 2], "gold": 2},
                    ]},
                    {"id": 2, "gold": 4, "units": [
                        {"position": None}, {"position": None},
                    ]},
                ],
                "npcs": [],
            },
            "snapshot": {
                "round": 5,
                "window": [0, 4],
                "regions": [{"id": i, "enter": i + 1, "leave": i + 2,
                              "gold_generated": i + 3, "gold_collected": i + 4,
                              "gold_remaining": i + 5, "occupants": i + 6}
                             for i in range(1, 6)],
            },
        }

        value = make_input(record, 1)

        self.assertEqual(value.snapshot_valid, 1)
        self.assertEqual(value.snapshot.window_begin, 0)
        self.assertEqual(value.snapshot.window_end, 4)
        self.assertEqual(value.snapshot.regions[4].id, 5)
        self.assertEqual(value.snapshot.regions[4].gold_remaining, 10)

    def test_selects_replay_side_by_account_id(self):
        players = [
            {"side": 1, "user_id": 17, "user": "same display"},
            {"side": 2, "user_id": 319, "user": "same display"},
        ]

        self.assertEqual(select_self_side(players, 319), 2)

    def test_rejects_replay_without_requested_account(self):
        with self.assertRaisesRegex(ValueError, "account 319"):
            select_self_side([{"side": 1, "user_id": 17}], 319)


if __name__ == "__main__":
    unittest.main()
