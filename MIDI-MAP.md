# `REWORKD v2.0` ("Volca Bass mk2") — MIDI Implementation & Global Settings

> [!WARNING]
> **External MIDI DIN IN/OUT Status (`UNTESTED LIVE`):**
> All MIDI CC, Program Change, Aftertouch, `Multi-3Ch`, and Clock features below are **emulator-verified** and remain **UNTESTED LIVE on physical MIDI DIN hardware**. Read [`DISCLAIMER.md`](./DISCLAIMER.md) before flashing.

All MIDI data values are safely clamped to standard 7-bit range (`0–127`). Synthesis CCs respond on your Volca Bass **Base Channel (`Ch N`)** (set via `MEMORY + Power`). When **`Multi-3Ch`** mode (`CC 14 = 118–127`) is active, Note On/Off and Channel Mode panic messages (`CC 120–127`) also respond on **`Ch N+1`** and **`Ch N+2`** (wrapping around after `Ch 16`).

---

## 1. MIDI Implementation Chart (Stock + `REWORKD v2.0`)

| Function | | Transmitted | Recognized | Remarks |
| :--- | :--- | :---: | :---: | :--- |
| **Basic Channel** | Default | `1` | `1–16` | Memorized (`1–16`) via `MEMORY + Power` (`Ch01`–`Ch16`). |
| | Changed | `X` | `1–16` | `Multi-3Ch` listens on `Ch N`, `Ch N+1`, `Ch N+2`. |
| **Mode** | Default | `X` | `Mode 3` | Boot default: Stock Unison (`Poly3` & `Multi-3Ch` selectable). |
| | Messages | `X` | `X` | See Aux Messages (`CC 120–127`). |
| | Altered | `**************` | `X` | |
| **Note Number** | | `0–127` (`*1`) | `0–127` | RX requires Global Step 7 (`Ston`). TX on sequencer steps & Arp Echo (`AtX1` / `CC 87`). |
| | True Voice | `**************` | `0–127` | Sounding range follows VCO pitch/octave settings. |
| **Velocity** | Note On | `O` `1–127` (`*1`) | `O` `1–127` (`VLo1`) / `X` (Stock) | Dynamic velocity & VCF accent active when Global Step 14 (`VLo1`) is On; `0` = Note Off. |
| | Note Off | `O` `0` (`*1`) | `X` | Arp Echo sends Note Off (`0`) when MIDI OUT mod is present (`*1`). |
| **Aftertouch** | Key's (Poly) | `X` | `X` | Not supported. |
| | Channel's | `X` | `O` (`REWORKD`) | Scales `LFO 2.0 -> Cutoff` depth (`CC 29`), mirroring Mod Wheel (`CC 1`). |
| **Pitch Bend** | | `X` | `O` | 14-bit stock Volca Bass pitch bend on Base Channel. |
| **Control Change** | Stock CCs | `X` | `O` (`5, 11, 40–49`) | Requires Global Step 7 (`Ston`) On. |
| | REWORKD CCs | `X` (`*2`) | `O` (`1, 7, 14–31, 70–87, 102–109, 118–119`) | All 48 extended parameters on Base Channel `N`. |
| **Program Change** | | `X` | `O` (`0–15`) | `0–7`: User Memory `M1–M8`; `8–15`: Factory Presets `1–8`; `16–127`: ignored. |
| | True # | `**************` | `0–15` | |
| **System Exclusive** | | `X` | `X` | Not used for user patch/parameter control. |
| **System Common** | Song Pos | `X` | `X` | |
| | Song Sel | `X` | `X` | |
| | Tune | `X` | `X` | |
| **System Real-Time** | Clock | `O` (`*1`) | `O` (`24 PPQN`) | Recognized when Global Step 6 is `CLAt` (Auto). |
| | Commands | `O` (`*1`) | `O` (`Start`, `Continue`, `Stop`) | Syncs internal sequencer and `REWORKD` Arpeggiator. |
| **Aux Messages** | All Sound Off (`CC 120`) | `X` | `O` | Stock Channel Mode panic. |
| | Reset All Ctrl (`CC 121`) | `X` | `O` | Stock Channel Mode reset. |
| | Local Control (`CC 122`) | `X` | `O` | Stock Channel Mode control. |
| | All Notes Off (`CC 123`) | `X` | `O` | Silences all VCOs & flushes Arp on `Ch N` (and `N+1, N+2` in `Multi-3Ch`). |
| | Omni/Mono/Poly (`124–127`) | `X` | `O` | Acts as All Notes Off & Arp Flush across active channels. |
| | Active Sensing | `O` (`*1`) | `O` | Stock heartbeat / RX timeout safety. |

> **Chart Legend:** `O` = Supported · `X` = Not Supported.
> - **`*1`:** The stock Volca Bass has no factory MIDI OUT jack; MIDI TX messages are sent on the internal serial output for units fitted with a physical MIDI OUT hardware modification.
> - **`*2`:** Global Step 16 (`CCt1`) toggles the MIDI TX Knob/CC Echo preference flag.

---

## 2. Preserved Stock CCs (`CC 5, 11, 40–49, 120–127`)

| CC # | Parameter | Range | Notes |
| :---: | :--- | :---: | :--- |
| **`5`** | **Slide Time** | `0–127` | Stock portamento / slide time between notes. |
| **`11`** | **Expression** | `0–127` | Stock expression volume scaling. |
| **`40`** | **Octave** | `0–127` | Stock octave switch. |
| **`41`** | **LFO Rate** | `0–127` | Stock analog LFO rate. |
| **`42`** | **LFO Int** | `0–127` | Stock analog LFO intensity. |
| **`43`** | **VCO Pitch 1** | `0–127` | Stock VCO1 pitch detune. |
| **`44`** | **VCO Pitch 2** | `0–127` | Stock VCO2 pitch detune. |
| **`45`** | **VCO Pitch 3** | `0–127` | Stock VCO3 pitch detune. |
| **`46`** | **EG Attack** | `0–127` | Stock EG Attack (also serves as **VCF Attack** in Split Dual ADSR mode). |
| **`47`** | **EG Decay / Release** | `0–127` | Stock EG Decay/Release. |
| **`48`** | **Cutoff EG Int** | `0–127` | Stock EG depth to filter cutoff. |
| **`49`** | **Gate Time** | `0–127` | Stock sequencer gate length. |
| **`120–122`** | **All Sound Off / Reset All Ctrl / Local Control** | `0` (`120–121`), `0/127` (`122`) | Stock Channel Mode messages. |
| **`123–127`** | **All Notes Off / Omni Off-On / Mono-Poly On** | `0–127` | Flushes the `REWORKD` Arpeggiator and silences all VCOs on Base `Ch N` and `Multi-3Ch` channels `N+1, N+2`. |

---

## 3. All 48 `REWORKD` Extended CCs

### 3.1 Performance, Voice Mode, Drift & Per-VCO Controls (`CC 1, 7, 14–23, 102–104`)

| CC # | Parameter | Range / Value Mapping | Default / Musician Notes |
| :---: | :--- | :--- | :--- |
| **`1`** | **Mod Wheel** | `0–127` | Default `0`; scales `CC 29` (`LFO 2.0 -> Cutoff`) proportionally when `> 0`. |
| **`7`** | **Master Level** | `0–127` | Default `127`; overall output level scale. |
| **`14`** | **Voice Mode** | `0–21`: `Unison` · `22–42`: `Poly3` · `43–63`: `Octave` · `64–85`: `Fifth` · `86–106`: `Chord` · `107–117`: `VcoCycle` · `118–127`: `Multi-3Ch` | Default `Unison` (or `Poly3` if Global Step 12 `PLy1` is On). |
| **`15`** | **Chord Type** | `0–15`: Maj · `16–31`: Min · `32–47`: Sus2 · `48–63`: Sus4 · `64–79`: Maj7 · `80–95`: Min7 · `96–111`: Dom7 · `112–127`: Dim | Default `0` (Maj); used when Voice Mode is `Chord`. |
| **`16`** | **Analog VCO Drift** | `0`: Off · `1–127`: Drift depth (up to `±15 cents`) | Default `0` (or `32` if Global Step 15 `drF1` is On); subtle organic analog detuning per trigger. |
| **`17`** | **VCO1 Waveform** | `0–63`: Saw · `64–127`: Square | Overrides VCO1 analog waveform. |
| **`18`** | **VCO2 Waveform** | `0–63`: Saw · `64–127`: Square | Overrides VCO2 analog waveform. |
| **`19`** | **VCO3 Waveform** | `0–63`: Saw · `64–127`: Square | Overrides VCO3 analog waveform. |
| **`20`** | **VCO1 Mute** | `0–63`: Unmuted · `64–127`: Muted | Muting immediately silences VCO1 and turns off its gate. |
| **`21`** | **VCO2 Mute** | `0–63`: Unmuted · `64–127`: Muted | Muting immediately silences VCO2 and turns off its gate. |
| **`22`** | **VCO3 Mute** | `0–63`: Unmuted · `64–127`: Muted | Muting immediately silences VCO3 and turns off its gate. |
| **`23`** | **Sequencer Swing** | `0–127` -> `50%–75%` | Default `0` (`50%` straight); linked with `CC 86` Arp Swing. |
| **`102`** | **VCO1 Octave Shift** | `0–42`: `-1 Oct` · `43–84`: `0 Oct` · `85–127`: `+1 Oct` | Default `0 Oct`. |
| **`103`** | **VCO2 Octave Shift** | `0–42`: `-1 Oct` · `43–84`: `0 Oct` · `85–127`: `+1 Oct` | Default `0 Oct`. |
| **`104`** | **VCO3 Octave Shift** | `0–42`: `-1 Oct` · `43–84`: `0 Oct` · `85–127`: `+1 Oct` | Default `0 Oct`. |

### 3.2 Velocity Accent & LFO 2.0 (`CC 24–30`)

| CC # | Parameter | Range / Value Mapping | Default / Musician Notes |
| :---: | :--- | :--- | :--- |
| **`24`** | **Velocity Accent Threshold** | `0–126`: 15 threshold levels · `127`: Accent Off | Default `100`; active when Global Step 14 (`VLo1`) is On. |
| **`25`** | **Velocity -> Cutoff Depth** | `0`: Off · `1–42`: Low (`1`) · `43–85`: Med (`2`) · `86–127`: High (`3`) | Default `1` (Low). |
| **`26`** | **Velocity -> Amp Depth** | `0`: Off · `1–42`: Low (`1`) · `43–85`: Med (`2`) · `86–127`: High (`3`) | Default `1` (Low). |
| **`27`** | **LFO 2.0 Waveform** | `0–25`: Triangle · `26–51`: Saw Down · `52–76`: Saw Up · `77–101`: Square · `102–127`: Sample & Hold | Default `0` (Triangle). |
| **`28`** | **LFO 2.0 Clock Sync** | `0–20`: Free-run · `21–42`: `1/4` · `43–63`: `1/8` · `64–84`: `1/8T` · `85–106`: `1/16` · `107–127`: `1/32` | Default `0` (Free-run). |
| **`29`** | **LFO 2.0 -> Cutoff Depth** | `0–127` | Default `0`; bipolar modulation on filter cutoff. |
| **`30`** | **LFO 2.0 -> VCA Amp Depth** | `0–127` | Default `0`; tremolo modulation on amplitude. |

### 3.3 Sequencer, Filter & Split Dual ADSR (`CC 31, 70–79, 105–109, 118`)

| CC # | Parameter | Range / Value Mapping | Default / Musician Notes |
| :---: | :--- | :--- | :--- |
| **`31`** | **Sequencer Default Step Velocity** | `1–127` (`0` becomes `1`) | Default `127`. |
| **`70`** | **Envelope Topology** | `0–63`: Shared Stock EG · `64–127`: Split Dual ADSR (`VCF` & `VCA` independent) | Default `0` (or `1` if Global Step 13 `dEn1` is On). |
| **`71`** | **Filter Resonance / Accent Trim** | `0–127` | Default `64`; scales the Velocity-to-VCF Accent impulse. |
| **`72`** | **VCA Release** | `0–127` | Default `32` (used in Split Dual ADSR mode). |
| **`73`** | **VCA Attack** | `0–127` | Default `0` (used in Split Dual ADSR mode). |
| **`74`** | **Filter Cutoff** | `0–127` (`64` = center) | Boots in front-panel knob-follow mode until `CC 74` is received. |
| **`75`** | **VCA Decay** | `0–127` | Default `48` (used in Split Dual ADSR mode). |
| **`76`** | **VCF Decay** | `0–127` | Default `48` (used in Split Dual ADSR mode). |
| **`77`** | **VCF Sustain** | `0–127` | Default `64` (used in Split Dual ADSR mode). |
| **`78`** | **VCF Release** | `0–127` | Default `32` (used in Split Dual ADSR mode). |
| **`79`** | **VCA Sustain** | `0–127` | Default `127` (used in Split Dual ADSR mode). |
| **`105`** | **Step Velocity Index** | `0–15` (values `> 15` clamp to `15`) | Selects target sequencer step (`Step 1–16`) for `CC 106`. |
| **`106`** | **Step Velocity Value** | `1–127` (`0` becomes `1`) | Writes velocity to the step chosen by `CC 105`. |
| **`107`** | **Active Step Low (Steps 1–7)** | `0–127` (7-bit mask) | Bits `0–6` enable/disable Steps `1–7` across all 3 parts. |
| **`108`** | **Active Step Mid (Steps 8–14)** | `0–127` (7-bit mask) | Bits `0–6` enable/disable Steps `8–14` across all 3 parts. |
| **`109`** | **Active Step High (Steps 15–16)** | `0–3` (2-bit mask) | Bits `0–1` enable/disable Steps `15–16` across all 3 parts. |
| **`118`** | **Save Settings to Memory** | `127`: Request save | Queues a safe memory save during normal playback idle time. |

### 3.4 Arpeggiator (`CC 80–87, 119`)

| CC # | Parameter | Range / Value Mapping | Default / Musician Notes |
| :---: | :--- | :--- | :--- |
| **`80`** | **Arp Enable** | `0–63`: Off · `64–127`: On | Default `0` (or `1` if Global Step 9 `ArP1` is On). |
| **`81`** | **Arp Mode** | `0–25`: `Up` · `26–51`: `Down` · `52–76`: `Up-Down` · `77–101`: `Order` · `102–127`: `Random` | Default `0` (`Up`). |
| **`82`** | **Arp Octaves** | `0–31`: `1 Oct` · `32–63`: `2 Oct` · `64–95`: `3 Oct` · `96–127`: `4 Oct` | Default `0` (`1 Oct`). |
| **`83`** | **Arp Clock Division** | `0–21`: `1/4` · `22–42`: `1/8` · `43–63`: `1/8T` · `64–84`: `1/16` · `85–106`: `1/16T` · `107–127`: `1/32` | Default `1/16` (`6` clock pulses per step at `24 PPQN`). |
| **`84`** | **Arp Latch / Hold** | `0–63`: Off · `64–127`: On | Default `0` (or `1` if Global Step 10 `Ltc1` is On); holds while `PLAY` runs. |
| **`85`** | **Arp Gate Length** | `0–127` -> `5%–100%` | Default `50%`. |
| **`86`** | **Arp Swing** | `0–127` -> `50%–75%` | Default `0` (`50%` straight); linked with `CC 23` Sequencer Swing. |
| **`87`** | **Arp MIDI TX Echo** | `0–63`: Off · `64–127`: On | Default `0` (or `1` if Global Step 11 `AtX1` is On). |
| **`119`** | **Arp Flush / Panic** | `127`: Flush & All Notes Off | Clears Arp note buffer, releases Latch, and silences all VCOs. |

---

## 4. Program Change, Channel Aftertouch & Pitch Bend

| MIDI Message | Range | Behavior |
| :--- | :---: | :--- |
| **Program Change** | `0–7` | Loads User Memory Pattern **`M1–M8`** (including any saved Mk2 sound settings). |
| **Program Change** | `8–15` | Loads Factory Preset **`1–8`** (applies your Global Menu boot defaults). |
| **Program Change** | `16–127` | Ignored safely (no pattern change). |
| **Channel Aftertouch** | `0–127` | Controls the same depth target as Mod Wheel (`CC 1`), scaling `LFO 2.0 -> Cutoff` (`CC 29`). |
| **Pitch Bend** | 14-bit | Preserved stock Volca Bass pitch bend on Base Channel. |

---

## 5. Complete Global Menu (`FUNC + Power`) — Steps `1–16`

Hold **`FUNC`** while turning power **ON** to enter Global Settings (`GLob`). Tap Steps **`1–16`** to toggle each setting, then press **`REC`** to save or **`PLAY`** to discard and exit.

### 5.1 Stock Volca Bass Settings (`Steps 1–8`)

| Step | Off (`0`) / On (`1`) Display | Parameter | Factory Default |
| :---: | :---: | :--- | :---: |
| **1** | `APoF` / `APon` | **Auto Power Off** (`Off` / `On`) | `APon` (`On`) |
| **2** | `btAL` / `btnH` | **Battery Type** (`Alkaline` / `NiMH`) | `btAL` (`Alkaline`) |
| **3** | `SoHI` / `SoLo` | **`SYNC OUT` Polarity** (`Rise` / `Fall`) | `SoHI` (`Rise`) |
| **4** | `SIHI` / `SILo` | **`SYNC IN` Polarity** (`Rise` / `Fall`) | `SIHI` (`Rise`) |
| **5** | `TPnr` / `TPFL` | **Tempo Range** (`Normal` / `Full`) | `TPnr` (`Normal`) |
| **6** | `CLIn` / `CLAt` | **MIDI Clock Source** (`Internal` / `Auto`) | `CLAt` (`Auto`) |
| **7** | `StoF` / `Ston` | **MIDI RX Short Messages** (`Off` / `On`) | `Ston` (`On`) |
| **8** | `StP2` / `StP1` | **Sync Unit** (`2-step` / `1-step`) | `StP2` (`2-step`) |

### 5.2 `REWORKD v2.0` Extended Settings (`Steps 9–16`)

| Step | Off (`0`) | On (`1`) | Parameter & Boot Behavior |
| :---: | :---: | :---: | :--- |
| **9** | `ArPo` | `ArP1` | **Arp Enable at Boot** (`Off` / `On`) |
| **10** | `Ltc0` | `Ltc1` | **Arp Latch at Boot** (`Momentary` / `Latch-on-Play`) |
| **11** | `AtX0` | `AtX1` | **Arp MIDI TX Echo** (`Local Only` / `Send Arp Notes to MIDI OUT`) |
| **12** | `PLy0` | `PLy1` | **Boot Voice Mode** (`Stock Unison` / `Poly3 Paraphonic`) |
| **13** | `dEn0` | `dEn1` | **Envelope Topology** (`Shared Stock EG` / `Split Dual ADSR VCF/VCA`) |
| **14** | `VLo0` | `VLo1` | **Dynamic Velocity & VCF Accent** (`Fixed/Off` / `Dynamic Velocity`) |
| **15** | `drF0` | `drF1` | **Analog VCO Drift at Boot** (`Off` / `Subtle Analog Drift`) |
| **16** | `CCt0` | `CCt1` | **MIDI TX Knob/CC Echo** (`Off` / `On` preference flag) |
