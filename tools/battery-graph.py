#!/usr/bin/env python3
# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
"""battery-graph -- docs/battery-when-new.png: how the X1's battery fills, and its voltage by charge beside Seeed's table (the one
Meshtastic's firmware has for the X1). From the two measured files in reference/."""
import csv, pathlib
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = pathlib.Path(__file__).resolve().parent.parent
SEEED = [3100, 3500, 3594, 3643, 3677, 3728, 3798, 3889, 4002, 4118, 4290]  # mV at 0, 10 ... 100 %
BLUE, ORANGE, AQUA, INK, GREY = "#257de0", "#f47230", "#00b894", "#191919", "#666666"


def rows(name): return [[float(x) for x in r] for r in list(csv.reader(open(ROOT / "reference" / name)))[1:]]


def plain(ax, title, x, xt, y, yt):
    ax.grid(color="#e6e6e6", lw=.8); ax.set_axisbelow(True); ax.tick_params(length=0)
    for side in ("top", "right", "left"): ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color("#bbbbbb")
    ax.set_xticks(x, [xt.format(v) for v in x]); ax.set_yticks(y, [yt.format(v) for v in y])
    ax.set_title(title, loc="left", weight="bold", fontsize=13, color=INK, pad=12)


charge = rows("charging_curve.csv"); logging = [(float(r[2]), 4320 if r[0] == "full" else int(r[0])) for r in csv.reader(open(ROOT / "reference/logging_curve.csv")) if r[0] != "mv"]
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11, "text.color": INK, "axes.labelcolor": GREY, "xtick.color": GREY, "ytick.color": GREY})
fig, (a, b) = plt.subplots(2, 1, figsize=(9, 11), dpi=130); fig.subplots_adjust(hspace=.4, left=.09, right=.96, top=.95, bottom=.06)
a.plot([r[1] / 60 for r in charge], [r[0] for r in charge], color=BLUE, lw=2.4)
for p, s, *_ in charge:
    if p in (20, 40, 60, 80, 90, 100):
        a.plot(s / 60, p, "o", ms=8, color=BLUE, mec="white", mew=2)
        a.annotate(f"{p:.0f} % · {s / 60:.0f} min", (s / 60, p), xytext=(1, 11) if p in (20, 100) else (-8, 7), textcoords="offset points", ha="right", fontsize=10)
plain(a, "MeshTracker X1, battery when new: charging from empty", range(0, 181, 30), "{}", range(0, 101, 20), "{} %")
a.set(xlim=(0, 192), ylim=(0, 112), xlabel="minutes on the cable, switched off")
b.plot([r[0] for r in charge[1:]], [r[2] / 1000 for r in charge[1:]], color=BLUE, lw=2.4)
b.plot([r[0] for r in logging], [r[1] / 1000 for r in logging], color=ORANGE, lw=2.4, ls=(0, (5, 2)))
b.plot(range(0, 101, 10), [v / 1000 for v in SEEED], color=AQUA, lw=2, ls=(0, (1.2, 1.4)), marker="s", ms=5)
b.text(22, 4.235, "charging, measured", weight="bold"); b.text(12, 3.84, "logging, measured", weight="bold"); b.text(45, 3.62, "Seeed's table", weight="bold")
plain(b, "Voltage at each charge: measured, and Seeed's table", range(0, 101, 20), "{} %", [3.2, 3.4, 3.6, 3.8, 4.0, 4.2, 4.4], "{:.1f} V")
b.set(xlim=(0, 102), ylim=(3.05, 4.5), xlabel="charge (measured: 0 % is the logger's switch-off at 3.30 V)")
fig.savefig(ROOT / "docs/battery-when-new.png", facecolor="white", metadata={"Software": None})
