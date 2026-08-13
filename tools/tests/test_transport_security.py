import asyncio
import json
import sys
import tempfile
import unittest
from pathlib import Path


TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import archive_games  # noqa: E402
import fetch_public_data  # noqa: E402


class _UnexpectedSession:
    def post(self, *args, **kwargs):
        raise AssertionError("network request must not be attempted")


class _RecordingResponse:
    def raise_for_status(self):
        return None

    def json(self):
        return {"code": 0, "data": {"value": 1}}


class _RecordingSession:
    def __init__(self):
        self.urls = []

    def get(self, url, **kwargs):
        self.urls.append(url)
        return _RecordingResponse()


class TransportSecurityTests(unittest.TestCase):
    def test_api_login_rejects_plain_http_before_request(self):
        with self.assertRaisesRegex(ValueError, "HTTPS"):
            archive_games.login(_UnexpectedSession(), "credential", "http://example.test")

    def test_api_rejects_plain_http_loopback(self):
        with self.assertRaisesRegex(ValueError, "HTTPS"):
            archive_games.secure_base_url("http://127.0.0.1:8443")

    def test_api_requests_use_the_validated_base_url(self):
        session = _RecordingSession()

        result = archive_games.get_data(
            session, "/api/example", "https://goldrush.example/base/", page=1
        )

        self.assertEqual(result, {"value": 1})
        self.assertEqual(session.urls, ["https://goldrush.example/base/api/example"])

    def test_ssh_fetch_requires_existing_known_hosts(self):
        with tempfile.TemporaryDirectory() as directory:
            missing = Path(directory) / "known_hosts"
            output = Path(directory) / "data.tar.gz"
            with self.assertRaisesRegex(ValueError, "known-hosts"):
                asyncio.run(fetch_public_data.fetch(
                    "example.test", "user", "credential", output, missing
                ))

    def test_archive_index_uses_current_round_end_timing(self):
        item = {
            "id": 9, "map_id": 1,
            "players": [
                {"model_name": "left", "user_name_cn": "left", "coin_num": 4,
                 "is_win": True},
                {"model_name": "right", "user_name_cn": "right", "coin_num": 3,
                 "is_win": False},
            ],
        }
        header = {"player1": "left", "player2": "right"}
        raw_map = [["0"] * 17 for _ in range(17)]
        rounds = []
        for round_number, end_cost in enumerate((10, 20)):
            rounds.append({
                "round": round_number,
                "start": {"players": [
                    {"id": 1, "cost": 0 if round_number == 0 else 10,
                     "vision_spent": 0},
                    {"id": 2, "cost": 1, "vision_spent": 0},
                ]},
                "end": {"players": [
                    {"id": 1, "cost": end_cost, "vision_spent": 2},
                    {"id": 2, "cost": 2, "vision_spent": 0},
                ]},
            })
        text = "\n".join(json.dumps(value) for value in (header, raw_map, *rounds))

        result = archive_games.game_index(item, text)

        self.assertEqual(result["players"][0]["p90_ns"], 20)
        self.assertEqual(result["players"][0]["vision_spent"], 2)

    def test_local_reindex_preserves_metadata_and_recomputes_log_fields(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            game_dir = output / "map_1"
            game_dir.mkdir()
            item = {
                "game_id": 9, "map_id": 1, "map_name": "map one",
                "stage": 1, "created_at": "frozen", "players": [
                    {"side": 1, "user_id": 319, "model": "left", "user": "left",
                     "score": 4, "is_win": True},
                    {"side": 2, "user_id": 7, "model": "right", "user": "right",
                     "score": 3, "is_win": False},
                ],
            }
            header = {"player1": "left", "player2": "right"}
            raw_map = [["0"] * 17 for _ in range(17)]
            round_record = {
                "round": 0,
                "start": {"players": [{"id": 1}, {"id": 2}]},
                "end": {"players": [
                    {"id": 1, "cost": 42, "vision_spent": 2},
                    {"id": 2, "cost": 17, "vision_spent": 0},
                ]},
            }
            (game_dir / "game_9.ndjson").write_text(
                "\n".join(json.dumps(value) for value in (header, raw_map, round_record)),
                encoding="utf-8",
            )

            result = archive_games.reindex_local({"games": [item]}, output)

            self.assertEqual(result[0]["created_at"], "frozen")
            self.assertEqual(result[0]["players"][0]["user_id"], 319)
            self.assertEqual(result[0]["players"][0]["p90_ns"], 42)


if __name__ == "__main__":
    unittest.main()
