"""Read grid-meter telemetry independently of the ESP32's active energy source.

Run on the Raspberry Pi. This module only reads Modbus; a separate publisher or
recorder can consume the normalized MeterSample returned by ``poll``.
"""

from __future__ import annotations

from dataclasses import asdict, dataclass
import argparse
import json
import logging
import math
import socket
import struct
import time


class ModbusError(Exception):
    pass


@dataclass(frozen=True)
class MeterSample:
    source: str
    sampled_at_utc: int
    grid_power_w: float
    grid_import_total_wh: float
    grid_export_total_wh: float
    grid_current_l1_a: float
    grid_current_l2_a: float
    grid_current_l3_a: float

    def as_record(self) -> dict:
        return asdict(self)


@dataclass(frozen=True)
class InverterSample:
    source: str
    sampled_at_utc: int
    pv_power_w: float
    inverter_ac_total_wh: float  # Huawei accumulated AC yield; not PV-only with storage
    battery_soc_pct: float | None = None
    battery_power_w: float | None = None  # positive discharge, negative charge

    def as_record(self) -> dict:
        return asdict(self)


class ModbusTcp:
    def __init__(self, host: str, port: int = 502, timeout: float = 3.0):
        self.host, self.port, self.timeout = host, port, timeout
        self._transaction = 0

    def read(self, unit: int, address: int, count: int) -> tuple[int, ...]:
        if not (0 <= address <= 65535 and 1 <= count <= 125 and 0 <= unit <= 247):
            raise ValueError("Invalid Modbus address, count, or unit")
        self._transaction = (self._transaction + 1) & 0xFFFF
        tid = self._transaction
        request = struct.pack(">HHHBBHH", tid, 0, 6, unit, 3, address, count)
        with socket.create_connection((self.host, self.port), self.timeout) as connection:
            connection.settimeout(self.timeout)
            connection.sendall(request)
            header = _receive(connection, 7)
            response_tid, protocol, length, response_unit = struct.unpack(">HHHB", header)
            if response_tid != tid or protocol != 0 or response_unit != unit or not 2 <= length <= 253:
                raise ModbusError("Invalid Modbus TCP response header")
            body = _receive(connection, length - 1)
        if body[0] == 0x83:
            raise ModbusError(f"Modbus exception {body[1] if len(body) > 1 else '?'}")
        if body[0] != 3 or len(body) != 2 + count * 2 or body[1] != count * 2:
            raise ModbusError("Invalid Modbus register response")
        return struct.unpack(">" + "H" * count, body[2:])


def _receive(connection: socket.socket, size: int) -> bytes:
    data = b""
    while len(data) < size:
        chunk = connection.recv(size - len(data))
        if not chunk:
            raise ModbusError("Modbus connection closed early")
        data += chunk
    return data


def _i16(word: int) -> int:
    return word - 65536 if word & 0x8000 else word


def _i32(words: tuple[int, ...], index: int = 0) -> int:
    return struct.unpack(">i", struct.pack(">HH", words[index], words[index + 1]))[0]


def _u32(words: tuple[int, ...], index: int = 0) -> int:
    return words[index] << 16 | words[index + 1]


def _f32(words: tuple[int, ...], index: int = 0) -> float:
    value = struct.unpack(">f", struct.pack(">HH", words[index], words[index + 1]))[0]
    if not math.isfinite(value):
        raise ModbusError("Unavailable SunSpec float value")
    return value


def _sunspec_model(client: ModbusTcp, unit: int) -> tuple[int, int]:
    # SunSpec base is 40000 as a zero-based Modbus wire address on Fronius.
    if client.read(unit, 40000, 2) != (0x5375, 0x6E53):
        raise ModbusError("No SunSpec signature at 40000")
    address = 40002
    for _ in range(32):
        model, length = client.read(unit, address, 2)
        if model in (203, 213):
            return address, model
        if model == 0xFFFF or length == 0 or address + length + 2 > 65535:
            break
        address += length + 2
    raise ModbusError("No three-phase SunSpec meter model 203/213")


def read_fronius_gen24(client: ModbusTcp, meter_unit: int = 200) -> MeterSample:
    """Read the grid-located Fronius Smart Meter exposed by GEN24.

    The installation must place this meter at the grid connection. The GEN24
    SunSpec setting selects integer+scale-factor model 203 or float model 213.
    """
    base, model = _sunspec_model(client, meter_unit)
    if model == 203:
        first = client.read(meter_unit, base + 2, 22)
        energy = client.read(meter_unit, base + 38, 17)
        amp_sf = _i16(first[4])
        watt_sf = _i16(first[20])
        energy_sf = _i16(energy[16])
        if not all(-10 <= sf <= 10 for sf in (amp_sf, watt_sf, energy_sf)):
            raise ModbusError("Invalid SunSpec scale factor")
        if (energy[0:2] == (0xFFFF, 0xFFFF) or
                energy[8:10] == (0xFFFF, 0xFFFF)):
            raise ModbusError("Unavailable SunSpec energy counter")
        currents = tuple(_i16(first[i]) * 10 ** amp_sf for i in (1, 2, 3))
        power = _i16(first[16]) * 10 ** watt_sf
        export_wh = _u32(energy) * 10 ** energy_sf
        import_wh = _u32(energy, 8) * 10 ** energy_sf
    else:
        first = client.read(meter_unit, base + 2, 28)
        energy = client.read(meter_unit, base + 60, 10)
        currents = tuple(_f32(first, i) for i in (2, 4, 6))
        power = _f32(first, 26)
        export_wh = _f32(energy)
        import_wh = _f32(energy, 8)
    if min(*currents, import_wh, export_wh) < 0:
        raise ModbusError("Invalid grid-meter counter or current")
    return MeterSample("fronius_gen24", int(time.time()), float(power),
                       float(import_wh), float(export_wh), *map(float, currents))


def read_huawei(client: ModbusTcp, unit: int = 1) -> MeterSample:
    """Read the meter block mirrored by a Huawei SUN2000 inverter/dongle."""
    words = client.read(unit, 37100, 23)
    if words[0] != 1:
        raise ModbusError("Huawei meter is offline")
    currents = tuple(_i32(words, index) / 100 for index in (7, 9, 11))
    # Huawei grid sign: positive export; normalized sign: positive import.
    power = -_i32(words, 13)
    export_wh = _i32(words, 19) * 10  # raw kWh/100 -> Wh
    import_wh = _i32(words, 21) * 10
    if min(*currents, import_wh, export_wh) < 0:
        raise ModbusError("Invalid Huawei meter counter or current")
    return MeterSample("huawei", int(time.time()), float(power),
                       float(import_wh), float(export_wh), *map(float, currents))


def read_huawei_inverter(client: ModbusTcp, unit: int = 1) -> InverterSample:
    pv_power = _i32(client.read(unit, 32064, 2))
    inverter_ac_total = _u32(client.read(unit, 32106, 2)) * 10  # kWh/100 -> Wh
    soc = None
    battery_power = None
    try:
        soc_raw = client.read(unit, 37760, 1)[0]
        power_raw = _i32(client.read(unit, 37765, 2))
        if soc_raw != 0xFFFF and 0 <= soc_raw <= 1000:
            soc = soc_raw / 10
            battery_power = -float(power_raw)
    except ModbusError:
        pass  # An installation without storage still has PV telemetry.
    return InverterSample("huawei", int(time.time()), float(pv_power),
                          float(inverter_ac_total), soc, battery_power)


def poll(vendor: str, host: str, *, port: int = 502, unit: int | None = None) -> MeterSample:
    client = ModbusTcp(host, port)
    if vendor == "fronius_gen24":
        return read_fronius_gen24(client, 200 if unit is None else unit)
    if vendor == "huawei":
        return read_huawei(client, 1 if unit is None else unit)
    raise ValueError("vendor must be fronius_gen24 or huawei")


def main() -> None:
    parser = argparse.ArgumentParser(description="Publish independent Modbus meter snapshots to MQTT")
    parser.add_argument("vendor", choices=("fronius_gen24", "huawei"))
    parser.add_argument("inverter_host")
    parser.add_argument("--modbus-port", type=int, default=502)
    parser.add_argument("--unit", type=int)
    parser.add_argument("--mqtt-host", required=True)
    parser.add_argument("--mqtt-port", type=int, default=1883)
    parser.add_argument("--mqtt-user")
    parser.add_argument("--mqtt-password")
    parser.add_argument("--interval", type=int, default=30)
    parser.add_argument("--once", action="store_true")
    args = parser.parse_args()
    if args.interval < 5:
        parser.error("--interval must be at least 5 seconds")

    import paho.mqtt.client as mqtt

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,
                         client_id=f"energy-modbus-{args.vendor}")
    if args.mqtt_user:
        client.username_pw_set(args.mqtt_user, args.mqtt_password)
    client.connect(args.mqtt_host, args.mqtt_port, keepalive=60)
    client.loop_start()
    topic = f"energy/modbus/{args.vendor}/meter"
    try:
        while True:
            try:
                sample = poll(args.vendor, args.inverter_host,
                              port=args.modbus_port, unit=args.unit)
                info = client.publish(topic, json.dumps(sample.as_record()), qos=1, retain=True)
                info.wait_for_publish(timeout=5)
                if not info.is_published():
                    raise ConnectionError("MQTT publish timed out")
                if args.vendor == "huawei":
                    inverter = read_huawei_inverter(ModbusTcp(args.inverter_host,
                                                               args.modbus_port),
                                                   1 if args.unit is None else args.unit)
                    info = client.publish(f"energy/modbus/{args.vendor}/inverter",
                                          json.dumps(inverter.as_record()), qos=1, retain=True)
                    info.wait_for_publish(timeout=5)
                    if not info.is_published():
                        raise ConnectionError("MQTT inverter publish timed out")
            except (OSError, ModbusError, ConnectionError) as error:
                logging.warning("Meter poll failed: %s", error)
                # Do not publish zeroes; consumers reject stale timestamps.
            if args.once:
                break
            time.sleep(args.interval)
    finally:
        client.loop_stop()
        client.disconnect()


if __name__ == "__main__":
    main()
