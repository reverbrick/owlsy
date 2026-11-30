# GuitarPedal1590b — investigation status

State of the Owlsy port on the original **through-hole** bkshepherd GuitarPedal1590b PCB with a
Daisy Seed Rev 5 (Seed 1.1, WM8731). Last updated 2026-11-30.
Build, upload and recovery are in [README.md](README.md).

## Summary

| Area | Status |
|---|---|
| Firmware boot, bootloader compatibility (HW ID 0xa4), QSPI patch storage | ✅ verified on hardware |
| Dynamic patch loading over USB MIDI | ✅ verified |
| USB MIDI input: notes, CCs (both delivery paths), editor keyboard | ✅ verified |
| Stereo **inputs** (independent L/R into the patch) | ✅ verified with the patch's own input meters |
| Stereo **outputs** | ❌ **only one output works**: jack Tip carries patch-RIGHT; Ring (Right) is silent; patch-LEFT is not audible anywhere |
| USB MIDI device→host replies | ⚠️ can stall permanently (defect 1 below) |
| Audio after soft reset (`F0 7D 52 7D F7`) | ⚠️ output dead until a full power cycle (defect 2 below) |

Practical consequence today: a patch is audible on this unit only if it writes the **RIGHT** channel.
Left-only patches (e.g. library patch *Midi Test Tone*, which writes `LEFT_CHANNEL` only) are silent.

## Hardware (from the original KiCad files)

Source: `Hardware/GuitarPedal1590b/pcb/DaisySeedPedal1590b.kicad_pcb` in
[bkshepherd/DaisySeedProjects](https://github.com/bkshepherd/DaisySeedProjects) (not the SMD or 125b
variants). Connectivity taken from the PCB pad→net table.

- **One TRS jack per direction**, J2 (input) and J3 (output), Neutrik NMJ6HCD2 switched 1/4":
  **Tip = Left, Ring = Right, Sleeve = GND**. Normal contacts TN/RN go to GND (inputs grounded when
  no plug). A mono TS plug uses Tip (Left) only and its sleeve grounds the Ring.
  Stereo needs a TRS cable (or a TRS ↔ 2×TS insert/Y cable).
- **Input path** (unity-gain, AC-coupled, 2.5 V bias, single +5 V isolated supply):
  - L: J2.T → C9 10 µF → U3D (MCP6004) + → U3 pin 14 → Daisy pin 16 (Audio In L); R1 2 MΩ to GND, R4 2 MΩ bias
  - R: J2.R → C10 10 µF → U3A (MCP6004) + → U3 pin 1 → Daisy pin 17 (Audio In R); R2 2 MΩ to GND, R5 2 MΩ bias
  - Bias: R3/R6 100 k divider → U3B buffer → V_AUDIOBIAS
- **Output path** (unity-gain, AC-coupled, single +5 V isolated supply, U4 OPA2134):
  - L: Daisy pin 18 (Audio Out L) → C11 10 µF → U4B + (bias R7/R8 2 MΩ) → U4 pin 7 → R11 100 Ω → C15 10 µF → J3.T; R13 2 MΩ to GND
  - R: Daisy pin 19 (Audio Out R) → C12 10 µF → U4A + (bias R9/R10 2 MΩ) → U4 pin 1 → R12 100 Ω → C16 10 µF → J3.R; R14 2 MΩ to GND
- No mono summing or shared signal path; L and R are symmetric. Supply: U2 PDS1-S5-S5-D isolated 5 V.

### Signal levels — estimates only, not measured

- Input impedance ≈ 1 MΩ (guitar-friendly). MCP6004 is rail-to-rail on 5 V (≈ ±2.5 V swing); the
  practical clip point is expected to be the WM8731 ADC (≈ 1 V RMS at 0 dB line-in gain).
  Observed: a mixer line out at its normal level clipped both inputs; after turning it down it read
  about −14 dBFS (peaks near 0).
- Output: OPA2134 is not rail-to-rail and runs at its minimum supply (5 V total), so the output
  swing is expected to be limited to roughly 0.5–0.7 V RMS — fine for −10 dBV gear, low for +4 dBu.

## Firmware stereo configuration (reviewed, no defect found)

- Seed 1.1 detected via PD3 = GND (same as libDaisy `CheckBoardVersion`).
- WM8731 on I2C2 (PH4/PB11), **slave**, MSB-first left-justified, 24-bit, `LRP=0`, `LRSWAP=0`
  (`Source/wm8731_daisy.c`).
- SAI1 block A = master RX, block B = synchronous slave TX, `SAI_I2S_MSBJUSTIFIED`, 24-bit,
  2 slots, 48 kHz (`GuitarPedal1590b/Src/main.c`); HAL MSB-justified → FS active-high, slot 0 = Left.
  Identical to libDaisy for Seed 1.1.
- `Source/Codec.cpp`: `HSAI_RX1 = hsai_BlockA1`, `HSAI_TX1 = hsai_BlockB1`; interleaved int32
  buffers, half/full DMA callbacks → `audioCallback`; ProgramVector format `AUDIO_FORMAT_24B32 | 2`.
- Open question: `Codec::start()` starts the master RX block before the synchronous slave TX block.
  A one-slot TX misalignment would swap the outputs; not proven.

## Hardware test results (2026-11-30)

Diagnostic patch: [`Tools/StereoDiag/StereoDiagPatch.hpp`](../Tools/StereoDiag/StereoDiagPatch.hpp).

| Test | Result |
|---|---|
| Input noise floor, nothing connected | L −79 dBFS, R −78 dBFS (both channels live) |
| B: mono TS into input (feeds Tip only) | patch-L ≈ −6.5 dBFS, patch-R at floor (−78): **Tip → patch-LEFT**, > 70 dB separation ✅ |
| B: TRS↔2×TS splitter, one leg fed, other leg open | each leg lands on its own patch channel ✅; ≈ −32 dB leakage into the open leg (open 2 MΩ node + cable capacitance, expected) |
| A: patch-LEFT 440 Hz only | **silent** in both ears (stereo headphones) ❌ |
| A: patch-RIGHT 440 Hz only | heard in the **left** ear = Tip ⚠️ (also after a full power cycle) |
| A: Ring output | silent for every test ❌ |
| Loopback (output → input via splitter) | **invalid**: taken while the output was dead after a soft reset (defect 2) |
| C (swap), D (one channel processed), E (line levels) | not run |

Unresolved explanation of the output result — either
(a) an output channel swap (patch-R lands on Tip) **plus** a dead Ring output path, or
(b) a single board/cabling fault. Next checks:
1. confirm the headphones/adapter give both ears on another device;
2. with a multimeter/scope, measure Daisy pins 18/19 and U4 pins 7/1 while StereoDiag mode 1
   (L only) and mode 2 (R only) play — this separates codec/firmware from the analog output stage.

## Known defects (not fixed)

1. **USB MIDI TX can stall permanently** — `Source/usbd_midi.c`: `midi_tx_lock` is set before each
   IN transfer and cleared only in `USBD_Midi_DataIn`; it is never reset on USB reset/init. An
   aborted IN transfer leaves `usbd_midi_ready()` false forever. Observed twice, each time right
   after audio cables were re-plugged; RX (notes/CCs) kept working. Cause suspected, not proven.
   Likely fix: clear `midi_tx_lock` on interface init/reset. Workaround: power cycle or soft reset.
2. **No audio output after a soft reset until power cycle** — `device_reset()` resets only the
   STM32, the WM8731 stays active, and `codec_init()` rewrites its interface registers while active
   (the datasheet requires deactivating first). `jump_to_bootloader()` already calls `codec_reset()`.
   Observed once. Likely fix: reset/deactivate the codec in `device_reset()` too.
3. **L/R swap setting `SW` is stored but not applied** — `settings.audio_codec_swaplr` is never used
   by `Codec.cpp`.

## USB MIDI investigation (concluded)

Notes reach patches via both delivery paths (`processMidi()` callback and note→`buttonChanged`),
from CoreMIDI and from the Patch Library editor keyboard, balanced on/off, no stuck notes, also after
replacing the patch. The original "no sound" report was the left-only *Midi Test Tone* patch on an
output that carries patch-RIGHT. Details and tools: README → *USB MIDI testing*.

## Diagnostic tools

| Tool | Purpose |
|---|---|
| `Tools/owl_sysex.py` | `.bin` → `.syx` (FirmwareSender-compatible); `-noflash` for patches |
| `Tools/verify_syx.c` | replays a firmware `.syx` through the bootloader logic |
| `Tools/syxsend.c` | send a `.syx` / bootloader request over CoreMIDI |
| `Tools/midiprobe.c` | send MIDI, print device replies (OWL SysEx as text) |
| `Tools/MidiDiag/MidiDiagPatch.hpp` | per-path note counters; notes 60–71 both channels, < 60 L only, ≥ 72 R only |
| `Tools/StereoDiag/StereoDiagPatch.hpp` | stereo test modes + per-channel peak/clip meters |

StereoDiag modes (Parameter A = CC 20, value `m*16+8`): 0 mute (`08`), 1 L 440 Hz (`18`),
2 R 440 Hz (`28`), 3 L 440 / R 660 (`38`), 4 passthrough (`48`), 5 swap (`58`),
6 passthrough with R −12 dB (`68`), 7 1 kHz both channels at −60 + 60·B dBFS, B = CC 21 (`78`).
Tones in modes 1–3 are −20 dBFS. Report (CC 67 = `0x22`):
`m<mode> in <L> <R> out <L> <R> clip <L> <R>`, peaks in tenths of dBFS (−999 = silence), clip counts
cumulative since the last mode change. Never use modes 4–6 with an output→input loopback (feedback).

Patches are built with [OwlProgram](https://github.com/RebelTechnology/OwlProgram) `PLATFORM=OWL3`
and run from RAM (upload + `SYSEX_FIRMWARE_RUN`), see README → *USB MIDI testing*. Loading any patch
from the Patch Library replaces a RAM-only diagnostic patch.

### Line-level procedure (test E, pending)

1. Input clip point: StereoDiag mode 0 (mute); raise a 1 kHz tone from the mixer until the clip
   counter starts increasing; note the mixer's output level there.
2. Output level: mode 7; step CC 21 upward, read the mixer input meter at each step until the
   waveform flattens.
