# Third-party licenses (software)

| Source | Used in | Copyright | License |
| --- | --- | --- | --- |
| [libDaisy](https://github.com/electro-smith/libDaisy) | submodule `libDaisy`, `libDaisyCustom/encoderNoSwitch.*` (modified encoder class) | 2019 Electrosmith | MIT |
| [DaisySP](https://github.com/electro-smith/DaisySP) | submodule `DaisySP`, `common/osc_lfo.*` (modified oscillator) | 2020 Electrosmith, Corp. | MIT |
| [STM32-ILI9341](https://github.com/martnak/STM32-ILI9341) | values of the display settings in `Tft` | 2017 martnak | MIT |
| [Spotykach](https://github.com/Synthux-Academy/Spotykach) | `Examples/launcher/syscalls.cpp`, parts of dada and grainstorm | 2026 Synthux Academy | MIT |
| [Grainwaves](https://github.com/TurpinL/Grainwaves) | granular engine of grainstorm (ported) | TurpinL | with permission of the author, no license file yet |
| [DaisySP-LGPL](https://github.com/electro-smith/DaisySP-LGPL) | reverb of grainstorm, submodule in `DaisySP` | 2023 Electrosmith, Corp. and others | [LGPL-2.1](Examples/grainstorm/LICENSE-LGPL-2.1) |
| Font 9x14, derived from the X11 font 9x15 | `oled_font_9x14.c` in the examples | - | public domain |

The submodules contain more code by others, see the license files there. Each firmware can have its own list, for example
[dada](Examples/dada/THIRD_PARTY_LICENSES.md) and [grainstorm](Examples/grainstorm/THIRD_PARTY_LICENSES.md). For the hardware see [Hardware](Hardware/THIRD_PARTY_LICENSES.md).

## MIT License

```
Copyright (c) 2019 Electrosmith
Copyright (c) 2020 Electrosmith, Corp.
Copyright (c) 2017 martnak
Copyright (c) 2026 Synthux Academy

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```
