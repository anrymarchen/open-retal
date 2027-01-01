# Sound

Read from our copy (X.EXE v2) on 2026-12-29. The release of March 1991 has another driver: docs/releases.md. Addresses in X.EXE are offsets in the program
image (file offset - 0x200).

## Where it is

- The whole sound system is one program inside `RETAL.00`, entry 15 (7,957 bytes unpacked): the
  driver, the songs and the effects. X.EXE has no sound data and calls it through one far pointer
  (`ds:FD70`, 38 places), with the command in AH.
- Devices it knows, by bit: 01 PC speaker, 10 AdLib (OPL2), 20 MT-32 (MIDI). The game takes MT-32
  if it answers, which is why a plain DOSBox set-up sounds wrong; `emulator/play.cmd` turns MIDI
  off and gets AdLib. **We play the AdLib version.**

## Driver commands (AH)

| AH | Does |
|---|---|
| 0 | silence |
| 3 | music volume (AL) |
| 4 | tick: the game's timer calls it 500 times a second (PIT divisor 0952h) |
| 6 | pick a device (AL = allowed bits, we send 10h); returns the bit in DL |
| 7 | start song AL (0..5) |
| 8 | start effect AL (0 = stop). DL = channel 0 or 1; DL = 80h is channel 0 at volume DH |
| A | which effect is playing on channel DL |
| C | AL = 0 turns effects off (Q key), FFh on |
| D | engine period DX for channel AL |
| E | tone of the effect on channel AL from DL (the warning tone) |

## What triggers what

Channel 0 carries outside sounds, channel 1 the cockpit's.

| Effect | Sound | Trigger (address) | Channel |
|---|---|---|---|
| 0, 1 | nothing (0 stops the channel); wind without engine above height 80 | view 12 and up, or outside view at zero throttle (4297) | 0 |
| 2, 3 | engine: outside, cockpit | every frame (4263) | 0 |
| 4 | missile warning tone | an incoming missile close by (366A, 38D1) | 1 |
| B, C, D | explosion: far, middle, near | every explosion (41D9) but a burning plane's own | 0 |
| F | short beep | toggles (Q, X, I, .) and messages (A1BB) | 1 |
| 10 | click | views, display pages, gear, flaps, brakes, autopilot, level, HUD, ECM, stealth, radar range, target search, full throttle, arming the seat (9F1F); not when the switch does not work | 1 |
| 11 | next weapon | Enter (9FCB) | 1 |
| 12 | target locked | a new lock (96D5) | 1 |
| 13 | cannon | fire with the cannon (3A05) | 1 |
| 14 | chaff, flare | release (3F03) | 1 |
| 15 | missile launch | fire with a missile (3A5B) | 1 |
| 1A | rolling | on the ground at speed (95D5) | 1 |
| 1B | alarm | fatal damage, FC97 bit 80h: eject (430B) | 1 |
| 1C, 1D, 1E | end of flight | crash; nuked, code 12; anything else, ejection included (F91A) | 0 |

Not identified, and not played by us: 16 and 17 (CF45, a mission event), 18 and
19 (D2E4, seems to compare aircraft positions).

- **Engine** (4263): only while channel 0 plays nothing above effect 3. Cockpit (views 0..3, 10,
  11): effect 3, period = (87Fh + 2 * load - 2 * throttle) * 4; zero throttle stops it. Views 4..9:
  effect 2, period = (39Dh + 2 * load - throttle) * 4. Load is AC76 (10 = 1 g), throttle B563.
- **Explosions** (41D9): d = squared distance / 65536; cannon hits double it, the third kind
  multiplies it by 8. From d = 1024 on, silent. d above 511 counts as 511. Volume =
  NOT (((d / 2) AND FFh) / 4). Effect D from volume ECh, C from D7h, else B.
- **Warning tone**: only while channel 0 plays nothing from 6 up and channel 1 nothing above 4; not
  in view 12 and up. Tone = the missile's angle error (under 7Eh) / 2.
- **Alarm** (42CC): asked for in every frame while fatally hit. Starting it clears 4250h, and then 424B starts
  no other cockpit sound; only the pilot leaving the plane sets it again (A106). So nothing cuts it off.
- **Q** (A153) goes round three settings: all sound, no engine, no effects and no engine.

## Songs

| Song | Where the original starts it |
|---|---|
| 0 | at start-up (C5) |
| 1 | after the logo (E4), until the main menu; enrolling after a pilot's file was closed (F6C2) |
| 2 | the main menu after the opening, a quick mission, a new pilot's enrolment, or mission control (D79A). Its other pages, and back (D7BE), change nothing |
| 3 | mission control: from the main menu (7594, its key 7), after a mission (F6CF), after songs 4 and 5 (880B, 8821) |
| 4 | a promotion (879A) |
| 5 | the end of Europe's war (93EE); after a flight it goes on through the debriefing |

A song goes on until another starts. A flight has none, and the outcome screen has a short tune, an effect
(F91A): 1C after a crash, 1D when nuked, 1E for the rest.
The volume of song 1 rises by screen (DDh to 1EEh): A0 title and credits, B4 mountain, C8 command room,
DC enrolment, F0 from then on. Measured from the driver's output, that is 3.5 dB a step, five times in all.
Read from the code and played by the player's own driver (2026-12-30).

## How we play it

The C version runs the driver from the player's own `RETAL.00` in a small 8086 interpreter and
feeds the chip writes to an OPL2 emulator of our own. Songs and effects are therefore the
original's, and their format never had to be decoded. No game data is in the repository and no
library was added. Files: `native/src/sound/`.

| Part | Job |
|---|---|
| `events.h` | what the game reports: kind, place, speed, start or stop |
| `logic.c` | the original's rules above: events in, driver commands out (tested without files or a device) |
| `i8086.c`, `driver.c` | run the player's driver |
| `opl.c` | the FM chip |
| `audio.c` | SDL3 output and replacement files |

The emulated chip is written from its documented behaviour, not measured against a real one; small
differences in tone from DOSBox are possible.

## Replacing sounds

A WAV file in `override/sound/` replaces one effect: `wind`, `engine-outside`,
`engine`, `warning`, `explosion-far`, `explosion-middle`, `explosion`, `beep`, `view`, `lock`,
`cannon`, `decoy`, `missile`, `rolling`, `damage`, `crash`, `eject`, `landed` (each `.wav`).
The first five loop. In `override/music/`: `song0.wav` to `song5.wav`, looping. A replaced engine
does not change pitch.

The launcher chooses: the original's or replacement files, for effects and music separately.

The launcher's Sound tab (owner, 2026-12-29) chooses the device for effects and for music apart
(below), turns replacement files on for both at once, and has volume sliders: all, effects,
music, replacements and each effect, 0 to 200%. The chip mixes its voices itself, so music and effects
are told apart by whether a song plays, and a single effect played by the driver cannot get louder
than the driver's top volume. The volumes have not been checked by ear.

## Advanced engine (design only, not built)

A second player behind the same events, chosen in the launcher; Original stays the default.

- **Split by kind.** Engine, wind, explosions, cannon, missile launch and crash are outside sounds:
  Advanced plays them. Warning, lock, beeps, view change and damage stay the original's: Advanced
  passes them to the Original player, which therefore keeps running with those channels only.
- **Sources.** A fixed set of voices (32). Each holds a sample, the event's place and speed, gain
  and a read position. Looping sources (engines) are kept by the event's `id` and moved with each
  report; one-shots end themselves.
- **Distance and Doppler by delay.** Each source keeps a short history of its positions. A listener
  sample is read from where the source was `distance / speed of sound` ago, so an explosion arrives
  late and a passing jet changes pitch without a separate Doppler formula. The read position moves
  with the change of delay, interpolated per sample; a jump (view change) is crossfaded over 20 ms.
- **3D.** Stereo by panning with a little inter-ear delay, gain 1/distance with a floor, a low-pass
  filter that closes with distance. No HRTF and no new library.
- **Samples.** Made by us or under a free licence, loaded like replacement files.
- **What the game must add:** speed for explosions' causes, and an `id` for other aircraft and
  missiles so their engines can be followed. `SoundEvent` already has place, speed and `id`.

## What the C version does differently

`watch.c` finds the events by comparing the game's state after each step. Where our port does not
have the original's variable, it approximates; compare these by ear:

- warning tone: a missile 1,024 to 3,397 units away whose heading is within 7Eh (of 4096) of the
  way to the plane, as the original's test reads;
- rolling (effect 1A): at touchdown at 40 or more;
- ejection: the wind until the pilot lands, then 1E; a crash 1C. The original's sound at the
  moment of ejecting is not identified (not 1D, which the owner heard as a crash); 11, 16..19 and
  1D are candidates;
- engine views: the cockpit, or outside with the free camera (ours).

## MT-32 music (built 2027-01-01, for 0.7.8)

The player's driver runs a second time, told that there is an MT-32, and plays the songs as MIDI. The emulator Munt
(`mt32emu` 2.8.4, LGPL 2.1 or later, built into the program) turns them into sound with the player's own ROM files. Only
`native/src/sound/roland.c` knows Munt; without its source the game builds and plays as before.

- **What the original does with an MT-32:** the music goes there, the effects to the PC speaker. It has no MT-32 effects: none of
  the 23 sends a MIDI byte. So the launcher offers Sound Blaster or MT-32 for music, Sound Blaster or PC speaker for
  effects, chosen apart (owner, 2027-01-01). Both versions of the driver play the same.
- **How the driver finds it:** port 331h, FFh, then 3Fh. It times the second answer with the speaker's counter and takes only a card that needs about
  14 ms, so `driver.c` keeps such a clock.
- **Its habit:** on every music tick it sends the drums' volume and opens a drum message, mostly with no drum in it. Munt's log about that is turned off.
- **The ROM files** (owner, 2027-01-01): a folder `mt32` beside `game` in every build, empty but for a note. Needed are the control and the PCM
  ROM of an MT-32 or a CM-32L; they are known by their contents, and the launcher has a choice for each model (owner, 2027-01-02). With one missing, or files of the other model, a red message
  under the launcher's list says so, and the Sound Blaster plays. The owner's set is kept outside the repository. We never ship them.
- **Measured** (`test_roland`, `test_sound`): about as loud as the AdLib song by song, at most 3% of one processor core, nothing while no song plays.
- **Song 2's second part** (31 s in; owner: "a little bit weird", 2027-01-01) is the original's own arrangement: every note equals the AdLib's, but the score
  (5A at 199D) has a branch for the MT-32 that leaves out the lead's echo, and its table gives other instruments (Chorale for the lead, Warm Bell, Oboe). No note
  is cut short or refused by the emulator, with the 32 voices of the real one.
- **ROM versions** (song 2): 1.07 and the patched one of 1988 have the same instruments and sound the same. The CM-32L has other settings for
  seven of the eight it uses and is about 1 dB louder.
- Not built: sending the MIDI to a real MT-32.

## Nothing to distribute

Sound is made while the game runs, from the player's files; nothing is rendered or stored, and the
repository and releases hold no sound data. Samples written by the sound test go to `build/`, which
Git ignores.
