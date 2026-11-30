# GuitarPedal1590b (Owlsy on a Daisy Seed guitar pedal)

Owlsy / OpenWare firmware for an **Electro-Smith Daisy Seed Rev 5 (Seed 1.1, WM8731 codec)**
installed in the original [bkshepherd GuitarPedal1590b](https://github.com/bkshepherd/DaisySeedProjects/tree/main/Hardware/GuitarPedal1590b) PCB.

The firmware gives stereo audio processing with OWL patches loaded dynamically over USB MIDI
(OWL Patch Library / OpenWare SysEx), without reflashing firmware for each patch.

Based on `owlsy-v25.0.0`, derived from the `Bluemchen` target. The `Bluemchen` target and the shared
runtime (`Source/`, `LibSource/`, linker script, bootloader) are unchanged.

## Status

Verified on hardware:

- [x] OWL Patch Library recognizes the firmware (`Owlsy GuitarPedal1590b v25.0`)
- [x] Patch storage reported correctly (7680 KiB QSPI storage)
- [x] `Error 0xa0 uart error` no longer appears
- [x] Sine oscillator patch: audible output
- [x] Passthrough patch: audio in → out (one output only — see stereo results below)
- [x] Stereo inputs: independent L/R into the patch
- [ ] Stereo outputs: **only Tip works and carries patch-RIGHT; Ring is silent** — open, see [STATUS.md](STATUS.md)
- [x] Active patch replaced over USB without reflashing

Not implemented yet: knobs, footswitches, LEDs, hardware (DIN/TRS) MIDI.

Current investigation state, hardware signal paths, test results and known defects:
**[STATUS.md](STATUS.md)**.

## What is enabled / disabled

| Feature | State | Notes |
|---|---|---|
| WM8731 stereo codec, SAI1 + DMA, 48 kHz / 24-bit | enabled | Seed 1.1 detected via PD3 = GND (same check as libDaisy `CheckBoardVersion`); codec on I2C2 (PH4/PB11), SAI1 A = master RX, B = slave TX — identical to libDaisy for Seed 1.1 |
| USB device MIDI (+ USB audio TX) | enabled | USB product string `OWL-1590B` |
| OWL dynamic patch loading, patch ABI | enabled | unchanged runtime |
| SDRAM (64 MB) | enabled | |
| QSPI firmware + patch storage | enabled | firmware `0x90000000` (512K), patches `0x90080000` (7680K) |
| IWDG watchdog | enabled | |
| UART MIDI | **disabled** | Bluemchen listened on USART1 **PB7/D14**, which is unconnected on this PCB → floating input → `HAL_UART_ErrorCallback` → *uart error*. Pedal MIDI is on D30 (RX, PB15) / D29 (TX, PB14). |
| OLED (SSD1309, I2C1 PB8/PB9) | **disabled** | no display on this pedal |
| SD card / FatFs (SDMMC1) | **disabled** | SDMMC1 uses PC8–PC12 + PD2 = D1–D6, which includes the footswitches **D5 (PD2)** and **D6 (PC12)** |
| ADC knob processing | **disabled** | knobs are on D15–D18 (PC0, PA3, PB1, PA7) |
| Bluemchen encoder GPIO (D26–D28) | **disabled** | |

For each disabled peripheral the `MX_*_Init()` call, its IRQ handler (`stm32h7xx_it.c`) and its DMA
stream IRQ enable (`MX_DMA_Init`) were removed. Remaining IRQs: SAI1 DMA (DMA1 stream 6/7), SAI1,
QUADSPI, OTG_FS. The HAL MSP callbacks in `stm32h7xx_hal_msp.c` are unchanged and are dead code
(never called).

Pedal pin map (from `Software/GuitarPedal/Hardware-Modules/guitar_pedal_1590b.cpp`):
knobs D15–D18, footswitches D6 / D5, LEDs D22 / D23, MIDI RX D30 / TX D29. There is no
firmware-controlled bypass relay.

### Hardware ID

`HARDWARE_ID` is temporarily `BLUEMCHEN_HARDWARE` (`0xa4`). The installed `MidiBoot-Bluemchen`
bootloader (`MidiBootDaisy/Src/MidiBoot.cpp`) only stores (`handleFirmwareFlashCommand`) and boots
(`loadFirmware`) images whose header `hardware_id == HARDWARE_ID` of the bootloader build. A new ID
would require a new bootloader.

## Build

Requirements: GNU Arm Embedded toolchain (tested with `arm-none-eabi-gcc` 10.3-2021.10), GNU Make ≥ 4
(`gmake` on macOS), Python 3. No STM32CubeIDE, Docker or FirmwareSender needed.

```bash
git clone --recurse-submodules https://github.com/reverbrick/owlsy.git
cd owlsy/GuitarPedal1590b
gmake -j8 all     # -> Build/GuitarPedal1590b.bin
gmake sysex       # -> Build/GuitarPedal1590b.syx
```

or from the top level: `gmake guitarpedal1590b`.

`gmake sysex` uses [`Tools/owl_sysex.py`](../Tools/owl_sysex.py), a port of `FirmwareSender -in X.bin
-flash <crc32> -save X.syx` (pingdynasty/FirmwareSender `sendPart()`): 240-byte SysEx blocks
(210 data bytes, 7-bit encoded with `Source/sysex.c` semantics), size header, CRC32 trailer and
`SYSEX_FIRMWARE_FLASH` command with the same CRC32.

### Verifying an artifact against the bootloader

[`Tools/verify_syx.c`](../Tools/verify_syx.c) replays a `.syx` through the real `Source/sysex.c` and
`Source/crc32.c` and a line-for-line copy of `FirmwareLoader::handleFirmwareUpload()` and
`MidiBoot.cpp` `handleSysEx()` / `handleFirmwareFlashCommand()`:

```bash
cc -O2 -DOWL_ARCH_H7 -ISource Tools/verify_syx.c Source/sysex.c Source/crc32.c -o verify_syx
./verify_syx GuitarPedal1590b/Build/GuitarPedal1590b.syx 0xa4 GuitarPedal1590b/Build/GuitarPedal1590b.bin
```

It checks framing, package sequence, payload CRC, FLASH checksum, header magic `0xBABECAFE`,
checksum placeholder `0xDEADC0DE`, hardware ID, the three H7 relocation sections and the 512K
firmware size limit, and that the decoded payload equals the `.bin`.

## Upload

The firmware `.syx` must be sent to the **bootloader** (`OWL-BOOT`), not to the running firmware.
(In the running firmware `SYSEX_FIRMWARE_FLASH` means *bootloader update*; it is rejected with
"Invalid bootloader" because the image has no `0xB007C0DE` token, so nothing is written.)

[`Tools/syxsend.c`](../Tools/syxsend.c) is a dependency-free CoreMIDI sender for macOS:

```bash
cc -O2 Tools/syxsend.c -framework CoreMIDI -framework CoreFoundation -o syxsend
./syxsend -l                                    # list MIDI destinations
./syxsend -d OWL- -bootloader                   # running firmware -> bootloader (F0 7D 52 7E F7)
./syxsend -l                                    # wait until OWL-BOOT is listed
./syxsend -d OWL-BOOT GuitarPedal1590b/Build/GuitarPedal1590b.syx   # ~30 s, 20 ms/message
printf '\xF0\x7D\x52\x7D\xF7' > reset.syx && ./syxsend -d OWL-BOOT reset.syx   # or power-cycle
```

The bootloader writes only the firmware region (`0x90000000`–`0x9007FFFF`); stored patches are kept.
A transfer error is caught by the CRC check before anything is written.

Check which firmware is actually running from the live USB descriptor (CoreMIDI may keep showing a
cached port name such as `OWL-BLUEMCHEN`; remove the stale device in Audio MIDI Setup → MIDI Studio):

```bash
ioreg -p IOUSB -l -w0 | grep '"USB Product Name" = "OWL'
```

### Recovery

- A hanging firmware triggers the IWDG; the bootloader then stays active ("Watchdog reset").
- Holding **D28 (PA2) to GND** at power-up forces the bootloader (`BOOT1` pin of the Bluemchen
  bootloader). D28 is unused on this PCB.
- Reflash `Bluemchen/Build/Bluemchen.syx` (unmodified v25.0.0 build) to return to stock Owlsy.

## USB MIDI testing

USB MIDI note input is verified on hardware: Note On/Off reach patches through both firmware
delivery paths (registered `processMidi()` callback via `MidiReceiver::receive()`, and the legacy
note → `buttonChanged(MIDI_NOTE_BUTTON + note)` path), from macOS CoreMIDI and from the OWL Patch
Library editor's virtual keyboard, with balanced on/off counts and no stuck notes, also after
replacing the running patch.

**Check the output channel before suspecting MIDI.** Some library patches write only one channel;
e.g. *Midi Test Tone* generates its sine on `LEFT_CHANNEL` only, and with OWL's in-place audio
buffers the right output then just carries the right input. Monitoring with a mono cable that
picks up the right channel makes such a patch silent even though MIDI works.
(`settings.audio_codec_swaplr` / config key `SW` is stored but not applied by `Codec.cpp`, so it
cannot be used to swap channels.)

Tools:

- [`Tools/midiprobe.c`](../Tools/midiprobe.c) — CoreMIDI send/listen probe (macOS, no deps):

  ```bash
  cc -O2 Tools/midiprobe.c -framework CoreMIDI -framework CoreFoundation -o midiprobe
  ./midiprobe -l                                            # sources/destinations
  ./midiprobe -d OWL- send B0 43 20 wait 300                # firmware version
  ./midiprobe -d OWL- send B0 43 01 wait 400                # patch names (slot 0 = running)
  ./midiprobe -d OWL- send B0 43 24 wait 300                # CPU / memory
  ./midiprobe -d OWL- send B0 43 22 wait 300                # patch debug message
  ./midiprobe -d OWL- send 90 3C 64 wait 1000 send 80 3C 00 # note C4 for 1 s
  ```

  (In zsh, build step lists in a variable with `${=VAR}` or run from bash; zsh does not word-split.)

- [`Tools/MidiDiag/MidiDiagPatch.hpp`](../Tools/MidiDiag/MidiDiagPatch.hpp) — diagnostic patch that
  counts notes per delivery path and reports `cb/bt <on*10000+off*100+other> <btnOn*100+btnOff>
  <lastNote>` as the debug message (`CC 67 = 0x22`). Notes 60–71 sound on both channels, < 60 on
  LEFT only, ≥ 72 on RIGHT only (identifies which channel an output carries).
  Build with [OwlProgram](https://github.com/RebelTechnology/OwlProgram) (submodules not needed)
  and run from RAM without storing:

  ```bash
  cd OwlProgram
  gmake PLATFORM=OWL3 libs          # web/emscripten errors can be ignored; ARM libs are built
  rm -f Build/PatchProgram.o        # force rebuild after editing the patch header
  gmake PLATFORM=OWL3 PATCHSOURCE=../owlsy/Tools/MidiDiag PATCHNAME=MidiDiag patch
  python3 -I ../owlsy/Tools/owl_sysex.py -noflash -in Build/patch.bin -save MidiDiag.syx
  printf '\xF0\x7D\x52\x12\xF7' >> MidiDiag.syx     # SYSEX_FIRMWARE_RUN
  syxsend -d OWL- MidiDiag.syx                      # to the running firmware, not OWL-BOOT
  ```

## Next steps

- Knobs D15–D18 via ADC1 (re-enable `USE_ADC` with the pedal's channel list)
- Footswitches D6/D5 and LEDs D22/D23 as OWL buttons
- UART MIDI on USART1 PB15 (RX) / PB14 (TX), AF4
- Dedicated hardware ID (requires a matching bootloader build)
