import sys
import unittest
from pathlib import Path


TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

from analyze_games import (  # noqa: E402
    action_policy_is_visible,
    partition_games,
    summarize_game_events,
    summarize_player,
)


class AnalysisEventTests(unittest.TestCase):
    def test_reads_trample_and_keeps_global_burn_unattributed(self):
        rounds = [{
            "round": 10,
            "start": {
                "players": [
                    {"id": 1, "cost": 100, "gold": 100, "vision_spent": 0, "order": 0,
                     "units": [{"position": [5, 5], "gold": 100, "actions": [3], "pickup": 0},
                               {"position": [6, 6], "gold": 0, "actions": [], "pickup": 0}]},
                    {"id": 2, "cost": 200, "gold": 0, "vision_spent": 0,
                     "units": [{"position": None, "gold": 0}, {"position": None, "gold": 0}]},
                ],
                "overlap_events": [],
            },
            "end": {
                "players": [
                    {"id": 1, "gold": 87, "units": []},
                    {"id": 2, "gold": 0, "units": []},
                ],
                "trample_events": [
                    {"unit_owner": 1, "npc_count": 3, "penalty": 5, "pos": [5, 6]},
                    {"unit_owner": 2, "npc_count": 3, "penalty": 4, "pos": [9, 9]},
                ],
                "burned": 8,
            },
        }]

        summary = summarize_player(rounds, 1)

        self.assertEqual(summary["npc_contact_events"], 1)
        self.assertEqual(summary["npc_penalty"], 5)
        self.assertEqual(summary["bomb_loss_attributed"], 0)
        self.assertNotIn("global_burned_unattributed", summary)
        self.assertEqual(summarize_game_events(rounds)["global_burned_unattributed"], 8)

    def test_uses_same_record_end_actions_including_last_round(self):
        rounds = [{
            "round": 499,
            "start": {"players": [
                {"id": 1, "cost": 100, "gold": 10, "vision_spent": 0,
                 "units": [{"position": [1, 1], "actions": [2]},
                           {"position": [2, 2], "actions": []}]},
                {"id": 2, "cost": 200, "gold": 0, "vision_spent": 0,
                 "units": [{"position": None}, {"position": None}]},
            ]},
            "end": {"players": [
                {"id": 1, "cost": 101, "gold": 12,
                 "units": [{"position": [1, 3], "actions": [3, 3], "pickup": 2},
                           {"position": [2, 2], "actions": [], "pickup": 0}]},
                {"id": 2, "cost": 201, "gold": 0,
                 "units": [{"position": None}, {"position": None}]},
            ], "burned": 0, "trample_events": []},
        }]

        summary = summarize_player(rounds, 1, action_policy_visible=True)

        self.assertEqual(summary["attempted_steps"], [2, 0])
        self.assertEqual(summary["late_pickups"], [2, 0])
        self.assertNotIn("revisit_steps", summary)

    def test_hidden_opponent_has_only_explicit_observations(self):
        rounds = [{
            "round": 1,
            "start": {"players": [
                {"id": 1, "cost": 10, "gold": 3, "units": []},
                {"id": 2, "cost": 20, "gold": 4,
                 "units": [{"position": None, "actions": [0, 0, 0]}]},
            ]},
            "end": {"players": [
                {"id": 1, "gold": 3, "units": []},
                {"id": 2, "gold": 5,
                 "units": [{"position": None, "actions": [3, 3, 3], "pickup": 1}]},
            ], "burned": 0, "trample_events": []},
        }]

        summary = summarize_player(rounds, 2, action_policy_visible=False)

        self.assertEqual(summary["final_gross_gold_observed"], 5)
        self.assertNotIn("attempted_steps", summary)
        self.assertNotIn("opening_attempts", summary)

    def test_uses_final_end_gold_not_peak_start_gold(self):
        rounds = [
            {"round": 0, "start": {"players": [{"id": 1, "gold": 100, "units": []}]},
             "end": {"players": [{"id": 1, "gold": 90, "units": []}], "burned": 10}},
            {"round": 1, "start": {"players": [{"id": 1, "gold": 90, "units": []}]},
             "end": {"players": [{"id": 1, "gold": 95, "units": []}], "burned": 0}},
        ]

        summary = summarize_player(rounds, 1, action_policy_visible=False)

        self.assertEqual(summary["final_gross_gold_observed"], 95)

    def test_shared_burned_loss_remains_unattributed(self):
        rounds = [{
            "round": 10,
            "start": {"players": [{"id": 1, "gold": 100, "units": []},
                                     {"id": 2, "gold": 80, "units": []}]},
            "end": {"players": [{"id": 1, "gold": 90, "units": []},
                                   {"id": 2, "gold": 72, "units": []}],
                    "burned": 18, "trample_events": []},
        }]

        left = summarize_player(rounds, 1, action_policy_visible=False)
        right = summarize_player(rounds, 2, action_policy_visible=False)

        self.assertEqual(left["bomb_loss_attributed"], 0)
        self.assertEqual(right["bomb_loss_attributed"], 0)
        self.assertEqual(summarize_game_events(rounds)["global_burned_unattributed"], 18)

    def test_net_decrease_does_not_invent_burn_ownership(self):
        rounds = [{
            "round": 10,
            "start": {"players": [{"id": 1, "gold": 100, "units": []},
                                      {"id": 2, "gold": 80, "units": []}]},
            "end": {"players": [{"id": 1, "gold": 90, "units": []},
                                    {"id": 2, "gold": 80, "units": []}],
                    "burned": 10, "trample_events": []},
        }]

        left = summarize_player(rounds, 1, action_policy_visible=False)
        right = summarize_player(rounds, 2, action_policy_visible=False)

        self.assertEqual(left["bomb_loss_attributed"], 0)
        self.assertEqual(right["bomb_loss_attributed"], 0)
        self.assertEqual(summarize_game_events(rounds)["global_burned_unattributed"], 10)

    def test_attributes_burn_when_complete_round_balances_identify_one_side(self):
        rounds = [{
            "round": 10,
            "start": {"players": [
                {"id": 1, "gold": 100, "units": []},
                {"id": 2, "gold": 80, "units": []},
            ]},
            "end": {
                "players": [
                    {"id": 1, "gold": 95, "units": [
                        {"pickup": 5}, {"pickup": 0},
                    ]},
                    {"id": 2, "gold": 82, "units": [
                        {"pickup": 2}, {"pickup": 0},
                    ]},
                ],
                "burned": 10,
                "trample_events": [],
            },
        }]

        left = summarize_player(rounds, 1, action_policy_visible=False)
        right = summarize_player(rounds, 2, action_policy_visible=False)
        events = summarize_game_events(rounds)

        self.assertEqual(left["bomb_loss_attributed"], 10)
        self.assertEqual(right["bomb_loss_attributed"], 0)
        self.assertEqual(events["global_burned_unattributed"], 0)

    def test_does_not_split_global_burn_across_two_possible_owners(self):
        rounds = [{
            "round": 10,
            "start": {"players": [
                {"id": 1, "gold": 100, "units": []},
                {"id": 2, "gold": 80, "units": []},
            ]},
            "end": {
                "players": [
                    {"id": 1, "gold": 94, "units": [
                        {"pickup": 0}, {"pickup": 0},
                    ]},
                    {"id": 2, "gold": 76, "units": [
                        {"pickup": 0}, {"pickup": 0},
                    ]},
                ],
                "burned": 10,
                "trample_events": [],
            },
        }]

        left = summarize_player(rounds, 1, action_policy_visible=False)
        right = summarize_player(rounds, 2, action_policy_visible=False)

        self.assertEqual(left["bomb_loss_attributed"], 0)
        self.assertEqual(right["bomb_loss_attributed"], 0)
        self.assertEqual(summarize_game_events(rounds)["global_burned_unattributed"], 10)

    def test_partitions_external_games_from_self_play(self):
        games = [
            {"game_id": 1, "players": [{"user_id": 319, "is_win": True},
                                         {"user_id": 7, "is_win": False}]},
            {"game_id": 2, "players": [{"user_id": 319, "is_win": False},
                                         {"user_id": 319, "is_win": True}]},
        ]

        external, self_play = partition_games(games, 319)

        self.assertEqual([game["game_id"] for game in external], [1])
        self.assertEqual([game["game_id"] for game in self_play], [2])

    def test_policy_visibility_requires_complete_same_side_positions(self):
        rounds = [{
            "start": {"players": [{"id": 1, "units": [
                {"position": [1, 1]}, {"position": None},
            ]}]},
            "end": {"players": [{"id": 1, "units": [
                {"position": [1, 2], "actions": [3]},
                {"position": None, "actions": []},
            ]}]},
        }]

        self.assertFalse(action_policy_is_visible(rounds, 1))


if __name__ == "__main__":
    unittest.main()
