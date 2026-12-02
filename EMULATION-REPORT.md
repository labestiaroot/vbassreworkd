# Pre-Hardware Emulation & Verification Report (`REWORKD v3.00`)

> [!IMPORTANT]
> **All results below were obtained in compiler checks, C11 host simulation, and ARM Cortex-M3 binary emulation.** Physical Volca Bass hardware testing (`UNTESTED LIVE`) has **not** yet been performed. See Section 4 for what emulation does not cover.

---

## 1. ARM Cortex-M3 Build & Memory Footprint (`zig cc 0.17.1`)

Firmware compilation targets bare-metal Toshiba `TMPM330` (ARM Cortex-M3 Thumb-2) using:

```text
zig cc -target thumb-freestanding-eabi -mcpu=cortex_m3 -Os -std=c11 -Wall -Wextra -Werror -pedantic -Wvla -ffreestanding -fno-builtin -fno-exceptions -fdata-sections -ffunction-sections
```

| Metric | Measured Result | Budget / Constraint | Status |
| :--- | :---: | :---: | :---: |
| **Code Cave Footprint (`0xB800..0xDFFF`)** | **`7,544 B`** | `<= 10,240 B` | **PASS** (`2,696 B` spare) |
| **REWORKD SRAM Footprint (`0x20001BB4..0x20001BFF`)** | **`76 B`** | Exact `76 B` | **PASS** (`_Static_assert` enforced) |
| **Patched ROM Size** | **`65,536 B`** | Exact `65,536 B` | **PASS** |
| **Cypress `PSoC 1` Image (`0xE000..0xFFFF`)** | **Bit-exact intact** | SHA-256 `de7d3bdcf3965cc812f28e4545771031ca6d62ea7cf6b199e62d62e5204a703c` | **PASS** |
| **Downgrade Unlock (`0x3800..0x3801`)** | **`0x00 0xBF` (`nop`)** | Bypass `<=` version lock | **PASS** |
| **FSK `.wav` Encode/Decode Round-Trip** | **Bit-exact SHA-256 match** | `roundTripMatch: true` | **PASS** |

---

## 2. ARM Cortex-M3 Binary Emulation (`tests/test_cortex_m3_unicorn.py`)

Using Unicorn Engine (`UC_ARCH_ARM`, `UC_MODE_THUMB | UC_MODE_MCLASS`), the compiled `65,536 B` patched binary executes real Thumb-2 machine instructions across **8 end-to-end scenarios (`T-EMU-01..T-EMU-08`)**, with strict read+exec protection on Main Flash (`0x0000..0xFFFF`) and write-trap monitoring on stock SRAM overlay (`0x20000000..0x200001FF`).

**Run command:** `python tests/test_cortex_m3_unicorn.py --json`  
**Overall result:** **`8/8 PASS`** | `min_sp=0x20001f40` | `max_isr_insns=75` | `flashWrites=0` | `sramOverlayWrites=0`

| Scenario | Scope Verified | Key Observed Metrics | Result |
| :--- | :--- | :--- | :---: |
| **`T-EMU-01`** | Reset Vector & Watchdog Timer Disable | `vec0Sp=0x20002000`, `vec1Reset=0x10d`, `wdmod=0`, `wdcr=0xb1`, `insns=12` | **PASS** |
| **`T-EMU-02`** | Global Menu Hooks (`0x0868`, `0x08BA`) | Steps `9..16` labels (`ArPo`/`ArP1`), `committedFlags=0x961`, `spBalanced=true` | **PASS** |
| **`T-EMU-03`** | MIDI CC Dispatch (`0x3AE8 -> 0x3BB6 -> 0x3BC8`) | `sramMagic=0x5257`, `voiceMode=1` (`Poly3`), `cutoffCc74=100`, `arpCfg=0x45`, panic `AllNotesOff=1` | **PASS** |
| **`T-EMU-04`** | MIDI RX Ext (`0x1FE0`: `0xE0`/`0xC0`/`0xD0`) | Pitch bend passthrough intact, `PC 8` copied `256` preset bytes, Aftertouch `0xD0=91` -> `mod_wheel=91` | **PASS** |
| **`T-EMU-05`** | Note-On/Off (`0x3BFA`/`0x3C18`) & Arp Clock (`0x2D34`) | `Unison` stock fallthrough, `Poly3` voice stealing `[36, 48, 60]`, `Multi-3Ch` `[36, 48, 60]`, Arp clock `[48, 52, 55]` | **PASS** |
| **`T-EMU-06`** | Start/Stop, Tick, Touch Arp, Step TX, VCO/EG Hooks | `startStopVerified=true`, deferred Flash commit serviced, touch arp `[45, 47]`, step TX `[0x90, 48, 99]`, `Maj7` `[48, 52, 59]`, EG vel `115` | **PASS** |
| **`T-EMU-07`** | Fast DSP PWM ISR (`0xA2D8 -> 0xB838`) | Bypass `74` insns (`0x500000`), Active `CC 74=100` `75` insns (`0x740000`), `r1..r11` preserved (`regsIntact=true`) | **PASS** |
| **`T-EMU-08`** | Hardware Flash / SRAM / Stack Protection | `flashWrites=0`, `sramOverlayWrites=0`, `min_sp=0x20001f40` (`192 B` max used, `704 B` above `0x20001C80` guard), negative PSoC write trap verified | **PASS** |

---

## 3. C11 Host Emulation Suite (`tests/run-host-tests.mjs`)

**Run command:** `node tests/run-host-tests.mjs` (or `npm test`)  
**Overall result:** **`6/6` suites PASS** + ARM Cortex-M3 Thumb-2 SRAM ABI check (`exact 76 B`, `zig 0.17.1`).

Covered suites in [`tests/test_reworkd_host.c`](./tests/test_reworkd_host.c):
1. `test_sram_layout_and_init` — `76 B` struct parity, magic `0x5257`, `0x80` cutoff bypass, LFSR `0xACE1` init.
2. `test_stress_zero_stuck_notes_and_voice_modes` — `Poly3` Single/Multi-Trigger, Smart Voice Stealing, 30-cycle rapid chord stress + panic (`CC 120`/`123`/`119`), `VcoCycle`, `Octave`, `Fifth`, `Chord`, `Unison`.
3. `test_multi_3ch_independent_and_wrap` — Independent `Ch N / N+1 / N+2` routing and modulo-16 wrap (`Ch 15 -> 15, 16, 1`).
4. `test_arpeggiator_full_engine` — `Up`, `Down`, `Up-Down`, `Order`, `Random`, `1..4` octaves, `24 PPQN` divisions, `Latch`, `Gate 5..100%`, `Swing 50..75%`, Touch 16-key + MIDI IN merge, `MIDI TX Echo`.
5. `test_modulation_and_v201_parity` — Dual ADSR, `CC 74` clamping, Velocity-to-VCF Accent, LFO 2.0 (`CC 27..30`, `CC 1`), Per-VCO wave/mute/oct/drift, `v2.01` step velocity TX, `PC 0..15`.
6. `test_midi_clamp7_and_sysex_qa_guard` — 7-bit clamping for corrupt `0x80..0xFF` bytes, zero collision with stock CCs, and SysEx guard ensuring no unintended state mutation.

---

## 4. What Emulation Does NOT Cover (`UNTESTED LIVE` Checklist)

Emulation proves deterministic machine-code correctness, stack safety, and memory isolation, **not physical analog electronics or real-world bus timing**. Early community testers flashing at their own risk are encouraged to verify and report results via GitHub Issues on:

- [ ] **FSK `SYNC IN` Flash & Downgrade Cycle:** Boot into `FUNC + PLAY` (`"UPdt"`), flash `volca_bass_reworkd.wav`, verify `REC + Power` shows `3.00` / `P0.08`, then downgrade back to stock `v1.02` (`1.02` / `P0.08`).
- [ ] **Global Menu Steps `9..16` & Flash Commit:** Toggle Steps `9..16` in `FUNC + Power`, save with `REC`, power-cycle, and confirm settings persist without corrupting User Patterns `1..8`.
- [ ] **Physical Analog Behavior:** Listen for EG click/pop artifacts in `Poly3` Single-Trigger vs Multi-Trigger, `VcoCycle`, and `Multi-3Ch`, plus real-world `CC 74` + physical `CUTOFF` pot feel.
- [ ] **PSoC 1 I2C & Touch Arp Latency:** Test per-VCO Saw/Square overrides (`CC 17..19`) and rapid 16-key touch arpeggio input under real hardware I2C timing.
- [ ] **24 PPQN `SYNC IN` & MIDI Clock Jitter:** Verify tight sync across `SYNC IN`, `MIDI Clock 0xF8`, and `MIDI TX Echo` (`CC 87`).
