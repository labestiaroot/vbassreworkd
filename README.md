# `vbassreworkd` — `REWORKD v2.0` ("Volca Bass mk2") Custom Firmware

> [!CAUTION]
> **FIRST LIVE HARDWARE TESTED (BETA / WIP) — NO WARRANTY — FLASH AT YOUR OWN RISK.**
>
> `REWORKD v2.0` ("**Volca Bass mk2**") is a **Beta / Work-in-Progress** custom firmware. Core FSK flashing, boot, `FUNC + Power` Global Menu (`Steps 1..16`), sequencer playback, the 16-key capacitive touch strip (with Touch BugHunt anti-stuck & `STEP REC` passthrough hardening), the built-in Arpeggiator (including **Latch-on-Play**, **`HOLD REC + TAP PLAY`** live Latch toggle, and **`Arp-Rec-16`** recording into the 16-step sequencer), and `Poly3` paraphonic touch play have been **verified live on a physical Korg Volca Bass**. **External MIDI DIN IN / OUT has still NOT been tested on physical hardware** (MIDI workflows and MIDI-driven synthesis/clock features are verified in C11 host simulation and ARM Cortex-M3 emulation only — **UNTESTED LIVE**). Flashing unofficial firmware carries an inherent risk of **permanent bricking**, unexpected behavior, or hardware damage. By building or flashing this firmware, you accept **100% of the risk**. Read [`DISCLAIMER.md`](./DISCLAIMER.md) before proceeding.
>
> **AVISO (ES):** *Firmware **Beta / WIP** con pruebas en hardware real (`FIRST LIVE HARDWARE TESTED`). Flashear firmware no oficial conlleva riesgo de daño permanente, pérdida de patrones o brickeo; **MIDI DIN externo (IN/OUT) aún NO ha sido probado en hardware físico** (`UNTESTED LIVE`). Lee [`DISCLAIMER.md`](./DISCLAIMER.md) antes de continuar; lo haces 100% bajo tu propia cuenta y riesgo.*

---

## Overview & Single Rolling Version (`v2.0`)

`REWORKD v2.0` (**"Volca Bass mk2"**) is an open-source, clean-room custom firmware patcher for the **Korg Volca Bass** (Toshiba `TMPM330` ARM Cortex-M3 MCU + Cypress `PSoC 1` CapSense touch controller), built on top of the official **Korg `v1.02`** baseline. The git source repository itself contains **zero Korg proprietary binaries** (clean-room source code and patcher only), while pre-built `.wav` FSK audio updaters are attached to [GitHub Releases](https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0) for convenience.

**Single Rolling Version Policy:** **`v2.0`** ("Volca Bass mk2") is maintained as a **single rolling version** (binary header **`2.00`** / `0x0200` BE at `0x01FC..0x01FD`). Rather than incrementing major version numbers across incremental fixes, this release stays on **`v2.0`** and receives continuous bugfixes and refinements as live hardware testing progresses.

All extended features default to **Off (`0`)** in Global Settings until you enable them via the extended Global Menu (`FUNC + Power`) or MIDI CC, preserving full stock panel workflow, analog filter/VCO character, and `0x3800` downgrade capability back to stock `v1.02`.

---

## Live Hardware vs. Emulator Verification Matrix

| Category / Feature Area | Status | Verification Scope & Notes |
| :--- | :---: | :--- |
| **FSK `SYNC IN` Flash & `POWER + REC` Check** | **VERIFIED LIVE** | Flashed via `SYNC IN` audio updater; `POWER + REC` confirms **`2.00`** header and intact stock `PSoC 1` **`P0.08`**. |
| **Boot, Panel Controls, Global Menu & Sequencer** | **VERIFIED LIVE** | Normal boot, front-panel knobs/VCO controls, `FUNC + Power` Global Menu (`Steps 1..16`), and internal sequencer playback. |
| **16-Key Capacitive Touch Strip & BugHunt Hardening** | **VERIFIED LIVE** | 80 kHz Timer B0 pure-leaf ASM fast path; **`FUNC + pad` Race A/B anti-stuck guard** (pressing `FUNC`/`MEMORY`/`STEP MODE` while holding a pad or lifting `FUNC` before releasing `FUNC + 11` Sustain cleanly releases notes & blocks phantom triggers); **live `OCTAVE` shift anti-stuck guard**; native **`STEP REC` (`FUNC + REC`, `ui_mode == 0x27`) 100% stock passthrough**. |
| **Built-in Arpeggiator & `Arp-Rec-16` (Touch Keyboard)** | **VERIFIED LIVE** | Live arpeggiated touch play with **Latch-on-Play (`PLAY` required, auto-flushes on stop)**, **Live Panel Latch Toggle (`HOLD REC + TAP PLAY` -> `Ltc1`/`Ltc0`)** without toggling `PLAY`/arming `REC`/rebooting, and **`Arp-Rec-16`** (arm `REC` + play touch chord -> auto-starts `PLAY`, records 16 exact Arp steps, auto-disarms `REC` & flushes at Step 16). |
| **`Poly3` 3-Voice Paraphonic (Touch Keyboard)** | **VERIFIED LIVE** | `ArPo` + `PLy1` live paraphonic play from the touch strip, including Single-Trigger physical VCO2/VCO3 audio-gate unmuting, front-panel VCO group preservation, and live `OCTAVE` shift anti-stuck release. |
| **External MIDI DIN IN / OUT & Extended CCs** | **UNTESTED LIVE** | **NOT tested on physical hardware.** Verified in ARM Cortex-M3 emulation & C11 host tests only: all MIDI CCs (`CC 1, 14..26, 31, 46, 70..119`), `Multi-3Ch` (`Ch N / N+1 / N+2`), `Program Change 0..15`, External `24 PPQN` Clock Sync, `MIDI TX Echo`, Split Dual ADSR, `LFO 2.0`, LFSR Analog Drift via CC, and Step Velocity via CC (`CC 118` flash commit). |
| **C11 Host Simulation** | **PASS** | **`7/7` suites** in [`tests/run-host-tests.mjs`](./tests/run-host-tests.mjs) (`zig 0.17.1`, `-std=c11 -Wall -Wextra -Werror -pedantic -Wvla`) + Thumb-2 `76 B` SRAM ABI check. |
| **ARM Cortex-M3 Binary Emulation** | **PASS** | **`8/8` scenarios (`T-EMU-01..08`)** in [`tests/test_cortex_m3_unicorn.py`](./tests/test_cortex_m3_unicorn.py): `max_isr_insns=36` (`<= 45`, `500`-cycle Timer B0 budget), `min_sp=0x20001f30`, `0` illegal Flash/PSoC/SRAM writes, **`16` Thumb-2 trampolines** (including slot `15` at `0x00001AA8` for the panel button hook). |
| **Code Cave, SRAM & FSK Round-Trip** | **PASS** | **`8,792 / 10,240 B`** code cave (`0xB800..0xDFFF`, `1,448 B` free headroom), **`76 / 76 B`** SRAM (`0x20001BB4..0x20001BFF` — zero additional SRAM bytes; reuses free bitfields in `arp_dir_oct` & `glob_pending`), `2.00` (`0x0200` BE) header, bit-exact `volca_fw_encode -n Bass -v 2.00` round-trip (`roundTripMatch: true`). |

See [`EMULATION-REPORT.md`](./EMULATION-REPORT.md) for the complete technical test ledger, live-discovered bugfix notes, and remaining hardware test checklist.

---

## What `REWORKD v2.0` ("Volca Bass mk2") Unlocks

| Feature Area | Details |
| :--- | :--- |
| **3-Channel Independent MIDI (`Multi-3Ch`)** | Address each analog oscillator independently across 3 consecutive MIDI channels: `Ch N -> VCO1`, `Ch N+1 -> VCO2`, `Ch N+2 -> VCO3` (modulo-16 wrap). |
| **3-Voice Paraphonic (`Poly3`) + 7 Voice Modes** | `Unison`, `Poly3` (round-robin with Smart Voice Stealing preserving the lowest root), `Octave`, `Fifth`, `Chord` (8 chord types via `CC 15`), `VcoCycle`, and `Multi-3Ch`, plus Single/Multi-Trigger EG. |
| **Built-in Clock-Synced Arpeggiator & `Arp-Rec-16`** | Modes `Up`, `Down`, `Up-Down`, `Order`, `Random`; `1..4` octaves; divisions `1/4..1/32` at `24 PPQN`; **Latch-on-Play (`PLAY` required)** + **`HOLD REC + TAP PLAY`** live panel Latch toggle (`Ltc1`/`Ltc0`); **`Arp-Rec-16`** (records 16 Arp steps straight into the internal sequencer and auto-disarms); `Gate 5..100%`; `Swing 50..75%`; `MIDI TX Echo`; 16-key touch panel + MIDI IN. |
| **Extended Synthesis over MIDI** | `CC 74` Filter Cutoff (with pot-follow bypass until received), `CC 24..26` Velocity-to-VCF Accent & VCA dynamics, Split Dual ADSR (`VCF != VCA` via `CC 70, 46, 72..79`), and `LFO 2.0` (Triangle, Saw Down, Saw Up, Square, Sample & Hold, Clock Sync, Mod Wheel `CC 1` / Aftertouch). |
| **Per-VCO Control & Analog Drift** | Per-VCO Saw/Square override (`CC 17..19`), Mute (`CC 20..22`), Octave Shift (`CC 102..104`), and organic LFSR Analog Drift (`CC 16`, up to `±15 cents`). |
| **Sequencer & Program Change** | Per-step velocity editing (`CC 31, 105, 106`), remote Active Step masks (`CC 107..109`), `Program Change 0..15` (RAM User `0..7` / Factory `8..15`), and deferred Flash save (`CC 118`). |
| **Global Menu Steps `9..16` & Downgrade Unlock** | Steps `9..16` (`ArPo/ArP1` .. `CCt0/CCt1`) in `FUNC + Power`, plus `0x3800 = 0x00 0xBF` (`nop`) so you can flash back to official Korg `v1.02` via `SYNC IN` at any time. |

---

## Quickstart

### Option A: Download Ready-to-Flash `.wav` (Easiest)

1. Download **`volca_bass_reworkd_v2.0.wav`** and **`SHA256SUMS.txt`** from the [`v2.0` GitHub Release](https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0).
2. Verify the SHA-256 checksum against `SHA256SUMS.txt` before flashing:

```bash
# Linux / macOS
sha256sum -c SHA256SUMS.txt --ignore-missing

# Windows PowerShell
Get-FileHash .\volca_bass_reworkd_v2.0.wav -Algorithm SHA256
```

3. Hold **`FUNC` + `PLAY`** while powering **ON** your Volca Bass until the display reads **`"UPdt"`**, then play `volca_bass_reworkd_v2.0.wav` directly into **`SYNC IN`** (`75%–85%` volume, no EQ/notifications — **never** through speakers or headphones).
4. Follow the full flashing, `POWER + REC` verification (`2.00` / `P0.08`), and stock `v1.02` downgrade instructions in [`FLASHING.md`](./FLASHING.md).

### Option B: Build From Source (BYO-ROM)

#### Prerequisites
- **Node.js `>= 20.0.0`**
- **Zig `0.17.1+`** (provides the freestanding ARM Cortex-M3 Thumb-2 compiler, linker, and host C11 compiler)
- **Official Korg Volca Bass `v1.02` firmware** (`.bin` or `.wav` downloaded by you from Korg Support)
- *(Optional)* `volca_fw_encode` / `volca_fw_decode` binaries in `PATH` or `--tools-dir` to generate and verify the FSK `.wav` audio updater (`volca_fw_encode -n Bass -v 2.00`)

#### 1. Build `REWORKD v2.0`

```bash
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.bin
```

Or from an official `.wav` update file (with FSK encoder/decoder tools in `./tools`):

```bash
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.wav --tools-dir ./tools
```

Outputs are written to `build/`:
- `build/volca_bass_reworkd.bin` (`65,536 B` patched firmware binary with `0x0200` / `2.00` BE header)
- `build/volca_bass_reworkd.wav` (FSK audio file for `SYNC IN`, encoded with `-n Bass -v 2.00` when `volca_fw_encode` is available)
- `build/reworkd-build-receipt.json` and `build/reworkd-patch-manifest.json`

#### 2. Run Verification Suites

```bash
npm test
python tests/test_cortex_m3_unicorn.py --json
```

---

## Documentation Index

| Document | Purpose |
| :--- | :--- |
| [`DISCLAIMER.md`](./DISCLAIMER.md) | Full legal disclaimer, bricking risk warning, and zero-binary git / release asset policy (**EN + ES**) |
| [`USAGE.md`](./USAGE.md) | User guide: Global Menu Steps `1..16`, 7 Voice Modes, `Poly3` touch tips, Arpeggiator (`HOLD REC + TAP PLAY`, Latch-on-Play, `Arp-Rec-16`), Dual ADSR, LFO 2.0, and quick recipes |
| [`FLASHING.md`](./FLASHING.md) | Release `.wav` flashing, BYO-ROM source build, FSK audio flashing (`SYNC IN`), `POWER + REC` verification (`2.00` / `P0.08`), and downgrade to stock `v1.02` |
| [`MIDI-MAP.md`](./MIDI-MAP.md) | Complete 1:1 reference for all 48 `REWORKD` CCs, stock CCs, Program Change `0..15`, and `GLOB` bits `8..15` |
| [`EMULATION-REPORT.md`](./EMULATION-REPORT.md) | Live hardware vs. emulator verification matrix, Arp/BugHunt live-tested fixes, `zig 0.17.1` budgets, Unicorn `T-EMU-01..08`, and Host `7/7` results |
| [`LICENSE`](./LICENSE) | MIT License with explicit hardware damage/bricking exclusion |
