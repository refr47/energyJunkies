"""Checks for period accounting and data-quality rules of the Pi API."""

from datetime import datetime
from pathlib import Path
import sqlite3
import sys
import tempfile
import unittest
from zoneinfo import ZoneInfo

sys.path.insert(0, str(Path(__file__).parent))
from energy_api import overview, period_bounds  # noqa: E402
from energy_collector import SCHEMA  # noqa: E402


class EnergyApiTests(unittest.TestCase):
    def test_day_summary_and_forecast(self):
        midnight = datetime(2026, 12, 19, tzinfo=ZoneInfo("Europe/Vienna"))
        start = int(midnight.timestamp() * 1000)
        now = start + 12 * 3_600_000
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "energy.sqlite3"
            db = sqlite3.connect(path)
            db.executescript(SCHEMA)
            db.executemany(
                "INSERT INTO meter_snapshots(received_at_ms, import_wh, export_wh, pv_received_at_ms) VALUES (?, ?, ?, ?)",
                [(start + minute * 60_000, minute, minute // 2, start + minute * 60_000)
                 for minute in range(721)]
            )
            db.executemany(
                "INSERT INTO fronius_values(received_at_ms, field, value) VALUES (?, ?, ?)",
                [(start + minute * 60_000, field, watts)
                 for minute in range(0, 721, 15)
                 for field, watts in (("pv_w", 2000), ("load_w", -1000))]
            )
            issued = (now - 3_600_000) // 1000
            db.execute("INSERT INTO forecast_runs(issued_at_s, first_received_at_ms, parts, received_mask, completed_at_ms) VALUES (?, ?, 4, 15, ?)",
                       (issued, now - 3_000_000, now - 2_000_000))
            db.execute("INSERT INTO forecast_hours(issued_at_s, target_end_s, irradiation_w_m2, cloud_pct, temperature_c, pv_power_w) VALUES (?, ?, 500, 20, 15, 1500)",
                       (issued, now // 1000 + 3600))
            db.commit()
            db.close()
            result = overview(path, "day", now)
        self.assertEqual(result["balance"]["import_kwh"], 0.72)
        self.assertEqual(result["balance"]["pv_kwh"], 24)
        self.assertEqual(result["balance"]["load_kwh"], 12)
        self.assertEqual(result["balance"]["autonomy_pct"], 94)
        self.assertTrue(result["forecast"]["valid"])
        self.assertEqual(result["forecast"]["hours"][0]["pv_power_w"], 1500)
        self.assertTrue(result["quality"]["values"]["pv_w"]["valid"])
        self.assertTrue(all(value >= 0.95 for value in result["balance"]["coverage"].values()))

    def test_gaps_do_not_become_zero_or_valid_ratios(self):
        now = int(datetime(2026, 12, 19, 12, tzinfo=ZoneInfo("Europe/Vienna")).timestamp() * 1000)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "energy.sqlite3"
            db = sqlite3.connect(path)
            db.executescript(SCHEMA)
            db.commit()
            db.close()
            result = overview(path, "day", now)
        self.assertIsNone(result["balance"]["autonomy_pct"])
        self.assertIsNone(result["balance"]["self_consumption_pct"])
        self.assertEqual(result["balance"]["coverage"]["meter"], 0)
        self.assertFalse(result["forecast"]["valid"])
        self.assertFalse(result["quality"]["meter"]["valid"])

    def test_vienna_day_handles_daylight_saving(self):
        noon = int(datetime(2026, 3, 29, 12, tzinfo=ZoneInfo("Europe/Vienna")).timestamp() * 1000)
        start, end = period_bounds("day", noon)
        self.assertEqual(end - start, 23 * 3_600_000)


if __name__ == "__main__":
    unittest.main()
