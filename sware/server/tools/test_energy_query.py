import json
import tempfile
import unittest
from pathlib import Path

from energy_collector import EnergyCollector, TELEMETRY_TOPIC, WEATHER_TOPIC
from energy_query import EnergyQuery, parse_utc_ms


class EnergyQueryTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = Path(self.tmp.name) / "energy.sqlite3"
        self.collector = EnergyCollector(self.path)
        self.query = EnergyQuery(self.path)

    def tearDown(self):
        self.query.close()
        self.collector.close()
        self.tmp.cleanup()

    def send(self, topic, payload, seconds):
        self.assertTrue(self.collector.handle(
            topic, payload, received_at_ms=seconds * 1000,
            monotonic_at=float(seconds)))

    def meter(self, seconds, import_wh):
        payload = json.dumps({"ts": None, "import_wh": import_wh,
                              "export_wh": 20, "current_a": [1.0, None, 3.0]}).encode()
        self.send(TELEMETRY_TOPIC, payload, seconds)

    def test_asof_never_uses_future_measurements(self):
        self.send("fronius/p_socc_prozent", b"0", 100)
        self.meter(110, 1000)
        self.send("fronius/p_socc_prozent", b"75", 130)
        self.meter(140, 1010)

        before = self.query.state_at(120000)
        self.assertTrue(before["meter"]["valid"])
        self.assertEqual(before["meter"]["import_wh"], 1000)
        self.assertEqual(before["fronius"]["soc_pct"]["value"], 0)
        self.assertEqual(before["fronius"]["soc_pct"]["received_at_ms"], 100000)
        after = self.query.state_at(140000)
        self.assertEqual(after["fronius"]["soc_pct"]["value"], 75)
        self.assertEqual(after["meter"]["import_wh"], 1010)

    def test_stale_meter_and_unseen_field_are_invalid(self):
        self.meter(100, 1000)
        state = self.query.state_at(100000)
        self.assertFalse(state["fronius"]["battery_w"]["valid"])
        self.assertIsNone(state["fronius"]["battery_w"]["value"])
        old = self.query.state_at(230000)
        self.assertFalse(old["meter"]["valid"])
        self.assertIsNone(old["meter"]["import_wh"])
        self.assertEqual(old["meter"]["received_at_ms"], 100000)

    def test_series_is_regular_and_read_only(self):
        self.meter(60, 1000)
        rows = list(self.query.series(0, 181000, step_ms=60000))
        self.assertEqual([row["at_ms"] for row in rows],
                         [0, 60000, 120000, 180000])
        self.assertFalse(rows[0]["meter"]["valid"])
        self.assertEqual(rows[1]["meter"]["import_wh"], 1000)
        self.assertEqual(self.collector.db.execute(
            "SELECT COUNT(*) FROM meter_snapshots").fetchone()[0], 1)

    def test_utc_timestamp_requires_timezone(self):
        self.assertEqual(parse_utc_ms("1970-01-01T01:00:00+01:00"), 0)
        with self.assertRaises(ValueError):
            parse_utc_ms("2026-01-01T00:00:00")

    def test_forecast_becomes_visible_only_after_last_part_arrives(self):
        issue = 1765990000
        first_end = (issue // 3600 + 1) * 3600
        for part in range(4):
            hours = [[first_end + (part * 6 + i) * 3600, 500, 40,
                      12, 4000] for i in range(6)]
            payload = json.dumps({"issued_at": issue, "part": part,
                                  "parts": 4, "hours": hours}).encode()
            self.send(WEATHER_TOPIC, payload, issue + part + 1)
            state = self.query.state_at((issue + part + 1) * 1000)
            self.assertEqual(state["weather"]["valid"], part == 3)
        self.assertEqual(len(state["weather"]["hours"]), 24)
        self.assertFalse(self.query.state_at((first_end + 24 * 3600) * 1000)
                         ["weather"]["valid"])


if __name__ == "__main__":
    unittest.main()
