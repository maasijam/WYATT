# WYATT hwtest

Hardware test for the [WYATT](https://github.com/maasijam/WYATT) Eurorack module. It tests everything that is on the module and shows what is
OK, what is still open and what has an error.

![summary](docs/summary.png)

Version 2.1 is tested on a module: all 14 items show OK.

## Installation
Like the other WYATT firmwares, hwtest needs the Daisy bootloader: open the [Daisy Web Programmer](https://flash.daisy.audio/), install the
bootloader first, then flash `firmware/hwtest-2.1.bin`. With the WYATT launcher, copy the file to `/firmware` on the SD card.

Presets and the calibration of the other firmwares stay in the flash.

## Operation
| Buttons | Function |
| --- | --- |
| SHIFT + DOWN / UP | next / previous page |
| any button except SHIFT and REC for 2 s | next page, in case SHIFT, UP or DOWN is defective |
| FUNC | starts the test of the page |
| SHIFT + FUNC | marks what only you can see or hear as OK, once more: ERROR |

Buttons, encoders, pots, CV inputs and gate are watched on every page. On the summary page the LED is green when everything is OK and red
when there is an error.

Helpful cables: two patch cables, one MIDI cable (TRS) and an SD card with FAT32.

## Pages
![controls](docs/controls.png) ![audio](docs/audio.png)

| Page | Test | OK when |
| --- | --- | --- |
| 1 Summary | list of all 14 results. FUNC saves it to the SD card as `HWTEST.TXT` | |
| 2 Controls | 9 buttons and the push buttons of the encoders | each was pressed and released |
| | encoders | 5 steps in both directions |
| | pots, with the noise of the value (0 to 1000) | below 30 and above 970 |
| | LED: red, green, off | you confirm it |
| 3 CV / Gate | three CV inputs with voltage, range and noise | the voltage changed by 2 V or more |
| | gate input | two gates were received |
| 4 Audio | level meters, 1 kHz tone (ENC1: left, right, both, or input to output) | input: both sides above -40 dB, output: you confirm it |
| | loop test: OUT L to IN L, OUT R to IN R. Measures level, separation of the sides and noise | level above -15 dB, 20 dB separation |
| 5 MIDI | list of received messages, REC sends a note | input: any message, output: you confirm it |
| | loop test: cable from MIDI OUT to MIDI IN | all 64 messages arrive unchanged |
| 6 SD card | writes 1 MB, reads it back with 25 MHz and 50 MHz and deletes it | writing and reading with 25 MHz work |
| 7 Memory | SDRAM: all 64 MB, twice | no wrong value |
| | QSPI flash: erases, writes and restores 4 KB near the end | the data are correct |
| 8 Display | colors, grays, fonts, frame at the edge, full screen colors for dead pixels | you confirm it |

- **No CV source?** Press FUNC on the CV page. Both audio outputs then send a slow sine (5 Hz). Patch one of them to the CV inputs one after the
  other. Do not connect speakers meanwhile.
- **Gate:** use positive gates only (5 to 10 V), not an audio output or a bipolar LFO.
- **CV:** the voltages are not calibrated. Without a cable an input should show about 0 V.
- **SD card:** 50 MHz is only for information, some cards or boards do not reach it. The firmwares that use 25 MHz are not affected. If a card does
  not answer, it can take up to 30 seconds until the error appears.

## Building
The folder belongs in `WYATT/Examples/hwtest`. It needs the display driver (folder `Tft`) of WYATT from 2026-12-29 or later.

```
cd WYATT/Examples/hwtest
make
make program-dfu
```

## Files
| File | Content |
| --- | --- |
| `main.cpp` | init, main loop, results |
| `ui.cpp/h` | pages, buttons, encoders, LED |
| `analog.cpp/h` | audio, pots, CV and gate inputs |
| `midi_test.cpp/h` | MIDI |
| `card.cpp/h` | SD card |
| `memory.cpp/h` | SDRAM and QSPI flash |
| `daisy.lds` | memory layout (program in the SRAM, 256 KB DMA memory) |
| `grays.h`, `oled_font_9x14.c` | gray tones, font (X11 9x15 Fixed, public domain) |

## License
MIT, see the [license of WYATT](../../LICENSE).

## Versions
| Version | Changes |
| --- | --- |
| 2.1 | Flash test: no longer uses the very end of the flash, which the STM32H7 cannot read reliably (ST errata ES0392). Shows details of wrong data |
| 2.0 | Completely new: tests with results, loop tests for audio and MIDI, SD card, SDRAM, flash and display. Needs the Daisy bootloader now |
| 1.1 | New display driver |
| 1.0 | First version |
