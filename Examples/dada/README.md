<h1>WYATT – dada</h1>

Drum machine for the [WYATT](https://github.com/maasijam/WYATT) Eurorack module: four slots with samples or drum sounds of
**Mutable Instruments Plaits and Peaks**, a step sequencer in the spirit of the
[performer](https://github.com/westlicht/performer) and a random generator with common rhythms, Euclidean and random patterns.
Pages, modulation, MIDI and presets are built like WYATT plax, chloe and betty.

Version 0.7 runs on the module. The details were checked in simulations on a PC (see [Checks](#checks)).

**Video tutorial:** [dada on YouTube](https://youtu.be/rlBE6thAd0s) (6 minutes, made with version 0.4)

![Start page](docs/preview_beat.png)

## Features
- **Four slots**, each with its own audio path: sample or one of 15 DSP sounds, pitch envelope, VCA with attack, hold and
  decay, low-pass gate, tuning ±1 octave, level, pan, two sends, choke groups
- **Eight patterns** with four tracks of 1 to 16 steps. Every track has its own length and speed (polyrhythm, polymeter)
- Every step is **on, off or random** and has a chance, accent, roll, condition, micro timing and pitch
- **Dice:** one push or trigger creates new patterns, sounds and mix settings. What may change is set per slot. Undo and redo
- **DENSITY** per track on the pots: thins out a pattern or fills it, without changing it
- **Two send effects:** delay, string (Karplus-Strong), reverb or bit crusher. Stereo compressor on the sum
- Internal clock, clock at the gate input or MIDI clock. Swing, pattern chain
- Three CVs, two LFOs and two envelope followers with free targets, MIDI notes and CC with MIDI learn
- 10 named presets in QSPI flash, HELP page on the display

## Building
The folder belongs in `WYATT/Examples/dada`. It needs the display driver (folder `Tft`) of WYATT from 2026-12-29 or
later. libDaisy needs no change.

```
cd WYATT/Examples/dada
make
make program-dfu      # or firmware/dada-0.7.bin with the Daisy Web Programmer
```
If the folder lives elsewhere: `make WYATT_DIR=/path/to/WYATT`. `Makefile.txt`, if present, is a copy of `Makefile`; if there is
no `Makefile`, rename it.

The app type is `BOOT_SRAM`, so the Daisy bootloader must be installed. The firmware can also be started from the SD
card with the WYATT launcher: copy `dada-0.7.bin` to `/firmware`.

## Samples
WAV files in **`/percsamples`** on the SD card, directly or in one level of subfolders. 16, 24 or 32 bit or 32 bit float, mono or
stereo (mixed to mono), any sample rate from 4 to 192 kHz, up to 12 seconds (at 48 kHz). At most 1000 files, folder and file
name together up to 63 characters.

`not supported` means that the format of the file does not fit. `Read error` has nothing to do with the format: the card did
not deliver the data after several attempts. The message shows the cause (`CRC` = disturbed transfer, `timeout` = no answer
from the card, `overrun` = data not fetched in time). Formatting the card again (FAT32) or another card can help.

The dice look for files that fit to a slot. They recognize them by the name of the file or folder:

| Slot | Part | Words |
| --- | --- | --- |
| 1 | bass drum | kick, bd, bassdrum, kik |
| 2 | snare | snare, sd, snr, clap, rim, cp |
| 3 | hi-hat | hat, hh, cym, ride, crash, shaker, maraca, ch_, oh_ |
| 4 | percussion | everything else |

## Controls
Everywhere: **column, encoder and pot 1 to 4 belong to slot 1 to 4** wherever a page shows all slots.

| Element | Function |
| --- | --- |
| **REC** (LED button) | play / stop. **SHIFT + REC** held = FILL |
| **FUNC** | roll the dice. **SHIFT + FUNC** = undo, again = redo |
| **Pots 1–4** | DENSITY of the tracks, with SHIFT: LEVEL. Both functions can be changed on the SETUP page. **Pickup:** a pot has no effect until it reaches the current value, so nothing jumps after loading a preset. A red line in the bar shows where the pot is as long as it has not picked up the value |
| **TOP1–TOP4** | pages. Pushing the same button again shows its second page |
| **UP / DOWN** | select row, on the BEAT page the track |
| **SHIFT + UP / DOWN** | select slot, on the BEAT page the pattern |
| **SHIFT + encoder push** | mute slot 1–4 (BEAT, TRACKS, SOUND, MIX, RANDOM) |
| Encoder | value, SHIFT + turn = steps of 10, push = default value. While a parameter with a bar is turned, its value replaces the label |
| LED | green = beat (fast blinking: waits for the clock), red = fill or dice |

| Button | Page | Second page | with SHIFT |
| --- | --- | --- | --- |
| TOP1 | BEAT | TRACKS | SETUP |
| TOP2 | SOUND | SAMPLES | MIDI |
| TOP3 | MIX | FX | MOD, again: LFO |
| TOP4 | RANDOM | PRESETS | HELP |

### TOP1 – BEAT (start page)
| Encoder | Function | with SHIFT |
| --- | --- | --- |
| 1 | select step, push: on, random (50 %), off | four steps at once |
| 2 | CHANCE, 0 = off, 100 = always | COND, see below |
| 3 | ACCENT | NUDGE: earlier or later, up to 40 % of a step |
| 4 | ROLL, 1 to 4 hits | TUNE of the step, ±24 semitones |

Yellow = on (height = accent), cyan = random (height = chance), white dot = has a condition, cuts = roll, orange = added by
DENSITY, gray = removed by DENSITY, green line = current step. The small boxes in the header are the eight patterns. A selected
pattern blinks until it starts with the next bar. It can already be edited meanwhile.

**Conditions:** FILL and !FILL (only during a fill or only without), PRE and !PRE (if the last step with a chance or condition
has played or not), 1ST and !1ST (first run after the start), 1:2 to 4:4 (for example 2:4 = the second of four runs).

**DENSITY:** to the left the least important steps disappear first. To the right quiet hits fill the gaps, the
most common steps of the grooves first. **FILL** adds hits in the same way, except on tracks whose PATTERN is protected on the RANDOM page.

### TOP1 again – TRACKS
![TRACKS](docs/preview_tracks.png)

LENGTH (1–16 steps), SPEED (1/4 to 1/32, also triplets) and ROTATE per track. Row 4: select, copy, paste and clear a pattern.
Paste and clear can be undone with SHIFT + FUNC. An external clock and the RESYNC setting keep the tracks aligned.

### TOP2 – SOUND
![SOUND](docs/preview_sound.png)
![SOUND with a sample](docs/preview_sound_sample.png)

| Parameter | Function |
| --- | --- |
| SOUND | see the table below. A new sound starts with its own values, push = these values again |
| next three | parameters of the sound |
| TUNE | ±1 octave in semitones, SHIFT = 10 cents |
| PITCH ENV, P.DECAY | pitch at the start of the hit, up to ±48 semitones, and its decay |
| CHOKE | slots of the same group stop each other, for example open and closed hi-hat |
| ATTACK, HOLD, DECAY | envelope of the VCA. The drum sounds of Plaits and Peaks also use DECAY for their own envelopes |
| COLOR | low-pass gate of Plaits: right = only VCA, left = the filter closes together with the envelope |

While the sequencer is stopped, every change plays the slot.

| Sound | Parameters | From |
| --- | --- | --- |
| SAMPLE | START, LENGTH, REVERSE | SD card |
| 808 BD | TONE, PUNCH, SELF FM | Plaits, analog bass drum |
| 909 BD | TONE, DIRT, FM | Plaits, synthetic bass drum |
| 808 SD | TONE, SNAPPY, DRIVE | Plaits, analog snare drum |
| 909 SD | FM, SNAPPY, DRIVE | Plaits, synthetic snare drum |
| 808 HH, RING HH | TONE, NOISE, DRIVE | Plaits, both hi-hats |
| PEAKS BD | PUNCH, TONE, DRIVE | Peaks, bass drum |
| PEAKS SD | TONE, SNAPPY, DRIVE | Peaks, snare drum |
| PEAKS HH | TONE, RESO, DRIVE | Peaks, hi-hat (has no parameters there) |
| PEAKS FM | FM, NOISE, DRIVE | Peaks, FM drum |
| 2-OP FM | RATIO, AMOUNT, FEEDBK | Plaits engine |
| MODAL, STRING | MATERIAL, BRIGHT, DAMP | Plaits engines |
| PARTICLE | SPREAD, DENSITY, FILTER | Plaits engine |
| NOISE | LP-BP-HP, CLOCK, RESO | Plaits engine |

### TOP2 again – SAMPLES
![SAMPLES](docs/preview_samples.png)

ENC1 = select, SHIFT = next folder, push = load. ENC2 push = AUTO: load while browsing. ENC3 push = read the card again.
ENC4 = slot, push = play. The green numbers show which slots use a file.

### TOP3 – MIX and FX
![MIX](docs/preview_mix.png)
![FX](docs/preview_fx.png)

FX1 and FX2 can each be one of these effects:

| Effect | Parameters |
| --- | --- |
| DELAY | TIME 1/32 to 1/2 in sync with the clock, FEEDBACK, TONE |
| STRING | Karplus-Strong resonator: NOTE C1 to C6, DECAY, BRIGHT. As a modulation target, NOTE follows with 1 V per octave at 100 % |
| REVERB | TIME, TONE, PRE DLY. The reverb of Rings |
| CRUSH | BITS 16 to 1, RATE 48 kHz to 800 Hz, TONE |

The compressor has an automatic make-up gain, RATIO 1:1 switches it off. The orange bar is the gain reduction.

### TOP4 – RANDOM
![RANDOM](docs/preview_random.png)

| Parameter | Function |
| --- | --- |
| PATTERN 1–4 | share of the steps that are replaced. **0 = KEEP: the track is protected** |
| SOUND 1–4 | OFF, TWEAK (same sound, slightly changed), DSP, SAMPLE or ANY |
| PAN+FX 1–4 | new pan and sends. The level never changes |
| STYLE | GROOVE (variations of 12 common rhythms), EUCLID, RANDOM or ANY |
| EXTRAS | how often steps get rolls, chances, conditions, micro timing and pitches |
| LENGTH | also new track lengths |
| FX | also new effects |

Slot 1 to 4 are treated as bass drum, snare, hi-hat and percussion. Besides FUNC, the gate input (GATE IN = RANDOM on the MOD page), every modulation source (target
RANDOM), MIDI and AUTO RND can roll the dice.

### TOP4 again – PRESETS
ENC1 = select, push = load. ENC2 push = save with a name. SHIFT + ENC4 push = delete. A preset holds all patterns, parameters, the
names of the sample files and the MIDI mapping. The preset used last is loaded at power-up.

### SHIFT + TOP1 – SETUP
| Parameter | Function |
| --- | --- |
| BPM, SWING | 30–300, 50–75 % |
| CLOCK | INT, GATE (gate input) or MIDI (with start, continue and stop) |
| CLOCK IN | what one pulse at the gate input means: 1/4, 1/8, 1/16 or 24 PPQ |
| CHAIN | plays 2, 4 or 8 patterns in a row |
| RESYNC | all tracks start again together after 1, 2, 4 or 8 bars |
| AUTO RND | rolls the dice every 1, 2, 4 or 8 bars |
| SENDS | POST = after LEVEL, PRE = independent of LEVEL |
| POTS, SH+POTS | DENSITY, LEVEL, TUNE, DECAY, PARAM 1, PAN, FX1 or FX2 send |

With an external clock, REC arms the sequencer: it starts with the next pulse and stops together with the clock.

### SHIFT + TOP2 – MIDI
Notes 36, 38, 42 and 46 play the slots with their velocity. PLAY, RANDOM, FILL, all important parameters of the slots, effects and tempo
have a CC. ENC1 = select, ENC2 push = learn, ENC3 = CC by hand, ENC4 = channel, push = default.

### SHIFT + TOP3 – MOD, again: LFO
![MOD](docs/preview_mod.png)

GATE IN: OFF (default), RANDOM, RESET, RUN, FILL or TRIG 1–4. With CLOCK = GATE it is the clock, then a CV can take over RESET or RANDOM.
Targets of CV1–3, LFO1/2 and EF1/2: tuning and decay of all slots or one slot, PARAM 1 and 2, LEVEL, PAN, DENSITY, the first two
parameters of both effects, and as gates (on above 1 V) RESET, RANDOM, FILL, TRIG 1–4. TUNE follows with 1 V per octave at 100 %.

**Display:** bars, values, the pots on the BEAT page, the step grid (DENSITY) and the graph of the SOUND page show the values
including the modulation. While a parameter is turned, the text shows the setting. If a pot still has to pick up a modulated
value, an empty frame marks the setting.

**Calibration:** push ENC4 in row 1. It is shared with the other WYATT firmwares.

## Checks
Version 0.7 was tried on the module and works. The checks in detail were all made on a PC:
- **Sequencer:** position of the hits exact to the sample with different lengths, speeds, swing, rolls, micro timing, conditions,
  pattern change, chain and resync. External clock with 5 % jitter, MIDI clock with 1 ms jitter, reset shortly after a clock
- **Dice:** protected tracks and slots do not change in 200 rolls, undo and redo restore everything including the sample
- **Sounds:** all 15 with random parameters and random block sizes, no invalid values. Levels matched by measuring the peaks
- **Effects:** delay times, tuning of the string (within 4 cents), stability at maximum feedback, curve of the compressor
- **Samples:** read errors at every position of a file, 16, 24 and 32 bit float, mono, stereo, different sample rates, broken files, no card. With a simulated file system
- **Presets:** save, load, power-up and a damaged preset with simulated flash
- **Pots:** no jump after loading a preset, SHIFT, undo or power-up, pickup when turned slowly and fast
- **Modulation display:** compared with the values the sound engine gets, for all targets. Presets of 0.3 keep their GATE IN setting
- **Controls:** 190,000 random button, encoder, pot, CV, gate and MIDI inputs without an access outside of the buffers or the display
- **CPU:** in an emulator about 37 % of the available instructions for the most expensive combination (four MODAL, two reverbs), typical kits
  well below. The time for the memory is not included. The real load is on the SETUP page
- Not part of these checks: audio, gate, CV and MIDI hardware, SD card, display and the calibration dialog

## Files
| File | Contents |
| --- | --- |
| `app.cpp/h` | audio callback, gate input, mixer, commands |
| `voice.cpp/h`, `sounds.cpp/h` | sample player, DSP sounds, envelopes; list of the sounds |
| `fx.cpp/h` | send effects, compressor |
| `sequencer.cpp/h`, `pattern.cpp/h` | clock and sequencer, pattern data and DENSITY |
| `generator.cpp/h`, `dice.cpp/h` | random patterns; dice with undo |
| `sample_io.cpp/h` | SD card |
| `ui.cpp/h`, `widgets.cpp/h` | pages and drawing |
| `params.cpp/h`, `preset.cpp/h`, `flash.h` | parameters and presets |
| `cv.cpp/h`, `lfo.h`, `follower.cpp/h`, `midi_map.cpp/h` | modulation and MIDI |

QSPI flash: presets from 0x1E0000 to 0x1F3FFF, last preset 0x1F8000, MIDI mapping 0x1FC000, calibration 0x010000 (shared). The areas of
the other WYATT firmwares and the launcher are not touched.

## Third-party code
| Folder | Source | License |
| --- | --- | --- |
| `plaits/`, `peaks/`, `rings/`, `stmlib/` | [eurorack](https://github.com/pichenettes/eurorack), Emilie Gillet | MIT |
| `follower.cpp/h` | Spotykach, Synthux Academy | MIT |

Only the parts that are needed were copied. Changes are marked with `WYATT dada`: the Peaks drums have a wider pitch range, the hi-hat
of Peaks has parameters, some products use 64 bit, and a few variables are initialized. The ideas for step conditions, chances and
polymeter come from the performer by Simon Kallweit, no code of it is included.

## License
MIT, see [LICENSE](LICENSE). The licenses of the third-party code are in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md). This firmware is
not an official product of Mutable Instruments.

Versions 0.1 to 0.4 contained the drum map of Mutable Instruments Grids and were under GPL-3.0. Later versions contain no code or data of it.

Developed with the help of Claude (Anthropic).

## Versions
| Version | Changes |
| --- | --- |
| 0.7 | The display driver sets up the memory itself, libDaisy needs no change any more |
| 0.6 | New display driver (folder `Tft` of WYATT). Red and green texts look slightly different |
| 0.5 | Own grooves instead of the drum map of Grids: STYLE = GROOVE and the order in which DENSITY adds hits. MIT License |
| 0.4 | Display follows the modulation. GATE IN can be OFF, this is the new default. Presets of older versions keep their setting |
| 0.3 | Pots with pickup, red line shows the position of a pot that has no effect yet |
| 0.2 | SD card: 25 instead of 50 MHz bus clock, repeats after read errors (also with a slower clock), messages with the cause; SAMPLES page finds a card that was inserted later |
| 0.1 | First version |
