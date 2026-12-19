"""Read historical energy states from the collector database without modifying it."""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import sqlite3


FIELDS = ("grid_w", "load_w", "pv_w", "battery_w", "soc_pct")
FIELD_TIME_COLUMNS = {
    "grid_w": "grid_received_at_ms",
    "load_w": "load_received_at_ms",
    "pv_w": "pv_received_at_ms",
    "battery_w": "battery_received_at_ms",
    "soc_pct": "soc_received_at_ms",
}
METER_FIELDS = ("import_wh", "export_wh", "current_l1_a", "current_l2_a",
                "current_l3_a")


def parse_utc_ms(text: str) -> int:
    """Accept timezone-aware ISO 8601 timestamps only."""
    try:
        value = datetime.fromisoformat(text.replace("Z", "+00:00"))
    except ValueError as exc:
        raise ValueError(f"Invalid ISO 8601 timestamp: {text}") from exc
    if value.tzinfo is None:
        raise ValueError("Timestamp needs a timezone, e.g. Z or +01:00")
    return int(value.timestamp() * 1000)


class EnergyQuery:
    def __init__(self, path: str | Path):
        path = Path(path).resolve()
        if not path.is_file():
            raise FileNotFoundError(path)
        self.db = sqlite3.connect(path.as_uri() + "?mode=ro", uri=True)
        self.db.row_factory = sqlite3.Row

    def close(self) -> None:
        self.db.close()

    def state_at(self, at_ms: int, *, max_age_ms: int = 120000,
                 include_forecast_hours: bool = True) -> dict:
        """Return only information already observed at the requested time."""
        if max_age_ms <= 0:
            raise ValueError("max_age_ms must be positive")
        row = self.db.execute(
            """SELECT * FROM meter_snapshots
               WHERE received_at_ms <= ? ORDER BY received_at_ms DESC, id DESC
               LIMIT 1""",
            (at_ms,),
        ).fetchone()
        meter_time = row["received_at_ms"] if row is not None else None
        meter_age = at_ms - meter_time if meter_time is not None else None
        meter_fresh = meter_age is not None and meter_age <= max_age_ms
        meter = {
            "received_at_ms": meter_time,
            "age_ms": meter_age,
            "valid": meter_fresh,
            "device_ts_s": row["device_ts_s"] if meter_fresh else None,
        }
        for field in METER_FIELDS:
            meter[field] = row[field] if meter_fresh else None

        fronius = {}
        for field in FIELDS:
            field_time = row[FIELD_TIME_COLUMNS[field]] if meter_fresh else None
            field_age = at_ms - field_time if field_time is not None else None
            field_fresh = (field_age is not None and 0 <= field_age <= max_age_ms)
            fronius[field] = {
                "value": row[field] if field_fresh else None,
                "received_at_ms": field_time,
                "age_ms": field_age,
                "valid": field_fresh,
            }
        run = self.db.execute(
            """SELECT issued_at_s, completed_at_ms FROM forecast_runs
               WHERE issued_at_s * 1000 <= ? AND completed_at_ms <= ?
               ORDER BY issued_at_s DESC LIMIT 1""",
            (at_ms, at_ms),
        ).fetchone()
        weather = {"valid": False, "issued_at_s": None,
                   "completed_at_ms": None, "next_hour": None, "hours": []}
        if run is not None:
            sql = (
                """SELECT target_end_s, irradiation_w_m2, cloud_pct,
                          temperature_c, pv_power_w
                   FROM forecast_hours WHERE issued_at_s = ? AND target_end_s * 1000 > ?
                   ORDER BY target_end_s"""
            )
            if not include_forecast_hours:
                sql += " LIMIT 1"
            hours = self.db.execute(sql, (run["issued_at_s"], at_ms)).fetchall()
            if hours:
                weather = {
                    "valid": True,
                    "issued_at_s": run["issued_at_s"],
                    "completed_at_ms": run["completed_at_ms"],
                    "next_hour": dict(hours[0]),
                    "hours": [dict(hour) for hour in hours] if include_forecast_hours else [],
                }
        return {"at_ms": at_ms, "meter": meter, "fronius": fronius,
                "weather": weather}

    def series(self, start_ms: int, end_ms: int, *, step_ms: int = 900000,
               max_age_ms: int = 120000):
        """Yield evenly spaced as-of states; end is exclusive."""
        if end_ms <= start_ms or step_ms <= 0:
            raise ValueError("end must be after start and step must be positive")
        if (end_ms - start_ms - 1) // step_ms + 1 > 100000:
            raise ValueError("requested series exceeds 100000 steps")
        for at_ms in range(start_ms, end_ms, step_ms):
            yield self.state_at(at_ms, max_age_ms=max_age_ms,
                                include_forecast_hours=False)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, required=True)
    parser.add_argument("--max-age", type=int, default=120,
                        help="Maximum age in seconds for meter and each value")
    sub = parser.add_subparsers(dest="command", required=True)
    state = sub.add_parser("state", help="One state known at the requested time")
    state.add_argument("--at", required=True, help="ISO 8601 with timezone")
    series = sub.add_parser("series", help="Regular historical states as JSON Lines")
    series.add_argument("--from", dest="start", required=True,
                        help="Inclusive ISO 8601 start with timezone")
    series.add_argument("--to", dest="end", required=True,
                        help="Exclusive ISO 8601 end with timezone")
    series.add_argument("--step-minutes", type=int, default=15)
    args = parser.parse_args()
    if args.max_age <= 0:
        parser.error("--max-age must be positive")
    if args.command == "series" and args.step_minutes <= 0:
        parser.error("--step-minutes must be positive")
    try:
        query = EnergyQuery(args.db)
        try:
            if args.command == "state":
                print(json.dumps(query.state_at(parse_utc_ms(args.at),
                                                max_age_ms=args.max_age * 1000)))
            else:
                for row in query.series(parse_utc_ms(args.start), parse_utc_ms(args.end),
                                        step_ms=args.step_minutes * 60000,
                                        max_age_ms=args.max_age * 1000):
                    print(json.dumps(row))
        finally:
            query.close()
    except (ValueError, FileNotFoundError, sqlite3.Error) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
