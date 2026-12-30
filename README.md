# WYATT - A Daisy Seed based Eurorack module

> [!NOTE]
> This is a DIY project. Use at your own risk.

## Features
- Daisy Seed based
- Big color tft (ili9341)
- 8 Push buttons
- 1 Button with red/green led
- 4 Encoder
- 4 Pots
- Stereo IO
- 1 Gate/Trig in
- Midi IO (TRS Type B)
- 3 CV ins
- Micro SD Card
- 20 HP
<br/>

## Examples
| Project name | Description | App type | Firmware |
| ------------ | -------- | -----------| --------- |
| [Grainstorm](Examples/grainstorm/) | Granular synth / effect | BOOT_SRAM | [grainstorm-0.42.bin](Examples/grainstorm/firmware/) |
| [Launcher](Examples/launcher/) | Choose a firmware from the SD card at power-up | BOOT_SRAM | [launcher-0.3.bin](Examples/launcher/firmware/) |
| [dada](Examples/dada/) | Drum machine with samples, drum sounds and dice | BOOT_SRAM | [dada-0.7.bin](Examples/dada/firmware/) |
| [hwtest](Examples/hwtest/) | Hardware test: controls, CV, audio, MIDI, SD card, memory, display | BOOT_SRAM | [hwtest-2.1.bin](Examples/hwtest/firmware/) |
<br/>
<br/>

## Images
![maasijam wyatt panel](Hardware/Images/DSC00858.jpg)
![maasijam wyatt back](Hardware/Images/DSC00860.jpg)

## License
- **Software:** [MIT](LICENSE), unless a folder or file says otherwise. Code by others is listed in the
  [third-party licenses](THIRD_PARTY_LICENSES.md)
- **[Grainstorm](Examples/grainstorm/)** contains a port of [Grainwaves](https://github.com/TurpinL/Grainwaves) by TurpinL, used with the
  permission of the author. Grainwaves has no license file yet, so the MIT License of this repository does not cover these parts, see
  [its third-party licenses](Examples/grainstorm/THIRD_PARTY_LICENSES.md)
- **Hardware** (everything in [Hardware](Hardware/)): [CC BY-NC-SA 4.0](Hardware/LICENSE), free for non-commercial use. Parts of the
  schematic are based on the Daisy Patch by Electrosmith, see [third-party licenses](Hardware/THIRD_PARTY_LICENSES.md)
