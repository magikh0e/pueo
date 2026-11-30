# The bug detector

SubGHz → Bug Detector.

A wireless bug or a hot microphone gives itself away by not stopping. A key
fob keys up for a fifth of a second and is gone; a transmitter planted in a
room holds its carrier for as long as it is listening. So the thing worth
detecting is not a signal, it is a signal that stays, and that is the one
measurement the Freq Analyser does not make.

This screen makes it. It sweeps the same eighteen frequencies the rest of the
sub-GHz menu uses, 300 MHz to 925 MHz, reads the RSSI on each, and keeps a
clock on every one of them. A frequency that climbs above the threshold starts
its clock; if it drops back, the clock resets. Hold above the line for three
seconds without a break and the row is called: that is a carrier, not a burst.

## Reading it

Every frequency is a row, coloured by what its clock says:

- **Green** is quiet. Nothing above the threshold.
- **Yellow** is a signal that is up but has not held long enough yet. A fob
  press, someone's remote, a doorbell, all show yellow and fall back to green.
- **Red** is a bug: three seconds and still transmitting. A banner flashes
  across the top naming the strongest held frequency and its peak level.

Two views, because eighteen bars and eighteen labelled readings want different
room. **Bars** is the default and shows the live level as a coloured bar.
**List** drops the bars for a wider reading per row, the frequency, a word for
its state, and the dBm. Up switches to bars, Down to list. Right clears every
clock and every call, for when you have moved to a new room and want to start
the timing clean. The centre button leaves.

## The threshold

The line is **-65 dBm** on the bands at and above 350 MHz, and **-70 dBm**
below it, because the low bands sit on a higher noise floor here and a flat
-65 would call the band's own hum a bug. Three seconds is the hold. These are
chosen to catch a transmitter in the room with you, not one two floors down;
something faint and far is not usually the thing you are sweeping for.

Receive only. Nothing here transmits, so it runs under Stealth like the Freq
Analyser does.

## What it writes

When a frequency is first called, one row goes to the card, if you have SD
logging on for it. The master switch is Settings → SD Logging, and this
feature has its own row there, Bug Detector, both have to say yes. With both
on, a detection appends to `/logs/bugdetect.csv`:

    ms, freq_mhz, event, peak_dbm, dur_ms

the uptime in milliseconds, the frequency in MHz, the word `BUG`, the peak
level while it was held, and how long it had been up when it was called. One
row per episode: a carrier that drops and returns is a new row, not a second
entry on the first. If you have turned on JSON logging in settings, the same
rows go to `/logs/bugdetect.jsonl` with the fields named.

## Why it is its own screen

The Freq Analyser sweeps and shows levels, but it has no clock and no
alert: it is for finding which frequency a remote is on, and it holds a peak so
you can read it after the fact. It will show a bug as a tall steady bar, but it
will not tell you the bar has been tall for three seconds, which is the whole
point here.

The [jamming detector](jammers.md) also watches for a signal that stays, but it
is a different instrument: four common frequencies, a duty-cycle model, looking
for the broadband wall of noise a jammer puts up. A bug is the opposite shape,
a clean narrow carrier on any of the eighteen bands, so it wants its own
threshold and its own sweep rather than a corner of that one.
