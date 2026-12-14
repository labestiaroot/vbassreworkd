# Hardware & Emulation Verification Report (`REWORKD v2.0` — "Volca Bass mk2")

> [!IMPORTANT]
> **Current Status: `LIVE HARDWARE BETA (ROLLING v2.0)`.**
> Core flashing, `POWER + REC` verification (`2.00` / `P0.08`), Global Menu (`Steps 1..16`), sequencer playback, the 16-key capacitive touch strip (including Touch BugHunt anti-stuck & `STEP REC` passthrough hardening), the built-in Arpeggiator (**Latch-on-Play** + clean native `REC` overdub), and `Poly3` touch play have been **verified live on a physical Korg Volca Bass**.
> - **Emulator-Verified (`11/11` Real-Silicon Unicorn + `32` Host Suites + Fuzz + `108/108` Mutants Killed) · Ready for Live Hardware Test:** The **Live Mk2 Menu Pro (`Double-Tap FUNC`)** — covering cold-boot lazy init (`reworkd_init_lazy()`), `ui_mode == 0x13` button-release acceptance, `440 ms` (`110u`) `PSoC 1` 3-scan debounce window, Staged `mk2_draft`, Hold-to-Peek (`>= 300 ms`), Pad `16` (`----`) reservation, Bar-End Apply (with reopen-pending commit & selective note-off preserving sustained notes), `STEP MODE` Live Switch (`1.5 s` resetting debounce; `LIoF` preserves queued apply), Dual `FUNC` (Stock Passthrough + Literal `Undo` + clean `FUNC + PLAY/REC` exit), `MEMORY` (`rLd ` entry live reload / `----` disabled on `1..8` / `I M1..M8` sound-only import), **B1–B5 real-silicon exit/Flash/touch hardening** (stock LED restore without `FUN_000048C4`, `0x7534` Slot-1 RAM backup + `REC` LED `0x23` restore, `STEP MODE` LED `0x21` restore, timed `-1000` ticks 7-segment overlay slot 3, and touch `Poly3..CycL` `mode_flags = 2u`), and Per-Memory `M1..M8` Save (`0xE0..0xEF`) — passes all flows including fully de-stubbed `1054`/`0DBC`/`17FC`/`1848`/`48C4`/`53F8`/`6230`/`7534`/`7AC8` execution and bad-path regression in Real-Silicon ARM Cortex-M3 Unicorn (`T-EMU-09`, `T-EMU-10` `14/14`, `T-EMU-11` `5/5` B1..B5 PASS) and C11 host simulation (`32` suites, WSL2 GCC ASan+UBSan `0` errors) and is ready to flash and test on physical hardware.
> - **Untested Live (`UNTESTED LIVE`):** **External MIDI DIN IN / OUT** has still **NOT** been tested on physical hardware — all MIDI CCs, `Multi-3Ch`, `Program Change`, External `24 PPQN` Clock Sync, `MIDI TX Echo`, Split Dual ADSR, `LFO 2.0`, LFSR Drift via CC, and Step Velocity via CC remain verified in ARM Cortex-M3 emulation & C11 host tests only.

---

## 1. Live Hardware vs. Emulator Verification Matrix

| Area | Verification Tier | Status | Details & Evidence |
| :--- | :---: | :---: | :--- |
| **FSK `SYNC IN` Flash & `POWER + REC` Check** | Physical Hardware | **VERIFIED LIVE** | `volca_fw_encode -n Bass -v 2.00` flashed via `SYNC IN`; `POWER + REC` displays `2.00` (`0x0200` BE) and intact `P0.08` (`PSoC 1`). |
| **Boot, Front Panel, `FUNC + Power` & Sequencer** | Physical Hardware | **VERIFIED LIVE** | Normal boot, panel knobs/VCO selection, Global Menu `Steps 1..16` persistence, and internal sequencer playback. |
| **16-Key Capacitive Touch Strip & BugHunt Hardening** | Physical Hardware | **VERIFIED LIVE** | Stable at 80 kHz (pure-leaf Thumb-2 ASM ISR fast path); **`FUNC + pad` Race A/B anti-stuck guard** (`FUNC`/`MEMORY`/`STEP MODE` + `FUNC + 11` Sustain), **live `OCTAVE` shift anti-stuck guard**, and **native `STEP REC` (`FUNC + REC`, `ui_mode == 0x27`) 100% stock passthrough**. |
| **Built-in Arpeggiator (`Latch-on-Play` + Native `REC` Overdub)** | Physical Hardware | **VERIFIED LIVE** | Live arpeggiated touch play with **Latch-on-Play (`PLAY` required, auto-flushes on stop)** and clean stock `REC` passthrough (`FUN_00007AC8 -> FUN_00006230`) for manual overdubbing without auto-start `PLAY` or 16-step flush. |
| **`Poly3` Paraphonic Play (Touch Keyboard)** | Physical Hardware | **VERIFIED LIVE** | `ArPo` + `PLy1` 3-voice paraphonic chords on the touch strip with Single-Trigger VCO2/VCO3 audio-gate unmuting, VCO group preservation, and live `OCTAVE` shift anti-stuck release. |
| **Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Save** | Real-Silicon Unicorn + Host Sim Only | **EMULATOR-VERIFIED · READY FOR LIVE TEST** | Verified across `T-EMU-09`, `T-EMU-10` (`14/14` sub-scenarios), `T-EMU-11` (`5/5` B1..B5 PASS) with `1054`/`0DBC`/`17FC`/`1848`/`48C4`/`53F8`/`6230`/`7534`/`7AC8` de-stubbed via `passthrough_tracers` (`0x20000F7F` `0x00 -> 0x13 -> 0x00`, `cold_boot_double_tap_func`, `func_pad_outside_menu_no_arm`), and `32` C11 host-sim suites: `Double-Tap FUNC` (`Mh2 `, `440 ms` / `110u`, `ui_mode == 0x13` accept, cold-boot `reworkd_init_lazy()`), Staged `mk2_draft[16]`, Hold-to-Peek (`>= 300 ms`) vs. Tap-to-Cycle (`< 300 ms`), Pad `16` (`----` reserved), Bar-End Apply (`cur_step < mk2_prev_step` for `PLAY` `LIVE` / `REC` `S M1..S M8`), reopen-pending commit before new session, selective note-off (voice-structure changes only), `STEP MODE` Live Apply (`LIon`/`LIoF`, `94 x 16 ms` `~1.5 s` resetting debounce, `LIoF` keeps queued apply), Dual `FUNC` (`Hold + Pad 1..16` passthrough, Literal `Undo`, clean `FUNC+PLAY`/`REC` exit), `MEMORY` (`rLd ` entry live state, `1..8` disabled `----`, `I M1..M8` keeping `0x00..0xDF` & `0xF0..0xFB` intact), B1–B5 exit LED (`0x21`/`0x23`/`led_words[4]`), timed 7-seg slot 3, `0x7534` Slot-1 backup, touch `mode_flags = 2u`, and `0x4942 -> 0xB840` / `0x4B58 -> 0xB844` save/load hooks. |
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
   - **`Latch-on-Play` & Native `REC` Overdub (Auto-Record Removed):** Latch holds notes only while `PLAY` is running and auto-flushes on `PLAY` stop. Legacy `Arp-Rec-16` (16-step auto-disarm + `reworkd_arp_flush`) and stopped+`REC` touch auto-start `PLAY` were removed so multi-note chords in Latch can be overdubbed freely via native stock `REC` (`FUN_00007AC8 -> FUN_00006230`), freeing `200 B` in the code cave (`glob_pending` bit 2 and `arp_dir_oct` bits `4..7` reserved).
   - **Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Persistence:** Upgrades the live overlay to a non-destructive `16 B` staged draft (`mk2_draft`, `+0x64..+0x73`) with glitch-free **Bar-End Apply** (`cur_step < mk2_prev_step` on `synth[0x0C]`), reopen-pending commit before starting a new session, selective note-release (voice-structure changes only; gate/swing/division/LFO/drift/velocity preserve sustained notes), `STEP MODE` `1.5 s` resetting debounced Live Apply (`LIon`/`LIoF`, where `LIoF` preserves an already-queued apply), Dual `FUNC` (in-menu stock combos, `16 B` `+0x50..+0x5F` Literal `Undo` snapshot, and clean `FUNC+PLAY`/`REC` exit suppressing orphan stock release), `MEMORY` (`rLd ` entry live state / `1..8` disabled `----` / `I M1..M8` settings-only import), and `0xE0..0xEF` per-pattern storage (`'M','2'` magic + XOR checksum, leaving `0xF0..0xFB` reserved intact for future VCO Polyrhythm/Polymeter). The `REWORKD` SRAM layout stays exact at **`116 B`** (`0x20001BB4..0x20001C27`), keeping `+0x00..+0x4B` byte-identical for the 80 kHz DSP ISR.
   - **Surgical Double-Tap `FUNC` Live-Hardware Hotfix (`v2.0`):** Resolved three real-silicon failures exposed on physical hardware:
     1. *Stock `ui_mode == 0x13` transition:* Stock `FUN_00007ac8(7, 0x80)` transitions `0x20000F7F` (`ui_mode`) from `0x00` to `0x13` on Tap #1 `FUNC` press and back to `0x00` on release *after* `reworkd_ui_on_button_event` runs; `reworkd_mk2_handle_button` now accepts `btn_idx == 7u && pressed == 0u && ui_mode == 0x13u && (s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u`.
     2. *Cold-boot `magic == 0`:* Added `reworkd_init_lazy()` at entry of `reworkd_ui_on_touch_event` and `reworkd_ui_on_button_event` so Double-Tap `FUNC` works immediately after power-on before any MIDI traffic (eliminating 3 now-dead post-init `s->magic` branches).
     3. *`PSoC 1` 3-scan I2C debounce & UBSan shift safety:* Widened `REWORKD_MK2_DBL_TAP_4MS` from `88u` (`352 ms`) to `110u` (`440 ms`), and replaced 3 pre-existing C11 `signed left shift` UB hits in `reworkd_dsp_lfo_eg.c:123,129,137` with `* 128`, `* 65536`, `* 64` (keeping `.text.reworkd_dsp_isr_fast` bit-exact at `130 B`).
4. **Real-Silicon Mk2 Menu Exit & Flash/Touch Hardening (`B1–B5`, `v2.0`):**
   - **B1 (No Stuck Memory-Slot Blink):** Eliminated `FUN_000048C4()` (Memory-mode LED routine that stuck `1 << active_slot` slow-blink in `led_words[4]` and `0x00FF` in `led_words[0]`) from `reworkd_plat_restore_panel_leds()`, replacing it with stock-clean restore (`17FC`/`1848(2,0,0)`/`4BF0`/`5408`/`57CC`/`5930`/`7858`).
   - **B2 (`FUN_00007534(0)` Slot-1 Backup & `REC` LED):** Preserved `ram_patterns[0]` (`0x200012B4`, 256 B stack backup via `0xA068`) across `FUN_00007534(0)` (which otherwise clobbered Slot 1 in RAM with `0xFF`/`"GLOB"`) and restored `REC` LED (`0x23`) across groups `0/2/3` after `0x75c8`.
   - **B3 (`STEP MODE` LED Restore):** Restored `STEP MODE` LED (`0x21`) steady (`ui[0x0E] & 0x02`) and fast-blink (`ui[0x12] & 0x02`) state on menu exit.
   - **B4 (Timed 7-Segment Exit Overlay):** Added `reworkd_plat_display_7seg4_timed()` (`-1000` ticks timed overlay slot 3) called after `reworkd_plat_restore_panel_leds()` so exit messages (`"Undo"`, `"LIVE"`, `"S M1"`) auto-revert to stock permanent slot 0 (`0x7858`).
   - **B5 (`Poly3..CycL` Touch `mode_flags`):** Added `reworkd_voice_note_on_ex(..., mode_flags)` so touch-ribbon triggers in `Poly3..CycL` (`voice_mode 1..5 && arp == 0`) pass `mode_flags = 2u` (touch semantics) while MIDI and Arpeggiator stay `3u`.

---

## 3. ARM Cortex-M3 Build & Memory Footprint (`zig cc 0.17.1`)

Firmware compilation targets bare-metal Toshiba `TMPM330` (ARM Cortex-M3 Thumb-2) using:

```text
zig cc -target thumb-freestanding-eabi -mcpu=cortex_m3 -Oz -flto -std=c11 -Wall -Wextra -Werror -pedantic -Wvla -ffreestanding -fno-builtin -fno-exceptions -fdata-sections -ffunction-sections
```

| Metric | Measured Result | Budget / Constraint | Status |
| :--- | :---: | :---: | :---: |
| **Version Header (`0x01FC..0x01FD`)** | **`0x0200` (`2.00` BE)** | Rolling `v2.0` header | **PASS** |
| **Code Cave Footprint (`0xB800..0xDFFF`)** | **`9,932 B`** | `<= 10,240 B` (**`308 B` free headroom** under `-Oz -flto`; `.data = 0 B`, `.bss = 0 B`; **`-200 B`** freed after removing `Arp-Rec-16` & touch auto-start) | **PASS** |
| **REWORKD SRAM Footprint (`0x20001BB4..0x20001C27`)** | **`116 / 116 B`** | Exact `116 B` (`+0x00..+0x4B` unchanged for 80 kHz ISR; `+0x4C..+0x5F` Mk2 Menu + Undo; `+0x60..+0x73` `mk2_flags2` + `1.5 s` timer + `mk2_draft`; **`984 B` MSP stack preserved**) | **PASS** (`_Static_assert` enforced) |
| **Per-Memory Pattern Layout** | **`0xE0..0xEF` (`16 B`)** | `'M','2'` + payload + XOR checksum; **`0xF0..0xFB` (`12 B`)** reserved intact for future VCO Polyrhythm | **PASS** |
| **Thumb-2 Patch Trampolines** | **`18` slots (`0..17`)** | `0xB800..0xB844` (incl. slot `16` `0x4942 -> 0xB840` save hook & slot `17` `0x4B58 -> 0xB844` load hook) | **PASS** |
| **Patched ROM & FSK `.wav` Checksum** | **`65,536 B` / `18,664,404 B`** | `volca_bass_reworkd.wav` SHA-256 `dd3b94955caa9a58e6f3b516b59ee571682343e10878066bdb50900aaaea6b21` (verify against release `SHA256SUMS.txt` before flashing) | **PASS** |
| **Cypress `PSoC 1` Image (`0xE000..0xFFFF`)** | **Bit-exact intact** | `psocIntact: true`; SHA-256 `de7d3bdcf3965cc812f28e4545771031ca6d62ea7cf6b199e62d62e5204a703c` | **PASS** |
| **Downgrade Unlock (`0x3800..0x3801`)** | **`0x00 0xBF` (`nop`)** | `downgradeUnlocked: true` (bypass `<=` version lock) | **PASS** |
| **FSK Audio Updater Round-Trip** | **Verified** | `-n Bass -v 2.00`; `roundTripMatch: true` (rolling `v2.0`: check `SHA256SUMS.txt` per download) | **PASS** |
| **Safety Preflight Verdict** | **`WARN` (`0` BLOCKs)** | Legitimate `VB-SAFE-07` extended-SRAM notice above `76 B` (well under `204 B` guard) | **PASS** |

---

## 4. ARM Cortex-M3 Binary Emulation (`tests/test_cortex_m3_unicorn.py`)

Using Unicorn Engine (`UC_ARCH_ARM`, `UC_MODE_THUMB | UC_MODE_MCLASS`), the compiled `65,536 B` patched firmware image executes real Thumb-2 machine instructions across **11 end-to-end scenarios (`T-EMU-01..T-EMU-11`)**, with strict read+exec protection on Main Flash (`0x0000..0xFFFF`) and write-trap monitoring outside the `REWORKD` SRAM overlay (`0x20000000..0x200001FF`).

**Run command:** `python tests/test_cortex_m3_unicorn.py --json`  
**Overall result:** **`11/11 PASS (T-EMU-01..11)`** | `minSp = 0x20001e9c` (`> 0x20001C80`, `984 B` MSP stack preserved) | `maxIsrInsns = 36 <= 45` (`500`-cycle Timer B0 budget) | `flashWrites = 0` | `sramOverlayWrites = 0` | **`1054`/`0DBC`/`17FC`/`1848`/`48C4`/`53F8`/`6230`/`7534`/`7AC8` de-stubbed via `passthrough_tracers`** (`0x20000F7F`: `0x00 -> 0x13 -> 0x00`) | **`18` Thumb-2 trampolines (`slots 0..17`)**

| Scenario | Scope Verified | Key Observed Metrics | Result |
| :--- | :--- | :--- | :---: |
| **`T-EMU-01`** | Reset Vector & Watchdog Timer Disable | `vec0Sp=0x20002000`, `vec1Reset=0x10d`, `wdmod=0`, `wdcr=0xb1`, `insns=12` | **PASS** |
| **`T-EMU-02`** | Global Menu Hooks (`0x0868`, `0x08BA`) | Steps `9..16` labels (`ArPo`/`ArP1`), `committedFlags=0x961`, `spBalanced=true` | **PASS** |
| **`T-EMU-03`** | MIDI CC Dispatch (`0x3AE8 -> 0x3BB6 -> 0x3BC8`) | `sramMagic=0x5257`, `voiceMode=1` (`Poly3`), `cutoffCc74=100`, `arpCfg=0x45`, panic `AllNotesOffCalls=1` | **PASS** |
| **`T-EMU-04`** | MIDI RX Ext (`0x1FE0`: `0xE0`/`0xC0`/`0xD0`) | Pitch bend passthrough intact, `PC 8` copied `256` preset bytes, Aftertouch `0xD0=91` -> `mod_wheel=91` | **PASS** |
| **`T-EMU-05`** | Note-On/Off (`0x3BFA`/`0x3C18`) & Arp Clock (`0x2D34`) | `Unison` stock fallthrough, `Poly3` voice stealing `[36, 48, 60]`, `Multi-3Ch` `[36, 48, 60]`, Arp clock `[48, 52, 55]` | **PASS** |
| **`T-EMU-06`** | Start/Stop, Tick, Touch Arp/`Poly3`, BugHunt Guards, Manual `REC` Overdub, Step TX, VCO/EG Hooks | `startStopVerified=true`, deferred Flash commit serviced, touch arp `[45, 47]`, touch `Poly3` `[45, 49, 52]` opens `eg[0x06]=0x07` while preserving `synth[0x0F]`, `STEP REC` (`0x27`) passthrough, `FUNC + 11` Race A/B lockout (`0` phantom notes), Latch-on-Play stop flush, stopped+`REC` touch does not call `FUN_00002fb4` & 3-note latched chord + `REC` runs 20+ steps without calling `FUN_00006230` or flushing `arp_count`, step TX `[0x90, 48, 99]`, `Maj7` `[48, 52, 59]`, EG vel `115` | **PASS** |
| **`T-EMU-07`** | Pure-Leaf ASM DSP PWM ISR (`0xA2D8 -> 0xB838`) | Uninit (`0x500000`, `13` insns), Bypass (`0x500000`, `18` insns), Active `CC 74=100` (`0x740000`, `29` insns), Active + LFO (`0x7c0000`, `36` insns), **`maxIsrInsns=36 <= 45`** (`500`-cycle / `12.5 us` Timer B0 budget), `.text.reworkd_dsp_isr_fast` bit-exact `130 B`, `r1..r11` preserved (`regsIntact=true`) | **PASS** |
| **`T-EMU-08`** | Hardware Flash / SRAM / Stack Protection | `flashWrites=0`, `sramOverlayWrites=0` (zero SRAM writes outside overlay), **`minSp = 0x20001e9c`** (`> 0x20001C80`, `984 B` MSP stack preserved above `0x20001C28`), `psocWriteTrapVerified=true` | **PASS** |
| **`T-EMU-09`** | Mk2 Menu Pro Happy Flows, `18` Trampolines & Per-Memory `0xE0..0xEF` | All `18` trampolines (`0x4942 -> 0xB840`, `0x4B58 -> 0xB844`), `Double-Tap FUNC` (`Mh2 `, `440 ms` / `110u`) + `FUNC` blink, staged `mk2_draft` + Hold-to-Peek Pad 4 (`>= 300 ms` -> `d 16` without mutation) + Pad 16 (`----`), Bar-End Apply (`cur_step < mk2_prev_step`) for `PLAY` (`LIVE`) & `REC` (`S M2`, `'M','2'` + XOR in `0xE0..0xEF`, `0xF0..0xFB` intact, deferred Flash save), `STEP MODE` (`LIon`/`LIoF`, LED `0x21`, `94` x `16 ms` `~1.5 s` debounce), Dual `FUNC` (`Hold + Pad 11` passthrough stays open vs. clean `Undo` reverting Live Apply), `MEMORY` (`rLd ` entry live state, `I M5` notes intact), and `0x4B58`/`0x4942` load/save hooks | **PASS** |
| **`T-EMU-10`** | Mk2 Menu Pro Bad Paths & Real-Silicon Regressions (`FUN_00007ac8` De-Stubbed) | **`14/14` sub-scenarios PASS** via `passthrough_tracers` on real Flash `FUN_00007ac8` (`0x20000F7F` `0x00 -> 0x13 -> 0x00`), incl. `cold_boot_double_tap_func` (`magic == 0` -> `reworkd_init_lazy()`), `func_pad_outside_menu_no_arm`, `MEMORY + 1..8` disabled (`----`, zero state/note/memory change), `STEP MODE` resetting `1.5 s` debounce on each edit & `LIoF` preserving already-queued Bar-End Apply, reopening menu with pending `PLAY`/`REC` commits pending changes before new session, selective note-off (preserves sustained notes on non-structural edits), and `FUNC + PLAY`/`REC` clean exit suppressing orphan stock release | **PASS** |
| **`T-EMU-11`** | Real-Silicon Post-Exit LEDs, 7-Seg, Step Mode & Flash `0x7534` Integrity (`B1–B5`) | **`5/5` sub-scenarios PASS** with `1054`/`0DBC`/`17FC`/`1848`/`48C4`/`53F8`/`6230`/`7534`/`7AC8` de-stubbed: `B1` no stuck `led_words[4]` slow-blink or `0x00FF` step LEDs; `B2` `ram_patterns[0]` (`0x200012B4`) `256/256 B` preserved across `FUN_00007534(0)` & `REC` LED `0x23` intact; `B3` `STEP MODE` LED `0x21` restored from `ui[0x0E]`/`ui[0x12]`; `B4` exit 7-seg uses `-1000` ticks timed overlay slot 3 leaving permanent slot 0 intact; `B5` `Poly3` touch (`0x1A51`) passes `mode_flags == 2` while MIDI (`0x3BFA`) passes `mode_flags == 3` | **PASS** |

---

## 5. Test Pyramid / Pirámide de tests (Mk2 Menu Pro)

1. **L1 — Unit Suites (`8` suites, `2,802` checks):** Low-level parameter packing, checksum validation, state transitions, and voice/arp helpers (ASan+UBSan `0` errors).
2. **L2 — Host-Sim Integration (`32` suites via `node tests/run-host-tests.mjs` / `npm test` + `36/36` Node checks):** Full `tests/test_reworkd_host.c` compiled with `zig 0.17.1` (`-std=c11 -Wall -Wextra -Werror -pedantic -Wvla`) and WSL2 GCC ASan+UBSan (`-fno-sanitize-recover=all`, `0` errors), plus `116 B` ARM Cortex-M3 Thumb-2 SRAM ABI check.
3. **L2b — Deterministic Fuzzing (`5,000` sequences, `120,372` events, `66,526,337` checks):** Randomized gesture/timing sequences across Mk2 Menu Pro, `STEP MODE`, `MEMORY`, `FUNC`, `PLAY`/`REC`, and sequencer wrap with full state invariants verified after every event (`ASan+UBSan` `0` errors).
4. **L3 — Real-Silicon ARM Cortex-M3 Binary E2E (`11/11` Unicorn scenarios `T-EMU-01..T-EMU-11`):** Real Thumb-2 execution on the patched `65,536 B` ROM with stock `1054`/`0DBC`/`17FC`/`1848`/`48C4`/`53F8`/`6230`/`7534`/`7AC8` de-stubbed via `passthrough_tracers` (`0x20000F7F` `0x00 -> 0x13 -> 0x00`), `T-EMU-10` `14/14`, `T-EMU-11` `5/5` (B1–B5), `0` Flash writes, `0` SRAM writes outside overlay, DSP ISR `maxIsrInsns = 36 <= 45`, and `minSp = 0x20001e9c > 0x20001C80`.
5. **L4 — Mutation Testing & Code Coverage:** **`108/108` (`100%`) non-equivalent mutants killed** (`0` survived, `2` justified equivalents). Measured `gcov` coverage of `reworkd_mk2_menu.c`: **`100.00%` of `534` lines** and **`100.00%` of `316` branches** (**`98.42%` taken**).

### C11 Host Integration Baseline (`tests/test_reworkd_host.c`, `32` suites)
- Core engine suites covering `116 B` SRAM layout (`0x5257` magic, `0x80` cutoff bypass, LFSR `0xACE1`), `Poly3` Single/Multi-Trigger & Smart Voice Stealing, `Multi-3Ch` modulo-16 wrap, full Arpeggiator (`Up`/`Down`/`Up-Down`/`Order`/`Random`, `Latch-on-Play`, manual `REC` overdub regression without auto-start or 16-step flush), Dual ADSR / `LFO 2.0` / Per-VCO / `CC 74` / Drift, 7-bit MIDI clamping & SysEx guard, Touch BugHunt (`FUNC+pad`, live `OCTAVE` shift, `STEP REC` `0x27` passthrough), and **Mk2 Menu Pro** (`ui_mode == 0x13` release accept, cold-boot `reworkd_init_lazy()`, `440 ms` `110u` double-tap, `rLd ` entry live state, disabled `MEMORY + 1..8` `----`, `I M1..M8`, `1.5 s` resetting debounce with `LIoF` queue preservation, reopen-pending commit, selective note-off, and `FUNC + PLAY`/`REC` orphan-release fix).

---

## 6. Known Limitations / Limitaciones conocidas

- **Not yet tested on physical hardware (post-hotfix Mk2 Menu Pro):** The current Mk2 Menu Pro B1–B5 hardened build (`9,932 / 10,240 B` cave, `308 B` free) is **Emulator-Verified / Ready for Live Hardware Test**, pending physical confirmation on a Volca Bass unit.
- **External MIDI DIN IN / OUT (`UNTESTED LIVE`):** Physical hardware MIDI DIN testing has not yet been performed.
- **Unicorn timing abstraction:** Unicorn ARM Cortex-M3 verifies Thumb-2 instructions, memory traps, stack bounds, and ISR instruction count (`<= 36`), but does **not** model real analog/DSP timing, capacitive sensor physics, or analog VCO/VCF behavior.
- **Long `FUNC` hold (`> 1 s`):** A `FUNC` press held longer than `1 s` does not have its own expiration timeout.
- **Post-`Undo` touch lockout edge case:** After `Undo` when the finger was lifted while `FUNC` was held, a brief touch lockout may remain until the next touch (unfixed; to be evaluated with dedicated tests).

---

## 7. Live Hardware Test Checklist (Completed vs. Remaining)

### Completed on Physical Volca Bass Hardware
- [x] **FSK `SYNC IN` Flash & `POWER + REC` Check:** Flashed FSK audio updater (`-n Bass -v 2.00`), verified `POWER + REC` alternates `2.00` and intact `P0.08`.
- [x] **Boot, Front Panel, Global Menu `Steps 1..16` & Sequencer:** Verified normal boot, panel controls, `FUNC + Power` settings, and sequencer playback.
- [x] **16-Key Capacitive Touch Strip:** Confirmed responsive touch scanning after 80 kHz pure-leaf ASM ISR hardening.
- [x] **Built-in Arpeggiator & Latch-on-Play (Touch Keyboard):** Verified live arpeggiated touch playback and Latch holding only while `PLAY` runs (auto-flushing on stop).
- [x] **Native `REC` Overdub with Latch-on-Play:** Removed legacy `Arp-Rec-16` auto-disarm/flush and stopped+`REC` touch auto-start `PLAY` so 3-note latched chords overdub cleanly via stock `REC` (verified in host C11 + Unicorn `T-EMU-06`).
- [x] **Touch BugHunt Hardening:** Verified `FUNC + pad` Race A/B anti-stuck guard (including `FUNC + 11` Sustain), live `OCTAVE` shift anti-stuck release, and 100% stock passthrough in `STEP REC` (`FUNC + REC`, `ui_mode == 0x27`).
- [x] **`Poly3` Touch Keyboard (`ArPo` + `PLy1`):** Verified 3-voice paraphonic chords on the touch strip with Single-Trigger physical VCO2/VCO3 audio-gate unmuting and VCO group preservation.

### Remaining (`Ready for Live Hardware Test` & `UNTESTED LIVE` on External MIDI)
- [ ] **Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Save (Emulator-Verified · Ready for Live Test):** Flash rolling `v2.0` (verifying `.wav` against `SHA256SUMS.txt`) and confirm `Double-Tap FUNC` (`Mh2 `), Staged `mk2_draft`, Hold-to-Peek (`0.3 s`) vs. Tap-to-Cycle across Pads `1–15` (incl. Pad 5 Latch `Ltc0`/`Ltc1` & Pad 16 `----`), Bar-End Apply (`PLAY` `LIVE`, `REC` `S M1..S M8`), reopen-pending commit, sustained-note preservation on non-structural edits, `STEP MODE` Live Switch (`LIon`/`LIoF`, resetting `1.5 s` debounce, `LIoF` keeping queued apply), Dual `FUNC` (`Hold + Pad 1..16` stock passthrough, Literal `Undo`, clean `FUNC + PLAY/REC` exit), and `MEMORY` (`rLd ` entry live state, `1..8` disabled `----`, `I M1..M8` sound import) on physical hardware.
- [ ] **External MIDI DIN IN / OUT & Extended CCs (`UNTESTED LIVE`):** Physical hardware MIDI DIN testing has **not yet been performed** for `CC 1, 14..26, 31, 46, 70..119`, `Multi-3Ch` (`Ch N / N+1 / N+2`), `Program Change 0–15`, and `MIDI TX Echo` (`CC 87` / Step 16 `CCt1`).
- [ ] **External `24 PPQN` MIDI Clock & `SYNC IN` Jitter (`UNTESTED LIVE` on MIDI):** Verify tight sync across external `MIDI Clock 0xF8`, `Start 0xFA`, `Stop 0xFC`, and `SYNC IN`.
- [ ] **Split Dual ADSR, `LFO 2.0`, LFSR Drift via CC & Step Velocity via CC (`UNTESTED LIVE`):** Audition real-world analog filter/VCA response and deferred Flash commit (`CC 118 = 127`) over physical DIN MIDI.
- [ ] **Downgrade Cycle Check (`v2.0` -> `v1.02`):** Verify `SYNC IN` downgrade back to official Korg `v1.02` (`1.02` / `P0.08`) on a physical unit.
