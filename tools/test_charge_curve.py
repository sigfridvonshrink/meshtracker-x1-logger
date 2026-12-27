#!/usr/bin/env python3
# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
"""The new X1's charging and logging curves, the same in the measured file, the firmware and the app."""
import csv, pathlib, re, unittest

HERE = pathlib.Path(__file__).resolve().parent.parent


def numbers(path, name):
    return [int(x) for x in re.findall(r"\d+", re.search(name + r"\b[^={]*=\s*(?:intArrayOf\(|\{)([\d,\s]+)", (HERE / path).read_text())[1])]


class Same(unittest.TestCase):
    # TST-curve_same_in_all_three: The seconds and voltages of the new X1's curve are the same in the measured file, the firmware and the app. Verifies RUL-curve_same_as_seed, RUL-log_curve_seed.
    def test_all_three(self):
        with open(HERE / "reference/charging_curve.csv") as f:
            rows = list(csv.DictReader(f))
        s = [int(r["seconds"]) for r in rows]
        v = [255] + [int((int(r["cable_mv"]) - 3300) / 10 + 0.5) for r in rows[1:]]  # the plug's own second is no voltage of the curve
        self.assertEqual(len(s), 51)
        for path in ("firmware/src/core/battery.h", next((HERE / "app/src/main").rglob("ChargingCurve.kt")).relative_to(HERE)):
            self.assertEqual(numbers(path, "NEW_S"), s, path); self.assertEqual(numbers(path, "NEW_V"), v, path)

    def test_logging(self):
        with open(HERE / "reference/logging_curve.csv") as f:
            rows = list(csv.DictReader(f))
        left = [round(float(r["hours_left"]) * 1000) for r in rows]
        app = next((HERE / "app/src/main").rglob("Learning.kt")).relative_to(HERE)
        self.assertEqual(numbers(app, "FRESH_H"), left[:-1]); self.assertIn(f"FRESH_FULL = {left[-1]}\n", (HERE / app).read_text())
        self.assertEqual(numbers("firmware/src/core/battery.cpp", "NEW_P"), [int(100 * h / left[-1] + 0.5) for h in left])


if __name__ == "__main__": unittest.main()
