#!/usr/bin/env python3
"""Every drone OUI belongs to the vendor the label names, and the menu wires up.

DroneLink reports "DJI" or "Parrot" on a screen somebody reads to decide
whether a drone's control link is overhead. The OUI is the claim, and the
only authority for it is the IEEE registry. This re-resolves every OUI in
DroneLinkSignatures.h against the cache tools/check_oui_registry.py keeps,
and checks that the feature is actually reachable from the Detect menu.

    python tools/check_oui_registry.py --fetch   (first, to populate the cache)
    python tools/check_dronelink.py

Reads source and the cache; needs no board.
"""
import csv
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SIGS = ROOT / "ESP32-DIV" / "DroneLinkSignatures.h"
INO = ROOT / "ESP32-DIV" / "ESP32-DIV.ino"
CACHE = Path(__file__).resolve().parent / ".oui-cache.csv"

# Which registry assignees count as which label. A label may map to several
# organisations (DJI has subsidiaries); the OUI must resolve to one of them.
VENDOR_ORG = {
    "DJI": ("dji",),
    "Parrot": ("parrot",),
    "Skydio": ("skydio",),
}

OUI = re.compile(
    r"\{\s*\{\s*0x([0-9A-Fa-f]{2})\s*,\s*0x([0-9A-Fa-f]{2})\s*,"
    r"\s*0x([0-9A-Fa-f]{2})\s*\}\s*,\s*\"([^\"]+)\"\s*\}")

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


def load_registry():
    reg = {}
    with CACHE.open(encoding="utf-8", errors="replace") as fh:
        for row in csv.reader(fh):
            if len(row) >= 3 and len(row[1]) == 6:
                reg[row[1].upper()] = row[2]
    return reg


def main():
    text = SIGS.read_text(encoding="utf-8")
    entries = OUI.findall(text)
    ok("signatures parse", len(entries) >= 15, "found %d OUIs" % len(entries))

    if not CACHE.exists():
        print("\n  cache missing: run  python tools/check_oui_registry.py --fetch")
        print("  (OUI resolution skipped)")
    else:
        reg = load_registry()
        for a, b, c, vendor in entries:
            oui = (a + b + c).upper()
            org = reg.get(oui)
            want = VENDOR_ORG.get(vendor)
            if want is None:
                ok("%s label known" % oui, False, "no org mapping for '%s'" % vendor)
                continue
            if org is None:
                ok("%s in registry" % oui, False, "unassigned block labelled %s" % vendor)
                continue
            ok("%s is %s" % (oui, vendor), any(w in org.lower() for w in want),
               "registry says '%s'" % org)

    # The feature has to be reachable, not just compiled.
    ino = INO.read_text(encoding="utf-8")
    ok("menu lists Drone Link", '"Drone Link"' in ino)
    ok("count bumped to 4", "other_NUM_SUBMENU_ITEMS = 4" in ino)
    ok("dispatch launches DroneLink", "DroneLink::setup" in ino)

    print()
    if FAILED:
        print("FAILED: %d of %d" % (len(FAILED), CHECKS))
        return 1
    print("%d checks passed" % CHECKS)
    return 0


if __name__ == "__main__":
    sys.exit(main())
