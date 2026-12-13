<div align="center">

![REWORKD v2.0 — Volca Bass mk2](./assets/banner.svg)

**Turn your Korg Volca Bass into a *Volca Bass mk2* in 3 minutes — with just an audio cable.**

[![Download v2.0 (.wav)](https://img.shields.io/badge/Download-v2.0_(.wav)-D4A843?style=for-the-badge)](https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0)
[![Status: Live Hardware Beta](https://img.shields.io/badge/Status-Live_Hardware_Beta-2ea44f?style=flat-square)](#-beta-status-whats-verified-live-vs-pending)
[![Mk2 Menu Pro: Emulator-Verified · Ready for Live Test](https://img.shields.io/badge/Mk2_Menu_Pro-Ready_for_Live_Test_(11%2F11_Unicorn_%2B_32_Suites)-1f6feb?style=flat-square)](#-beta-status-whats-verified-live-vs-pending)
[![External MIDI: Untested Live](https://img.shields.io/badge/External_MIDI-Untested_Live-fb8500?style=flat-square)](#-beta-status-whats-verified-live-vs-pending)
[![Downgrade: Reversible to v1.02](https://img.shields.io/badge/Downgrade-Reversible_to_v1.02-1f6feb?style=flat-square)](./FLASHING.md)
[![License: MIT](https://img.shields.io/badge/License-MIT-6e7681?style=flat-square)](./LICENSE)

[⚡ Flash in 3 Minutes](#-flash-in-3-minutes) · [✨ What It Unlocks](#-what-it-unlocks) · [🎛️ Mk2 Menu Pro](#-live-mk2-menu-pro-double-tap-func) · [📖 User Guide](./USAGE.md) · [🎹 MIDI Map](./MIDI-MAP.md) · [⚠️ Disclaimer](./DISCLAIMER.md)

</div>

---

## Why REWORKD?

Inside the compact Korg Volca Bass chassis sit three real analog oscillators (`VCO1`, `VCO2`, `VCO3`) feeding a raw analog filter and VCA—normally locked together in monophonic unison. **`REWORKD v2.0` ("Volca Bass mk2")** is an open-source custom firmware that unlocks all three oscillators into a paraphonic poly-synth, clock-synced arpeggiator, instant phrase generator, and deep MIDI sound-design engine—flashed straight through the **`SYNC IN`** jack with a standard 3.5 mm audio cable.

Every extended feature starts switched **Off** so your Volca Bass boots and plays 100% like stock Korg `v1.02` out of the box. Sculpt patches live on the front panel anytime mid-jam with the **Live Mk2 Menu Pro (`Double-Tap FUNC`)** and save per-pattern setups into **`M1..M8`**, set boot defaults via **`FUNC + Power`**, or send MIDI CCs—no reboot and no MIDI cable needed, and you can switch back to official `v1.02` anytime over the same audio cable. **`REWORKD v2.0`** follows a **single rolling `v2.0` (`2.00`) policy**, receiving continuous bugfixes and refinements on `v2.0` as live hardware testing progresses.

---

## ✨ What It Unlocks

- **🎛️ Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Save** — Double-tap **`FUNC`** mid-jam (no reboot, no MIDI needed!) to stage changes safely in a live draft without glitching audio. **Hold any pad `1–15` for `0.3 s`** to peek its current setting on the 7-segment display, or **short-tap** (`< 0.3 s`) to cycle `Arp`, `Latch` (Pad 5), `Poly3`, `Chord`, `LFO 2.0`, `Dual ADSR`, `Swing`, and `Drift` (`Pad 16` shows `----`, reserved for future VCO Polyrhythm/Polymeter). Toggle **`STEP MODE`** for `1.5 s` debounced Live Apply, use **`MEMORY`** to revert to the entry live state (`rLd `) or import sound settings across patterns while keeping your notes (`I M1..M8`), **`FUNC`** for stock combos or Literal Undo, and **`PLAY`** / **`REC`** for seamless **Bar-End Apply**.
- **🎹 Paraphonic `Poly3` & 7 Voice Modes** — Play 3-note analog chords on the touch strip or MIDI keyboard with root-preserving Smart Voice Stealing (`Poly3`), or switch between `Unison`, `Octave`, `Fifth`, `Chord` (8 chord types), `VcoCycle`, and 3-channel `Multi-3Ch`, complete with Single-Trigger and Multi-Trigger envelope modes.
- **🔁 Built-in Arpeggiator + Live Latch + `Arp-Rec-16`** — Sync to internal clock, `SYNC IN`, or MIDI Clock (`Up`, `Down`, `Up-Down`, `Order`, `Random`; `1–4` octaves; `1/4–1/32` divisions; Swing & Gate). Flip Latch on the fly mid-jam via **Pad 5 (`Ltc1`/`Ltc0`) inside the Live Mk2 Menu Pro** (or `CC 84` / Global Step 10) with **Latch-on-Play** (`PLAY` required, auto-flushes on stop), or arm **`REC`** and hold a chord to auto-record a 16-step riff into the sequencer (`Arp-Rec-16`) with automatic disarm at Step 16.
- **🎚️ Split Dual ADSR & Dynamic Velocity** — Separate the VCF and VCA envelopes (`dEn1`), shape filter cutoff smoothly over MIDI (`CC 74` with pot-follow bypass until received), and add punchy velocity-to-VCF accent and VCA dynamics (`VLo1`).
- **🌊 LFO 2.0 & Organic Analog Drift** — Five LFO waveforms (Triangle, Saw Down, Saw Up, Square, Sample & Hold) with `24 PPQN` clock sync, Mod Wheel / Aftertouch depth control, per-VCO waveform/mute/octave overrides, and subtle random analog drift (`drF1`, up to `±15 cents` per trigger).
- **🎛️ Extended Global Menu (`Steps 9–16`) & 3-Channel `Multi-3Ch` MIDI** — Toggle Arp, Latch, `Poly3`, Dual ADSR, Dynamic Velocity, Analog Drift, and MIDI Echo directly on the Volca Bass panel (`FUNC + Power`), or drive `VCO1`, `VCO2`, and `VCO3` independently from three DAW/sequencer tracks on MIDI channels `N`, `N+1`, and `N+2`.
- **🔄 Safe 1-Cable Return to Official `v1.02`** — The stock anti-downgrade lock is bypassed cleanly, so you can install `REWORKD` updates or restore official Korg `v1.02` anytime via `SYNC IN`—no soldering or hardware programmer required.

![Quick Live Workflows](./assets/panel-cheatsheet.svg)

---

## 🎛️ Live Mk2 Menu Pro (`Double-Tap FUNC`)

> **Status:** Emulator-Verified (`11/11` Real-Silicon Unicorn + `32` Host-Sim Suites + Fuzz + `108/108` Mutants Killed) · **Ready for Live Hardware Test**

Double-tapping **`FUNC`** within `440 ms` (`Mh2 `) works immediately from cold boot (before any MIDI traffic) and opens a non-destructive **Staged Draft** overlay so you can audition and prepare changes mid-set without cutting notes or restarting the sequencer:

- **Pads `1–15` (Tap vs. Hold):** **Short-tap** (`< 0.3 s`) cycles the parameter in your staged draft; **Hold (`0.3 s`)** peeks the current 7-segment code without changing anything.
- **Pad `16` (`----`):** Explicitly **reserved for future VCO Polyrhythm / Polymeter** (does not alter audio or draft).
- **Glitch-Free Bar-End Apply & Pending Reopen Safety:** When the sequencer is running (`PLAY`), confirming edits waits until the 16-step bar wraps back to Step 1 before switching sound parameters—or applies immediately if stopped. If you exit with `PLAY`/`REC` and reopen the menu before the pattern ends, any pending commit is applied/saved first so nothing is lost and the new session's Undo starts from that state.
- **Sustained-Note Preservation:** Applying changes only cuts held notes when voice structure changes (voice mode, chord/trigger, arp enable, waveforms, mute, octaves); gate, swing, division, LFO, drift, and velocity edits leave sustained notes ringing.
- **Clean Exit LEDs, Timed 7-Segment Overlay & Flash Safety:** Exiting the menu cleanly restores stock panel LEDs (`STEP MODE`, `REC`, and step LEDs without stuck memory-slot blink) and shows exit confirmations (`Undo`, `LIVE`, `S M1`) on a timed 7-segment overlay that auto-reverts to normal display. Saving via `REC` preserves Pattern Slot 1 in RAM across User Flash commits, and touch-strip paraphonic triggers preserve native touch semantics.

| Control | Gesture Inside Mk2 Menu Pro | 7-Segment | Behavior |
| :--- | :--- | :---: | :--- |
| **`FUNC`** | **Hold `FUNC` + Tap Pad `1..16`** | Stock | Passes through stock `FUNC` combos (e.g., `FUNC + 11` Sustain, `FUNC + 4..6` Wave) and **stays open** in Mk2 Menu Pro. |
| **`FUNC`** | **Clean Tap `FUNC`** | `Undo` | **Literal Undo** (restores pre-menu snapshot even after `STEP MODE` Live Apply has committed) and exits. |
| **`MEMORY`** | **Clean Tap `MEMORY`** | `rLd ` | Reloads the staged draft to the **live state active when the menu was opened** (does not reload saved Flash memory) and **stays open**. |
| **`MEMORY`** | **Hold `MEMORY` + Pad `1..8`** | `----` | **Disabled inside the menu** (alters neither sound, notes, nor active memory) so `FUNC` Literal Undo stays 100% deterministic. |
| **`MEMORY`** | **Hold `MEMORY` + Pad `9..16`** | `I M1` .. `I M8` | **Import Sound Settings Only** from `M1..M8` into the draft **while keeping your current sequence notes intact**, and **stays open**. |
| **`STEP MODE`** | **Tap `STEP MODE`** | `LIon` / `LIoF` | Toggles **Live Apply** (`STEP MODE` LED on/off). When `LIon`, every new edit **resets** a `1.5 s` idle wait; after `1.5 s` with no edits it queues a **Bar-End Apply** (or immediate if stopped). Turning `LIoF` does **not** cancel an already-queued apply. |
| **`PLAY`** | **Tap `PLAY`** | `LIVE` | Commits staged draft to live RAM at **Bar-End** (or immediately if stopped) without touching Flash, and exits (cleanly suppresses orphan `FUNC` release if `FUNC` was held). |
| **`REC`** | **Tap `REC`** | `S M1` .. `S M8` | Commits staged draft at **Bar-End**, saves into the active Memory slot (`M1..M8`) with safe deferred Flash write on stop, and exits (cleanly suppresses orphan `FUNC` release if `FUNC` was held). |

See [`USAGE.md`](./USAGE.md) for the full 16-pad table and step-by-step live workflows.

---

## ⚡ Flash in 3 Minutes

> [!WARNING]
> **NEVER play the `.wav` updater through speakers, studio monitors, or headphones!**
> The FSK update audio uses high-amplitude pulses that can destroy speaker drivers or hurt your ears. Always plug your audio output directly into the Volca Bass **`SYNC IN`** jack before pressing play.

1. **Download the updater:** Grab **`volca_bass_reworkd_v2.0.wav`** and **`SHA256SUMS.txt`** from [GitHub Releases](https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0).
   > **`v2.0` Rolling Release:** `v2.0` is a single rolling release—assets are replaced in-place under the same tag as fixes land. Always verify the `.wav` SHA-256 against the release `SHA256SUMS.txt` before flashing; two downloads of the same tag on different dates may differ.
   <details>
   <summary>Verify the SHA-256 checksum against <code>SHA256SUMS.txt</code></summary>

   ```bash
   # Linux / macOS
   sha256sum -c SHA256SUMS.txt --ignore-missing

   # Windows PowerShell (compare output against SHA256SUMS.txt)
   Get-FileHash .\volca_bass_reworkd_v2.0.wav -Algorithm SHA256
   ```

   </details>
2. **Flash over `SYNC IN`:** Use fresh batteries or a KA-350 adapter, disable all OS EQ/notifications, and set output volume to **75%–85%**. Hold **`FUNC + PLAY`** while powering **ON** until the display reads **`UPdt`**, then play `volca_bass_reworkd_v2.0.wav` from `0:00` directly into **`SYNC IN`** (~3 minutes until **`End`** appears).
3. **Verify & start jamming:** Power **OFF**, unplug `SYNC IN`, and hold **`POWER + REC`** to confirm **`2.00`** and **`P0.08`**. Head to the [**User Guide (`USAGE.md`)**](./USAGE.md) for 5-minute jam recipes!

Need full troubleshooting tips or step-by-step downgrade instructions back to `v1.02`? See [`FLASHING.md`](./FLASHING.md).

---

## 🧪 Beta Status: What's Verified Live vs. Pending

| Feature Area | Current Status | Notes |
| :--- | :---: | :--- |
| **FSK `SYNC IN` Flashing & `POWER + REC` Check (`2.00` / `P0.08`)** | **✅ Verified Live on Hardware** | Flashed via audio cable into `SYNC IN`; stock touch controller (`P0.08`) stays untouched. |
| **Boot, Front Panel, Global Menu (`Steps 1–16`) & Sequencer** | **✅ Verified Live on Hardware** | Stock boot behavior, panel knobs, Global Menu saving, and internal sequencer playback verified. |
| **16-Key Capacitive Touch Strip + Anti-Stuck & `STEP REC` Hardening** | **✅ Verified Live on Hardware** | Includes `FUNC + pad` and live `OCTAVE` shift anti-stuck note release plus 100% stock `STEP REC` passthrough. |
| **Built-in Arpeggiator (`Latch-on-Play`, `Arp-Rec-16`)** | **✅ Verified Live on Hardware** | Live touch arpeggiator, Latch-on-Play (holds while `PLAY` runs, auto-flushes on stop), and 16-step auto-disarming capture verified. |
| **`Poly3` 3-Voice Paraphonic Touch Play** | **✅ Verified Live on Hardware** | Live 3-voice chords from the touch strip with Single-Trigger physical VCO gate unmuting and front-panel VCO group preservation. |
| **Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory `M1..M8` Save** | **🧪 Emulator-Verified (`11/11` Real-Silicon Unicorn + `32` Host Suites) · Ready for Live Hardware Test** | Cold-boot-ready `440 ms` `Double-Tap FUNC` (de-stubbed real-silicon UI/LED/7-segment/Flash state transitions verified), Staged Draft, Bar-End Apply (including reopen-pending commit & sustained-note preservation), `STEP MODE` resetting `1.5 s` debounce (`LIoF` preserves queued apply), Dual `FUNC` (Stock Passthrough, Literal Undo, and `FUNC+PLAY`/`REC` clean exit), `MEMORY` (`rLd ` entry-state reload, `----` disabled on `1..8`, `I M1..M8` sound-only import), clean post-exit LED/`STEP MODE`/`REC` & timed 7-seg restoration, Slot 1 RAM preservation across `REC` Flash save, touch paraphonic semantics, and `PLAY`/`REC` Per-Memory Save verified in ARM Cortex-M3 emulation & C11 host simulation (`ASan+UBSan` clean); awaiting live hardware confirmation. |
| **External MIDI DIN IN / OUT & MIDI-Driven Features** | **🧪 Emulator-Verified · `UNTESTED LIVE`** | **NOT yet tested on physical hardware MIDI DIN.** Validated in C11 simulation + Unicorn ARM Cortex-M3 emulation only. Covers `Multi-3Ch`, extended MIDI CCs (`CC 1, 14–26, 31, 46, 70–119`), `Program Change 0–15`, External `24 PPQN` MIDI Clock sync, `MIDI TX Echo`, Split Dual ADSR via CC, `LFO 2.0` via CC, and Analog Drift via CC. |

> [!CAUTION]
> **BETA / WIP — NO WARRANTY — FLASH AT YOUR OWN RISK.**
> Flashing unofficial firmware carries an inherent risk of **permanent bricking**, pattern loss, or unexpected behavior. **External MIDI DIN IN / OUT has NOT yet been tested on physical hardware (`UNTESTED LIVE`).** By building or flashing this firmware, you accept **100% of the risk** — read [`DISCLAIMER.md`](./DISCLAIMER.md) before proceeding.
>
> **AVISO (ES):** *Firmware **Beta / WIP** sin garantía. Flashear firmware no oficial conlleva riesgo de daño permanente o brickeo; **MIDI DIN externo (IN/OUT) aún NO ha sido probado en hardware físico (`UNTESTED LIVE`)**. Lee [`DISCLAIMER.md`](./DISCLAIMER.md) antes de continuar; lo haces 100% bajo tu propia cuenta y riesgo.*

---

<details>
<summary>🛠️ For Developers: Build From Source &amp; Technical Verification</summary>

`vbassreworkd` is a **clean-room repository**: zero proprietary Korg firmware or audio updater binaries are tracked in git. Local builds use a **BYO-ROM** workflow starting from your own official Korg Volca Bass `v1.02` update file.

### Prerequisites
- **Node.js `>= 20.0.0`**
- **Zig `0.17.1+`** (compiles both the ARM Cortex-M3 firmware overlay and host C11 test harness)
- **Official Korg Volca Bass `v1.02` firmware** downloaded from Korg Support
- *(Optional)* `volca_fw_encode` / `volca_fw_decode` in `PATH` or `--tools-dir` to generate and round-trip verify the `SYNC IN` updater audio

### Build & Verification Commands

```bash
# Build the patched firmware and FSK updater locally from your official v1.02 file
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.wav

# Run the C11 host simulation & ABI test suites
npm test

# Run the ARM Cortex-M3 binary emulation test suite
python tests/test_cortex_m3_unicorn.py --json
```

### Verification Summary & Resource Budgets
- **ARM Cortex-M3 Memory Budgets (`-Oz -flto`):** **`10,132 / 10,240 B`** Flash cave used (**`108 B` free**: `9,456 B` code, `72 B` entry stubs, `604 B` read-only data; `0 B` mutable static data / BSS) and exact **`116 B` SRAM** (`984 B` MSP stack preserved).
- **ARM Cortex-M3 Binary Emulation:** **`11/11`** Real-Silicon Unicorn scenarios (de-stubbed stock button, LED, 7-segment display, and Flash compaction routines, `14/14` Mk2 Menu Pro bad-path sub-scenarios including cold-boot `Double-Tap FUNC` and `FUNC + pad` outside menu, plus `5/5` post-exit LED, timed 7-segment overlay, Flash Slot 1 preservation, and touch-mode checks), bounded DSP ISR (`<= 36` instructions vs. `45` limit), `0` Flash writes, `0` out-of-overlay SRAM writes, `minSp` safely above the stack guard, and an untouched Cypress `PSoC 1` touch controller image (`P0.08`).
- **Mk2 Menu Pro Test Pyramid:** **L1** unit (`8` suites, `2,802` checks) · **L2** host-sim integration (`32` suites) + strict GCC `ASan+UBSan` (`0` errors) + `36/36` repository checks · **L2b** deterministic fuzzing (`5,000` sequences, `120,372` events, `66,526,337` invariant checks) · **L3** Real-Silicon Unicorn Thumb-2 E2E (`11/11` scenarios) · **L4** mutation testing (**`108/108`** non-equivalent mutants killed, `0` survived, `2` justified equivalents; **`100.00%`** of `534` lines and **`100.00%`** of `316` branches executed, **`98.42%`** branches taken on menu logic).
- Full engineering ledger, test pyramid details, and known limitations are documented in [`EMULATION-REPORT.md`](./EMULATION-REPORT.md).

</details>

---

## 📚 Guides & Reference

| Document | What You'll Find Inside |
| :--- | :--- |
| [**`USAGE.md`**](./USAGE.md) | 5-minute jam recipes (no MIDI needed!), Live Mk2 Menu Pro (`Double-Tap FUNC`, Staged Draft, Bar-End Apply, `STEP MODE`, Dual `FUNC`, `MEMORY` `rLd`/`----`/`I M1..M8`, Per-Memory `M1..M8`), Global Menu `Steps 1–16`, 7 Voice Modes, Arpeggiator (`Arp-Rec-16`), Dual ADSR, and LFO 2.0 |
| [**`FLASHING.md`**](./FLASHING.md) | Before-you-start checklist, 3-minute `SYNC IN` flashing, `POWER + REC` check (`2.00` / `P0.08`), returning to stock `v1.02`, BYO-ROM build, and troubleshooting |
| [**`MIDI-MAP.md`**](./MIDI-MAP.md) | Complete 1:1 MIDI CC reference (`48` `REWORKD` CCs + stock CCs), `Program Change 0–15`, and Global Menu flags *(MIDI DIN `UNTESTED LIVE`)* |
| [**`DISCLAIMER.md`**](./DISCLAIMER.md) | Full legal disclaimer, bricking risk notice, and clean-room binary policy (**EN + ES**) |
| [**`EMULATION-REPORT.md`**](./EMULATION-REPORT.md) | Detailed hardware vs. emulator test ledger, Test Pyramid (`L1..L4`), memory budgets (`116 B` SRAM, `10,132 / 10,240 B` cave), known limitations, and Real-Silicon Unicorn Cortex-M3 verification results |
| [**`LICENSE`**](./LICENSE) | MIT License with explicit hardware damage/bricking exclusion |
