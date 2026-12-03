# Hardware & Emulation Verification Report (`REWORKD v2.0` — "Volca Bass mk2")

> [!IMPORTANT]
> **Current Status: `FIRST LIVE HARDWARE TESTED (BETA / WIP)`.**
> Core flashing, `POWER + REC` verification (`2.00` / `P0.08`), Global Menu (`Steps 1..16`), sequencer playback, the 16-key capacitive touch strip, the built-in Arpeggiator, and `Poly3` touch play have been **verified live on a physical Korg Volca Bass**. External MIDI DIN IN/OUT and extended MIDI synthesis/clock features are **verified in C11 host simulation and ARM Cortex-M3 emulation** and remain **Pending Live MIDI Test**.

---

## 1. Live Hardware vs. Emulator Verification Matrix

| Area | Verification Tier | Status | Details & Evidence |
| :--- | :---: | :---: | :--- |
| **FSK `SYNC IN` Flash & `POWER + REC` Check** | Physical Hardware | **VERIFIED LIVE** | `volca_fw_encode -n Bass -v 2.00` flashed via `SYNC IN`; `POWER + REC` displays `2.00` (`0x0200` BE) and intact `P0.08` (`PSoC 1`). |
| **Boot, Front Panel, `FUNC + Power` & Sequencer** | Physical Hardware | **VERIFIED LIVE** | Normal boot, panel knobs/VCO selection, Global Menu `Steps 1..16` persistence, and internal sequencer playback. |
| **16-Key Capacitive Touch Strip** | Physical Hardware | **VERIFIED LIVE** | Stable under live play after fixing the 80 kHz Timer B0 ISR livelock (pure-leaf Thumb-2 ASM fast path). |
| **Built-in Arpeggiator (Touch Keyboard)** | Physical Hardware | **VERIFIED LIVE** | Live arpeggiator note ingestion and clock-synced playback from the 16-key touch panel. |
| **`Poly3` Paraphonic Play (Touch Keyboard)** | Physical Hardware | **VERIFIED LIVE** | `ArPo` + `PLy1` 3-voice paraphonic chords on the touch strip after Single-Trigger VCO2/VCO3 physical audio-gate unmuting & VCO group preservation fixes. |
| **External MIDI DIN IN/OUT & Extended CCs** | Unicorn + Host Sim | **Pending Live MIDI Test** | `CC 1, 14..26, 31, 46, 70..119`, `Multi-3Ch` (`Ch N / N+1 / N+2`), `Program Change 0..15`, External `24 PPQN` Clock Sync, `MIDI TX Echo`, Split Dual ADSR, `LFO 2.0`, LFSR Drift, Step Velocity (`CC 118`). |

---

## 2. Live-Discovered Hardware Bugs & Fixes

Real-hardware testing on a physical Volca Bass immediately surfaced two hardware-timing and analog-gate behaviors that did not fail in unit-level isolation and were resolved directly in `REWORKD v2.0`:

1. **80 kHz Timer B0 ISR Livelock (`max_isr_insns`: `75` -> `36`):**
   - **Symptom on physical hardware:** The stock Timer B0 DSP PWM ISR runs at `80 kHz` (`500` CPU cycles / `12.5 us` budget at `40 MHz`). An earlier C-compiled prologue/call path pushed `r0..r12` and hit up to `75` instructions per interrupt, starving main-loop `PSoC 1` CapSense touch scanning.
   - **Fix:** Rewrote `reworkd_stub_dsp_isr_fast` as a **pure-leaf Thumb-2 ASM fast path** (`__attribute__((naked))`) that pushes only `r1, r3` (`8 B`), performs zero subroutine calls, exits early when `CC 74 == 0x80` and `lfo_cutoff_depth == 0`, and clamps PWM `[0x00010000 .. 0x00F8FFFF]` inline.
   - **Verified result:** Reduced `max_isr_insns` from `75` down to **`36`** (`<= 45` threshold), keeping the 16-key touch strip and panel UI responsive at `80 kHz`.

2. **Single-Trigger VCO2/VCO3 Audio-Gate Muting & Touch `Poly3` Interception:**
   - **Symptom on physical hardware:** In `Poly3` Single-Trigger mode (`ArPo` + `PLy1`), pressing a 2nd or 3rd note while holding a root note assigned pitch to `VCO2` / `VCO3` without opening their physical audio gates (because the shared EG was already running), and touch-keyboard chords routed through stock mono touch handling instead of `Poly3` allocation.
   - **Fix:**
     - In `reworkd_plat_eg_note_on` (`velocity == 0` Single-Trigger path), newly assigned VCO bits not already active in `eg[0x06]` now unmute their physical VCO audio gates via `0x00003F8C` and `0x00000E2E` (or set pending bits in `eg[0x3D]` when the EG pending mask is non-zero).
     - `reworkd_plat_trigger_vco_note_q8` temporarily enables the target VCO bit in `synth[0x0F]` and restores the user's front-panel VCO group mask afterward.
     - `reworkd_c_touch_hook` intercepts Play/Note touch masks (`ui_mode == 0x00` or `0x27`) whenever Arp is On or a paraphonic mode such as `Poly3` is active.

---

## 3. ARM Cortex-M3 Build & Memory Footprint (`zig cc 0.17.1`)

Firmware compilation targets bare-metal Toshiba `TMPM330` (ARM Cortex-M3 Thumb-2) using:

```text
zig cc -target thumb-freestanding-eabi -mcpu=cortex_m3 -Os -std=c11 -Wall -Wextra -Werror -pedantic -Wvla -ffreestanding -fno-builtin -fno-exceptions -fdata-sections -ffunction-sections
```

| Metric | Measured Result | Budget / Constraint | Status |
| :--- | :---: | :---: | :---: |
| **Version Header (`0x01FC..0x01FD`)** | **`0x0200` (`2.00` BE)** | Rolling `v2.0` header | **PASS** |
| **Code Cave Footprint (`0xB800..0xDFFF`)** | **`7,996 B`** | `<= 10,240 B` | **PASS** (`2,244 B` headroom) |
| **REWORKD SRAM Footprint (`0x20001BB4..0x20001BFF`)** | **`76 B`** | Exact `76 B` | **PASS** (`_Static_assert` enforced) |
| **Patched ROM Size** | **`65,536 B`** | Exact `65,536 B` | **PASS** |
| **Cypress `PSoC 1` Image (`0xE000..0xFFFF`)** | **Bit-exact intact** | SHA-256 `de7d3bdcf3965cc812f28e4545771031ca6d62ea7cf6b199e62d62e5204a703c` | **PASS** |
| **Downgrade Unlock (`0x3800..0x3801`)** | **`0x00 0xBF` (`nop`)** | Bypass `<=` version lock | **PASS** |
| **FSK `.wav` Round-Trip (`-n Bass -v 2.00`)** | **Bit-exact SHA-256 match** | `roundTripMatch: true` | **PASS** |

---

## 4. ARM Cortex-M3 Binary Emulation (`tests/test_cortex_m3_unicorn.py`)

Using Unicorn Engine (`UC_ARCH_ARM`, `UC_MODE_THUMB | UC_MODE_MCLASS`), the compiled `65,536 B` patched binary executes real Thumb-2 machine instructions across **8 end-to-end scenarios (`T-EMU-01..T-EMU-08`)**, with strict read+exec protection on Main Flash (`0x0000..0xFFFF`) and write-trap monitoring on stock SRAM overlay (`0x20000000..0x200001FF`).

**Run command:** `python tests/test_cortex_m3_unicorn.py --json`  
**Overall result:** **`8/8 PASS`** | `min_sp=0x20001f40` | `max_isr_insns=36` (`<= 45` threshold) | `flashWrites=0` | `sramOverlayWrites=0`

| Scenario | Scope Verified | Key Observed Metrics | Result |
| :--- | :--- | :--- | :---: |
| **`T-EMU-01`** | Reset Vector & Watchdog Timer Disable | `vec0Sp=0x20002000`, `vec1Reset=0x10d`, `wdmod=0`, `wdcr=0xb1`, `insns=12` | **PASS** |
| **`T-EMU-02`** | Global Menu Hooks (`0x0868`, `0x08BA`) | Steps `9..16` labels (`ArPo`/`ArP1`), `committedFlags=0x961`, `spBalanced=true` | **PASS** |
| **`T-EMU-03`** | MIDI CC Dispatch (`0x3AE8 -> 0x3BB6 -> 0x3BC8`) | `sramMagic=0x5257`, `voiceMode=1` (`Poly3`), `cutoffCc74=100`, `arpCfg=0x45`, panic `AllNotesOff=1` | **PASS** |
| **`T-EMU-04`** | MIDI RX Ext (`0x1FE0`: `0xE0`/`0xC0`/`0xD0`) | Pitch bend passthrough intact, `PC 8` copied `256` preset bytes, Aftertouch `0xD0=91` -> `mod_wheel=91` | **PASS** |
| **`T-EMU-05`** | Note-On/Off (`0x3BFA`/`0x3C18`) & Arp Clock (`0x2D34`) | `Unison` stock fallthrough, `Poly3` voice stealing `[36, 48, 60]`, `Multi-3Ch` `[36, 48, 60]`, Arp clock `[48, 52, 55]` | **PASS** |
| **`T-EMU-06`** | Start/Stop, Tick, Touch Arp & Touch `Poly3`, Step TX, VCO/EG Hooks | `startStopVerified=true`, deferred Flash commit serviced, touch arp `[45, 47]`, touch `Poly3` `[45, 49, 52]` opens `eg[0x06]=0x07` while preserving `synth[0x0F]`, step TX `[0x90, 48, 99]`, `Maj7` `[48, 52, 59]`, EG vel `115` | **PASS** |
| **`T-EMU-07`** | Pure-Leaf ASM DSP PWM ISR (`0xA2D8 -> 0xB838`) | Uninit/Bypass (`0x500000`), Active `CC 74=100` (`0x740000`), Active + LFO (`0x7C0000`), **`max_isr_insns=36`** (`<= 45` threshold, `500`-cycle / `12.5 us` Timer B0 budget), `r1..r11` preserved (`regsIntact=true`) | **PASS** |
| **`T-EMU-08`** | Hardware Flash / SRAM / Stack Protection | `flashWrites=0`, `sramOverlayWrites=0`, `min_sp=0x20001f40` (`192 B` max used, `704 B` above `0x20001C80` guard), negative PSoC write trap verified | **PASS** |

---

## 5. C11 Host Emulation Suite (`tests/run-host-tests.mjs`)

**Run command:** `node tests/run-host-tests.mjs` (or `npm test`)  
**Overall result:** **`6/6` suites PASS** + ARM Cortex-M3 Thumb-2 SRAM ABI check (`exact 76 B`, `zig 0.17.1`, `-Werror`).

Covered suites in [`tests/test_reworkd_host.c`](./tests/test_reworkd_host.c):
1. `test_sram_layout_and_init` — `76 B` struct parity, magic `0x5257`, `0x80` cutoff bypass, LFSR `0xACE1` init.
2. `test_stress_zero_stuck_notes_and_voice_modes` — `Poly3` Single/Multi-Trigger, Smart Voice Stealing, 30-cycle rapid chord stress + panic (`CC 120`/`123`/`119`), `VcoCycle`, `Octave`, `Fifth`, `Chord`, `Unison`.
3. `test_multi_3ch_independent_and_wrap` — Independent `Ch N / N+1 / N+2` routing and modulo-16 wrap (`Ch 15 -> 15, 16, 1`).
4. `test_arpeggiator_full_engine` — `Up`, `Down`, `Up-Down`, `Order`, `Random`, `1..4` octaves, `24 PPQN` divisions, `Latch`, `Gate 5..100%`, `Swing 50..75%`, Touch 16-key + MIDI IN merge, `MIDI TX Echo`.
5. `test_modulation_and_v201_parity` — Dual ADSR, `CC 74` clamping, Velocity-to-VCF Accent, LFO 2.0 (`CC 27..30`, `CC 1`), Per-VCO wave/mute/oct/drift, step velocity TX, `PC 0..15`.
6. `test_midi_clamp7_and_sysex_qa_guard` — 7-bit clamping for corrupt `0x80..0xFF` bytes, zero collision with stock CCs, and SysEx guard ensuring no unintended state mutation.

---

## 6. Live Hardware Test Checklist (Completed vs. Remaining)

### Completed on Physical Volca Bass Hardware
- [x] **FSK `SYNC IN` Flash & `POWER + REC` Check:** Flashed `volca_bass_reworkd.wav` (`-n Bass -v 2.00`), verified `POWER + REC` alternates `2.00` and intact `P0.08`.
- [x] **Boot, Front Panel, Global Menu `Steps 1..16` & Sequencer:** Verified normal boot, panel controls, `FUNC + Power` settings, and sequencer playback.
- [x] **16-Key Capacitive Touch Strip:** Confirmed responsive touch scanning after 80 kHz pure-leaf ASM ISR hardening.
- [x] **Built-in Arpeggiator (Touch Keyboard):** Verified live arpeggiated playback from the 16-key touch panel.
- [x] **`Poly3` Touch Keyboard (`ArPo` + `PLy1`):** Verified 3-voice paraphonic chords on the touch strip with Single-Trigger physical VCO2/VCO3 audio-gate unmuting and VCO group preservation.

### Remaining (`Pending Live MIDI Test`)
- [ ] **External MIDI DIN IN/OUT & Extended CCs:** Test `CC 1, 14..26, 31, 46, 70..119`, `Multi-3Ch` (`Ch N / N+1 / N+2`), `Program Change 0..15`, and `MIDI TX Echo` (`CC 87` / Step 16 `CCt1`).
- [ ] **External `24 PPQN` MIDI Clock & `SYNC IN` Jitter:** Verify tight sync across external `MIDI Clock 0xF8`, `Start 0xFA`, `Stop 0xFC`, and `SYNC IN`.
- [ ] **Split Dual ADSR, `LFO 2.0`, LFSR Drift & Step Velocity (`CC 118`):** Audition real-world analog filter/VCA response and deferred Flash commit (`CC 118 = 127`) over DIN MIDI.
- [ ] **Downgrade Cycle Check (`v2.0` -> `v1.02`):** Verify `SYNC IN` downgrade back to official Korg `v1.02` (`1.02` / `P0.08`) on a physical unit.
