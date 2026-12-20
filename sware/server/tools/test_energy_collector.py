import json
import tempfile
import unittest
from pathlib import Path

from energy_collector import EnergyCollector, TELEMETRY_TOPIC, WEATHER_TOPIC


def telemetry(import_wh=100, export_wh=20):
    return json.dumps({
        "ts": 1765990000,
        "import_wh": import_wh,
        "export_wh": export_wh,
        "current_a": [4.2, None, 1.0],
        "mqtt": {"battery_w": 0, "soc_pct": 0},
    }).encode()


class CollectorTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.collector = EnergyCollector(Path(self.tmp.name) / "energy.sqlite3",
                                         max_age_s=120, heartbeat_s=900)

    def tearDown(self):
        self.collector.close()
        self.tmp.cleanup()

    def receive(self, topic, payload, seconds, **kwargs):
        return self.collector.handle(topic, payload, received_at_ms=seconds * 1000,
                                     monotonic_at=float(seconds), **kwargs)

    def test_soc_unknown_until_real_message_then_zero_is_valid(self):
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(), 100))
        self.assertTrue(self.receive("fronius/p_socc_prozent", b"0", 110))
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(), 120))
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(), 240))
        rows = self.collector.db.execute(
            "SELECT soc_pct, soc_received_at_ms FROM meter_snapshots ORDER BY id"
        ).fetchall()
        self.assertEqual(rows, [(None, None), (0.0, 110000), (None, None)])

    def test_duplicate_values_are_compacted_but_meter_counters_are_not(self):
        for seconds in (100, 200, 999, 1000):
            self.assertTrue(self.receive("fronius/p_pv_watt", b"500", seconds))
        self.assertEqual(self.collector.db.execute(
            "SELECT received_at_ms FROM fronius_values ORDER BY id"
        ).fetchall(), [(100000,), (1000000,)])
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(), 1000))
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(), 1060))
        self.assertEqual(self.collector.db.execute(
            "SELECT import_wh FROM meter_snapshots"
        ).fetchall(), [(100,), (100,)])

    def test_scaled_meter_counters_accept_fractional_wh(self):
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(1234.6, 25.2), 100))
        self.assertEqual(self.collector.db.execute(
            "SELECT import_wh, export_wh FROM meter_snapshots"
        ).fetchone(), (1235, 25))
        self.assertFalse(self.receive(TELEMETRY_TOPIC, telemetry(-1.0, 0), 110))

    def test_retained_and_invalid_values_cannot_seed_snapshot(self):
        self.assertFalse(self.receive("fronius/p_socc_prozent", b"70", 100,
                                      retained=True))
        self.assertFalse(self.receive("fronius/p_socc_prozent", b"nan", 110))
        self.assertFalse(self.receive("fronius/p_socc_prozent", b"105", 120))
        self.assertFalse(self.receive(TELEMETRY_TOPIC, b"{}", 130))
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(), 140))
        self.assertIsNone(self.collector.db.execute(
            "SELECT soc_pct FROM meter_snapshots"
        ).fetchone()[0])

    def test_disconnect_requires_new_live_value(self):
        self.assertTrue(self.receive("fronius/p_batt_watt", b"-400", 100))
        self.collector.clear_latest()
        self.assertTrue(self.receive(TELEMETRY_TOPIC, telemetry(), 110))
        self.assertIsNone(self.collector.db.execute(
            "SELECT battery_w FROM meter_snapshots"
        ).fetchone()[0])

    def test_weather_run_is_complete_only_after_four_parts(self):
        issue = 1765990000
        first_end = (issue // 3600 + 1) * 3600
        for part in range(4):
            hours = [[first_end + (part * 6 + i) * 3600, 500.0, 40.0,
                      12.0, 4000] for i in range(6)]
            payload = json.dumps({"issued_at": issue, "part": part,
                                  "parts": 4, "hours": hours}).encode()
            self.assertTrue(self.receive(WEATHER_TOPIC, payload,
                                         issue + part + 1))
            complete = self.collector.db.execute(
                "SELECT completed_at_ms FROM forecast_runs WHERE issued_at_s = ?",
                (issue,)).fetchone()[0]
            self.assertEqual(complete is not None, part == 3)
        self.assertEqual(self.collector.db.execute(
            "SELECT COUNT(*) FROM forecast_hours WHERE issued_at_s = ?",
            (issue,)).fetchone()[0], 24)
        altered = [[first_end + i * 3600, 1000, 90, 30, 8000]
                   for i in range(6)]
        duplicate = json.dumps({"issued_at": issue, "part": 0,
                                "parts": 4, "hours": altered}).encode()
        self.assertTrue(self.receive(WEATHER_TOPIC, duplicate, issue + 10))
        self.assertEqual(self.collector.db.execute(
            "SELECT pv_power_w FROM forecast_hours WHERE issued_at_s = ? "
            "ORDER BY target_end_s LIMIT 1", (issue,)).fetchone()[0], 4000)


if __name__ == "__main__":
    unittest.main()
