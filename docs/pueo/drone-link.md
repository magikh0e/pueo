# The drone-link detector

Detect → Drone Link.

Drone Detector listens for Remote ID, which is what an aircraft is required to
broadcast about itself. This listens for the other thing a consumer drone puts
on the air, and the one that tells you someone is flying it right now: the
Wi-Fi link between the aircraft and its controller.

Most consumer drones carry that link on ordinary 802.11. The aircraft runs a
soft access point and the controller or the phone associates to it, so the
link beacons a BSSID and an SSID the same way a home router does, and the
traffic on it shows up as data frames between the two. This screen walks the
Wi-Fi channels and picks that out.

It transmits nothing. It does not associate, does not probe, and does not
touch the link it finds. That is the whole reason it sits in Detect next to
Surveillance rather than anywhere near the jammers: it tells you a link is up
and who made the radio, and leaves it alone.

## How it decides

Two kinds of evidence, neither of them proof on its own:

- **The OUI.** The first three bytes of the BSSID say who built the radio. A
  block the IEEE registry assigns to DJI, Parrot or Skydio is a drone maker.
  But an OUI says who made the radio, not that the thing is a drone, and DJI
  also makes gimbals and cameras, so an OUI on its own is only a maybe.
- **The SSID.** `TELLO-A1B2C3`, `Mavic Air`, `ANAFI-123456`: a drone names its
  own AP by convention. A convention is not an assignment, so this too is only
  a maybe on its own.

An OUI and an SSID agreeing on the same BSSID is a strong call, and so is
seeing a controller actually associated to the AP, because a live link is
better evidence than a lone beacon. A row carries `!` when the call is strong
and `?` when it rests on one kind of evidence.

The signatures live in `DroneLinkSignatures.h`, apart from the detector, for
the same reason Surveillance keeps its own: the OUI blocks and the naming
conventions go stale, the matching does not. `tools/check_dronelink.py`
re-resolves every OUI in that file against the IEEE registry, so a block that
was wrong, or that a vendor let go, is caught rather than shown to you.

## Reading it

Each link is three lines: the vendor, the strong/maybe mark and the SSID on
the first, with the channel and signal to its right; the BSSID on the second;
and the third saying whether a controller is associated, with how long ago the
link was last heard and how many frames have been seen. The newest sighting is
green, one gone quiet is grey. The first link found raises a one-shot banner,
once, and re-arms when the list empties, so a busy sky does not strobe.

What it cannot see is on the header rather than left to an empty list. A drone
on a licensed command-and-control link rather than Wi-Fi will not appear, and
neither will one whose radio uses a block the table does not carry. "Nothing
found" means "no recognised Wi-Fi control link", which is a narrower thing
than "no drones".
