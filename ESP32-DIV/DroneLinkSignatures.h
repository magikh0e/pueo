#pragma once
/* ─────────────────────────────────────────────────────────────────────────────
 * Drone-link signatures — what the control-link detector looks for.
 *
 * This is the stale-prone half of DroneLink, kept out of DroneLink.cpp for the
 * same reason Spotter keeps SpotterSignatures.h: vendors buy new OUI blocks
 * and rename products, the matching logic does not.
 *
 * Everything here is passive. A consumer drone's Wi-Fi control link is an
 * ordinary 802.11 link: the aircraft runs a soft AP and the controller or
 * phone associates to it. The AP beacons its BSSID and SSID to anybody in
 * range, exactly as any router does. This table is how those beacons, and the
 * data frames on the link, get recognised as a drone rather than a doorbell.
 *
 * Two kinds of evidence, and neither is proof on its own:
 *
 *   OUI       the first three bytes of the BSSID, matched against blocks the
 *             IEEE registry assigns to a drone maker. An OUI says who built
 *             the radio, not that the thing is a drone -- DJI also makes
 *             gimbals and cameras -- so a lone OUI is Likely, never Strong.
 *
 *   SSID      a naming convention, not an assignment. "TELLO-A1B2C3" is what
 *             a Tello calls its AP, but nothing stops a laptop being named
 *             the same, so this too is Likely on its own.
 *
 * An OUI and an SSID agreeing on the same BSSID is Strong, and so is seeing a
 * controller actually associated to the AP: a live link is better evidence
 * than a lone beacon. DroneLink.cpp promotes on that basis, the same way
 * Spotter does.
 *
 * Sources, so a future reader can re-check rather than trust. Every OUI below
 * was resolved against the IEEE MA-L registry (standards-oui.ieee.org/oui/
 * oui.csv, the copy tools/check_oui_registry.py caches) and carries the
 * assignee the registry names:
 *
 *   SZ DJI TECHNOLOGY        04:A8:5A 0C:9A:E6 34:D2:62 48:1C:B9 4C:43:F6
 *                            58:B8:58 60:60:1F 88:29:85 8C:58:23 E4:7A:2C
 *   DJI BAIWANG TECHNOLOGY   34:91:F0 9C:5A:8A C8:A1:62 EC:72:F7
 *   PARROT SA                00:12:1C 00:26:7E 90:03:B7 90:3A:E6 A0:14:3D
 *   Skydio Inc.              38:1D:14
 *
 * Deliberately left out: DJI's Osmo (20:1F:55) and Ronin (F8:40:68) blocks.
 * Those are gimbals and pocket cameras, which also raise a soft AP, and
 * reporting one as a drone overhead would be wrong in the way that matters.
 * The registry held no Yuneec, Hubsan or Autel Robotics block at the time of
 * writing; Autel's networking namesake (Beijing Autelan) is a different
 * company and is not a drone maker, so its blocks are not here.
 *
 * check_dronelink.py re-resolves every OUI against the cached registry.
 * ──────────────────────────────────────────────────────────────────────────── */

#include <stddef.h>
#include <stdint.h>

namespace DroneLink {

/* Likely on its own; two agreeing is Strong. Same meaning as Spotter::Conf,
 * kept separate so this table owns its own vocabulary. */
enum class Conf : uint8_t { Likely = 0, Strong };

struct OuiSig {
  uint8_t     oui[3];
  const char* vendor;
};

struct NameSig {
  const char* prefix;   // matched case-insensitively against the SSID
  const char* vendor;
};

/* BSSID OUIs assigned to a drone maker. */
constexpr OuiSig kOuiSigs[] = {
  { { 0x04, 0xA8, 0x5A }, "DJI" },
  { { 0x0C, 0x9A, 0xE6 }, "DJI" },
  { { 0x34, 0xD2, 0x62 }, "DJI" },
  { { 0x48, 0x1C, 0xB9 }, "DJI" },
  { { 0x4C, 0x43, 0xF6 }, "DJI" },
  { { 0x58, 0xB8, 0x58 }, "DJI" },
  { { 0x60, 0x60, 0x1F }, "DJI" },
  { { 0x88, 0x29, 0x85 }, "DJI" },
  { { 0x8C, 0x58, 0x23 }, "DJI" },
  { { 0xE4, 0x7A, 0x2C }, "DJI" },
  { { 0x34, 0x91, 0xF0 }, "DJI" },
  { { 0x9C, 0x5A, 0x8A }, "DJI" },
  { { 0xC8, 0xA1, 0x62 }, "DJI" },
  { { 0xEC, 0x72, 0xF7 }, "DJI" },
  { { 0x00, 0x12, 0x1C }, "Parrot" },
  { { 0x00, 0x26, 0x7E }, "Parrot" },
  { { 0x90, 0x03, 0xB7 }, "Parrot" },
  { { 0x90, 0x3A, 0xE6 }, "Parrot" },
  { { 0xA0, 0x14, 0x3D }, "Parrot" },
  { { 0x38, 0x1D, 0x14 }, "Skydio" },
};
constexpr size_t kOuiSigCount = sizeof(kOuiSigs) / sizeof(kOuiSigs[0]);

/* SSID prefixes a consumer drone gives its own AP. Case-insensitive. */
constexpr NameSig kNameSigs[] = {
  { "TELLO-",  "Tello" },
  { "RMTT-",   "Tello" },     // RoboMaster TT, the EDU Tello
  { "Mavic",   "DJI" },
  { "Phantom", "DJI" },
  { "Spark-",  "DJI" },
  { "DJI-",    "DJI" },
  { "DJI_",    "DJI" },
  { "ANAFI-",  "Parrot" },
  { "Bebop",   "Parrot" },
  { "Disco-",  "Parrot" },
  { "Autel_",  "Autel" },
  { "Autel-",  "Autel" },
  { "Hubsan",  "Hubsan" },
};
constexpr size_t kNameSigCount = sizeof(kNameSigs) / sizeof(kNameSigs[0]);

}  // namespace DroneLink
