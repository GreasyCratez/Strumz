# Strumz: design notes

Strumz is the seventh GreasyCratez instrument: a strum harp with chord keys, a strum plate that is always in tune, a
chord organ, a rhythm box and an auto bass. It is our own instrument, drawn and voiced in code, in the spirit of the
electronic strum harps of the 1980s. No samples, no copied artwork, no brand or product names in the plugin, the skin
or the programs.

## Why this instrument

* Nothing like it is in the OpenMPC catalog or among the SampleMods plugins (checked 2026-12-14). The closest is a
  MIDI chord tool, which makes no sound of its own.
* The sound is popular again: the classic strum harp was reissued in 2024, sample packs of it sell, a free MIDI
  "strum plate" effect came out in 2025 and hobby firmware turns small synths into strum harps. On the MPC it fits the
  way people already work: a chord on a pad, a Q-Link to strum.

## Sources

* Wikipedia, "Omnichord": https://en.wikipedia.org/wiki/Omnichord (the first model in 1981, 27 chord buttons, a
  touch-sensitive plate that plays a harp-like sound over about four octaves of the held chord's notes, so a stroke is
  always in tune; rhythm patterns and an auto bass; later models add chord memory).
* Muzines (magazine archive), review of the Omnichord: https://www.muzines.co.uk/articles/omnichord/5275 (36 chord
  buttons in three rows, major, minor and seventh; pressing buttons together for more chords; chord hold; a simple
  organ-like chord sound; rhythm patterns with sync start; auto bass; the strip's glissando; sustain and vibrato).
* Juno Daily, review of the 2024 reissue: https://www.juno.co.uk/junodaily/2024/08/07/suzuki-omnichord-om-108-review
  (the major chords laid out in fifths from left to right, more chord types from button combinations such as
  augmented, diminished and suspended, an instant-off, sync start and hold).

## What the sources say, and what we did with it

* **Chord keys.** Three rows of twelve, in fifths, with an off key. On the MPC's screen the rows become three tall
  columns (MAJOR, MINOR, SEVENTH), Db at the top, so the Q-Link columns stay vertical (the house rule). From the pads
  and keys, **Rows** mode gives each row an octave of notes (36-47 major, 48-59 minor, 60-71 seventh, repeating every
  three octaves).
* **Button combinations.** The sources say pressing buttons together gives more chords but none of them gives the
  full table. **Our reading:** major + minor on the same root = diminished, major + seventh = major 7th, minor +
  seventh = minor 7th, all three = augmented. **Root+Type** mode and **Chord Type** give fourteen types directly,
  including the suspended chords, for anyone who wants them without combinations.
* **The plate.** About four octaves of the chord's notes (Span, 1 to 4 octaves; Octave moves it). A stroke plays each
  string it crosses once; a jump of more than half the plate is taken as lifting the finger, so it moves without
  playing. The strings follow the chord, so the plate is always in tune (the BENT Plate jumper's Chromatic setting is
  the one way to break that, on purpose).
* **Harp sound.** The sources describe a bright plucked tone that decays; ours is a band-limited plucked tone with a
  closing filter (Plate), plus five voices of our own (Pluck, Bell, Glass, Celeste, Synth).
* **Chord sound.** A simple organ in the sources; ours is a soft organ plus five voices, voiced around middle C with
  common tones kept between chords.
* **Rhythm box and bass.** Twelve patterns written for this instrument in the plain styles such boxes offered (rock,
  slow rock, shuffle, swing, waltz, bossa, latin, disco, march, ballad) plus a boom-bap beat for the MPC. Sync start
  as in the sources: the rhythm starts with the first chord and, our reading, finishes the bar after you let go. OFF
  stops it at once (the instant-off). The bass vamps a line written for each pattern or walks with a lead-in to the
  next bar.
* **Chord memory.** The later models store chord sequences; on the MPC that is better done with the MPC's own
  sequencer, so ours is eight progressions built on the chord you hold, a bar a chord.
* **Clock.** Locked to the MPC's tempo and bar line while it plays (Clock: MPC), or its own Tempo (Free).

## BENT (REV GC-78)

Six bends and the Plate jumper, all off until Bend is on (bit-identical with Bend off, tested): Sag (dying batteries),
Stutter (the rhythm ROM skips), Ratchet (strings re-pluck), Crosstalk (the drums leak into the chord organ), Crush (a
starved clock), Drift (the divider wanders), Plate (Stock, Ninths, Chromatic). The board's mask is mustard and its
mascot a harp. GC-78 is provisional: the revision numbers of the family are kept in one list, and this one must be
checked against it before a release.

## Levels (house rule)

Every program rendered for 10 s with a held chord: RMS between -15 and -23 dBFS, peaks at most -1.1 dBFS, left and
right within 0.3 dB (tests/dsp_test.cpp prints the table). The harp has a gentle leveller so a full stroke of the
Pluck voice does not jump out; low strings are trimmed a little so the stereo spread stays even.

## CPU

0.86 % of one desktop core in the busiest case (every string ringing, fast strums, 44.1 kHz); host_sim averages
0.49 %. No allocation, locks or I/O in process(); tables are built when the plugin loads.

## Look

A control panel, not a pedal: a warm charcoal deck, bone print and one accent colour (marigold) for whatever is lit.
Choice lists are drawn as keys, never the MPC's menu overlay. The strum plate is a tall strip with octave lines; its
marker is a 21-frame film strip (160 x 8064 px, under the 8192 px texture limit).
