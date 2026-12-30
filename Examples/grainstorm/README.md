<h1>WYATT – grainstorm</h1>

Granular synth / effect for the [WYATT](https://github.com/maasijam/WYATT) Eurorack module, ported from the awesome
[Grainwaves](https://github.com/TurpinL/Grainwaves). Version 0.30 brought new controls, modulation (LFOs, envelope
followers), V/Oct calibration, presets, SD handling and MIDI.

The grain engine is the one of version 0.21 with three fixes, see [Sound fixes](#sound-fixes).

Version 0.42 was tested on the module. It was also checked in a simulation on a PC (see [Checks](#checks)).

## Features (version 0.42)
- 5 s mono buffer, up to 20 grains of 10 ms to 3 s, forward and reverse
- Random pan and octaves per grain, adjustable grain window, 2–7 spawn points (up to 12 with modulation)
- Reverb with damping and high pass
- Recording into the buffer with the REC button, the gate input or MIDI
- CV1–3, two LFOs and two envelope followers, freely assignable; CV1 on PITCH is V/Oct (calibratable)
- Selectable gate input: OFF, REC, GRAIN, CLK
- Load WAV files from the SD card, save the buffer to the SD card
- 10 named presets in QSPI flash (including the sample)
- MIDI CC via TRS with MIDI learn
- HELP page: all button combinations on the display

## Building
The folder belongs in `WYATT/Examples/grainstorm`. It needs the display driver (folder `Tft`) of WYATT from 2026-12-29 or
later, libDaisy needs no change. DaisySP needs its submodule `DaisySP-LGPL` (reverb).

```
cd WYATT/Examples/grainstorm
make
make program-dfu      # or firmware/grainstorm-0.42.bin with the Daisy Web Programmer
```
If the folder lives elsewhere: `make WYATT_DIR=/path/to/WYATT`.

The app type is `BOOT_SRAM`, so the Daisy bootloader must be installed. The firmware can
also be started from the SD card with the WYATT launcher.

## Coming from version 0.21
**Settings are taken over.** At the first start, the settings saved with 0.21 become preset 1 "FROM 0.21", which is
loaded. The CV zero points of 0.21 are used until the module is calibrated. Both old areas in the flash
are only read, so 0.21 still finds its settings.

| Version 0.21 | Since version 0.30 |
| --- | --- |
| SHIFT + FUNC: save preset | TOP4, ENC2 push (10 slots with names) |
| SHIFT + TOP1: restore preset | push the encoder = default value of this parameter |
| hold FUNC for 5 s: calibration | TOP3, row 1, ENC4 push |
| page 2: reverb TIME / DAMP / HPF | TOP1 again |
| page 3: levels | TOP1 again |
| page 4: WAV | TOP2 |
| page 4: targets of CV and LFO | TOP3 |
| – | FUNC: play one grain |

- **Targets:** in 0.21 the names from "Reverb" on were shifted by one (e.g. "RvTime" changed the reverb amount).
  The names are now correct; the takeover keeps what the setting did, so the name may differ.
- **LFOs:** the ranges have changed, speeds are converted. PTRI, PSAW and PSQR became
  TRI, SAW and SQR (no audible difference at LFO speeds). The LFOs still swing in both directions.
- **CV1 on PITCH** has a dead zone of ±0.15 semitones around 0 V.

## Controls

### Always
| Element | Function |
| --- | --- |
| **Pot 1** | **PITCH**: center = original pitch, fully left = -2 octaves, fully right = +2 octaves |
| **Pot 2** | **LENGTH**: center = 10 ms, right = up to 3 s, left = up to 3 s in reverse |
| **Pot 3** | **POSITION**: speed of the spawn points, center = stop (then SCAN sets the position) |
| **Pot 4** | **DENSITY**: number of grains, fully left = none |
| **REC** (LED button) | recording on / off |
| **FUNC** | play one grain |
| **TOP1–TOP4** | first page of the button. Every further push opens its next page |
| **UP / DOWN** | select row (yellow bar on the left) |
| Encoder | value, SHIFT + turn = steps of 10, push = default value |
| LED | red = recording |

The bars at the top edge of the display show the page (yellow). The bar of the current button is divided into its pages. SHIFT makes
no difference for the TOP buttons.

| Button | Page | again | third page |
| --- | --- | --- | --- |
| TOP1 | GRAIN | SOUND (reverb, levels) | |
| TOP2 | SAMPLES | | |
| TOP3 | MOD | LFO / ENVELOPE FOLLOWER | |
| TOP4 | PRESETS | MIDI | HELP |

### TOP1 – GRAIN (start page)
![GRAIN](docs/preview_grain.png)

The waveform of the buffer with the write head (red = recording, yellow = pitch at a full octave), the spawn points
(blue) and the grains. The display is normalized: quiet samples and recordings also fill the height. The sound and the levels
stay as they are.

| Parameter | Function |
| --- | --- |
| COUNT | 2–7 spawn points |
| SPLAY | distance between the spawn points, center = 0 |
| JITTER | random time between the grains |
| SCAN | position of the spawn points while POSITION is at its center |
| RND PAN | random position of the grains in the stereo image |
| RND OCT | random octaves of the grains: from 5 % 0 / +1, from 25 % -1 / 0 / +1, from 50 % 0 / +1 / +2, from 75 % -2 … +2 |
| WINDOW | envelope of the grains, from soft to hard edges |
| REVERB | reverb amount |

The bottom row shows the pots including modulation.

### TOP1 again – SOUND
![SOUND, SAMPLES, MOD, LFO](docs/preview_pages.png)

- Row 1: reverb **TIME**, **DAMP** (low pass), **HPF** (high pass), **REVERB** (amount, same as on the GRAIN page)
- Rows 2/3: **IN LVL** and **OUT LVL** with level meters

### TOP2 – SAMPLES
| Control | Function |
| --- | --- |
| turn ENC1 | select file (SHIFT = steps of 5) |
| push ENC1 | LOAD: load the file into the buffer |
| push ENC2 | SAVE: save the buffer as WAV in `/samples`, opens a window for the name |
| push ENC3 | RESCAN: start the card again and read the list of files, also finds a card that was inserted later |
| push ENC4 | CLEAR BUFFER: with a recording that is not saved yet, push again within 3 s to confirm |

**Saving:** the window suggests the next free name `GS_nnn`. ENC1 = position, ENC2 = character (up to 16), push ENC3 = save,
push ENC4 = cancel. If the name already exists, a number is added (`KICK` → `KICK1`, `KICK2` …), nothing is overwritten. The
window shows the final file name before saving, then the progress and the result: SAVED or NOT SAVED with the reason. After
an error the name is kept for another try. If the card is full, the incomplete file is deleted.

![SAMPLES: name, name already exists, saved, error](docs/preview_save.png)

### TOP3 – MOD
- Row 1: **GATE IN** (turning ENC1 only pre-selects the function, it blinks until the ENC1 push activates it),
  **CV1** (ENC2 target, ENC3 attenuator), calibration (**ENC4 push**)
- Row 2: **CV2 / CV3**, row 3: **LFO1 / LFO2**, row 4: **EF1 / EF2**. ENC1/ENC3 target, ENC2/ENC4 attenuator.
  Several sources on the same target are added.
- Targets: PITCH, LENGTH, POSITION, DENSITY, COUNT, SPLAY, JITTER, SCAN, RND PAN, RND OCT, REVERB, RV TIME, RV DAMP, RV HPF
- **CV1 on PITCH** at 100 % is V/Oct
- Below: voltages at CV1–3

| GATE IN | Function |
| --- | --- |
| OFF | no function (default) |
| REC | recording on / off, like in 0.21 |
| GRAIN | play one grain |
| CLK | clock for LFO SYNC, one clock = one quarter note |

Presets contain the function of the gate input. Presets of older versions keep theirs, REC if it was never changed.

**Calibration** (shared: one calibration applies to all WYATT firmwares that use it):
1. Unplug all cables from CV1–3, push ENC1 (measures the zero point of all three inputs)
2. Apply exactly 1.00 V to CV1, push ENC1 (or ENC2: save only the zero points, without V/Oct)
3. Apply exactly 3.00 V to CV1, push ENC1 → saved

ENC4 cancels. Without calibration the nominal value (±5 V = ±1) is used.

### TOP3 again – LFO / ENVELOPE FOLLOWER

On the right a live meter runs along: LFOs after the attenuator on the MOD page (without target they are switched off),
envelope followers before it, so they always show the level. **OFF** and a gray bar mean that the source has no target
or its attenuator is at 0 on the MOD page, so it modulates nothing. SOURCE, SPEED and GAIN belong to the source named in the same row.
- Rows 1/2: **LFO1 / LFO2** (both directions): WAVE (SINE, TRI, SAW, RAMP, SQR, S&H, SMOOTH), SPEED, RANGE
  (SLOW 0.01–0.5 Hz, MED 0.1–5 Hz, FAST 1–50 Hz, SYNC: SPEED selects a note value 4 BAR … 1/32 of the clock at the
  gate input; one clock = one quarter note, 120 BPM without clock)
- Rows 3/4: **EF1 / EF2**: SOURCE (IN L, IN R, OUT L, OUT R), SPEED (release 8 ms – 4 s), GAIN
  (0 = off, then 0.5 to 54 dB). Set GAIN so that the meter moves but does not stick at its right end. Grains are much
  quieter than the live input, so OUT L / OUT R need more GAIN without input.

### TOP4 – PRESETS
![PRESETS, MIDI, HELP](docs/preview_top4.png)

Turning ENC1 selects one of the ten slots.

| Push | Function |
| --- | --- |
| ENC1 | load preset |
| ENC2 | save preset: name editor (ENC1 position, ENC2 character, **ENC3 save**, ENC4 cancel) |
| SHIFT + ENC4 | delete preset (the sample stays on the card) |

A preset stores all encoder parameters, the pot values, the MIDI mapping and the sample. A new recording is written
to `/presets/PGnnn.WAV` when the preset is saved. A preset without sample keeps the current buffer. The pot values
apply until the respective pot is moved. The preset loaded or saved last is loaded at power-up.

### TOP4 again – MIDI

The MIDI input is the TRS jack.

| Control | Function |
| --- | --- |
| turn ENC1 | select entry (SHIFT = steps of 5) |
| push ENC2 | MIDI learn: the next received CC (or note for REC / GRAIN) is assigned |
| turn ENC3 | select a CC by hand (-- = none): the new CC blinks, the old one stays active |
| push ENC3 | activate the blinking CC |
| turn ENC4 | MIDI channel (OMNI, 1–16) |
| push ENC4 | default CC, **SHIFT + ENC4** = all to default |

Default CCs (value 0–127 across the whole range):

| GRAIN | CC | LFO | CC | SOUND | CC |
| --- | --- | --- | --- | --- | --- |
| COUNT / SPLAY / JITTER / SCAN | 14 / 15 / 16 / 17 | LFO1 WAVE / SPD / RNG | 28 / 29 / 30 | RV TIME / DAMP / HPF | 104 / 105 / 106 |
| RND PAN / RND OCT / WINDOW / REVERB | 18 / 19 / 20 / 21 | LFO2 WAVE / SPD / RNG | 31 / 85 / 86 | IN LVL | 107 |
| PITCH / LENGTH / POSITION / DENSITY (pots) | 22 / 23 / 24 / 25 | EF1 SRC / SPD / GAIN | 87 / 88 / 89 | OUT LVL | 108 |
| REC / GRAIN | 26 / 27 | EF2 SRC / SPD / GAIN | 90 / 102 / 103 | | |

REC / GRAIN trigger on a change to a value ≥ 64 (or on every note).

### TOP4, third page – HELP
All button combinations. Scroll with any encoder (line by line) or UP / DOWN (page by page).

## SD card
FAT32. WAV files in the folder `/samples`: 16, 24 or 32 bit PCM or 32 bit float, 48 kHz, mono or stereo (mixed to mono).
Only the first 5 s are loaded. Other sample rates play at the wrong pitch, the page shows a warning. Saved files are
32 bit float, mono, 48 kHz, always 5 s long. Samples of presets are in `/presets`.

The card runs with 25 MHz. After an error the firmware starts the card again and repeats the read or the whole save, up to
four times and from the second time on with a slower clock. If that does not help, the message shows the cause of the first error, for
example `Write error: CRC 2`, `underrun` (data came too late), `timeout`, or `FAT` with the result code of FatFS. `The card
is full` only appears if that is really the case.

## Flash layout (QSPI, below the program)
| Offset | Content |
| --- | --- |
| 0 KB | settings of version 0.21 and older, only read |
| 8 KB | CV zero points of version 0.21 and older, only read |
| 16 KB | presets |
| 32 KB | MIDI mapping |
| 64 KB | calibration (shared with other WYATT firmwares) |

The areas of the other firmwares (from 80 KB) are left untouched.

## Sound fixes
Different from 0.21 and 0.30 since version 0.31:
- **Short grains:** grains below 20 ms (LENGTH near its center) were almost silent, now they are as loud as the others.
- **RND OCT:** below 25 % nothing happened, -1 and +2 came only from 75 %, -2 never. Now all octaves listed for
  the GRAIN page occur, each equally often.
- **Reverse grains** that run past the start of the buffer continue at its end instead of holding the first sample.
  The interpolation between two samples is now also correct in reverse.
- In forward direction a transposed grain could occasionally read one sample too far (rounding), this is gone.

Settings that use none of this sound exactly as before.

## Checks
Version 0.33, all on a PC (0.34 only changes colors, 0.35 only the display driver). For 0.42 the simulated hardware ran again with the new pages:
- The engine and the audio code of 0.21 ran with the same input, settings and random numbers (22 settings, 8 s each,
  including modulation of every target). With the fixes above added to the old code, the output was identical.
  The LFOs were off, they are different now.
- Loudness by grain length, distribution of the random octaves, grains across both ends of the buffer.
- Envelope followers with loud and quiet samples; the compiled firmware was also run in an ARM emulator.
- Simulated hardware: takeover of the 0.21 settings, recording, presets, power-up, SD card (all formats, card full,
  no card), calibration, MIDI, display.

## Files
| File | Content |
| --- | --- |
| `main.cpp` | init and main loop |
| `app.cpp/h` | audio callback, pots, gate, buttons → engine |
| `grain_engine.cpp/h` | granular engine, recording, reverb |
| `params.cpp/h` | encoder parameters |
| `ui.cpp/h` | pages, buttons, encoders, TFT output |
| `grays.h` | gray tones of the display |
| `cv.cpp/h` | CV inputs, V/Oct, calibration, LFOs, envelope followers, modulation |
| `lfo.h`, `follower.cpp/h` | LFO; envelope follower from [Spotykach](https://github.com/Synthux-Academy/Spotykach) (MIT License) |
| `sample_io.cpp/h` | load and save WAV files |
| `preset.cpp/h` | presets in QSPI flash, takeover of the 0.21 settings |
| `midi_map.cpp/h` | MIDI CC, learn, mapping |
| `oled_font_9x14.c` | 9x14 font for lists and help |

## License
- **Code of grainstorm:** MIT, see [LICENSE](LICENSE)
- **Granular engine** (`grain_engine.cpp/h`): a port of [Grainwaves](https://github.com/TurpinL/Grainwaves) by TurpinL, used with the
  [permission of the author](https://github.com/TurpinL/Grainwaves/issues/3). Grainwaves has no license file yet, so the MIT License of
  this folder does not cover the parts that come from it
- **Reverb:** `ReverbSc` of DaisySP-LGPL, [LGPL-2.1](LICENSE-LGPL-2.1), not modified

The licenses of all third-party code are in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

Developed with the help of Claude (Anthropic).

## Versions
| Version | Changes |
| --- | --- |
| 0.42 | GATE IN: new function OFF, which is the default now (was REC). Presets keep their setting |
| 0.41 | SD card: more reliable writing and reading (25 instead of 50 MHz, buffer no longer in the SDRAM), repeats after errors, messages with the real cause. RESCAN finds a card that was inserted later |
| 0.40 | SAMPLES: save with a name of your own, cancel, clear message when saved or failed |
| 0.39 | SAMPLES: LOAD, SAVE, RESCAN and CLEAR BUFFER side by side without SHIFT. Clearing an unsaved recording asks first |
| 0.38 | GRAIN: coarser waveform, normalized, so that quiet samples are easy to see |
| 0.37 | New navigation: every further push of a TOP button opens its next page. No SHIFT pages any more |
| 0.36 | Pages arranged like in dada: GRAIN, SAMPLES, SOUND and PRESETS on TOP1–TOP4, MIDI, MOD / LFO and HELP with SHIFT |
| 0.35 | New display driver, libDaisy needs no change any more. Red and green texts look slightly different |
| 0.34 | Brighter gray for texts, frames and lines (`grays.h`), hard to read on the module before. Unavailable buttons have a frame instead of a dark area |
| 0.33 | LFO / EF page: OFF and a gray bar for sources that modulate nothing |
| 0.32 | Envelope followers: usable GAIN range for quiet and loud signals, finer SPEED, meters always run |
| 0.31 | Sound fixes: short grains, RND OCT, reverse grains at the start of the buffer |
| 0.30 | New structure: pages, 10 presets, shared calibration with V/Oct, envelope followers, LFO SYNC, gate functions, MIDI, save to SD, help page. Same grain engine |
| 0.21 | Last version of the original firmware |
