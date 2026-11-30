# MELLO

An ambient tape loop machine for the M-VAVE FM-1: a Mellotron meets an ambient synth, with the tape built in. You play it from the keys or
over MIDI; the tape is part of the instrument, with no clean signal and no bypass.

**The voices.** Three Mellotron-style patches, synthesised in that spirit: M-FLUTE (breathy, a chiff, a late
vibrato), M-STRINGS (a bowed section of three saws), M-CHOIR (an "aah" through a vowel's formants). Each key is
its own strip of tape: it comes up to speed a little flat, wobbles on its own, and with TAPE END on runs out after
eight seconds, as a Mellotron's does. Two synths on the same tape, PAD (warm detuned saws) and BELL (soft FM), and
VIBES: a vibraphone's bar (its first, fourth and tenth partials, the mallet in the upper two), its motor turning.
And beyond the Mellotron: KALIMBA (a plucked tine, its bright overtone, the thumb's click), E-PIANO (soft FM and a
tine's bark), GLASS (two pure tones a hair apart, shimmering, the bow's noise), ENSEMBLE (a string machine, its saws
drifting against each other) and BREATH (noise tuned to the note and its octave). The struck ones, held on HOLD,
settle and sing on. Eight notes at once.

**The tape.** A tape echo (its own loop of tape: the repeats darker each time round, the pitch bending when TIME
moves), a room, then the deck: saturation and head bump on the way in; wow, flutter, motor drag and head
misalignment in the transport; dull highs, dropouts, hiss and channels that wander on the way out. Four tape types
and AGE over all of it.

**FREEZE and BASINSKI.** The loop records what you play, the last LENGTH seconds, all the time, unheard. FREEZE
holds it: what you just played goes round and round, and every pass the oxide comes off a little more, always where
it was already coming off, until only hiss and fragments are left (after William Basinski's *Disintegration
Loops*). It plays back into the echo, the room and the tape along with what you play now, so every knob still works
on it; LEVEL is its volume, and BASINSKI how fast it comes apart. SPEED slides the frozen loop like a reel slowed by hand, gliding
there: half speed an octave down and twice as long, a quarter, double, and backwards; each new freeze starts as
played. Hold REC while it's frozen and what you play goes onto the loop, sound on sound, under the old, each layer
wearing from the time it goes on. You hear what you play once, as you play it; the new layer comes back on the next
pass. A tap on REC lets it go. The gauge under the tape is the loop laid
flat: amber where the oxide holds, dark where it has gone.

| Control | What it does |
| --- | --- |
| Keys | Play (F3 to G5); MIDI notes in from USB and the TRS jack too |
| PRESET | The patch: M-FLUTE, M-STRINGS, M-CHOIR, PAD, BELL, VIBES, KALIMBA, E-PIANO, GLASS, ENSEMBLE, BREATH |
| ALGORITHM | The tape: CASSETTE, MICROCASSETTE, VHS, REEL TO REEL |
| PLAY | HOLD: the chord held down when you press it stays (or, with nothing held, the next chord you play: it's set the moment you lift a finger), and the keys play on over it; held BELL and VIBES settle and sing on; again: it goes |
| REC | FREEZE. Frozen: tap to let it go; hold to play onto the loop (sound on sound) |
| ARP | The arpeggiator on, and its page; on its page, off. It plays the keys held one at a time, or HOLD's chord (the keys then play on over it) |
| OCT- / OCT+ | The keys down or up an octave (-2 to +2) |
| SELECT | FILTER, ten steps each way: the middle open; down a low-pass closing (to ~150 Hz), up a high-pass rising (to ~5 kHz), a little resonance. On what you play (the held chord too), before the loop records it: the moves go onto the loop with each layer, and the layers already on it keep theirs. Then the echo and the room |
| LFO: page TAPE | AGE, WOW, FLUTTER, DRIVE (WOW and FLUTTER: the tape's own at 50) |
| FX: page ECHO | ECHO (level), TIME (50 to 1100 ms), FEEDBACK, SPACE (the room) |
| SEL: page LOOP | LEVEL (the loop's volume), LENGTH (2 to 12 s), BASINSKI (how fast it wears), SPEED (REV 1X .. REV 1/4, 1/4 .. 1X .. 2X, a semitone a step) |
| ENV: page SETUP | ATTACK, RELEASE (the patch's own at 50), TAPE END (OFF or 8 S; held notes never run out), TUNE (A = 415 to 446 Hz, 432 by default) |
| ARP: page ARP | STEPS (2 to 64 a loop LENGTH, so what it plays lines up with the loop), ORDER (UP, DOWN, UP-DOWN, RANDOM, PLAYED), RANGE (1 to 3 octaves), GATE (a blip to overlapping) |
| GLO: page AMBIENCE | NATURE (level), TYPE (STREAM, RAIN, BIRDS, ALL), MOTOR (the vibes' motor: OFF, or 1 to 8 Hz) |
| HOME | Shows the CPU (now / its peak); held 2 s, the tape's wear back to new |
| SAVE | Free. Every power-on starts fresh from the defaults; only the tape's wear is remembered |

**Ambience.** Nature that plays by itself, through the room and the tape: a stream (water and drops), rain (a soft
wide hiss and many small drops), birds (a few chirps now and then), or all of them.

**Level.** LEVEL is the frozen loop's volume alone; what you play is always at full. At 70 (the default) the loop sits about 5 dB up,
8 dB at 100. The loop holds the level it was frozen at as it
wears (up to +8 dB of makeup): it falls apart in its sound, the dulling, the dropouts and the holes, not by fading.
A limiter at the very end keeps the output under -2 dBFS however it all stacks up.

**Wear.** The tape wears as it plays, and remembers: each hour of sound ages it a little more on top of AGE, up to
+40 after ten hours, most of it early. It is written to the flash every ten minutes of play.

| Tape | Character |
| --- | --- |
| Cassette | The middle: some wobble, some hiss, highs go with age |
| Microcassette | Thin (no lows), wobbly, mono, hissy, dull |
| VHS | The linear audio track: slow wobble, dull, near mono, dropouts |
| Reel to reel | Wide, steady, quiet, warm head bump |

At most about two thirds of the FM-1's audio time (eight choir notes with everything up), measured against the
device's own readings of an earlier build.

**The screen.** A cassette deck's face. The tape in use, as itself, behind the door's window: a cassette, a microcassette, a VHS tape or two open reels, turning at
the tape's speed (the frozen loop's, while it's frozen), the patch's name on its label. The label yellows and the
shell scuffs as the tape ages (AGE and its wear). Under it the loop laid flat; below, the level in LEDs (-40 to -7
dBFS RMS, the peak held a moment), a tape counter (the loop's LENGTH, and frozen, its place in seconds and tenths,
running backwards with it), and three lamps: REC (a layer going on), LOOP (frozen) and HOLD.

## Build

```
python3 base/tools/build.py tape --host                     # the simulator
tape/build/host/mello_host tape/tests/basic.txt OUTDIR        # WAVs and screenshots in OUTDIR
python3 base/tools/build.py tape                             # tape/build/mello.fwsc
```

Or on GitHub: Actions, "MELLO firmware", Run workflow (or push to a `tape/*` branch).

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0.
