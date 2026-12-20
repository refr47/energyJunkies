"""Collect Fronius MQTT measurements in a local SQLite database on a Pi."""

from __future__ import annotations

import argparse
import json
import logging
import math
import sqlite3
import time
from dataclasses import dataclass
from pathlib import Path


FRONIUS_TOPICS = {
    "fronius/p_grid_watt": "grid_w",
    "fronius/p_load_watt": "load_w",
    "fronius/p_pv_watt": "pv_w",
    "fronius/p_batt_watt": "battery_w",
    "fronius/p_socc_prozent": "soc_pct",
}
TELEMETRY_TOPIC = "energy/fronius/telemetry"
WEATHER_TOPIC = "energy/weather/forecast"
SCHEMA = """
CREATE TABLE IF NOT EXISTS fronius_values (
    id INTEGER PRIMARY KEY,
    received_at_ms INTEGER NOT NULL,
    field TEXT NOT NULL CHECK (field IN
        ('grid_w', 'load_w', 'pv_w', 'battery_w', 'soc_pct')),
    value REAL NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_fronius_values_field_time
    ON fronius_values(field, received_at_ms);

CREATE TABLE IF NOT EXISTS meter_snapshots (
    id INTEGER PRIMARY KEY,
    received_at_ms INTEGER NOT NULL,
    device_ts_s INTEGER,
    import_wh INTEGER NOT NULL CHECK (import_wh >= 0),
    export_wh INTEGER NOT NULL CHECK (export_wh >= 0),
    current_l1_a REAL,
    current_l2_a REAL,
    current_l3_a REAL,
    grid_w REAL,
    grid_received_at_ms INTEGER,
    load_w REAL,
    load_received_at_ms INTEGER,
    pv_w REAL,
    pv_received_at_ms INTEGER,
    battery_w REAL,
    battery_received_at_ms INTEGER,
    soc_pct REAL,
    soc_received_at_ms INTEGER
);
CREATE INDEX IF NOT EXISTS idx_meter_snapshots_time
    ON meter_snapshots(received_at_ms);

CREATE TABLE IF NOT EXISTS forecast_runs (
    issued_at_s INTEGER PRIMARY KEY,
    first_received_at_ms INTEGER NOT NULL,
    parts INTEGER NOT NULL,
    received_mask INTEGER NOT NULL DEFAULT 0,
    completed_at_ms INTEGER
);
CREATE TABLE IF NOT EXISTS forecast_hours (
    issued_at_s INTEGER NOT NULL REFERENCES forecast_runs(issued_at_s),
    target_end_s INTEGER NOT NULL,
    irradiation_w_m2 REAL NOT NULL,
    cloud_pct REAL NOT NULL,
    temperature_c REAL NOT NULL,
    pv_power_w INTEGER NOT NULL,
    PRIMARY KEY (issued_at_s, target_end_s)
);
CREATE INDEX IF NOT EXISTS idx_forecast_hours_target
    ON forecast_hours(target_end_s);
"""


@dataclass
class LatestValue:
    value: float
    received_at_ms: int
    monotonic_at: float
    stored_at_ms: int


def finite_number(value: object) -> float:
    if isinstance(value, bool):
        raise ValueError("boolean is not a measurement")
    try:
        result = float(value)
    except (TypeError, ValueError) as exc:
        raise ValueError("invalid number") from exc
    if not math.isfinite(result):
        raise ValueError("non-finite number")
    return result


def counter(value: object) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value < 0:
        raise ValueError("invalid energy counter")
    return value


def meter_counter_wh(value: object) -> int:
    """Accept scaled SunSpec Wh values and store whole Wh in SQLite."""
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise ValueError("invalid energy counter")
    number = finite_number(value)
    if number < 0 or number >= 2**63 - 1:
        raise ValueError("invalid energy counter")
    return round(number)


class EnergyCollector:
    def __init__(self, path: str | Path, *, max_age_s: int = 120,
                 heartbeat_s: int = 900):
        self.db = sqlite3.connect(path)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA busy_timeout=5000")
        self.db.executescript(SCHEMA)
        self.max_age_s = max_age_s
        self.heartbeat_s = heartbeat_s
        self.latest: dict[str, LatestValue] = {}

    def close(self) -> None:
        self.db.close()

    def clear_latest(self) -> None:
        """Require new live MQTT messages after a broker connection loss."""
        self.latest.clear()

    def handle(self, topic: str, payload: bytes, *, retained: bool = False,
               received_at_ms: int | None = None,
               monotonic_at: float | None = None) -> bool:
        """Store one MQTT message; return False for ignored or invalid messages."""
        if topic not in FRONIUS_TOPICS and topic not in (TELEMETRY_TOPIC, WEATHER_TOPIC):
            return False
        # Retained messages do not carry the original observation time.
        if retained:
            return False
        received_at_ms = int(time.time() * 1000) if received_at_ms is None else received_at_ms
        monotonic_at = time.monotonic() if monotonic_at is None else monotonic_at
        try:
            if topic == WEATHER_TOPIC:
                self._store_weather(json.loads(payload), received_at_ms)
                return True
            if topic in FRONIUS_TOPICS:
                field = FRONIUS_TOPICS[topic]
                value = finite_number(payload.decode("utf-8").strip())
                if field == "soc_pct" and not 0 <= value <= 100:
                    raise ValueError("SoC outside 0..100 %")
                old = self.latest.get(field)
                should_store = (old is None or value != old.value or
                                monotonic_at - old.monotonic_at >= self.heartbeat_s or
                                received_at_ms - old.stored_at_ms >= self.heartbeat_s * 1000)
                stored_at_ms = old.stored_at_ms if old is not None else received_at_ms
                if should_store:
                    self.db.execute(
                        "INSERT INTO fronius_values(received_at_ms, field, value) VALUES (?, ?, ?)",
                        (received_at_ms, field, value),
                    )
                    self.db.commit()
                    stored_at_ms = received_at_ms
                self.latest[field] = LatestValue(value, received_at_ms,
                                                 monotonic_at, stored_at_ms)
                return True

            doc = json.loads(payload)
            if not isinstance(doc, dict):
                raise ValueError("telemetry must be a JSON object")
            import_wh = meter_counter_wh(doc.get("import_wh"))
            export_wh = meter_counter_wh(doc.get("export_wh"))
            currents = doc.get("current_a")
            if not isinstance(currents, list) or len(currents) != 3:
                raise ValueError("current_a must contain three entries")
            currents = [None if current is None else finite_number(current)
                        for current in currents]
            if any(current is not None and current < 0 for current in currents):
                raise ValueError("negative phase current")
            device_ts = doc.get("ts")
            if device_ts is not None and (isinstance(device_ts, bool) or
                                          not isinstance(device_ts, int) or device_ts < 0):
                raise ValueError("invalid device timestamp")

            values = {}
            for field in FRONIUS_TOPICS.values():
                sample = self.latest.get(field)
                fresh = (sample is not None and
                         0 <= monotonic_at - sample.monotonic_at <= self.max_age_s and
                         sample.received_at_ms <= received_at_ms)
                values[field] = sample.value if fresh else None
                values[field + "_received_at_ms"] = sample.received_at_ms if fresh else None
            self.db.execute(
                """INSERT INTO meter_snapshots (
                    received_at_ms, device_ts_s, import_wh, export_wh,
                    current_l1_a, current_l2_a, current_l3_a,
                    grid_w, grid_received_at_ms, load_w, load_received_at_ms,
                    pv_w, pv_received_at_ms, battery_w, battery_received_at_ms,
                    soc_pct, soc_received_at_ms
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)""",
                (received_at_ms, device_ts, import_wh, export_wh, *currents,
                 values["grid_w"], values["grid_w_received_at_ms"],
                 values["load_w"], values["load_w_received_at_ms"],
                 values["pv_w"], values["pv_w_received_at_ms"],
                 values["battery_w"], values["battery_w_received_at_ms"],
                 values["soc_pct"], values["soc_pct_received_at_ms"]),
            )
            self.db.commit()
            return True
        except (UnicodeDecodeError, ValueError, TypeError, sqlite3.Error) as exc:
            self.db.rollback()
            logging.warning("Ignoring %s: %s", topic, exc)
            return False

    def _store_weather(self, doc: object, received_at_ms: int) -> None:
        if not isinstance(doc, dict):
            raise ValueError("weather forecast must be an object")
        issued = counter(doc.get("issued_at"))
        part = counter(doc.get("part"))
        parts = counter(doc.get("parts"))
        hours = doc.get("hours")
        if parts != 4 or part >= parts or not isinstance(hours, list) or len(hours) != 6:
            raise ValueError("invalid forecast part count")
        if issued * 1000 > received_at_ms + 120000:
            raise ValueError("forecast issued in the future")
        parsed = []
        for item in hours:
            if not isinstance(item, list) or len(item) != 5:
                raise ValueError("invalid forecast hour")
            end = counter(item[0])
            irradiance = finite_number(item[1])
            cloud = finite_number(item[2])
            temperature = finite_number(item[3])
            power = counter(item[4])
            if (end <= issued or end % 3600 or
                not 0 <= irradiance <= 1600 or not 0 <= cloud <= 100 or
                not -80 <= temperature <= 65 or power > 10000):
                raise ValueError("forecast value out of range")
            parsed.append((issued, end, irradiance, cloud, temperature, power))
        if any(parsed[i + 1][1] - parsed[i][1] != 3600 for i in range(5)):
            raise ValueError("forecast hours are not consecutive")
        previous = self.db.execute(
            "SELECT parts, received_mask, completed_at_ms FROM forecast_runs WHERE issued_at_s = ?",
            (issued,),
        ).fetchone()
        if previous is not None and previous[0] != parts:
            raise ValueError("conflicting forecast run")
        if previous is not None and previous[2] is not None:
            return  # Keep a completed historical forecast immutable.
        if previous is None:
            self.db.execute(
                "INSERT INTO forecast_runs(issued_at_s, first_received_at_ms, parts) VALUES (?, ?, ?)",
                (issued, received_at_ms, parts),
            )
        self.db.executemany(
            """INSERT OR REPLACE INTO forecast_hours
               (issued_at_s, target_end_s, irradiation_w_m2, cloud_pct,
                temperature_c, pv_power_w) VALUES (?, ?, ?, ?, ?, ?)""",
            parsed,
        )
        mask = (previous[1] if previous is not None else 0) | (1 << part)
        completed_at = None
        if mask == (1 << parts) - 1:
            ends = [row[0] for row in self.db.execute(
                "SELECT target_end_s FROM forecast_hours WHERE issued_at_s = ? ORDER BY target_end_s",
                (issued,),
            )]
            if len(ends) != 24 or any(ends[i + 1] - ends[i] != 3600
                                      for i in range(23)):
                raise ValueError("incomplete or inconsistent forecast horizon")
            completed_at = received_at_ms
        self.db.execute(
            """UPDATE forecast_runs SET received_mask = ?,
               completed_at_ms = COALESCE(completed_at_ms, ?)
               WHERE issued_at_s = ?""",
            (mask, completed_at, issued),
        )
        self.db.commit()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="MQTT broker, e.g. raspi.local")
    parser.add_argument("--port", type=int, default=1883)
    parser.add_argument("--user")
    parser.add_argument("--password")
    parser.add_argument("--db", type=Path, default=Path("energy.sqlite3"))
    parser.add_argument("--max-age", type=int, default=120, help="Maximum MQTT value age in seconds")
    parser.add_argument("--heartbeat", type=int, default=900,
                        help="Store unchanged MQTT values at least this often, in seconds")
    args = parser.parse_args()
    if args.max_age <= 0 or args.heartbeat <= 0 or not 1 <= args.port <= 65535:
        parser.error("max-age, heartbeat and port must be positive")

    try:
        import paho.mqtt.client as mqtt
    except ImportError as exc:
        parser.error("Install paho-mqtt>=2,<3 first")
        raise exc

    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    collector = EnergyCollector(args.db, max_age_s=args.max_age,
                                heartbeat_s=args.heartbeat)
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,
                         client_id="energy-sqlite-collector")
    if args.user:
        client.username_pw_set(args.user, args.password)

    def on_connect(client, userdata, flags, reason_code, properties):
        if reason_code.is_failure:
            logging.error("MQTT connection failed: %s", reason_code)
            return
        for topic in (*FRONIUS_TOPICS, TELEMETRY_TOPIC, WEATHER_TOPIC):
            client.subscribe(topic, qos=0)
        logging.info("Subscribed to Fronius telemetry and weather forecast topics")

    def on_message(client, userdata, message):
        collector.handle(message.topic, message.payload, retained=message.retain)

    def on_disconnect(client, userdata, flags, reason_code, properties):
        collector.clear_latest()
        logging.warning("MQTT disconnected: %s", reason_code)

    client.on_connect = on_connect
    client.on_message = on_message
    client.on_disconnect = on_disconnect
    try:
        client.connect(args.host, args.port, keepalive=60)
        client.loop_forever(retry_first_connection=True)
    except KeyboardInterrupt:
        pass
    finally:
        client.disconnect()
        collector.close()


if __name__ == "__main__":
    main()
