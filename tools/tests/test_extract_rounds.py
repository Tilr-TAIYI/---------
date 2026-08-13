import sys
import unittest
from pathlib import Path


TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

from extract_rounds import normalize_round  # noqa: E402


class NormalizeRoundTests(unittest.TestCase):
    def test_preserves_observable_motion_pickup_and_losses(self):
        record = {
            "round": 4,
            "start": {"players": [{
                "id": 1, "cost": 1234, "gold": 10, "vision_spent": 2, "order": 1,
                "units": [{"position": [1, 1], "gold": 10}, {"position": [2, 2], "gold": 0}],
            }], "npcs": [{"id": -1, "position": [8, 8]}]},
            "end": {"players": [{
                "id": 1, "cost": 4321, "gold": 14, "vision_spent": 4, "order": 0,
                "units": [{"position": [1, 2], "gold": 14, "actions": [3, 3], "pickup": 5},
                          {"position": [2, 2], "gold": 0, "actions": [4], "pickup": 0}],
            }], "dispatch_order": [1, -1, 2], "burned": 1,
                "trample_events": [{"unit_owner": 1, "penalty": 1, "pos": [1, 2]}]},
        }

        result = normalize_round(record)

        self.assertEqual(result["round"], 4)
        self.assertEqual(result["bomb_loss_unattributed"], 1)
        self.assertEqual(result["sides"][0]["decision_ns"], 4321)
        self.assertEqual(result["sides"][0]["unit_order"], 0)
        self.assertEqual(result["sides"][0]["vision_spent"], 4)
        self.assertEqual(result["sides"][0]["units"][0]["attempted_actions"], [3, 3])
        self.assertEqual(result["sides"][0]["units"][0]["observed_net_displacement"], [0, 1])
        self.assertEqual(result["sides"][0]["trample_events"][0]["penalty"], 1)


if __name__ == "__main__":
    unittest.main()
