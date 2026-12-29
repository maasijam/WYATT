# WYATT launcher

Choose the firmware when WYATT starts. The firmwares are `.bin` files on the SD card, the launcher shows them in a list
and starts the selected one. The firmwares run unchanged.

![Preview](docs/preview.png)

*(Preview rendered on the PC: menu, saving, start without card, no card at all, error)*

Version 0.3 runs on the module, see also [Tested so far](#tested-so-far).

## Installation
1. Flash the launcher once like any other firmware: `firmware/launcher-0.3.bin` with the Daisy Web Programmer,
   or `make program-dfu`. It replaces the firmware that is flashed now; presets and calibration stay.
2. Create the folder `firmware` on the SD card and copy the firmware files into it:

```
/firmware/dada-0.7.bin
/firmware/grainstorm-0.21.bin
/firmware/hwtest-2.1.bin
```

**Do not put firmware files into the root folder of the card.** The Daisy bootloader looks there at every start and
flashes the first `.bin` file it finds, which would replace the launcher. (Then simply flash the launcher again.)

The Daisy bootloader v6.0 or newer is required. With an older one the launcher shows "Needs Daisy bootloader v6";
`make program-boot` installs the current version.

New firmware version: copy the file into `/firmware`, nothing needs to be flashed. Up to 32 files are listed.

## Controls
| Control | Function |
| --- | --- |
| ENC1 turn | select a firmware |
| ENC1 push | start it |
| SHIFT | read the card again (e.g. after inserting it) |
| any button or encoder | stops the countdown |

- The firmware used last is marked with a small square and starts by itself after 5 seconds.
- At the very first start nothing is marked, the launcher waits for a selection.
- To change the firmware, switch WYATT off and on again.

## Start without SD card
The launcher keeps a copy of the firmware used last in the QSPI flash. If the card or the file is missing, this copy is
listed as "internal" and starts as usual. The copy is only written when the selected firmware has changed, this
takes a moment ("Saving").

## Flash layout (QSPI)
| Offset | Content |
| --- | --- |
| 0–255 KB | presets of some firmwares, calibration (64 KB, shared) |
| 256 KB | the launcher (program area of the Daisy bootloader) |
| 1024–1535 KB | copy of the firmware used last, its header in the last 4 KB |
| from 1536 KB | presets of the other firmwares, e.g. dada at 1920 KB |

The launcher only writes to the area of the copy, so changing the firmware does not touch any presets.

## How it works
The Daisy bootloader starts a program by copying it into the SRAM, leaving a note in the backup SRAM and resetting the
chip; right after the reset it finds the note and jumps to the program. The launcher does the same with the selected
file. The firmware finds the same conditions as if it had been flashed directly, and the next power-up shows the
launcher again.

A file can be started if it was built with `APP_TYPE = BOOT_SRAM` and is not larger than 480 KB. Other files
(e.g. hwtest 1.x, which runs from the internal flash) are refused with a message.

## Build
The folder belongs in `WYATT/Examples/launcher`. libDaisy needs no changes.

```
make
make program-dfu
```

## Tested so far
Version 0.3 was tried on the module and works.

On a PC with version 0.1. The start code has not changed since then:
- The start code and the original Daisy bootloader v6.4 in a CPU emulator: spock 0.31, gene 0.18, morgan 0.12 and
  grainstorm 0.21 are reached at their entry point with an unchanged program in the SRAM.
- File list, checks and internal copy with simulated card and flash, including a power loss at every step of saving.

## Files
| File | Content |
| --- | --- |
| `main.cpp` | init, controls, countdown |
| `menu_view.cpp/h`, `tft.h` | display |
| `grays.h` | gray tones of the display |
| `fw_store.cpp/h` | folder `/firmware`, loading, internal copy |
| `fw_image.h` | checks of a firmware file, CRC, sort order |
| `launch.cpp/h` | start of the selected firmware |
| `syscalls.cpp` | from Spotykach, see [License](#license) |
| `oled_font_9x14.c` | font 9x14, public domain |

## License
MIT, see the [license of WYATT](../../LICENSE). `syscalls.cpp` is from [Spotykach](https://github.com/Synthux-Academy/Spotykach),
Copyright (c) 2026 Synthux Academy, also under the [MIT License](../../THIRD_PARTY_LICENSES.md). The font `oled_font_9x14.c` is
derived from the X11 font 9x15 and in the public domain.

## Versions
| Version | Changes |
| --- | --- |
| 0.3 | New display driver, no change to libDaisy needed. Reads the SD card with 25 MHz instead of 50 MHz, which is more reliable |
| 0.2 | Brighter gray for texts (`grays.h`), hard to read on the module before |
| 0.1 | first version |
