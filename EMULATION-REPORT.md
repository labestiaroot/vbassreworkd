# Hardware & Emulation Verification Report (`REWORKD v2.0` — "Volca Bass mk2")

> [!IMPORTANT]
> **Current Status: `LIVE HARDWARE BETA (ROLLING v2.0)`.**
> Core flashing, `POWER + REC` verification (`2.00` / `P0.08`), Global Menu (`Steps 1..16`), sequencer playback, the 16-key capacitive touch strip (including Touch BugHunt anti-stuck & `STEP REC` passthrough hardening), the built-in Arpeggiator (**Latch-on-Play** and **`Arp-Rec-16`**), and `Poly3` touch play have been **verified live on a physical Korg Volca Bass**.
> - **Emulator-Verified (`9/9` Unicorn + `9/9` C11) · Ready for Live Hardware Test:** The **Live Mk2 Menu Pro (`Double-Tap FUNC`)** — covering Staged `mk2_draft`, Hold-to-Peek (`>= 300 ms`), Pad `16` (`----`) reservation, Bar-End Apply, `STEP MODE` Live Switch (`1.5 s`), Dual `FUNC` (Stock Passthrough + Literal `Undo`), 3-Way `MEMORY` (`rLd ` / `M 1..8` / `I M1..8`), and Per-Memory `M1..M8` Save (`0xE0..0xEF`) — passes all 6 flows in ARM Cortex-M3 Unicorn (`T-EMU-09`) and C11 host simulation (`9/9`) and is ready to flash and test on physical hardware.
> - **Untested Live (`UNTESTED LIVE`):** **External MIDI DIN IN / OUT** has still **NOT** been tested on physical hardware — all MIDI CCs, `Multi-3Ch`, `Program Change`, External `24 PPQN` Clock Sync, `MIDI TX Echo`, Split Dual ADSR, `LFO 2.0`, LFSR Drift via CC, and Step Velocity via CC remain verified in ARM Cortex-M3 emulation & C11 host tests only.

---

## 1. Live Hardware vs. Emulator Verification Matrix

| Area | Verification Tier | Status | Details & Evidence |
| :--- | :---: | :---: | :--- |
| **FSK `SYNC IN` Flash & `POWER + REC` Check** | Physical Hardware | **VERIFIED LIVE** | `volca_fw_encode -n Bass -v 2.00` flashed via `SYNC IN`; `POWER + REC` displays `2.00` (`0x0200` BE) and intact `P0.08` (`PSoC 1`). |
| **Boot, Front Panel, `FUNC + Power` & Sequencer** | Physical Hardware | **VERIFIED LIVE** | Normal boot, panel knobs/VCO selection, Global Menu `Steps 1..16` persistence, and internal sequencer playback. |
| **16-Key Capacitive Touch Strip & BugHunt Hardening** | Physical Hardware | **VERIFIED LIVE** | Stable at 80 kHz (pure-leaf Thumb-2 ASM ISR fast path); **`FUNC + pad` Race A/B anti-stuck guard** (`FUNC`/`MEMORY`/`STEP MODE` + `FUNC + 11` Sustain), **live `OCTAVE` shift anti-stuck guard**, and **native `STEP REC` (`FUNC + REC`, `ui_mode == 0x27`) 100% stock passthrough**. |
| **Built-in Arpeggiator & `Arp-Rec-16` (Touch Keyboard)** | Physical Hardware | **VERIFIED LIVE** | Live arpeggiated touch play with **Latch-on-Play (`PLAY` required, auto-flushes on stop)** and **`Arp-Rec-16`** (arm `REC` + play touch chord -> auto-start `PLAY`, record 16 exact Arp steps, auto-disarm `REC` + flush at Step 16). |
| **`Poly3` Paraphonic Play (Touch Keyboard)** | Physical Hardware | **VERIFIED LIVE** | `ArPo` + `PLy1` 3-voice paraphonic chords on the touch strip with Single-Trigger VCO2/VCO3 audio-gate unmuting, VCO group preservation, and live `OCTAVE` shift anti-stuck release. |
| **Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Save** | Unicorn + Host Sim Only | **EMULATOR-VERIFIED · READY FOR LIVE TEST** | Verified across all 6 Mk2 Menu Pro flows in `T-EMU-09` & C11 `9/9`: `Double-Tap FUNC` (`Mh2 `), Staged `mk2_draft[16]`, Hold-to-Peek (`>= 300 ms`) vs. Tap-to-Cycle (`< 300 ms`), Pad `16` (`----` reserved), Bar-End Apply (`cur_step < mk2_prev_step` for `PLAY` `LIVE` / `REC` `S M1..S M8`), `STEP MODE` Live Apply (`LIon`/`LIoF`, `94 x 16 ms` `~1.5 s` debounce), Dual `FUNC` (`Hold + Pad 1..16` stock passthrough vs. Literal `Undo` reverting Live Apply), 3-Way `MEMORY` (`rLd `, `M 1..8`, `I M1..8` keeping `0x00..0xDF` & `0xF0..0xFB` intact), and `0x4942 -> 0xB840` / `0x4B58 -> 0xB844` save/load hooks. |
| **External MIDI DIN IN / OUT & Extended CCs** | Unicorn + Host Sim Only | **UNTESTED LIVE** | **NOT tested on physical hardware.** Verified in ARM Cortex-M3 emulation & C11 host tests only: all MIDI CCs (`CC 1, 14..26, 31, 46, 70..119`), `Multi-3Ch` (`Ch N / N+1 / N+2`), `Program Change 0..15`, External `24 PPQN` Clock Sync, `MIDI TX Echo`, Split Dual ADSR, `LFO 2.0`, LFSR Drift via CC, and Step Velocity via CC (`CC 118`). |

---

## 2. Live-Discovered Hardware Bugs & Fixes

Real-hardware testing on a physical Volca Bass immediately surfaced hardware-timing and analog-gate behaviors that did not fail in unit-level isolation and were resolved directly in `REWORKD v2.0`:

1. **80 kHz Timer B0 ISR Livelock (`maxIsrInsns`: `75` -> `36`):**
   - **Symptom on physical hardware:** The stock Timer B0 DSP PWM ISR runs at `80 kHz` (`500` CPU cycles / `12.5 us` budget at `40 MHz`). An earlier C-compiled prologue/call path pushed `r0..r12` and hit up to `75` instructions per interrupt, starving main-loop `PSoC 1` CapSense touch scanning.
   - **Fix:** Rewrote `reworkd_stub_dsp_isr_fast` as a **pure-leaf Thumb-2 ASM fast path** (`__attribute__((naked))`) that pushes only `r1, r3` (`8 B`), performs zero subroutine calls, exits early when `CC 74 == 0x80` and `lfo_cutoff_depth == 0`, and clamps PWM `[0x00010000 .. 0x00F8FFFF]` inline.
   - **Verified result:** Reduced `maxIsrInsns` from `75` down to **`36`** (`<= 45` threshold), keeping the 16-key touch strip and panel UI responsive at `80 kHz`.

2. **Single-Trigger VCO2/VCO3 Audio-Gate Muting & Touch `Poly3` Interception:**
   - **Symptom on physical hardware:** In `Poly3` Single-Trigger mode (`ArPo` + `PLy1`), pressing a 2nd or 3rd note while holding a root note assigned pitch to `VCO2` / `VCO3` without opening their physical audio gates (because the shared EG was already running), and touch-keyboard chords routed through stock mono touch handling instead of `Poly3` allocation.
   - **Fix:**
     - In `reworkd_plat_eg_note_on` (`velocity == 0` Single-Trigger path), newly assigned VCO bits not already active in `eg[0x06]` now unmute their physical VCO audio gates via `0x00003F8C` and `0x00000E2E` (or set pending bits in `eg[0x3D]` when the EG pending mask is non-zero).
     - `reworkd_plat_trigger_vco_note_q8` temporarily enables the target VCO bit in `synth[0x0F]` and restores the user's front-panel VCO group mask afterward.
     - `reworkd_c_touch_hook` intercepts normal Play touch masks (`ui_mode == 0x00` only) whenever Arp is On or a paraphonic mode such as `Poly3` is active, while leaving `STEP REC` (`ui_mode == 0x27`) 100% untouched.

3. **Touch BugHunt Hardening & Live Mk2 Menu Pro Panel Workflow:**
   - **`FUNC + pad` Race A/B Anti-Stuck Guard:** Pressing `FUNC`, `MEMORY`, or `STEP MODE` while holding a touch pad (intercepted at slot `15` panel button hook `0x00001AA8`), or lifting `FUNC` slightly before releasing a function pad such as `FUNC + 11` (`SUSTAIN`), cleanly releases active touch notes (`REWORKD_PEND_TOUCH_ACTIVE`) and sets `REWORKD_PEND_TOUCH_LOCKOUT` so returning to `ui_mode == 0x00` absorbs the resting pad without phantom triggers.
   - **Live `OCTAVE` Shift Anti-Stuck Guard:** Tracks previous `touch_octave` in `REWORKD_PEND_TOUCH_OCT_MASK` (`glob_pending` bits `4..6`), releasing held notes at the old octave before sounding notes at the new octave.
   - **`Latch-on-Play` & `Arp-Rec-16`:** Latch holds notes only while `PLAY` is running and auto-flushes on `PLAY` stop; `Arp-Rec-16` (`REWORKD_PEND_ARP_REC_ACTIVE` + `REWORKD_ARP_REC_STEPS_MASK` in `arp_dir_oct`) auto-starts `PLAY` from Step 1, records 16 Arp steps, and auto-disarms `REC` + flushes the Arp at Step 16—using zero additional bytes inside the `+0x00..+0x4B` hot block.
   - **Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Persistence:** Upgrades the live overlay to a non-destructive `16 B` staged draft (`mk2_draft`, `+0x64..+0x73`) with glitch-free **Bar-End Apply** (`cur_step < mk2_prev_step` on `synth[0x0C]`), `STEP MODE` `1.5 s` debounced Live Apply (`LIon`/`LIoF`), Dual `FUNC` (in-menu stock combos vs. `16 B` `+0x50..+0x5F` Literal `Undo` snapshot), 3-Way `MEMORY` (`rLd ` / `M 1..8` / `I M1..8` settings-only import), and `0xE0..0xEF` per-pattern storage (`'M','2'` magic + XOR checksum, leaving `0xF0..0xFB` reserved intact for future VCO Polyrhythm/Polymeter). The `REWORKD` SRAM layout expanded cleanly to **`116 B`** (`0x20001BB4..0x20001C27`), keeping `+0x00..+0x4B` byte-identical for the 80 kHz DSP ISR.

---

## 3. ARM Cortex-M3 Build & Memory Footprint (`zig cc 0.17.1`)

Firmware compilation targets bare-metal Toshiba `TMPM330` (ARM Cortex-M3 Thumb-2) using:

```text
zig cc -target thumb-freestanding-eabi -mcpu=cortex_m3 -Oz -flto -std=c11 -Wall -Wextra -Werror -pedantic -Wvla -ffreestanding -fno-builtin -fno-exceptions -fdata-sections -ffunction-sections
```

| Metric | Measured Result | Budget / Constraint | Status |
| :--- | :---: | :---: | :---: |
| **Version Header (`0x01FC..0x01FD`)** | **`0x0200` (`2.00` BE)** | Rolling `v2.0` header | **PASS** |
| **Code Cave Footprint (`0xB800..0xDFFF`)** | **`9,736 B`** | `<= 10,240 B` (**`504 B` free headroom** under `-Oz -flto`) | **PASS** |
| **REWORKD SRAM Footprint (`0x20001BB4..0x20001C27`)** | **`116 / 116 B`** | Exact `116 B` (`+0x00..+0x4B` unchanged for 80 kHz ISR; `+0x4C..+0x5F` Mk2 Menu + Undo; `+0x60..+0x73` `mk2_flags2` + `1.5 s` timer + `mk2_draft`; **`984 B` MSP stack preserved**) | **PASS** (`_Static_assert` enforced) |
| **Per-Memory Pattern Layout** | **`0xE0..0xEF` (`16 B`)** | `'M','2'` + payload + XOR checksum; **`0xF0..0xFB` (`12 B`)** reserved intact for future VCO Polyrhythm | **PASS** |
| **Thumb-2 Patch Trampolines** | **`18` slots (`0..17`)** | `0xB800..0xB844` (incl. slot `16` `0x4942 -> 0xB840` save hook & slot `17` `0x4B58 -> 0xB844` load hook) | **PASS** |
| **Patched ROM Size & SHA-256** | **`65,536 B`** | SHA-256 `e4ac8cbb5cd354054b97decf0c64d7df842e0fad54e1585aab3d43c5f8bd6a45` | **PASS** |
| **Cypress `PSoC 1` Image (`0xE000..0xFFFF`)** | **Bit-exact intact** | `psocIntact: true`; SHA-256 `de7d3bdcf3965cc812f28e4545771031ca6d62ea7cf6b199e62d62e5204a703c` | **PASS** |
| **Downgrade Unlock (`0x3800..0x3801`)** | **`0x00 0xBF` (`nop`)** | `downgradeUnlocked: true` (bypass `<=` version lock) | **PASS** |
| **FSK Audio Updater Round-Trip** | **`18,607,284 B`** | `-n Bass -v 2.00`; `roundTripMatch: true`; SHA-256 `a0d05db613356aa3984f651933d04eaa3ff85038efab1813aed3d4a6cc2f859b` | **PASS** |
| **Safety Preflight Verdict** | **`WARN` (`0` BLOCKs)** | Legitimate `VB-SAFE-07` extended-SRAM notice above `76 B` (well under `204 B` guard) | **PASS** |

---

## 4. ARM Cortex-M3 Binary Emulation (`tests/test_cortex_m3_unicorn.py`)

Using Unicorn Engine (`UC_ARCH_ARM`, `UC_MODE_THUMB | UC_MODE_MCLASS`), the compiled `65,536 B` patched firmware image executes real Thumb-2 machine instructions across **9 end-to-end scenarios (`T-EMU-01..T-EMU-09`)**, with strict read+exec protection on Main Flash (`0x0000..0xFFFF`) and write-trap monitoring on stock SRAM overlay (`0x20000000..0x200001FF`).

**Run command:** `python tests/test_cortex_m3_unicorn.py --json`  
**Overall result:** **`9/9 PASS (T-EMU-01..09)`** | `minSp = 0x20001f20 > 0x20001c80` (`984 B` MSP stack preserved) | `maxIsrInsns = 36 <= 45` (`500`-cycle Timer B0 budget) | `flashWrites = 0` | `sramOverlayWrites = 0` | **`18` Thumb-2 trampolines (`slots 0..17`)**

| Scenario | Scope Verified | Key Observed Metrics | Result |
| :--- | :--- | :--- | :---: |
| **`T-EMU-01`** | Reset Vector & Watchdog Timer Disable | `vec0Sp=0x20002000`, `vec1Reset=0x10d`, `wdmod=0`, `wdcr=0xb1`, `insns=12` | **PASS** |
| **`T-EMU-02`** | Global Menu Hooks (`0x0868`, `0x08BA`) | Steps `9..16` labels (`ArPo`/`ArP1`), `committedFlags=0x961`, `spBalanced=true` | **PASS** |
| **`T-EMU-03`** | MIDI CC Dispatch (`0x3AE8 -> 0x3BB6 -> 0x3BC8`) | `sramMagic=0x5257`, `voiceMode=1` (`Poly3`), `cutoffCc74=100`, `arpCfg=0x45`, panic `AllNotesOffCalls=1` | **PASS** |
| **`T-EMU-04`** | MIDI RX Ext (`0x1FE0`: `0xE0`/`0xC0`/`0xD0`) | Pitch bend passthrough intact, `PC 8` copied `256` preset bytes, Aftertouch `0xD0=91` -> `mod_wheel=91` | **PASS** |
| **`T-EMU-05`** | Note-On/Off (`0x3BFA`/`0x3C18`) & Arp Clock (`0x2D34`) | `Unison` stock fallthrough, `Poly3` voice stealing `[36, 48, 60]`, `Multi-3Ch` `[36, 48, 60]`, Arp clock `[48, 52, 55]` | **PASS** |
| **`T-EMU-06`** | Start/Stop, Tick, Touch Arp/`Poly3`, BugHunt Guards, `Arp-Rec-16`, Step TX, VCO/EG Hooks | `startStopVerified=true`, deferred Flash commit serviced, touch arp `[45, 47]`, touch `Poly3` `[45, 49, 52]` opens `eg[0x06]=0x07` while preserving `synth[0x0F]`, `STEP REC` (`0x27`) passthrough, `FUNC + 11` Race A/B lockout (`0` phantom notes), Latch-on-Play stop flush, `Arp-Rec-16` auto-start + 16-step auto-disarm & flush, step TX `[0x90, 48, 99]`, `Maj7` `[48, 52, 59]`, EG vel `115` | **PASS** |
| **`T-EMU-07`** | Pure-Leaf ASM DSP PWM ISR (`0xA2D8 -> 0xB838`) | Uninit (`0x500000`, `13` insns), Bypass (`0x500000`, `18` insns), Active `CC 74=100` (`0x740000`, `29` insns), Active + LFO (`0x7c0000`, `36` insns), **`maxIsrInsns=36 <= 45`** (`500`-cycle / `12.5 us` Timer B0 budget), `r1..r11` preserved (`regsIntact=true`) | **PASS** |
| **`T-EMU-08`** | Hardware Flash / SRAM / Stack Protection | `flashWrites=0`, `sramOverlayWrites=0`, **`minSp=0x20001f20 > 0x20001c80`** (`stackUsedMaxBytes=224`, `stackRemainingAboveGuardBytes=672`, `freeStackHeadroomBytes=760`, `984 B` MSP stack preserved above `0x20001C28`), `psocWriteTrapVerified=true` | **PASS** |
| **`T-EMU-09`** | Mk2 Menu Pro (6 Flows), `18` Trampolines & Per-Memory `0xE0..0xEF` | All `18` trampolines (`0x4942 -> 0xB840`, `0x4B58 -> 0xB844`), `Double-Tap FUNC` (`Mh2 `) + `FUNC` blink, staged `mk2_draft` + Hold-to-Peek Pad 4 (`>= 300 ms` -> `d 16` without mutation) + Pad 16 (`----`), Bar-End Apply (`cur_step < mk2_prev_step`) for `PLAY` (`LIVE`) & `REC` (`S M2`, `'M','2'` + XOR in `0xE0..0xEF`, `0xF0..0xFB` intact, deferred Flash save), `STEP MODE` (`LIon`/`LIoF`, LED `0x21`, `93` vs `94` x `16 ms` `1.5 s` debounce), Dual `FUNC` (`Hold + Pad 11` passthrough stays open vs. clean `Undo` reverting Live Apply), 3-Way `MEMORY` (`rLd `, `M 4 `, `I M5` notes intact), and `0x4B58`/`0x4942` load/save hooks (`loadHook0x4b58RestoredVoiceMode=2`, `saveHook0x4942VoiceMode=6`) | **PASS** |

---

## 5. C11 Host Emulation Suite (`tests/run-host-tests.mjs`)

**Run command:** `node tests/run-host-tests.mjs` (or `npm test`)  
**Overall result:** **`9/9` suites PASS** (`tests/test_reworkd_host.c`, `zig 0.17.1`, CI-enforced, `-std=c11 -Wall -Wextra -Werror -pedantic -Wvla`) + ARM Cortex-M3 Thumb-2 SRAM ABI check (`exact 116 B`).

Covered suites in [`tests/test_reworkd_host.c`](./tests/test_reworkd_host.c):
1. `test_sram_layout_and_init` — `116 B` struct parity (`+0x00..+0x4B` unchanged, `+0x4C..+0x73` Mk2 Pro state + Undo + staged `mk2_draft`), magic `0x5257`, `0x80` cutoff bypass, LFSR `0xACE1` init.
2. `test_stress_zero_stuck_notes_and_voice_modes` — `Poly3` Single/Multi-Trigger, Smart Voice Stealing, 30-cycle rapid chord stress + panic (`CC 120`/`123`/`119`), `VcoCycle`, `Octave`, `Fifth`, `Chord`, `Unison`.
3. `test_multi_3ch_independent_and_wrap` — Independent `Ch N / N+1 / N+2` routing and modulo-16 wrap (`Ch 15 -> 15, 16, 1`).
4. `test_arpeggiator_full_engine` — `Up`, `Down`, `Up-Down`, `Order`, `Random`, `1..4` octaves, `24 PPQN` divisions, `Latch`, `Gate 5..100%`, `Swing 50..75%`, Touch 16-key + MIDI IN merge, `MIDI TX Echo`.
5. `test_modulation_and_v201_parity` — Dual ADSR, `CC 74` clamping, Velocity-to-VCF Accent, LFO 2.0 (`CC 27..30`, `CC 1`), Per-VCO wave/mute/oct/drift, step velocity TX, `PC 0..15`.
6. `test_midi_clamp7_and_sysex_qa_guard` — 7-bit clamping for corrupt `0x80..0xFF` bytes, zero collision with stock CCs, and SysEx guard ensuring no unintended state mutation.
7. `test_latch_on_play_arp_rec_16_and_bughunt_guards` — Latch-on-Play (`seq_playing` guard & stop flush), `Arp-Rec-16` (auto-start, 16-step auto-disarm + flush, early manual disarm), live `OCTAVE` shift anti-stuck release (Arp & `Poly3`), and native `STEP REC` (`ui_mode == 0x27`) passthrough.
8. `test_mk2_menu_and_per_memory_save` — `Double-Tap FUNC` entry & combo guard, Hold-to-Peek (`>= 300 ms`) vs. Tap-to-Cycle (`< 300 ms`) across Pads `1–16` (`Pad 16` `----` reserved), Bar-End Apply (`PLAY` `LIVE`, `REC` `S M1..S M8`), `MEMORY` reload (`rLd `), `FUNC` literal `Undo`, per-memory `0xE0..0xEF` `'M','2'` + XOR pack/unpack + Global fallback, `0xF0..0xFB` preservation, and exit-while-holding touch lockout.
9. `test_mk2_menu_pro_live_flows` — `STEP MODE` (`LIon`/`LIoF`, `LED 0x21`, `93` vs. `94` x `16 ms` `1.5 s` debounce -> Bar-End Apply & immediate apply when stopped), Dual `FUNC` (`Hold + Pad 11` stock passthrough staying open vs. clean `Undo` reverting Live Apply), and 3-Way `MEMORY` (`rLd `, `M 4 `, and `I M5` importing `0xE0..0xEF` while keeping pattern notes `0x00..0xDF` and tail `0xF0..0xFB` byte-identical).

---

## 6. Live Hardware Test Checklist (Completed vs. Remaining)

### Completed on Physical Volca Bass Hardware
- [x] **FSK `SYNC IN` Flash & `POWER + REC` Check:** Flashed FSK audio updater (`-n Bass -v 2.00`), verified `POWER + REC` alternates `2.00` and intact `P0.08`.
- [x] **Boot, Front Panel, Global Menu `Steps 1..16` & Sequencer:** Verified normal boot, panel controls, `FUNC + Power` settings, and sequencer playback.
- [x] **16-Key Capacitive Touch Strip:** Confirmed responsive touch scanning after 80 kHz pure-leaf ASM ISR hardening.
- [x] **Built-in Arpeggiator & Latch-on-Play (Touch Keyboard):** Verified live arpeggiated touch playback and Latch holding only while `PLAY` runs (auto-flushing on stop).
- [x] **`Arp-Rec-16` (Arp -> 16-Step Internal Sequencer):** Verified arming `REC` + playing a touch chord auto-starts `PLAY` from Step 1, records 16 exact Arp steps, and auto-disarms `REC` + flushes the Arp at Step 16 for a clean loop.
- [x] **Touch BugHunt Hardening:** Verified `FUNC + pad` Race A/B anti-stuck guard (including `FUNC + 11` Sustain), live `OCTAVE` shift anti-stuck release, and 100% stock passthrough in `STEP REC` (`FUNC + REC`, `ui_mode == 0x27`).
- [x] **`Poly3` Touch Keyboard (`ArPo` + `PLy1`):** Verified 3-voice paraphonic chords on the touch strip with Single-Trigger physical VCO2/VCO3 audio-gate unmuting and VCO group preservation.

### Remaining (`Ready for Live Hardware Test` & `UNTESTED LIVE` on External MIDI)
- [ ] **Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Save (Emulator-Verified · Ready for Live Test):** Flash rolling `v2.0` and confirm `Double-Tap FUNC` (`Mh2 `), Staged `mk2_draft`, Hold-to-Peek (`0.3 s`) vs. Tap-to-Cycle across Pads `1–15` (incl. Pad 5 Latch `Ltc0`/`Ltc1` & Pad 16 `----`), Bar-End Apply (`PLAY` `LIVE`, `REC` `S M1..S M8`), `STEP MODE` Live Switch (`LIon`/`LIoF`, `1.5 s` debounce), Dual `FUNC` (`Hold + Pad 1..16` stock passthrough vs. Literal `Undo`), and 3-Way `MEMORY` (`rLd `, `M 1..8`, `I M1..8`) on physical hardware.
- [ ] **External MIDI DIN IN / OUT & Extended CCs (`UNTESTED LIVE`):** Physical hardware MIDI DIN testing has **not yet been performed** for `CC 1, 14..26, 31, 46, 70..119`, `Multi-3Ch` (`Ch N / N+1 / N+2`), `Program Change 0–15`, and `MIDI TX Echo` (`CC 87` / Step 16 `CCt1`).
- [ ] **External `24 PPQN` MIDI Clock & `SYNC IN` Jitter (`UNTESTED LIVE` on MIDI):** Verify tight sync across external `MIDI Clock 0xF8`, `Start 0xFA`, `Stop 0xFC`, and `SYNC IN`.
- [ ] **Split Dual ADSR, `LFO 2.0`, LFSR Drift via CC & Step Velocity via CC (`UNTESTED LIVE`):** Audition real-world analog filter/VCA response and deferred Flash commit (`CC 118 = 127`) over physical DIN MIDI.
- [ ] **Downgrade Cycle Check (`v2.0` -> `v1.02`):** Verify `SYNC IN` downgrade back to official Korg `v1.02` (`1.02` / `P0.08`) on a physical unit.
