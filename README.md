# Strumz

Strumz is a strum-harp instrument for standalone Akai MPCs. Pick a chord on the pads, on the MPC keys or on the screen,
then sweep the strum plate (on the screen or with a Q-Link) across it: every string on the plate is a note of the chord,
so whatever you strum is in tune. Under the harp, a soft chord organ holds the chord, a rhythm box plays along locked to
the MPC's clock, and an auto bass vamps or walks between the chords. Every sound is made on the MPC: no samples.

It is our own instrument in the spirit of the 1980s electronic strum harps (the "touch plate and chord buttons" kind).
Not affiliated with or endorsed by the makers of any of them.

![Strumz, PLAY page](docs/skin-preview/Strumz%20-%20PLAY%20(screen).png)

Demo (made from the factory programs, nothing added after): [docs/demo/strumz-demo.mp3](docs/demo/strumz-demo.mp3)

**Status:** 0.2.2 (2026-12-21) only adds the Sounds mode tile and Track Edit icon to 0.2.1, which was tried on an MPC Key 61 (firmware 3.11.0.12); 0.2.2 itself has not been on an MPC. 0.2.1 (2026-12-19): the strum plate jumps to your finger.

0.2.0 (2026-12-14): the skin is now the instrument itself (an ivory strum harp, baked in Blender, with
live keys, knobs and strum plate; sound and Q-Links unchanged). Built and tested offline 2026-12-14 (DSP tests pass,
host_sim PASS, validator 0 errors / 0 warnings, desktop snapshot ok). Tried on an MPC Key 61 (firmware 3.10.1.12).
First public release.

## Requirements

* An MPC with MPC OS 3.10.1 or later (32-bit and 64-bit MPCs both have a build).
* On the MPC, set **Preferences > Enhancements (Beta) > Enable Enhancements** and **External Plugin Support**.
* Strumz is an instrument, so it runs as a plugin program; the MPC Sample does not load instruments.

## Install

1. Copy the folder `GreasyCratez - VST - Strumz` into the folder `VST2 Plugins` at the root of an MPC drive.
2. Restart the MPC.
3. Make a plugin program: **External VST Plugins > GreasyCratez > Strumz**. It opens on **Front Porch**, which plays on
   its own as soon as you pick a chord.

## Playing it

* **Pick a chord** with the 37 chord keys on the PLAY page (12 majors, 12 minors, 12 sevenths, in fifths from Db at the
  top, and OFF), or from the pads and keys. OFF stops the chord, the harp and the rhythm at once.
* **Strum** with the tall plate on the PLAY page (low at the bottom, high at the top), with the first Q-Link of the
  second column, or with the mod wheel (CC 1) on a MIDI keyboard. The plate jumps to wherever your finger comes down, so
  you can sweep off the top and come straight back in from the bottom. A sweep plays every string it crosses; putting
  your finger down somewhere else plays just the string it lands on.
* **Auto Strum** plays the plate for you in time (up, down, up and down, a roll, or random strings) at the note value
  set by **Strum Rate**. **Pad Strum** rolls the chord each time you press a pad.
* **Hold** keeps the chord after you let go, the way the chord-hold button on the old strum harps does.

### What the pads and keys play (Keys)

* **Rows** (default): three octaves of keys work like the three rows of chord buttons. MIDI notes 36 to 47 play major
  chords, 48 to 59 minor and 60 to 71 seventh, on the root of the note you press (and again every three octaves). Hold
  the same root in two rows for more chords: major + minor = diminished, major + seventh = major 7th, minor + seventh =
  minor 7th, all three = augmented.
* **Root+Type**: any note gives its root; **Chord Type** on the STRUM page gives the chord (14 types, from major to
  m7b5).
* **Held**: the chord is the notes you hold, played from the lowest. With Hold on, notes you add join the chord.

The newest note decides the root, so you can change chords without letting go.

## The rhythm box and the bass

* **Rhythm**: Stop, **Sync** (starts with your first chord and stops at the end of the bar after you let go, or at
  once with OFF) or Run. **Clock**: MPC follows the MPC's tempo and bar while it plays (and Tempo when it is stopped);
  Free always uses Tempo.
* **Pattern**: Rock, Rock 2, Slow Rock, Shuffle, Swing, Waltz, Bossa, Latin, Disco, Boom Bap, March, Ballad. Swing
  adds swing on top.
* **Bass**: Off, Vamp (a bass line written for each pattern, on the chord's root, fifth and third) or Walk (root,
  third, fifth, then a lead-in a half step below the next bar's root).
* **Progression** (chord memory): Off, or one of eight progressions built on the chord you hold, a bar a chord
  (I-V-vi-IV, I-vi-IV-V, I-IV-V-IV, ii-V-I-VI, 12-Bar, i-VI-III-VII, i-iv-v-i, I-bVII-IV-I). Change the chord and
  the progression moves to the new key.

## Sounds

* **Harp Voice**: Plate (the bright plucked tone), Pluck (a plucked string), Bell, Glass, Celeste, Synth.
  **Harp Tone** brightens it, **Sustain** sets how long a string rings.
* **Chord Voice**: Organ, Reed, Strings, Pipe, Mellow, Choir, with **Chord Tone**, **Attack** and **Release**.
* **Vibrato**, **Width** (stereo spread of the strings) and **Level**. **Span** (1 to 4 octaves), **Octave** and
  **Roll** (how fast a pad strum rolls) shape the plate.

## Pages and Q-Links

The Q-Links read in columns, top to bottom, like the four knobs on the MPC (Q-Links 13, 9, 5, 1 are the first column).

| Page | Column 1 | Column 2 | Column 3 | Column 4 |
|---|---|---|---|---|
| PLAY | Chord, Hold | Strum, Sustain, Vibrato | Tempo, Pattern, Rhythm, Bass | Harp, Chord, Drum, Bass Vol |
| SOUND | Harp Vol, Harp Tone, Sustain, Harp Voice | Chord Vol, Chord Tone, Attack, Chord Voice | Release, Width, Level, Vibrato | |
| RHYTHM | Tempo, Swing, Rhythm, Clock | Drum Vol, Pattern | Bass Vol, Bass, Progression | |
| STRUM | Auto Strum, Strum Rate | Octave, Roll, Span, Pad Strum | Keys, Chord Type | |
| BENT | Sag, Stutter, Ratchet, Crosstalk | Crush, Drift, Plate, Bend | | |

Program mode Q-Links: Strum, Chord, Sustain, Harp Vol / Chord Vol, Drum Vol, Bass Vol, Tempo / Pattern, Auto Strum,
Harp Voice, Chord Voice / Hold, Rhythm, Swing, Level.

## Programs

20 programs: Front Porch (the default), Dream Pop, Lo-Fi Lullaby, Bossa Sunset, Boom Bap Strum, Cartoon Shuffle, Jazz
Lounge, Disco Glitter, Chord Memory, Twelve Bar, Campfire, Toy Parade, Harp Only, Choir Keys, Latin Night, Slow Dance,
and four bent ones: Bent: Dead Batteries, Bent: Broken Box, Bent: Glass Rain, Bent: Ring Circuit. A program never
picks a chord for you: it waits for yours.

## BENT

The BENT page (REV GC-78) is the family's circuit-bent board: six bends and a 3-way jumper, all off until you flip
**Bend**. With Bend off the sound is bit-for-bit the same as without the page.

* **Sag**: the batteries are dying: pitch and level sag when you play, and come back.
* **Stutter**: the rhythm ROM skips and repeats steps.
* **Ratchet**: strings re-pluck themselves in fast repeats.
* **Crosstalk**: the drums leak into the chord organ, which pumps with the beat.
* **Crush**: a starved clock crushes the whole output.
* **Drift**: the divider wanders out of tune, string by string.
* **Plate**: Stock, Ninths (the plate adds the 9th) or Chromatic (every semitone: no longer always in tune).

## CPU

On a desktop PC the busiest case (every string ringing, fast strums, 44.1 kHz) takes 0.86 % of one core; host_sim's
default run averages 0.49 %. That is the PC's figure, not the MPC's.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Building

`python tools/build_all.py` (DSP tests, demo, skin and previews, native + arm32 + arm64, validator, host_sim, zip),
with Akai's MPC Plugin SDK; see the comments at the top of that file. On Linux, `tools/check_linux.sh` adds the
sanitizer checks.

## Licence

MIT, Copyright (c) 2026 GreasyCratez. Fonts: OFL (`tools/fonts/`). All DSP and every sound is original and made in
code; no samples are shipped.

## Changes

* 0.2.2 (2026-12-21): Sounds mode tile and Track Edit icon added. Sound, parameters and Q-Links unchanged. 0.2.2 only adds the tile and icon to 0.2.1, which was tested on the MPC Key 61.
* 0.2.1 (2026-12-18): the strum plate tracks your finger from where it touches (it was a drag control that moved from
  where the cursor had been left). A new touch sounds the string it lands on. New parameter at the end, "Strum X"
  (the finger's sideways position, needed by the screen control; it does not change the sound).
* 0.2.0 (2026-12-14): first public release. New skin: the strum harp itself (3D bake, chord keys in three rows of twelve). Skin only.
* 0.1.0 (2026-12-14): first build (internal test build, never released).
