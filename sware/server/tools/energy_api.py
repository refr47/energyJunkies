"""Read-only HTTP API for the Raspberry Pi energy collector database."""

from __future__ import annotations

import argparse
from datetime import datetime, timedelta
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import sqlite3
import time
from urllib.parse import parse_qs, urlsplit
from zoneinfo import ZoneInfo


LOCAL_ZONE = ZoneInfo("Europe/Vienna")
PERIODS = ("day", "month", "year")
METER_MAX_GAP_MS = 5 * 60_000
POWER_MAX_GAP_MS = 20 * 60_000  # unchanged values have a 15-minute heartbeat


def period_bounds(period: str, now_ms: int) -> tuple[int, int]:
    now = datetime.fromtimestamp(now_ms / 1000, LOCAL_ZONE)
    if period == "day":
        start = now.replace(hour=0, minute=0, second=0, microsecond=0)
        end = start + timedelta(days=1)
    elif period == "month":
        start = now.replace(day=1, hour=0, minute=0, second=0, microsecond=0)
        end = start.replace(year=start.year + (start.month == 12), month=start.month % 12 + 1)
    elif period == "year":
        start = now.replace(month=1, day=1, hour=0, minute=0, second=0, microsecond=0)
        end = start.replace(year=start.year + 1)
    else:
        raise ValueError("period must be day, month or year")
    return int(start.timestamp() * 1000), int(end.timestamp() * 1000)


def samples(db: sqlite3.Connection, table: str, columns: str, start_ms: int, end_ms: int,
            where: str = "", parameters: tuple = ()) -> list[sqlite3.Row]:
    before = db.execute(
        f"SELECT {columns} FROM {table} WHERE {where + ' AND ' if where else ''}received_at_ms <= ? "
        "ORDER BY received_at_ms DESC, id DESC LIMIT 1", (*parameters, start_ms)
    ).fetchone()
    rows = db.execute(
        f"SELECT {columns} FROM {table} WHERE {where + ' AND ' if where else ''}"
        "received_at_ms > ? AND received_at_ms <= ? ORDER BY received_at_ms, id",
        (*parameters, start_ms, end_ms)
    ).fetchall()
    return ([before] if before else []) + rows


def integrate(rows: list[sqlite3.Row], start_ms: int, end_ms: int,
              key: str, max_gap_ms: int, counter: bool, absolute: bool = False) -> tuple[float, int]:
    total_wh = 0.0
    covered_ms = 0
    for left, right in zip(rows, rows[1:]):
        a, b = left["received_at_ms"], right["received_at_ms"]
        gap = b - a
        overlap = max(0, min(b, end_ms) - max(a, start_ms))
        if not overlap or gap <= 0 or gap > max_gap_ms:
            continue
        first, last = left[key], right[key]
        if first is None or last is None:
            continue
        if counter:
            delta = last - first
            if delta < 0:  # reset or replacement of a meter
                continue
            total_wh += delta * overlap / gap
        else:
            if absolute:
                first, last = abs(first), abs(last)
            if first < 0 or last < 0:
                continue
            total_wh += (first + last) / 2 * overlap / 3_600_000
        covered_ms += overlap
    return total_wh, covered_ms


def balance(db: sqlite3.Connection, period: str, now_ms: int) -> dict:
    start_ms, period_end_ms = period_bounds(period, now_ms)
    end_ms = min(period_end_ms, now_ms)
    duration_ms = max(0, end_ms - start_ms)
    meter = samples(db, "meter_snapshots", "received_at_ms, import_wh, export_wh",
                    start_ms, end_ms)
    power = {field: samples(db, "fronius_values", "received_at_ms, value", start_ms, end_ms,
                            "field = ?", (field,)) for field in ("pv_w", "load_w")}
    imported, meter_coverage = integrate(meter, start_ms, end_ms, "import_wh", METER_MAX_GAP_MS, True)
    exported, _ = integrate(meter, start_ms, end_ms, "export_wh", METER_MAX_GAP_MS, True)
    produced, pv_coverage = integrate(power["pv_w"], start_ms, end_ms, "value", POWER_MAX_GAP_MS, False)
    consumed, load_coverage = integrate(power["load_w"], start_ms, end_ms, "value", POWER_MAX_GAP_MS, False, True)
    coverage = {
        "meter": round(meter_coverage / duration_ms, 3) if duration_ms else 0,
        "pv": round(pv_coverage / duration_ms, 3) if duration_ms else 0,
        "load": round(load_coverage / duration_ms, 3) if duration_ms else 0,
    }
    # Ratios require matching, nearly complete periods. Export may include battery
    # discharge and PV energy is integrated from power, so self-consumption is an estimate.
    complete = all(value >= 0.95 for value in coverage.values())
    autonomy = max(0, min(100, (1 - imported / consumed) * 100)) if complete and consumed > 0 else None
    self_consumption = max(0, min(100, (1 - exported / produced) * 100)) if complete and produced > 0 else None
    return {
        "period": period, "start_ms": start_ms, "end_ms": end_ms,
        "import_kwh": round(imported / 1000, 3), "export_kwh": round(exported / 1000, 3),
        "pv_kwh": round(produced / 1000, 3), "load_kwh": round(consumed / 1000, 3),
        "autonomy_pct": round(autonomy, 1) if autonomy is not None else None,
        "self_consumption_pct": round(self_consumption, 1) if self_consumption is not None else None,
        "coverage": coverage, "estimated": True,
    }


def forecast(db: sqlite3.Connection, now_ms: int) -> dict:
    run = db.execute(
        """SELECT issued_at_s, completed_at_ms FROM forecast_runs
           WHERE completed_at_ms IS NOT NULL AND issued_at_s * 1000 <= ?
           ORDER BY issued_at_s DESC LIMIT 1""", (now_ms,)
    ).fetchone()
    if run is None:
        return {"source": "weather_api_via_mqtt", "valid": False,
                "issued_at_s": None, "hours": []}
    hours = [dict(row) for row in db.execute(
        """SELECT target_end_s, pv_power_w, cloud_pct, temperature_c
           FROM forecast_hours WHERE issued_at_s = ? AND target_end_s * 1000 > ?
           ORDER BY target_end_s""", (run["issued_at_s"], now_ms)
    )]
    valid = bool(hours) and now_ms - run["issued_at_s"] * 1000 <= 6 * 3_600_000
    if valid:
        for hour in hours:
            hour_end_ms = hour["target_end_s"] * 1000
            elapsed_ms = max(0, min(now_ms, hour_end_ms) - (hour_end_ms - 3_600_000))
            hour["actual_pv_w"] = None
            if elapsed_ms >= 5 * 60_000:
                power = samples(db, "fronius_values", "received_at_ms, value",
                                hour_end_ms - 3_600_000, min(now_ms, hour_end_ms),
                                "field = ?", ("pv_w",))
                watt_hours, covered_ms = integrate(power, hour_end_ms - 3_600_000,
                                                   min(now_ms, hour_end_ms), "value",
                                                   POWER_MAX_GAP_MS, False)
                if covered_ms / elapsed_ms >= 0.95:
                    hour["actual_pv_w"] = round(watt_hours * 3_600_000 / covered_ms)
    return {"source": "weather_api_via_mqtt", "valid": valid,
            "issued_at_s": run["issued_at_s"],
            "completed_at_ms": run["completed_at_ms"], "hours": hours if valid else []}


def live_quality(db: sqlite3.Connection, now_ms: int) -> dict:
    meter = db.execute("SELECT * FROM meter_snapshots ORDER BY received_at_ms DESC, id DESC LIMIT 1").fetchone()
    values = {}
    timestamps = {"grid_w": "grid_received_at_ms", "load_w": "load_received_at_ms",
                  "pv_w": "pv_received_at_ms", "battery_w": "battery_received_at_ms",
                  "soc_pct": "soc_received_at_ms"}
    for field, column in timestamps.items():
        received = meter[column] if meter else None
        values[field] = {"source": "fronius_mqtt", "received_at_ms": received,
                         "valid": bool(received is not None and 0 <= now_ms - received <= 120_000)}
    meter_received = meter["received_at_ms"] if meter else None
    return {"meter": {"source": "fronius_modbus", "received_at_ms": meter_received,
                      "valid": bool(meter_received is not None and 0 <= now_ms - meter_received <= 120_000)},
            "values": values}


def overview(path: Path, period: str, now_ms: int | None = None) -> dict:
    now_ms = int(time.time() * 1000) if now_ms is None else now_ms
    db = sqlite3.connect(path.resolve().as_uri() + "?mode=ro", uri=True)
    db.row_factory = sqlite3.Row
    try:
        return {"version": 1, "generated_at_ms": now_ms,
                "balance": balance(db, period, now_ms),
                "forecast": forecast(db, now_ms),
                "quality": live_quality(db, now_ms)}
    finally:
        db.close()


def make_handler(path: Path, allowed_origin: str):
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            uri = urlsplit(self.path)
            if uri.path != "/api/v1/energy/overview":
                self.send_error(404)
                return
            period = parse_qs(uri.query).get("period", ["day"])[0]
            if period not in PERIODS:
                self.send_error(400, "Invalid period")
                return
            try:
                payload = json.dumps(overview(path, period)).encode()
            except sqlite3.Error:
                self.send_error(503, "Collector database unavailable")
                return
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            if self.headers.get("Origin") == allowed_origin:
                self.send_header("Access-Control-Allow-Origin", allowed_origin)
                self.send_header("Vary", "Origin")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

    return Handler


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, required=True)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--allow-origin", required=True, help="ESP32 browser origin, e.g. http://esp32.local")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or not args.db.is_file():
        parser.error("Provide an existing database and a valid port")
    server = ThreadingHTTPServer((args.bind, args.port), make_handler(args.db, args.allow_origin.rstrip("/")))
    print(f"Energy API listening on {args.bind}:{args.port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
