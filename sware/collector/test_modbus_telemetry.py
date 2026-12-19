import math
import struct
import unittest

from modbus_telemetry import ModbusError, read_fronius_gen24, read_huawei


def float_words(value):
    return struct.unpack(">HH", struct.pack(">f", value))


class FakeClient:
    def __init__(self, blocks):
        self.blocks = blocks

    def read(self, unit, address, count):
        result = self.blocks.get((unit, address, count))
        if result is None:
            raise AssertionError((unit, address, count))
        return tuple(result)


class MeterTests(unittest.TestCase):
    def test_huawei_grid_sign_and_counters(self):
        data = [0] * 23
        data[0] = 1
        for offset, raw in ((7, 1234), (9, 2345), (11, 3456),
                            (13, -850), (19, 4567), (21, 6789)):
            data[offset:offset + 2] = struct.unpack(">HH", struct.pack(">i", raw))
        sample = read_huawei(FakeClient({(1, 37100, 23): data}))
        self.assertEqual(sample.grid_power_w, 850)
        self.assertEqual(sample.grid_import_total_wh, 67890)
        self.assertEqual(sample.grid_export_total_wh, 45670)
        self.assertEqual((sample.grid_current_l1_a, sample.grid_current_l2_a,
                          sample.grid_current_l3_a), (12.34, 23.45, 34.56))

    def test_fronius_sunspec_integer_meter(self):
        first = [0] * 22
        first[1:4] = [123, 234, 345]
        first[4] = 0xFFFF  # 10^-1 A
        first[16] = 500
        first[20] = 0  # W
        energy = [0] * 17
        energy[0:2] = [0, 1234]
        energy[8:10] = [0, 5678]
        energy[16] = 0
        sample = read_fronius_gen24(FakeClient({
            (200, 40000, 2): (0x5375, 0x6E53),
            (200, 40002, 2): (1, 65),
            (200, 40069, 2): (203, 105),
            (200, 40071, 22): first,
            (200, 40107, 17): energy,
        }))
        self.assertEqual(sample.grid_import_total_wh, 5678)
        self.assertEqual(sample.grid_export_total_wh, 1234)
        self.assertEqual(sample.grid_power_w, 500)
        self.assertAlmostEqual(sample.grid_current_l1_a, 12.3)

    def test_fronius_sunspec_float_meter(self):
        first = [0] * 28
        for offset, value in ((2, 1.5), (4, 2.5), (6, 3.5), (26, -750.0)):
            first[offset:offset + 2] = float_words(value)
        energy = [0] * 10
        energy[0:2] = float_words(1000)
        energy[8:10] = float_words(2000)
        sample = read_fronius_gen24(FakeClient({
            (200, 40000, 2): (0x5375, 0x6E53),
            (200, 40002, 2): (213, 0),
            (200, 40004, 28): first,
            (200, 40062, 10): energy,
        }))
        self.assertEqual(sample.grid_power_w, -750)
        self.assertEqual(sample.grid_import_total_wh, 2000)
        self.assertEqual(sample.grid_current_l3_a, 3.5)

    def test_meter_offline_rejected(self):
        with self.assertRaises(ModbusError):
            read_huawei(FakeClient({(1, 37100, 23): [0] * 23}))


if __name__ == "__main__":
    unittest.main()
