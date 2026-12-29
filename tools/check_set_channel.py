#!/usr/bin/env python3
"""Every channel change goes through the checked helper.

esp_wifi_set_channel returns an esp_err_t that every caller here used to
throw away. It fails when the softAP has an associated client, among other
cases, so a feature that hops or targets a channel could silently stay where
it was. wifiSetChannel (utils.cpp) wraps the call, logs the failure and hands
the error back.

    python tools/check_set_channel.py

Reads source; needs no board.

What it asserts
---------------
The raw esp_wifi_set_channel appears in exactly one place, its definition in
utils.cpp. Every other channel change calls wifiSetChannel.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SKETCH = ROOT / "ESP32-DIV"

CHECKS = 0
FAILED = []


def ok(name, cond, detail=""):
    global CHECKS
    CHECKS += 1
    if cond:
        print("  ok    %s" % name)
    else:
        print("  FAIL  %s%s" % (name, ("  -- " + detail) if detail else ""))
        FAILED.append(name)


def main():
    raw = {}
    for p in sorted(SKETCH.glob("*.cpp")) + sorted(SKETCH.glob("*.h")):
        n = p.read_text(encoding="utf-8").count("esp_wifi_set_channel(")
        if n:
            raw[p.name] = n

    # utils.cpp holds the one wrapper; nothing else calls the raw function.
    ok("raw call only in utils.cpp", set(raw) <= {"utils.cpp"},
       "raw esp_wifi_set_channel in: %s" % ", ".join(sorted(set(raw) - {"utils.cpp"})))
    ok("utils.cpp defines the wrapper once", raw.get("utils.cpp", 0) == 1,
       "found %d" % raw.get("utils.cpp", 0))

    callers = 0
    for p in sorted(SKETCH.glob("*.cpp")):
        callers += p.read_text(encoding="utf-8").count("wifiSetChannel(")
    # One of the wifiSetChannel hits is the definition's own name in utils.cpp.
    ok("callers go through wifiSetChannel", callers >= 19,
       "found %d" % callers)

    print()
    if FAILED:
        print("FAILED: %d of %d" % (len(FAILED), CHECKS))
        return 1
    print("%d checks passed" % CHECKS)
    return 0


if __name__ == "__main__":
    sys.exit(main())
