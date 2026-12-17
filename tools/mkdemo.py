#!/usr/bin/env python3
"""Demo history for the harness and the screenshots: the story of the mock-ups.
Port 3 of the 9300-8i collects link errors since 6 days, the 9300-8i reset on day -2 at
22:41, a RAID 5 consistency check finished on day -3, older alerts are resolved.
usage: mkdemo.py VAR_DIR"""
import json, math, sys, time
from pathlib import Path

var = Path(sys.argv[1])
(var / "history").mkdir(parents=True, exist_ok=True)
now = int(time.time())
day0 = now - now % 86400 + time.timezone   # local midnight (approximately)
HBA, RAID = "0000:01:00.0", "0000:02:00.0"


def at(days_ago, hh, mm):
    return int(day0 - days_ago * 86400 + hh * 3600 + mm * 60)


# temperatures: 24 h, every 5 min
rows = []
for i in range(288, 0, -1):
    t = now - i * 300
    x = (288 - i) / 288.0
    rows.append(f"{t},{HBA},{round(55 + 4 * math.sin(x * math.pi) + 0.3 * math.sin(i))}")
    rows.append(f"{t},{RAID},{round(67 + 6 * math.sin(x * math.pi * 0.9) + 0.3 * math.cos(i))}")
(var / "history/temps.csv").write_text("\n".join(rows) + "\n")

# per-hour counters of the HBA's ports for 7 days: port 3 gets worse every day
rows = []
per_day = {6: 10, 5: 18, 4: 60, 3: 140, 2: 330, 1: 380, 0: 260}
start = now - now % 3600 - 7 * 86400
for h in range(7 * 24):
    t = start + h * 3600
    d = (now - t) // 86400
    for phy in range(8):
        inv = disp = ls = rp = 0
        if phy == 3:
            base = per_day.get(int(d), 0) / 24.0
            inv = int(base * (0.7 + 0.6 * ((h * 7) % 10) / 10))
            disp = int(inv * 0.95)
            ls = 1 if h % 37 == 0 else 0
        if phy == 2 and h == 50:
            inv, disp = 2, 1
        rows.append(f"{t},{HBA},{phy},{inv},{disp},{ls},{rp}")
(var / "history/phy-hours.csv").write_text("\n".join(rows) + "\n")


def ev(t, sev, code, card, name, **p):
    return {"t": t, "sev": sev, "code": code, "card": card, "cardName": name, "params": p}


H, R = "SAS 9300-8i", "MegaRAID 9361-8i"
events = [
    ev(at(4, 9, 18), "warn", "link_errors", HBA, H, phy=3, rate=64, threshold=50, connector="C0", bay="sdd", first=True),
    ev(at(3, 4, 30), "ok", "cc_done", RAID, R, vd=0, type="RAID5", errors=0),
    ev(at(1, 22, 41), "warn", "ctl_reset", HBA, H, source="kernel", count=1, at=at(1, 22, 41), unreachable=8),
    ev(at(0, 3, 0), "info", "firmware_newer", HBA, H, component="firmware", installed="16.00.10.00", latest="16.00.12.00"),
    ev(now - 3 * 3600, "warn", "link_rate", HBA, H, phy=3, rate=212, threshold=50),
]
(var / "events.json").write_text(json.dumps(events, indent=1))


def alert(id_, rule, sev, card, name, since, **p):
    return {"id": id_, "rule": rule, "sev": sev, "card": card, "cardName": name, "since": since, "last": now, "ack": False, "params": p}


def resolved(rule, sev, card, name, start, minutes, **p):
    return {"id": f"{rule}:{card}:{start}", "rule": rule, "sev": sev, "card": card, "cardName": name, "since": start,
            "end": start + minutes * 60, "duration": minutes * 60, "params": p}


alerts = {
    "active": [
        alert(f"link:{HBA}:3", "link_errors", "warn", HBA, H, at(4, 9, 18), phy=3, rate=212, threshold=50, connector="C0", bay="sdd"),
        alert(f"reset:{HBA}", "ctl_reset", "warn", HBA, H, at(1, 22, 41), source="kernel", count=1, at=at(1, 22, 41), unreachable=8),
    ],
    "resolved": [
        resolved("temperature", "warn", RAID, R, at(9, 16, 4), 14, temp=87, warn=85, crit=95),
        resolved("cache_protection", "info", RAID, R, at(13, 3, 10), 38, state="Learning", model="CVPM02", learn=True),
        resolved("pcie_reduced", "warn", HBA, H, at(24, 19, 47), 72, gen=3, width=4, maxGen=3, maxWidth=8),
        resolved("vd_degraded", "crit", RAID, R, at(41, 8, 22), 580, vd=0, type="RAID5", state="Dgrd", pd="252:2"),
        resolved("pd_failed", "crit", RAID, R, at(41, 8, 21), 581, slot="252:2", state="Failed"),
        resolved("temperature", "warn", RAID, R, at(59, 22, 15), 9, temp=86, warn=85, crit=95),
    ],
}
# oldest first, as the monitor appends them
alerts["resolved"].reverse()
(var / "alerts.json").write_text(json.dumps(alerts, indent=1))
(var / "persist.json").write_text(json.dumps({"cards": {HBA: {"name": H, "kind": "hba", "resets": 1, "lastSeen": now},
                                                         RAID: {"name": R, "kind": "raid", "lastSeen": now}},
                                               "fwCheck": at(0, 3, 0), "fwCheckResult": "ok",
                                               "fwNotified": {f"{HBA}/firmware/16.00.12.00": True}}))
