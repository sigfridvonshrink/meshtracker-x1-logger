#!/usr/bin/env python3
# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
"""The X1's drive, read the way a computer does: files copied off the image with mtools, every sentence's checksum checked,
the fixes compared with the ones that went in (<image>.ref). The positions are made up."""
import csv, datetime, functools, glob, operator, os, shutil, subprocess, sys
import xml.etree.ElementTree as xml

img = sys.argv[1]
out = img + ".files"
shutil.rmtree(out, ignore_errors=True)
os.mkdir(out)
subprocess.run(["mcopy", "-s", "-i", img, "::*", out], check=True)


def degrees(text, half):
    d, m = divmod(float(text), 100)
    return (d + m / 60) * (-1 if half in "SW" else 1)


def fixes(path):
    """{UTC seconds: (latitude, longitude)} of the file's RMC sentences."""
    got = {}
    for line in open(path, "rb").read().split(b"\r\n")[:-1]:
        body, _, check = line[1:].partition(b"*")
        assert line[:1] == b"$" and int(check, 16) == functools.reduce(operator.xor, body), (path, line[:6])
        f = body.decode().split(",")
        if f[0] != "GNRMC": continue
        t = datetime.datetime.strptime(f[9] + f[1][:6], "%d%m%y%H%M%S").replace(tzinfo=datetime.timezone.utc)
        got[int(t.timestamp())] = degrees(f[3], f[4]), degrees(f[5], f[6])
    return got


got = {}
for f in sorted(glob.glob(os.path.join(out, "NMEA", "*.nmea"))):
    assert open(f, "rb").readline().startswith(b"$PX1LG,3,"), f
    got.update(fixes(f))
want = {int(t): (float(a), float(b)) for t, a, b in (l.split() for l in open(img + ".ref"))}
assert got.keys() == want.keys(), (len(got), len(want))
assert all(abs(got[t][0] - a) < 2e-7 and abs(got[t][1] - b) < 2e-7 for t, (a, b) in want.items())
# the GPX folder: the same tracks, each well-formed XML, with the same fixes
names = lambda folder: sorted(os.path.splitext(n)[0] for n in os.listdir(os.path.join(out, folder)))
assert names("GPX") == names("NMEA") and len(names("GPX")) > 1, (names("GPX"), names("NMEA"))
G = "{http://www.topografix.com/GPX/1/1}"
points = {}
for f in glob.glob(os.path.join(out, "GPX", "*.gpx")):
    root = xml.parse(f).getroot()
    assert root.tag == G + "gpx" and root.get("version") == "1.1" and [t.findtext(G + "name") + ".gpx" for t in root.findall(G + "trk")] == [os.path.basename(f)], f
    for p in root.iter(G + "trkpt"):
        assert [c.tag[len(G):] for c in p] == ["ele", "time", "sat", "hdop"], f
        points[int(datetime.datetime.fromisoformat(p.findtext(G + "time")).timestamp())] = float(p.get("lat")), float(p.get("lon"))
assert points.keys() == want.keys(), (len(points), len(want))
assert all(abs(points[t][0] - a) < 2e-7 and abs(points[t][1] - b) < 2e-7 for t, (a, b) in want.items())
log = list(csv.DictReader(open(os.path.join(out, "X1_battery.csv"), newline="")))
assert len(log) == 701 and log[0]["kind"] == "B" and [int(r["millivolts"]) for r in log[1:]] == list(range(4300, 3600, -1)), len(log)
assert log[1]["utc"] == "2026-12-23T04:26:40Z" and log[-1]["utc"] == "2026-12-23T16:05:40Z", (log[1]["utc"], log[-1]["utc"])
print(f"read back: {len(got)} fixes, the same as went in")
