# `REWORKD v2.0` ("Volca Bass mk2") User Guide

> [!CAUTION]
> **`REWORKD v2.0` is a Beta / WIP release (`First Live Hardware Tested`).** FSK flashing, boot, Global Menu `Steps 1..16`, touch play, Touch BugHunt anti-stuck & `STEP REC` passthrough hardening, the Arpeggiator (`Latch-on-Play`, `HOLD REC + TAP PLAY`, `Arp-Rec-16`), and `Poly3` have been verified on a physical unit, while **external MIDI DIN IN / OUT has still NOT been tested on physical hardware (`UNTESTED LIVE`)**. Read [`DISCLAIMER.md`](./DISCLAIMER.md) before flashing.

`REWORKD v2.0` ("**Volca Bass mk2**") is maintained as a **single rolling version** receiving continuous bugfixes on `v2.0` (`2.00` header). Every new feature starts disabled (`0`) in the extended Global Menu until enabled via `FUNC + Power` or MIDI CC, keeping stock front-panel behavior intact by default.

---

## 1. Power-On Combinations & Global Menu (`FUNC + Power`, Steps `1..16`)

### 1.1 Power-On Key Combos

| Power-On Combo | Function | 7-Segment Display |
| :--- | :--- | :--- |
| **`POWER + REC`** (`REC` + Power) | Firmware version check | Alternates MCU version (**`2.00`** on `REWORKD v2.0`) and intact stock `PSoC 1` touch MCU (**`P0.08`**) |
| **`FUNC` + Power** | Extended Global Menu (`Steps 1..16`) | `"GLob"` + parameter code; press **`REC`** to save to Flash, **`PLAY`** to discard |
| **`MEMORY` + Power** | Set base MIDI channel (`1..16`) | `"Ch01"` .. `"Ch16"` |
| **`FUNC + MEMORY` + Power** | Factory Reset | Restores factory patterns and settings |
| **`FUNC + PLAY` + Power** | FSK Audio Updater mode | `"UPdt"` (listens for firmware `.wav` on `SYNC IN`) |

### 1.2 Global Menu Steps `1..8` (Stock Preserved — `GLOB.flags` bits `0..7`)

| Step | Bit | `0` / `1` Display | Parameter | Factory Default |
| :---: | :---: | :--- | :--- | :--- |
| **1** | `b0` (`0x0001`) | `APoF` / `APon` | Auto Power Off (`Off` / `On`) | `1` (`APon`) |
| **2** | `b1` (`0x0002`) | `btAL` / `btnH` | Battery Type (`Alkaline` / `NiMH`) | `0` (`btAL`) |
| **3** | `b2` (`0x0004`) | `SoHI` / `SoLo` | `SYNC OUT` Polarity (`Rise` / `Fall`) | `0` (`SoHI`) |
| **4** | `b3` (`0x0008`) | `SIHI` / `SILo` | `SYNC IN` Polarity (`Rise` / `Fall`) | `0` (`SIHI`) |
| **5** | `b4` (`0x0010`) | `TPnr` / `TPFL` | Tempo Range (`Normal` / `Full`) | `0` (`TPnr`) |
| **6** | `b5` (`0x0020`) | `CLIn` / `CLAt` | Clock Source (`Internal` / `Auto`) | `1` (`CLAt`) |
| **7** | `b6` (`0x0040`) | `StoF` / `Ston` | MIDI RX Short Messages (`Off` / `On`) | `1` (`Ston`) |
| **8** | `b7` (`0x0080`) | `StP2` / `StP1` | Sync Unit (`2-step` / `1-step`, `v1.02`) | `0` (`StP2`) |

### 1.3 Global Menu Steps `9..16` (`REWORKD` — `GLOB.flags` bits `8..15`)

Touch any of Steps **`9..16`** in `FUNC + Power` to toggle its LED and view its exact 7-segment code:

| Step | Bit / Mask | `0` (Off) | `1` (On) | Startup Behavior |
| :---: | :---: | :---: | :---: | :--- |
| **9** | `b8` (`0x0100`) | `ArPo` | `ArP1` | Arpeggiator enabled at boot (`0`=Off, `1`=On) |
| **10** | `b9` (`0x0200`) | `Ltc0` | `Ltc1` | Arpeggiator Latch at boot (`0`=Momentary, `1`=Latch) |
| **11** | `b10` (`0x0400`) | `AtX0` | `AtX1` | Arp MIDI TX Echo (`0`=Internal synth only, `1`=Send arpeggiated notes to MIDI OUT) |
| **12** | `b11` (`0x0800`) | `PLy0` | `PLy1` | Boot Voice Mode (`0`=Stock Unison, `1`=Poly3 Paraphonic) |
| **13** | `b12` (`0x1000`) | `dEn0` | `dEn1` | Envelope Topology (`0`=Shared Stock EG, `1`=Split Dual ADSR VCF/VCA) |
| **14** | `b13` (`0x2000`) | `VLo0` | `VLo1` | Dynamic Velocity Response (`0`=Fixed/Off, `1`=Dynamic Velocity + VCF Accent) |
| **15** | `b14` (`0x4000`) | `drF0` | `drF1` | Analog VCO Drift via LFSR (`0`=Off, `1`=Subtle drift enabled at depth `32`) |
| **16** | `b15` (`0x8000`) | `CCt0` | `CCt1` | MIDI TX Knob/CC Echo (`0`=Off, `1`=Echo panel parameter changes to MIDI OUT) |

> [!TIP]
> Press **`REC`** before powering off to save changes from Steps `1..16` into User Flash. Press **`PLAY`** to exit without saving.

---

## 2. The 7 Voice Modes (`CC 14`) & Chord Types (`CC 15`)

The Volca Bass has three real analog VCOs (`VCO1`, `VCO2`, `VCO3`) summed into a shared analog VCF and VCA. Select how incoming notes map to the three VCOs with **`CC 14`** (or enable Global Step 12 `PLy1` for `Poly3` at boot):

| Mode | ID | `CC 14` Range | VCO1 / VCO2 / VCO3 Assignment | MIDI Channel(s) |
| :--- | :---: | :---: | :--- | :--- |
| **`Unison`** | `0` | `0..21` | Stock behavior: all 3 VCOs play the same note with 16-note LIFO last-note priority. | Base `Ch N` |
| **`Poly3`** | `1` | `22..42` | 3-voice paraphonic round-robin allocation. On a 4th simultaneous note, Smart Voice Stealing preserves the lowest held root note. | Base `Ch N` |
| **`Octave`** | `2` | `43..63` | `VCO1 = root`, `VCO2 = root + 12` (`+1` oct), `VCO3 = root - 12` (`-1` oct, clamped `0..127`). | Base `Ch N` |
| **`Fifth`** | `3` | `64..85` | `VCO1 = root`, `VCO2 = root + 7` (perfect fifth), `VCO3 = root + 12` (`+1` oct). | Base `Ch N` |
| **`Chord`** | `4` | `86..106` | Plays a 3-note chord selected by **`CC 15`** across `VCO1..VCO3`. | Base `Ch N` |
| **`VcoCycle`** | `5` | `107..117` | Rotates each Note-On sequentially across `VCO1 -> VCO2 -> VCO3` for per-oscillator timbral variation. | Base `Ch N` |
| **`Multi-3Ch`** | `6` | `118..127` | **3-channel multitimbral:** `Ch N -> VCO1`, `Ch N+1 -> VCO2`, `Ch N+2 -> VCO3` (modulo-16 wrap: if `N = 15`, uses `15, 16, 1`). | `Ch N`, `N+1`, `N+2` |

> [!TIP]
> **Playing `Poly3` Chords on the 16-Key Touch Strip:** Set Global Step 9 to **`ArPo`** (Arp Off) and Step 12 to **`PLy1`** (`Poly3`). For full sustained 3-note chords without short EG decay cutting off added voices, toggle **`FUNC + SUSTAIN ON`** or disable **`AMP EG`** (`FUNC + AMP EG`) on the front panel.

### 2.1 Chord Types (`CC 15` in `Chord` Mode)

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

### 2.2 Single-Trigger vs Multi-Trigger EG

In paraphonic modes (`Poly3`, `VcoCycle`, `Chord`, `Multi-3Ch`):
- **Single-Trigger (default):** The EG fires when transitioning from 0 active voices to 1 (`prev_active == 0`). Legato notes added on free VCOs update pitch and unmute the newly assigned physical VCO audio gates without re-triggering the envelope attack.
- **Multi-Trigger:** When multi-trigger is active (`voice_cursor` bit 5), every Note-On on any VCO or `Multi-3Ch` channel re-triggers the EG on the active VCO mask with incoming velocity.

> [!NOTE]
> In `Multi-3Ch`, `CC 123..127` (`All Notes Off` / Channel Mode messages) sent to any of `Ch N`, `Ch N+1`, or `Ch N+2` release all VCOs and flush the arpeggiator. Synthesis CCs (`CC 14..31`, `CC 70..87`, etc.) are always received on Base `Ch N`.

---

## 3. Built-in Clock-Synced Arpeggiator (`CC 80..87`, `CC 119`)

The arpeggiator queues up to `16` notes and runs locked to `24 PPQN` (internal clock, `SYNC IN`, or `MIDI Clock 0xF8`).

| CC # | Parameter | Values | Behavior |
| :---: | :--- | :--- | :--- |
| **`80`** | **Arp Enable** | `0..63`: Off · `64..127`: On | Disabling immediately sends Note-Off for the active step and clears the queue. |
| **`81`** | **Arp Mode** | `0..25`: `Up` · `26..51`: `Down` · `52..76`: `Up-Down` · `77..101`: `Order` · `102..127`: `Random` | `Up/Down/Up-Down` use ascending pitch order; `Order` follows arrival order; `Random` uses the 16-bit LFSR (`0xB400`). |
| **`82`** | **Octaves** | `0..31`: `1` · `32..63`: `2` · `64..95`: `3` · `96..127`: `4` | Transposes successive cycles by `+12 * oct` semitones (clamped `0..127`). |
| **`83`** | **Division** | `0..21`: `1/4` (`24` ticks) · `22..42`: `1/8` (`12`) · `43..63`: `1/8T` (`8`) · `64..84`: `1/16` (`6`) · `85..106`: `1/16T` (`4`) · `107..127`: `1/32` (`3`) | Step length in `24 PPQN` clock ticks. |
| **`84`** | **Latch / Hold** | `0..63`: Off · `64..127`: On | Holds notes only while `PLAY` is running (**Latch-on-Play**) and auto-flushes when `PLAY` stops; playing a new note when all keys were released (`held == 0`) replaces the latched chord. Also toggleable live via **`HOLD REC + TAP PLAY`**. |
| **`85`** | **Gate Length** | `0..127` -> `5%..100%` | Gate duration percentage per step (`5 + (val * 95) / 127`). |
| **`86`** | **Arp Swing** | `0..127` -> `50%..75%` | Shares `seq_swing` with `CC 23`; shifts odd steps while keeping two-step duration constant. |
| **`87`** | **MIDI TX Echo** | `0..63`: Local · `64..127`: MIDI OUT Echo | Emits arpeggiated `Note-On` (`0x90 | ch`) and `Note-Off` (`0x80 | ch`) on MIDI TX when enabled. |
| **`119`** | **Flush / Panic** | `127`: Flush | Clears arp queues, releases Latch, and triggers `All Notes Off`. |

### 3.1 Live Touch Arp Workflow: Latch-on-Play, Panel Toggle & `Arp-Rec-16` *(Verified Live)*

- **16-Key Touch Strip (Verified Live):** When the arpeggiator is enabled (`CC 80 >= 64` or Step 9 `ArP1`), pressing touch keys `1..16` in normal Play mode (`ui_mode == 0x00`) feeds notes (`21 + oct * 12 + key`, velocity `127`) directly into the arpeggiator queue.
- **Latch-on-Play (`PLAY` Required):** Arp Latch (`Ltc1` or `CC 84 >= 64`) **only holds notes while `PLAY` is running**. If `PLAY` is stopped, releasing keys behaves momentarily; stopping `PLAY` while notes are latched automatically flushes the arp buffer and silences active notes.
- **Live Panel Latch Toggle (`HOLD REC + TAP PLAY`):** In normal Play mode (`ui_mode == 0x00`, without holding `FUNC`), hold **`REC`** and tap **`PLAY`** to toggle Arp Latch on the fly. The 7-segment display shows **`Ltc1`** (Latch On) or **`Ltc0`** (Latch Off) without toggling `PLAY` transport, leaving `REC` armed, or rebooting into the Global Menu.
- **`Arp-Rec-16` (Arpeggiator -> Internal 16-Step Sequencer):** Arm **`REC`** (while stopped or playing) and play a chord on the 16-key touch keyboard:
  1. If `PLAY` is stopped, `REWORKD` automatically starts **`PLAY`** from Step 1.
  2. The sequencer records **16 exact Arp steps** into the active pattern.
  3. At **Step 16**, `REWORKD` automatically disarms **`REC`** and flushes the Arp so the freshly recorded 16-step sequence loops cleanly without overlapping notes. *(Manually disarming `REC` or stopping `PLAY` earlier cleanly cancels `Arp-Rec-16`.)*

```mermaid
flowchart LR
    ARM["Arm REC (Stopped or Playing)"] -->|"Play Chord on Touch Keyboard"| START["Auto-Start PLAY from Step 1 (if Stopped)"]
    START -->|"24 PPQN Clock Steps 1..16"| REC16["Record 16 Exact Arp Steps into Active Pattern"]
    REC16 -->|"Step 16 Reached"| DISARM["Auto-Disarm REC + Flush Arp"]
    DISARM --> LOOP["16-Step Pattern Loops Cleanly"]
```

### 3.2 Touch BugHunt Hardening *(Verified Live)*

- **`FUNC + pad` Race A/B Anti-Stuck Guard:** Pressing **`FUNC`**, **`MEMORY`**, or **`STEP MODE`** while holding a touch pad—or lifting `FUNC` slightly before releasing a function pad such as **`FUNC + 11` (`SUSTAIN`)**—cleanly releases any held touch notes, engages a touch lockout, and suppresses phantom triggers until a fresh pad press occurs after releasing.
- **Live `OCTAVE` Shift Anti-Stuck Guard:** Changing the touch keyboard octave (`OCTAVE -/+`) while holding keys cleanly releases the previous-octave notes first before triggering notes at the new octave (in both Arpeggiator and `Poly3`).
- **Native `STEP REC` (`FUNC + REC`) Passthrough:** When `ui_mode == 0x27` (`STEP REC`), `REWORKD` bypasses all Arp and `Poly3` touch interception so native stock step recording works 100% untouched.

### 3.3 External MIDI IN + Start/Stop *(UNTESTED LIVE on Hardware)*
- **MIDI IN + Start/Stop (UNTESTED LIVE — Emulation & C11 Host Verified Only):** External MIDI Note-On/Off on Base `Ch N` merges into the same `16`-note buffer. `MIDI Start (0xFA)` resets `arp_step_idx = 0` and fires Step 0 immediately; `MIDI Stop (0xFC)` releases the active gate and enters `LATCHED` (if Latch is On & playing) or `IDLE`. External MIDI DIN IN/OUT has **not yet been tested on physical hardware**.

---

## 4. Extended Synthesis: Dual ADSR, Cutoff, Velocity Accent, LFO 2.0 & Per-VCO

> [!NOTE]
> The MIDI-driven synthesis parameters in Section 4 are verified in C11 host simulation and ARM Cortex-M3 emulation only and remain **UNTESTED LIVE** on physical hardware MIDI DIN.

### 4.1 Dual ADSR (`CC 70`, `CC 46`, `CC 72..79`)

Set **`CC 70 = 64..127`** (or Global Step 13 `dEn1`) to split VCF and VCA envelopes:
- **VCF Envelope:** `CC 46` (Attack, default `0`), `CC 76` (Decay, `48`), `CC 77` (Sustain, `64`), `CC 78` (Release, `32`).
- **VCA Envelope:** `CC 73` (Attack, `0`), `CC 75` (Decay, `48`), `CC 79` (Sustain, `127`), `CC 72` (Release, `32`).

### 4.2 Filter Cutoff (`CC 74`), Resonance Trim (`CC 71`) & Velocity Accent (`CC 24..26`)
- **`CC 74` (Cutoff):** Boots at `0x80` (*pot-follow bypass*), letting the physical `CUTOFF` knob control the filter normally. Once any `CC 74` (`0..127`) is received, MIDI cutoff offsets the `TMRB8` PWM register centered at `64` (`(val - 64) << 16`, clamped `[0x00010000 .. 0x00F8FFFF]`).
- **`CC 71` (Resonance / Accent Trim):** Scales accent resonance weight (`0..127`, default `64`).
- **Velocity -> VCF Accent (`CC 24..26`):** Requires Global Step 14 `VLo1` (`0x2000`).
  - `CC 24`: Accent threshold (`0..126` quantized in 15 steps; `127` disables accent; default `100`).
  - `CC 25`: Velocity -> Cutoff depth (`0` = off, `1..127` = levels `1..3`).
  - `CC 26`: Velocity -> VCA Amp depth (`0` = off, `1..127` = levels `1..3`).

### 4.3 LFO 2.0 (`CC 27..30`, `CC 1` / Aftertouch `0xD0`)
- **`CC 27` Waveform:** `0..25` Triangle · `26..51` Saw Down · `52..76` Saw Up · `77..101` Square · `102..127` Sample & Hold (LFSR).
- **`CC 28` Clock Sync:** `0..20` Free-run · `21..42` `1/4` · `43..63` `1/8` · `64..84` `1/8T` · `85..106` `1/16` · `107..127` `1/32`.
- **`CC 29` Cutoff Depth (`0..127`)** and **`CC 30` VCA Amp Depth (`0..127`)**.
- **`CC 1` Mod Wheel (or Channel Aftertouch `0xD0`):** When `> 0`, scales `CC 29` multiplicatively (`(lfo_cutoff_depth * mod_wheel) >> 7`).

### 4.4 Per-VCO Controls & Analog Drift
- **Waveform Override (`CC 17` VCO1, `CC 18` VCO2, `CC 19` VCO3):** `0..63` Saw · `64..127` Square.
- **VCO Mute (`CC 20` VCO1, `CC 21` VCO2, `CC 22` VCO3):** `0..63` Unmuted · `64..127` Muted (silences VCO EG immediately).
- **Octave Shift (`CC 102` VCO1, `CC 103` VCO2, `CC 104` VCO3):** `0..42` `-1 Oct` · `43..84` `0 Oct` · `85..127` `+1 Oct`.
- **Analog Drift (`CC 16`):** `0` = off; `1..127` applies per-VCO random micro-detuning up to **`±15 cents`** on every note trigger using the 16-bit Galois LFSR.

### 4.5 Sequencer Step Velocity, Active Step & Program Change
- **Step Velocity (`CC 31`, `CC 105`, `CC 106`):** `CC 31` (`1..127`) sets default step velocity; send `CC 105` (`0..15`) to select a step and `CC 106` (`1..127`) to write its velocity.
- **Remote Active Step (`CC 107..109`):** `CC 107` (bits `0..6` -> Steps `1..7`), `CC 108` (bits `0..6` -> Steps `8..14`), `CC 109` (bits `0..1` -> Steps `15..16`).
- **Deferred Flash Save (`CC 118`):** Send `CC 118 = 127` to queue a safe main-loop Flash save (never executed inside an ISR).
- **Program Change (`0xC0`):** `0..7` loads RAM User Pattern `1..8`; `8..15` loads Factory Preset `1..8`; `16..127` is a safe no-op.

---

## 5. Practical Recipes

### Recipe 1: Clock-Synced Latching Arpeggiator & Live Panel Toggle *(Verified Live)*
1. In `FUNC + Power`, enable Step `9` (**`ArP1`**), then press **`REC`** to save.
2. Press **`PLAY`** (or sync via `SYNC IN`). Hold **`REC`** and tap **`PLAY`** on the front panel to toggle Latch on the fly (**`Ltc1`** / **`Ltc0`**)—no reboot or Global Menu needed.
3. Tap a chord on the 16-key touch panel; lift your fingers and the latched pattern locks to clock. Press **`PLAY`** to stop and Latch auto-flushes cleanly.

### Recipe 2: `Arp-Rec-16` — Print an Arpeggio Straight into the 16-Step Sequencer *(Verified Live)*
1. Enable Step `9` (**`ArP1`**) in `FUNC + Power` (and disable Latch `Ltc0` or keep `Ltc1` as preferred).
2. On the main panel (stopped or playing), press **`REC`** to arm recording.
3. Hold a chord on the 16-key touch keyboard—`REWORKD` automatically starts **`PLAY`** from Step 1 (if stopped), writes **16 exact Arp steps** into the pattern, and at **Step 16** automatically disarms **`REC`** and flushes the Arp so your 16-step riff loops cleanly.

### Recipe 3: `Poly3` Paraphonic Chords on the Touch Strip *(Verified Live)*
1. Enable Step `12` (**`PLy1`**) and ensure Step `9` is **`ArPo`** (Arp Off) in `FUNC + Power`, then press **`REC`**.
2. Toggle **`FUNC + SUSTAIN ON`** (or disable **`AMP EG`**) on the front panel so all 3 voices ring out cleanly.
3. Hold up to 3 notes on the 16-key touch keyboard; optionally enable Step `13` (`dEn1`) and Step `15` (`drF1`) for Split Dual ADSR and Analog Drift.

### Recipe 4: `Multi-3Ch` Three-Track Analog Bassline *(UNTESTED LIVE on Hardware MIDI)*
1. Set your Volca Bass base MIDI channel to `1` (`MEMORY + Power` -> `Ch01`).
2. Send **`CC 14 = 127`** (`Multi-3Ch`) on `Ch 1`.
3. Optionally differentiate the three oscillators via MIDI on `Ch 1`:
   - `CC 17 = 0` (`VCO1` Saw), `CC 102 = 0` (`VCO1 -1 Oct` sub-bass)
   - `CC 18 = 127` (`VCO2` Square), `CC 103 = 64` (`VCO2 0 Oct` mid riff)
   - `CC 19 = 0` (`VCO3` Saw), `CC 104 = 127` (`VCO3 +1 Oct` acid top line)
4. Route 3 DAW/hardware sequencer tracks to **MIDI Ch 1**, **Ch 2**, and **Ch 3**—each plays its assigned VCO independently through the shared analog filter.
