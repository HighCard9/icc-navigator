"""Convert a local Navigator JSON export to a portable observation stream."""
import json
import math
import re
import sys
from pathlib import Path


def convert(report):
    events = report["movement_events"]
    ticks = report["movement_ticks"]
    end = next(e for e in reversed(events) if e["kind"] == "stop")
    reason = end["reason"]
    fault = re.search(r"Bridge fault (\d+)", reason)
    focus = re.search(r"foreground_pid=(\d+) wow_pid=(\d+)", reason)
    if fault:
        stop = "watchdog" if fault[1] == "2" else "bridge"
    elif focus and focus[1] == focus[2]:
        stop = "focus"
    else:
        stop = "other"
    start = ticks[0]["t"] if ticks else events[0]["t"]
    prev = start
    yield "NAV1"
    for t in ticks:
        if t["t"] < prev or not re.fullmatch("[A-Za-z_]+", t["state"]):
            raise ValueError("Invalid time or phase")
        prev = t["t"]
        xyz = t["pos"]
        pose = [*xyz, t["facing"], t.get("pitch", 0)]
        if len(xyz) != 3 or not all(map(math.isfinite, pose)):
            raise ValueError("Invalid pose")
        flags = sum(1 << i for i, key in enumerate(
            ("flying", "mounted", "casting", "channeling", "target_present"))
                    if t.get(key))
        yield " ".join(map(str, ["T", prev - start, t["state"], *pose, flags]))
    if end["t"] < prev:
        raise ValueError("Stop precedes last observation")
    yield f"S {end['t'] - start} {stop}"


if __name__ == "__main__":
    report = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8-sig"))
    print("\n".join(convert(report)))
