# `REWORKD v2.0` ("Volca Bass mk2") User Guide

> [!CAUTION]
> **BETA / WIP (`Live Hardware Beta`) — NO WARRANTY — FLASH AT YOUR OWN RISK.**
> FSK flashing, boot, Global Menu `Steps 1..16`, the 16-key touch strip (with anti-stuck & `STEP REC` hardening), the Arpeggiator (`Latch-on-Play`, `Arp-Rec-16`), and touch `Poly3` have been **verified live on a physical Korg Volca Bass**. The **Live Mk2 Menu Pro (`Double-Tap FUNC`)** — including cold-boot readiness (works immediately after power-on before any MIDI traffic), `440 ms` double-tap tolerance, Staged Draft, Bar-End Apply (with reopen-pending commit & sustained-note preservation), `STEP MODE` Live Switch (`1.5 s` resetting debounce), Dual `FUNC` (plus clean `FUNC + PLAY/REC` exit), `MEMORY` (`rLd ` entry-state reload, `----` disabled on `1..8`, `I M1..M8` sound-only import), clean post-exit LED/`STEP MODE`/`REC` & timed 7-segment restoration, Pattern Slot 1 preservation during `REC` Flash save, touch paraphonic semantics, and Per-Memory `M1..M8` Save — is **Emulator-Verified (`11/11` Real-Silicon Unicorn ARM Cortex-M3 + `32` C11 Host Suites + Fuzz + `108/108` Mutants Killed) and Ready for Live Hardware Test**. **External MIDI DIN IN / OUT has still NOT been tested on physical hardware (`UNTESTED LIVE`)** — all MIDI-only CCs, `Multi-3Ch`, and MIDI clock sync are verified in C11 simulation and ARM Cortex-M3 emulation only. Read [`DISCLAIMER.md`](./DISCLAIMER.md) before flashing.

`REWORKD v2.0` ("**Volca Bass mk2**") follows a **single rolling `v2.0` (`2.00`) version policy**: assets are replaced in-place under the same `v2.0` tag as fixes land. **Always verify your `.wav` SHA-256 against the release `SHA256SUMS.txt` before flashing**—two downloads of the same tag on different dates may differ. Every new feature starts disabled (`0`) in the extended Global Menu (`FUNC + Power`) so your Volca Bass behaves like stock `v1.02` until you enable the modes you want.

---

## 🎵 5-Minute First Jam Recipes (No MIDI Required!)

Just flashed `REWORKD v2.0`? Try these three live-verified workflows right on the Volca Bass front panel—no computer or MIDI cable needed:

### 1. Play 3-Note Analog Chords in `Poly3` *(Verified Live)*
1. Power **OFF**, then hold **`FUNC`** while powering **ON** to open the Global Menu (`GLob`).
2. Tap **Step `9`** until it reads **`ArPo`** (Arpeggiator Off) and tap **Step `12`** until it reads **`PLy1`** (`Poly3` Paraphonic On).
3. *(Optional)* Tap **Step `13`** (**`dEn1`**) for Dual ADSR and **Step `15`** (**`drF1`**) for subtle analog VCO drift.
4. Press **`REC`** to save to Flash, then reboot normally.
5. Toggle **`FUNC + SUSTAIN ON`** (Step `11`) or switch **`AMP EG`** off on the front panel so all three analog voices ring out cleanly when you hold up to 3 keys on the touch strip!

### 2. Live Mk2 Menu Pro: Double-Tap `FUNC`, Staged Draft & Bar-End Acid Latch *(Emulator-Verified · Ready for Live Test)*
1. In normal Play mode, **double-tap `FUNC`** — the `FUNC` LED blinks and the display reads **`Mh2 `** (no reboot or MIDI needed!).
2. **Hold Pad `4`** or **Pad `5`** for **`0.3 s`** to **peek** its current value on the 7-segment display without changing anything, then lift your finger.
3. **Short-tap** (`< 0.3 s`) **Pad `1`** until it shows **`ArP1`** (Arpeggiator On) and **Pad `5`** until it shows **`Ltc1`** (Latch On). Your live groove keeps playing untouched while edits sit safely in your **staged draft** (`mk2_draft`).
4. Want to audition while tweaking? Press **`STEP MODE`** (`LIon`) so edits queue a **Bar-End Apply** after `1.5 s` without touching anything (each edit resets the `1.5 s` timer, and structural changes only cut notes when voice topology changes)—or press **`REC`** to save straight into your active Memory slot (`M1..M8` — e.g. **`S M1`**) at Bar-End and exit, or press **`PLAY`** (**`LIVE`**) to apply at Bar-End in RAM just for this jam.
5. Press **`PLAY`** (or clock via `SYNC IN`) and play a 2- or 3-note chord on the touch strip—**Latch-on-Play** keeps grooving in sync and auto-flushes as soon as you stop **`PLAY`**.

### 3. Record a 16-Step Arp Riff in One Take (`Arp-Rec-16`) *(Verified Live)*
1. Enable **Step `9`** (**`ArP1`**) in `FUNC + Power` (keep Latch either `Ltc0` or `Ltc1`).
2. On the main panel (stopped or already playing), tap **`REC`** to arm recording.
3. Hold a chord on the 16-key touch strip:
   - If stopped, `REWORKD` automatically starts **`PLAY`** from Step 1.
   - It writes **16 exact Arpeggiator steps** into your active sequencer pattern.
   - At **Step 16**, `REWORKD` automatically disarms **`REC`** and flushes the Arp so your new 16-step sequence loops cleanly!

---

## 🎛️ Live Mk2 Menu Pro (`Double-Tap FUNC`) & Per-Memory Save (`M1..M8`) *(Emulator-Verified · Ready for Live Test)*

Adjust any `REWORKD` mk2 parameter live on the panel without rebooting, stopping your sequence, or connecting MIDI—and save distinct mk2 configurations into each of your 8 Volca Bass pattern memories (**`M1..M8`**).

### 1. Entry (`Double-Tap FUNC`), Staged Draft (`mk2_draft`) & Pad Editing
- **Open (`Double-Tap FUNC`):** In normal Play mode (including immediately after **cold boot** before any MIDI traffic), double-tap **`FUNC`** within **`440 ms`** (widened for Cypress `PSoC 1` 3-scan CapSense debounce). The `FUNC` LED begins blinking, the `STEP MODE` LED reflects whether Live Apply (`LIon`) is active, the 7-segment display shows **`Mh2 `**, and Step LEDs `1..16` light up for any parameter changed from its default. *(Combo-safe: holding `FUNC` + tapping a pad such as `FUNC + 11` Sustain or `FUNC + REC` Step Rec cancels the double-tap window so normal `FUNC` shortcuts still work cleanly.)*
- **Non-Destructive Staged Draft (`mk2_draft`):** Upon entering, your current synth configuration is copied into a `16`-byte **staged draft buffer** (`mk2_draft`), and a separate pre-menu snapshot is captured for Literal `Undo`. Cycling Pads `1–15` updates `mk2_draft` and the Step LEDs **without mutating live audio** until you confirm (`PLAY`/`REC`) or `LIVE_APPLY` (`STEP MODE`) commits the draft.
- **Hold-to-Peek (`>= 0.3 s` / `300 ms`) vs. Tap-to-Cycle (`< 0.3 s`):** Press and hold any pad **`1–15`** for `0.3 s` to inspect its current staged value on the 7-segment display **without changing it**. Short-tap (`< 0.3 s`) to cycle to the next option and view the new 7-segment code immediately.
- **Pad `16` (`----`):** Explicitly **reserved for future VCO Polyrhythm / Polymeter** (`----` on both tap and hold; Step LED 16 remains off; zero mutation to audio or draft).

### 2. Bar-End Apply (`synth[0x0C]` Wrap vs. Immediate When Stopped) & Reopen Safety
- **While Sequencer Is Playing (`PLAY == 1`):** Any commit triggered by **`PLAY`** (`LIVE`), **`REC`** (`S M1..S M8`), or **`STEP MODE`** Live Apply waits cleanly for the current 16-step bar boundary (`synth[0x0C]` step wrap, crossing from Step 16 back to Step 1). This prevents mid-bar voice resets or arpeggiator glitches during live sets.
- **While Sequencer Is Stopped (`PLAY == 0`):** Changes commit **immediately** with zero wait.
- **Reopening With Pending Changes:** If you exited with **`PLAY`** or **`REC`** while playing and reopen the Mk2 Menu (`Double-Tap FUNC`) *before* the pattern ends, `REWORKD` applies/saves the pending changes first (nothing is lost) and only then starts the new menu session—so `Undo` in the new session starts from that applied state.
- **Sustained-Note Preservation:** When applying changes, held notes are only released if **voice structure** changes (`Voice Mode`, `Chord` / `EG Trigger`, `Arp Enable`, VCO waveforms, VCO mute, or VCO octaves). Tweaking `Arp Gate`, `Swing`, `Arp Division`, `LFO 2.0`, `Analog Drift`, or `Velocity` does **not** cut sustained notes.

### 3. `STEP MODE` Live Apply Switch (`LIon` / `LIoF` + `1.5 s` Resetting Debounce)
- Press **`STEP MODE`** inside the Mk2 Menu Pro to toggle **Live Apply**:
  - **`LIon`** (`STEP MODE` LED **ON**): Enables live auditioning while **staying inside** the Mk2 Menu. Every new edit (pad tap or `I M1..M8` import) **resets** a **`1.5 s` (`~1,504 ms`)** idle timer; the change is queued only after `1.5 s` without touching anything, and applies at the end of the current pattern (or immediately if stopped).
  - **`LIoF`** (`STEP MODE` LED **OFF**): Returns to manual staged-only editing (new edits wait until you press `PLAY` or `REC`). **Important:** turning `STEP MODE` off (`LIoF`) does **not** cancel a change that was already queued—it still fires at the next pattern wrap.
- Your `LIVE_APPLY` toggle preference (`LIon`/`LIoF`) persists across menu sessions in SRAM until changed or powered off.

### 4. Dual `FUNC`: Stock Shortcuts In-Menu, Literal `Undo` & Clean `FUNC + PLAY/REC` Exit
- **Hold `FUNC` + Tap Pad `1..16` (Stock Passthrough):** Hold **`FUNC`** and tap any pad while inside Mk2 Menu Pro—for example **`FUNC + 11`** (`SUSTAIN ON/OFF`) or **`FUNC + 4..6`** (`VCO WAVE`)—to trigger normal Volca Bass stock `FUNC` combinations **without exiting** the Mk2 Menu and without disturbing your staged draft. Releasing `FUNC` restores the Mk2 Menu LEDs and `FUNC` blink.
- **Clean Tap `FUNC` (`Undo`):** Press and release **`FUNC`** cleanly (without pressing any pad) to execute a **Literal Undo**—restoring the exact pre-menu RAM snapshot captured when you entered, **even if `STEP MODE` (`LIon`) already live-applied changes**—and exit the menu (`Undo`).
- **Held `FUNC` + `PLAY` / `REC` Exit Fix:** Exiting the menu with **`PLAY`** or **`REC`** while **`FUNC`** is still held cleanly suppresses any orphan `FUNC` release in stock firmware—so tapping `FUNC` immediately afterward will not accidentally reopen the Mk2 Menu.

### 5. `MEMORY` Control (All Stay Open in Menu)

| Gesture | 7-Segment | Action Inside Mk2 Menu Pro |
| :--- | :---: | :--- |
| **Clean Tap `MEMORY`** | **`rLd `** | Reloads `mk2_draft` back to the **live state that was sounding when you opened the menu** (does *not* reload saved Flash memory), discarding unapplied draft tweaks while **staying inside** the menu. |
| **Hold `MEMORY` + Pad `1..8`** | **`----`** | **Disabled inside Mk2 Menu Pro:** Displays `----` and changes nothing (neither sound, notes, nor active memory) so `FUNC` (`Undo`) stays 100% literal. *(To switch pattern slots outside the menu, exit first.)* |
| **Hold `MEMORY` + Pad `9..16`** | **`I M1`** .. **`I M8`** | **Import Sound Settings Only:** Imports *only* the `0xE0..0xEF` Mk2 sound block from Memory `1..8` (`Pad 9 -> M1` .. `Pad 16 -> M8`) into `mk2_draft` **while keeping your current pattern's notes and motion sequence intact**, and **stays inside** the menu. *(If `LIon` is active, resets the `1.5 s` debounce -> Bar-End Apply automatically.)* |

### 6. Confirming Edits: `PLAY` (`LIVE`) vs. `REC` (`S M1..S M8`)

| Button | 7-Segment | Action |
| :--- | :---: | :--- |
| **`PLAY`** | **`LIVE`** | Schedules **Bar-End Apply** (or applies immediately if stopped) to keep your edits live in RAM for the current jam **without writing to Flash**, restores panel LEDs (`STEP MODE`, `REC`, step LEDs) cleanly, displays `LIVE` via a timed 7-segment overlay that auto-reverts to normal display, and exits the menu (playback state untouched). |
| **`REC`** | **`S M1`** .. **`S M8`** | Schedules **Bar-End Apply** (or applies immediately if stopped), packs the `16`-byte Mk2 block (`0xE0..0xEF`) into the active pattern and its RAM bank slot (`M1..M8`), triggers a **deferred Flash save** (preserving Pattern Slot 1 in RAM across the Flash write and restoring the `REC` LED cleanly), shows `S M1..S M8` via a timed 7-segment overlay, and exits. |

### Full 16-Pad Reference Table

| Pad | Parameter | Exact 7-Segment Values | Notes |
| :---: | :--- | :--- | :--- |
| **1** | **Arp Enable** | `ArPo`, `ArP1` | Off / On |
| **2** | **Arp Mode** | `UP  `, `dn  `, `Ud  `, `ordr`, `rnd ` | Up, Down, Up-Down, Order, Random |
| **3** | **Arp Octaves** | `oc 1`, `oc 2`, `oc 3`, `oc 4` | `1–4` octaves |
| **4** | **Arp Division** | `d  4`, `d  8`, `d 8t`, `d 16`, `d16t`, `d 32` | `1/4`, `1/8`, `1/8T`, `1/16`, `1/16T`, `1/32` |
| **5** | **Arp Latch** | `Ltc0`, `Ltc1` | Momentary / Latch-on-Play (`PLAY` required) |
| **6** | **Arp Gate** | `Gt25`, `Gt50`, `Gt75`, `Gt95` | `25%`, `50%`, `75%`, `95%` gate length |
| **7** | **Swing** | `S 50`, `S 55`, `S 60`, `S 66`, `S 72` | `50%` straight up to `72%` heavy swing |
| **8** | **Voice Mode** | `UnIS`, `PLy3`, `oct `, `5th `, `Chrd`, `CycL`, `3Ch ` | `Unison`, `Poly3`, `Octave`, `Fifth`, `Chord`, `VcoCycle`, `Multi-3Ch` |
| **9** | **Chord Type** | `MAJ `, `MIn `, `SuS2`, `SuS4`, `MAJ7`, `MIn7`, `doM7`, `dIM ` | Active when Pad 8 is set to `Chrd` |
| **10** | **EG Trigger** | `SngL`, `MLtI` | Single-Trigger / Multi-Trigger |
| **11** | **LFO Wave** | `trI `, `SAdn`, `SAUP`, `Sqr `, `S-H ` | Triangle, Saw Down, Saw Up, Square, Sample & Hold |
| **12** | **LFO Sync** | `FrEE`, `1- 4`, `1- 8`, `1-8t`, `1-16`, `1-32` | Free-run or `24 PPQN` clock divisions |
| **13** | **LFO Cutoff Depth** | `Ld 0`, `Ld32`, `Ld64`, `Ld96`, `Ld12` | Depths `0`, `32`, `64`, `96`, `127` (`Ld12`) |
| **14** | **Dual ADSR** | `dEn0`, `dEn1` | Shared Stock EG / Split VCF+VCA ADSR |
| **15** | **Analog Drift** | `drF0`, `drF1`, `drF2`, `drF3` | Off / Subtle / Medium / Heavy VCO drift |
| **16** | **Reserved** | `----` | **Reserved for future VCO Polyrhythm / Polymeter** |

### Per-Memory `M1..M8` Persistence
- **Automatic Save & Recall:** Saving a pattern via **`FUNC + MEMORY + 1..8`** (or pressing **`REC`** inside the Live Mk2 Menu Pro) stores your `16`-byte Mk2 settings block at `0xE0..0xEF` inside that Memory slot (`M1..M8`), while keeping `0xF0..0xFB` (`12 B`) reserved intact for future VCO Polyrhythm/Polymeter. Recalling a pattern normally with **`MEMORY + 1..8`** (outside the Mk2 Menu, or via MIDI `Program Change 0..7`) automatically restores that slot's Mk2 settings.
- **Clean Global Fallback:** Any stock or previously saved slot without a valid `'M','2'` + XOR checksum block falls back cleanly to your **Global Menu (`FUNC + Power`)** defaults.

---

## 1. Power-On Combinations & Global Menu (`FUNC + Power`, Steps `1..16`)

### 1.1 Power-On Key Combos

| Power-On Combo | Function | 7-Segment Display |
| :--- | :--- | :--- |
| **`POWER + REC`** (`REC` + Power) | Firmware version check | Alternates MCU version (**`2.00`**) and intact stock `PSoC 1` touch controller (**`P0.08`**) |
| **`FUNC` + Power** | Extended Global Menu (`Steps 1..16`) | `"GLob"` + parameter code; press **`REC`** to save to Flash, **`PLAY`** to exit without saving |
| **`MEMORY` + Power** | Set base MIDI channel (`1..16`) | `"Ch01"` .. `"Ch16"` |
| **`FUNC + MEMORY` + Power** | Factory Reset | Restores factory patterns and settings |
| **`FUNC + PLAY` + Power** | FSK Audio Updater mode | `"UPdt"` (listens for FSK updater audio on `SYNC IN`) |

### 1.2 Global Menu Steps `1..8` (Stock Preserved)

| Step | `0` / `1` Display | Parameter | Factory Default |
| :---: | :--- | :--- | :--- |
| **1** | `APoF` / `APon` | Auto Power Off (`Off` / `On`) | `1` (`APon`) |
| **2** | `btAL` / `btnH` | Battery Type (`Alkaline` / `NiMH`) | `0` (`btAL`) |
| **3** | `SoHI` / `SoLo` | `SYNC OUT` Polarity (`Rise` / `Fall`) | `0` (`SoHI`) |
| **4** | `SIHI` / `SILo` | `SYNC IN` Polarity (`Rise` / `Fall`) | `0` (`SIHI`) |
| **5** | `TPnr` / `TPFL` | Tempo Range (`Normal` / `Full`) | `0` (`TPnr`) |
| **6** | `CLIn` / `CLAt` | Clock Source (`Internal` / `Auto`) | `1` (`CLAt`) |
| **7** | `StoF` / `Ston` | MIDI RX Short Messages (`Off` / `On`) | `1` (`Ston`) |
| **8** | `StP2` / `StP1` | Sync Unit (`2-step` / `1-step`, `v1.02`) | `0` (`StP2`) |

### 1.3 Global Menu Steps `9..16` (`REWORKD` Extended Features)

Touch any of Steps **`9..16`** in `FUNC + Power` to toggle its LED and view its 7-segment code:

| Step | `0` (Off) | `1` (On) | Startup Behavior |
| :---: | :---: | :---: | :--- |
| **9** | `ArPo` | `ArP1` | Arpeggiator enabled at boot (`0`=Off, `1`=On) |
| **10** | `Ltc0` | `Ltc1` | Arpeggiator Latch at boot (`0`=Momentary, `1`=Latch-on-Play) |
| **11** | `AtX0` | `AtX1` | Arp MIDI TX Echo (`0`=Internal synth only, `1`=Send arpeggiated notes to MIDI OUT) *(Untested live)* |
| **12** | `PLy0` | `PLy1` | Boot Voice Mode (`0`=Stock Unison, `1`=Poly3 Paraphonic) |
| **13** | `dEn0` | `dEn1` | Envelope Topology (`0`=Shared Stock EG, `1`=Split Dual ADSR VCF/VCA) |
| **14** | `VLo0` | `VLo1` | Dynamic Velocity Response (`0`=Fixed/Off, `1`=Dynamic Velocity + VCF Accent) |
| **15** | `drF0` | `drF1` | Analog VCO Drift (`0`=Off, `1`=Subtle random drift enabled at boot) |
| **16** | `CCt0` | `CCt1` | MIDI TX Knob/CC Echo (`0`=Off, `1`=Echo panel parameter changes to MIDI OUT) *(Untested live)* |

> [!TIP]
> Press **`REC`** before powering off to save changes from Steps `1..16` into User Flash. Press **`PLAY`** to discard and exit.

---

## 2. The 7 Voice Modes (`CC 14`) & Chord Types (`CC 15`)

The Volca Bass houses three real analog oscillators (`VCO1`, `VCO2`, `VCO3`) summed into a shared analog VCF and VCA. Enable **`Poly3`** directly from the front panel via Global Step `12` (**`PLy1`**), or switch between all 7 modes via MIDI **`CC 14`** *(External MIDI DIN untested live)*:

| Mode | ID | `CC 14` Range | VCO1 / VCO2 / VCO3 Assignment | MIDI Channel(s) |
| :--- | :---: | :---: | :--- | :--- |
| **`Unison`** | `0` | `0..21` | Stock behavior: all 3 VCOs play the same note with 16-note LIFO last-note priority. | Base `Ch N` |
| **`Poly3`** | `1` | `22..42` | 3-voice paraphonic round-robin allocation. On a 4th simultaneous note, Smart Voice Stealing preserves the lowest held root note. | Base `Ch N` |
| **`Octave`** | `2` | `43..63` | `VCO1 = root`, `VCO2 = root + 12` (`+1` oct), `VCO3 = root - 12` (`-1` oct, clamped `0..127`). | Base `Ch N` |
| **`Fifth`** | `3` | `64..85` | `VCO1 = root`, `VCO2 = root + 7` (perfect fifth), `VCO3 = root + 12` (`+1` oct). | Base `Ch N` |
| **`Chord`** | `4` | `86..106` | Plays a 3-note chord selected by **`CC 15`** across `VCO1..VCO3`. | Base `Ch N` |
| **`VcoCycle`** | `5` | `107..117` | Rotates each Note-On sequentially across `VCO1 -> VCO2 -> VCO3` for per-oscillator timbral variation. | Base `Ch N` |
| **`Multi-3Ch`** | `6` | `118..127` | **3-channel multitimbral:** `Ch N -> VCO1`, `Ch N+1 -> VCO2`, `Ch N+2 -> VCO3` (wraps after `Ch 16`: if `N = 15`, uses `15, 16, 1`). *(Untested live)* | `Ch N`, `N+1`, `N+2` |

### 2.1 Chord Types (`CC 15` in `Chord` Mode — *Untested Live via MIDI*)

| `CC 15` Value | Index | Chord Type | Semitone Offsets `[VCO1, VCO2, VCO3]` |
| :---: | :---: | :--- | :--- |
| `0..15` | `0` | **Maj** | `0, +4, +7` |
| `16..31` | `1` | **Min** | `0, +3, +7` |
| `32..47` | `2` | **Sus2** | `0, +2, +7` |
| `48..63` | `3` | **Sus4** | `0, +5, +7` |
| `64..79` | `4` | **Maj7** (no 5th) | `0, +4, +11` |
| `80..95` | `5` | **Min7** (no 5th) | `0, +3, +10` |
| `96..111` | `6` | **Dom7** (no 5th) | `0, +4, +10` |
| `112..127` | `7` | **Dim** | `0, +3, +6` |

### 2.2 Single-Trigger vs Multi-Trigger Envelope Behavior

In paraphonic modes (`Poly3`, `VcoCycle`, `Chord`, `Multi-3Ch`):
- **Single-Trigger (default):** The envelope triggers when the first note starts from silence. Additional legato notes assigned to free VCOs update pitch and open the newly assigned physical VCO audio gates without restarting the envelope attack.
- **Multi-Trigger:** Every new Note-On on any VCO or `Multi-3Ch` channel re-triggers the envelope across active voices with the incoming velocity.

> [!NOTE]
> In `Multi-3Ch`, `CC 123..127` (`All Notes Off` / Channel Mode messages) sent to `Ch N`, `Ch N+1`, or `Ch N+2` release all VCOs and flush the arpeggiator. Synthesis CCs (`CC 14..31`, `CC 70..87`, etc.) are always received on Base `Ch N`.

---

## 3. Built-in Clock-Synced Arpeggiator (`CC 80..87`, `CC 119`)

The arpeggiator queues up to `16` notes and runs locked to `24 PPQN` (internal clock, `SYNC IN`, or MIDI Clock). Panel touch operation (`ArP1`, Latch-on-Play, and `Arp-Rec-16`) is **verified live on hardware**; the Live Mk2 Menu Latch toggle (Pad 5 `Ltc1`/`Ltc0`), MIDI CCs, and External MIDI IN/OUT are verified in emulation/host tests and await live hardware confirmation.

| CC # | Parameter | Values | Behavior |
| :---: | :--- | :--- | :--- |
| **`80`** | **Arp Enable** | `0..63`: Off · `64..127`: On | Disabling immediately stops the active step and clears the queue. |
| **`81`** | **Arp Mode** | `0..25`: `Up` · `26..51`: `Down` · `52..76`: `Up-Down` · `77..101`: `Order` · `102..127`: `Random` | `Up/Down/Up-Down` sort by ascending pitch; `Order` follows the order you played them; `Random` picks pseudo-random steps. |
| **`82`** | **Octaves** | `0..31`: `1` · `32..63`: `2` · `64..95`: `3` · `96..127`: `4` | Transposes successive cycles by `+12 * oct` semitones (clamped to MIDI `0..127`). |
| **`83`** | **Division** | `0..21`: `1/4` (`24` ticks) · `22..42`: `1/8` (`12`) · `43..63`: `1/8T` (`8`) · `64..84`: `1/16` (`6`) · `85..106`: `1/16T` (`4`) · `107..127`: `1/32` (`3`) | Step length in `24 PPQN` clock ticks. |
| **`84`** | **Latch / Hold** | `0..63`: Off · `64..127`: On | Holds notes only while `PLAY` is running (**Latch-on-Play**) and auto-flushes when `PLAY` stops; playing a new note after releasing all keys replaces the latched chord. Also toggleable on the panel via **Pad 5 (`Ltc1`/`Ltc0`) inside the Live Mk2 Menu (`Double-Tap FUNC`)** or Global Step `10`. |
| **`85`** | **Gate Length** | `0..127` -> `5%..100%` | Gate duration percentage per step. |
| **`86`** | **Arp Swing** | `0..127` -> `50%..75%` | Shares Swing with `CC 23`; shifts odd steps while keeping two-step timing steady. |
| **`87`** | **MIDI TX Echo** | `0..63`: Local · `64..127`: MIDI OUT Echo | Emits arpeggiated `Note-On` / `Note-Off` messages on MIDI OUT when enabled *(Untested live)*. |
| **`119`** | **Flush / Panic** | `127`: Flush | Clears arp queues, releases Latch, and triggers `All Notes Off`. |

### 3.1 Live Touch Arp Workflow: Latch-on-Play, Mk2 Menu Pad 5 & `Arp-Rec-16`

- **16-Key Touch Strip *(Verified Live)*:** When the arpeggiator is enabled (`ArP1`, Mk2 Menu Pad 1, or `CC 80 >= 64`), pressing touch keys `1..16` in normal Play mode feeds notes directly into the arpeggiator queue.
- **Latch-on-Play (`PLAY` Required) *(Verified Live)*:** Arp Latch (`Ltc1` or `CC 84 >= 64`) **only holds notes while `PLAY` is running**. While stopped, releasing keys behaves momentarily; stopping `PLAY` while notes are latched automatically flushes the arp buffer and silences active notes.
- **Panel Latch Toggle (Live Mk2 Menu Pro Pad 5) *(Emulator-Verified · Ready for Live Test)*:** Double-tap **`FUNC`** (`Mh2 `), short-tap **Pad `5`** to flip between **`Ltc1`** (Latch On) and **`Ltc0`** (Latch Off) in your staged draft, and press **`PLAY`** (`LIVE`, Bar-End) to stay in RAM, **`REC`** (`S M1..S M8`, Bar-End) to save per memory slot, or **`STEP MODE`** (`LIon`) for `1.5 s` debounced Live Apply. (You can also set boot Latch via Global Step `10` or `CC 84`.)
- **`Arp-Rec-16` (Arpeggiator -> Internal 16-Step Sequencer) *(Verified Live)*:** Arm **`REC`** (while stopped or playing) and play a chord on the 16-key touch keyboard:
  1. If `PLAY` is stopped, `REWORKD` automatically starts **`PLAY`** from Step 1.
  2. The sequencer records **16 exact Arp steps** into the active pattern.
  3. At **Step 16**, `REWORKD` automatically disarms **`REC`** and flushes the Arp so your freshly recorded 16-step sequence loops cleanly without overlapping notes. *(Manually disarming `REC` or stopping `PLAY` earlier cleanly cancels `Arp-Rec-16`.)*

```mermaid
flowchart LR
    ARM["Arm REC (Stopped or Playing)"] -->|"Play Chord on Touch Keyboard"| START["Auto-Start PLAY from Step 1 (if Stopped)"]
    START -->|"24 PPQN Clock Steps 1..16"| REC16["Record 16 Exact Arp Steps into Active Pattern"]
    REC16 -->|"Step 16 Reached"| DISARM["Auto-Disarm REC + Flush Arp"]
    DISARM --> LOOP["16-Step Pattern Loops Cleanly"]
```

### 3.2 Touch Strip Anti-Stuck & `STEP REC` Hardening *(Verified Live)*

- **`FUNC + pad` Anti-Stuck Guard:** Pressing **`FUNC`**, **`MEMORY`**, or **`STEP MODE`** while holding a touch pad—or lifting `FUNC` slightly before releasing a function pad such as **`FUNC + 11` (`SUSTAIN`)**—cleanly releases held touch notes and blocks phantom note triggers until you release and press again.
- **Live `OCTAVE` Shift Anti-Stuck Guard:** Changing the touch keyboard octave (`OCTAVE -/+`) while holding keys cleanly releases the previous-octave notes before triggering notes at the new octave (in both Arpeggiator and `Poly3`).
- **Native `STEP REC` (`FUNC + REC`) Passthrough:** When `STEP REC` is active, `REWORKD` bypasses all Arp and `Poly3` touch interception so native stock step recording works 100% untouched.

### 3.3 External MIDI IN + Start/Stop *(Emulator-Verified · Untested Live)*
- **MIDI IN + Start/Stop (`UNTESTED LIVE`):** External MIDI Note-On/Off on Base `Ch N` merges into the same `16`-note arpeggiator buffer. `MIDI Start` resets the arpeggiator to Step 1 and fires immediately; `MIDI Stop` releases the active gate cleanly. External MIDI DIN IN/OUT has **not yet been tested on physical hardware**.

---

## 4. Extended Synthesis: Dual ADSR, Cutoff, Velocity Accent, LFO 2.0 & Per-VCO

> [!NOTE]
> The MIDI CC parameters in Section 4 are verified in C11 host simulation and ARM Cortex-M3 emulation only and remain **UNTESTED LIVE** on physical hardware MIDI DIN. (Dual ADSR `dEn1`, Dynamic Velocity `VLo1`, and Analog Drift `drF1` can also be switched on via `FUNC + Power`.)

### 4.1 Dual ADSR (`CC 70`, `CC 46`, `CC 72..79`)

Set **`CC 70 = 64..127`** (or Global Step 13 **`dEn1`**) to split the VCF and VCA envelopes:
- **VCF Envelope:** `CC 46` (Attack, default `0`), `CC 76` (Decay, `48`), `CC 77` (Sustain, `64`), `CC 78` (Release, `32`).
- **VCA Envelope:** `CC 73` (Attack, `0`), `CC 75` (Decay, `48`), `CC 79` (Sustain, `127`), `CC 72` (Release, `32`).

### 4.2 Filter Cutoff (`CC 74`), Resonance Trim (`CC 71`) & Velocity Accent (`CC 24..26`)
- **`CC 74` (Cutoff):** Boots in *pot-follow bypass*, letting the physical `CUTOFF` knob control the filter normally. Once any `CC 74` (`0..127`) is received, MIDI cutoff offsets the filter relative to center (`64`).
- **`CC 71` (Resonance / Accent Trim):** Scales accent resonance weight (`0..127`, default `64`).
- **Velocity -> VCF Accent (`CC 24..26`):** Requires Global Step 14 **`VLo1`**.
  - `CC 24`: Accent threshold (`0..126` in 15 steps; `127` disables accent; default `100`).
  - `CC 25`: Velocity -> Cutoff depth (`0` = off, `1..127` = levels `1..3`).
  - `CC 26`: Velocity -> VCA Amp depth (`0` = off, `1..127` = levels `1..3`).

### 4.3 LFO 2.0 (`CC 27..30`, `CC 1` / Channel Aftertouch)
- **`CC 27` Waveform:** `0..25` Triangle · `26..51` Saw Down · `52..76` Saw Up · `77..101` Square · `102..127` Sample & Hold.
- **`CC 28` Clock Sync:** `0..20` Free-run · `21..42` `1/4` · `43..63` `1/8` · `64..84` `1/8T` · `85..106` `1/16` · `107..127` `1/32`.
- **`CC 29` Cutoff Depth (`0..127`)** and **`CC 30` VCA Amp Depth (`0..127`)**.
- **`CC 1` Mod Wheel (or Channel Aftertouch):** When `> 0`, scales `CC 29` Cutoff Depth proportionally.

### 4.4 Per-VCO Controls & Analog Drift
- **Waveform Override (`CC 17` VCO1, `CC 18` VCO2, `CC 19` VCO3):** `0..63` Saw · `64..127` Square.
- **VCO Mute (`CC 20` VCO1, `CC 21` VCO2, `CC 22` VCO3):** `0..63` Unmuted · `64..127` Muted (silences VCO EG immediately).
- **Octave Shift (`CC 102` VCO1, `CC 103` VCO2, `CC 104` VCO3):** `0..42` `-1 Oct` · `43..84` `0 Oct` · `85..127` `+1 Oct`.
- **Analog Drift (`CC 16`):** `0` = off; `1..127` applies subtle per-VCO micro-detuning up to **`±15 cents`** on every note trigger (also toggleable at boot via Global Step 15 **`drF1`**).

### 4.5 Sequencer Step Velocity, Active Step & Program Change
- **Step Velocity (`CC 31`, `CC 105`, `CC 106`):** `CC 31` (`1..127`) sets default step velocity; send `CC 105` (`0..15`) to pick a step and `CC 106` (`1..127`) to write its velocity.
- **Remote Active Step (`CC 107..109`):** `CC 107` (Steps `1..7`), `CC 108` (Steps `8..14`), `CC 109` (Steps `15..16`).
- **Deferred Flash Save (`CC 118`):** Send `CC 118 = 127` to safely save settings in the main loop.
- **Program Change (`0..15`):** `0..7` loads User Pattern `1..8`; `8..15` loads Factory Preset `1..8`; `16..127` is ignored safely.

---

### Bonus MIDI Recipe: `Multi-3Ch` Three-Track Analog Bassline *(Untested Live on External MIDI DIN)*
1. Set your Volca Bass base MIDI channel to `1` (`MEMORY + Power` -> `Ch01`).
2. Send **`CC 14 = 127`** (`Multi-3Ch`) on `Ch 1`.
3. Optionally sculpt each oscillator separately via MIDI on `Ch 1`:
   - `CC 17 = 0` (`VCO1` Saw), `CC 102 = 0` (`VCO1 -1 Oct` sub-bass)
   - `CC 18 = 127` (`VCO2` Square), `CC 103 = 64` (`VCO2 0 Oct` mid riff)
   - `CC 19 = 0` (`VCO3` Saw), `CC 104 = 127` (`VCO3 +1 Oct` acid top line)
4. Route 3 DAW or hardware sequencer tracks to **MIDI Ch 1**, **Ch 2**, and **Ch 3**—each drives its own analog oscillator through the shared filter.
