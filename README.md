# `vbassreworkd` — `REWORKD v3.00` Custom Firmware for Korg Volca Bass

> [!CAUTION]
> **EXPERIMENTAL / UNTESTED ON PHYSICAL HARDWARE (`UNTESTED LIVE`) — FLASH AT YOUR OWN RISK.**
>
> `REWORKD v3.00` has been verified extensively under C11 host simulation and ARM Cortex-M3 machine-code emulation, **but has NOT yet been flashed or tested on a physical Korg Volca Bass unit**. Flashing firmware carries an inherent risk of **permanent bricking**, unexpected audio/hardware behavior, or update failure. By building or flashing this firmware, you accept **100% of the risk**. Read [`DISCLAIMER.md`](./DISCLAIMER.md) before proceeding.
>
> **AVISO (ES):** *Firmware experimental **NO PROBADO EN HARDWARE FÍSICO (`UNTESTED LIVE`)**. Flashearlo conlleva riesgo de daño permanente o brickeo. Lee [`DISCLAIMER.md`](./DISCLAIMER.md) antes de continuar; lo haces 100% bajo tu propia cuenta y riesgo.*

---

## Overview

`REWORKD v3.00` is an open-source, clean-room custom firmware patcher for the **Korg Volca Bass** (Toshiba `TMPM330` ARM Cortex-M3 MCU + Cypress `PSoC 1` CapSense touch controller), built on top of the official **Korg `v1.02`** baseline (**BYO-ROM**: no Korg proprietary binaries or ROMs are included or redistributed).

All extended features default to **Off (`0`)** in Global Settings until you enable them via the extended Global Menu (`FUNC + Power`) or MIDI CC, preserving full stock panel workflow, analog filter/VCO character, and `0x3800` downgrade capability back to stock `v1.02`.

---

## What `REWORKD v3.00` Unlocks

| Feature Area | Details |
| :--- | :--- |
| **3-Channel Independent MIDI (`Multi-3Ch`)** | Address each analog oscillator independently across 3 consecutive MIDI channels: `Ch N -> VCO1`, `Ch N+1 -> VCO2`, `Ch N+2 -> VCO3` (modulo-16 wrap). |
| **3-Voice Paraphonic (`Poly3`) + 7 Voice Modes** | `Unison`, `Poly3` (round-robin with Smart Voice Stealing preserving the lowest root), `Octave`, `Fifth`, `Chord` (8 chord types via `CC 15`), `VcoCycle`, and `Multi-3Ch`, plus Single/Multi-Trigger EG. |
| **Built-in Clock-Synced Arpeggiator** | Modes `Up`, `Down`, `Up-Down`, `Order`, `Random`; `1..4` octaves; divisions `1/4..1/32` at `24 PPQN`; `Latch`; `Gate 5..100%`; `Swing 50..75%`; `MIDI TX Echo`; works from the 16-key touch panel and MIDI IN simultaneously. |
| **Extended Synthesis over MIDI** | `CC 74` Filter Cutoff (with pot-follow bypass until received), `CC 24..26` Velocity-to-VCF Accent & VCA dynamics, Split Dual ADSR (`VCF != VCA` via `CC 70, 46, 72..79`), and `LFO 2.0` (Triangle, Saw Down, Saw Up, Square, Sample & Hold, Clock Sync, Mod Wheel `CC 1` / Aftertouch). |
| **Per-VCO Control & Analog Drift** | Per-VCO Saw/Square override (`CC 17..19`), Mute (`CC 20..22`), Octave Shift (`CC 102..104`), and organic LFSR Analog Drift (`CC 16`, up to `±15 cents`). |
| **Sequencer & Program Change** | `v2.01`-style per-step velocity editing (`CC 31, 105, 106`), remote Active Step masks (`CC 107..109`), `Program Change 0..15` (RAM User `0..7` / Factory `8..15`), and deferred Flash save (`CC 118`). |
| **Global Menu Steps `9..16` & Downgrade Unlock** | Steps `9..16` (`ArPo/ArP1` .. `CCt0/CCt1`) in `FUNC + Power`, plus `0x3800 = 0x00 0xBF` (`nop`) so you can flash back to official Korg `v1.02` via `SYNC IN` at any time. |

---

## Tested vs Untested Status

| Category | Status | Verified Evidence / Scope |
| :--- | :---: | :--- |
| **C11 Host Simulation** | **PASS** | `6/6` test suites in [`tests/run-host-tests.mjs`](./tests/run-host-tests.mjs) + ARM Cortex-M3 76 B SRAM ABI check (`zig 0.17.1`). |
| **ARM Cortex-M3 Binary Emulation** | **PASS** | `8/8` scenarios (`T-EMU-01..08`) in [`tests/test_cortex_m3_unicorn.py`](./tests/test_cortex_m3_unicorn.py): `min_sp=0x20001f40`, `max_isr_insns=75`, `0` illegal Flash/PSoC/SRAM writes. |
| **Code Cave & Memory Budgets** | **PASS** | `7,544 / 10,240 B` code cave (`0xB800..0xDFFF`), `76 / 76 B` SRAM (`0x20001BB4..0x20001BFF`), PSoC 1 region (`0xE000..0xFFFF`) SHA-256 bit-exact intact. |
| **FSK `.wav` Encode/Decode Round-Trip** | **PASS** | `volca_fw_encode` -> `volca_fw_decode` bit-exact SHA-256 verification (`roundTripMatch: true`). |
| **Physical Volca Bass Hardware (`KLM-3200` / `KLM-3201`)** | **UNTESTED LIVE** | Not yet flashed onto a physical Volca Bass unit. |
| **Analog Switch Click/Pop & DAC Feel** | **UNTESTED LIVE** | Real-world analog EG gate transitions, ADC pot + `TMRB8` DAC summing feel, and `SYNC IN` FSK comparator tolerances on physical hardware. |
| **PSoC 1 I2C Real-World Bus Timing** | **UNTESTED LIVE** | Live CapSense touch latency and hardware I2C arbitration under real play conditions. |

See [`EMULATION-REPORT.md`](./EMULATION-REPORT.md) for the complete technical test ledger and the physical-hardware tester checklist.

---

## Quickstart (BYO-ROM Build)

### Prerequisites
- **Node.js `>= 20.0.0`**
- **Zig `0.17.1+`** (provides the freestanding ARM Cortex-M3 Thumb-2 compiler, linker, and host C11 compiler)
- **Official Korg Volca Bass `v1.02` firmware** (`.bin` or `.wav` downloaded by you from Korg Support)
- *(Optional)* `volca_fw_encode` / `volca_fw_decode` binaries in `PATH` or `--tools-dir` to generate and verify the FSK `.wav` audio updater

### 1. Build `REWORKD v3.00`

```bash
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.bin
```

Or from an official `.wav` update file (with FSK encoder/decoder tools in `./tools`):

```bash
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.wav --tools-dir ./tools
```

Outputs are written to `build/`:
- `build/volca_bass_reworkd.bin` (`65,536 B` patched firmware binary)
- `build/volca_bass_reworkd.wav` (FSK audio file for `SYNC IN`, when `volca_fw_encode` is available)
- `build/reworkd-build-receipt.json` and `build/reworkd-patch-manifest.json`

### 2. Run Verification Suites

```bash
npm test
python tests/test_cortex_m3_unicorn.py --json
```

---

## Documentation Index

| Document | Purpose |
| :--- | :--- |
| [`DISCLAIMER.md`](./DISCLAIMER.md) | Full legal disclaimer, bricking risk warning, and BYO-ROM policy (**EN + ES**) |
| [`USAGE.md`](./USAGE.md) | User guide: Global Menu Steps `1..16`, 7 Voice Modes, Arpeggiator, Dual ADSR, LFO 2.0, and 3 quick recipes |
| [`FLASHING.md`](./FLASHING.md) | Step-by-step build, FSK audio flashing (`SYNC IN`), verification (`3.00`), and downgrade to stock `v1.02` |
| [`MIDI-MAP.md`](./MIDI-MAP.md) | Complete 1:1 reference for all 48 `REWORKD` CCs, stock CCs, Program Change `0..15`, and `GLOB` bits `8..15` |
| [`EMULATION-REPORT.md`](./EMULATION-REPORT.md) | Pre-hardware test results (`zig cc 0.17.1`, Unicorn `T-EMU-01..08`, Host `6/6`) and `UNTESTED LIVE` checklist |
| [`LICENSE`](./LICENSE) | MIT License with explicit hardware damage/bricking exclusion |
