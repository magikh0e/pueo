#pragma once
/* ─────────────────────────────────────────────────────────────────────────────
 * DroneLink — finding a drone's Wi-Fi control link, and listening only.
 *
 * Remote ID (DroneScan) is what an aircraft broadcasts about itself. This is
 * the other half: the 802.11 link between the aircraft and whoever is flying
 * it. A consumer drone runs a soft AP and the controller or phone associates
 * to it, so the link beacons a BSSID and an SSID like any router, and the
 * association shows up as data frames between the two.
 *
 * This walks the Wi-Fi channels in promiscuous mode and recognises that link
 * by the BSSID's OUI and the SSID's naming convention (DroneLinkSignatures.h),
 * and notes when a controller is actually associated. It transmits nothing,
 * associates with nothing and deauthenticates nothing, which is the whole
 * point of it being here rather than being a jammer: it tells you a link is
 * up and who made the radio, and does not touch it.
 *
 * What it cannot see is on screen rather than left to an empty list: a drone
 * on a licensed C2 link rather than Wi-Fi, or one whose radio uses a block not
 * in the table, will not appear. "Nothing found" means "no recognised Wi-Fi
 * control link", which is narrower than "no drones".
 * ──────────────────────────────────────────────────────────────────────────── */

#include <stdint.h>

namespace DroneLink {

void setup();
void loop();
void exit();

}  // namespace DroneLink
