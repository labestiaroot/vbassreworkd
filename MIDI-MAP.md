# `REWORKD v2.0` ("Volca Bass mk2") MIDI & Global Parameter Reference

> [!NOTE]
> **Verification Status:** The MIDI contract below is verified 1:1 against [`firmware/reworkd/include/reworkd_midi_map.h`](./firmware/reworkd/include/reworkd_midi_map.h), [`firmware/reworkd/src/reworkd_midi_cc.c`](./firmware/reworkd/src/reworkd_midi_cc.c), Host C11 tests, and ARM Cortex-M3 Unicorn emulation. External MIDI DIN hardware workflows are **Pending Live MIDI Test** on physical hardware.

All MIDI data bytes are clamped safely to 7-bit (`0..127`). Synthesis CCs listen on the Volca Bass **Base Channel (`Ch N`)**; Note-On/Off and Channel Mode panic messages (`CC 120..127`) also respond on `Ch N+1` and `Ch N+2` (modulo-16) when **`Multi-3Ch`** (`CC 14 = 118..127`) is active.

---

## 1. All 48 `REWORKD` Extended MIDI CCs

### 1.1 Performance, Voice Mode, Drift & Per-VCO Controls (`CC 1, 7, 14..23, 102..104`)

| CC # | Parameter | Range / Value Mapping | Default / Notes |
| :---: | :--- | :--- | :--- |
| **`1`** | **Mod Wheel** | `0..127` | `0`; scales `CC 29` LFO 2.0 Cutoff depth when `> 0` (`(depth * cc1) >> 7`). |
| **`7`** | **Master Level** | `0..127` | `127`; stored in `ext_status`. |
| **`14`** | **Voice Mode** | `0..21`: `Unison` · `22..42`: `Poly3` · `43..63`: `Octave` · `64..85`: `Fifth` · `86..106`: `Chord` · `107..117`: `VcoCycle` · `118..127`: `Multi-3Ch` | `Unison` (or `Poly3` if Global Step 12 `PLy1` is On). |
| **`15`** | **Chord Type** | `0..15`: Maj · `16..31`: Min · `32..47`: Sus2 · `48..63`: Sus4 · `64..79`: Maj7 · `80..95`: Min7 · `96..111`: Dom7 · `112..127`: Dim | `0` (Maj); used when `Voice Mode == Chord`. |
| **`16`** | **Analog VCO Drift** | `0`: Off · `1..127`: Drift depth (up to `±15 cents` via LFSR `0xB400`) | `0` (or `32` if Global Step 15 `drF1` is On). |
| **`17`** | **VCO1 Waveform** | `0..63`: Saw · `64..127`: Square | Overrides VCO1 wave via `PSoC 1` wave mask. |
| **`18`** | **VCO2 Waveform** | `0..63`: Saw · `64..127`: Square | Overrides VCO2 wave via `PSoC 1` wave mask. |
| **`19`** | **VCO3 Waveform** | `0..63`: Saw · `64..127`: Square | Overrides VCO3 wave via `PSoC 1` wave mask. |
| **`20`** | **VCO1 Mute** | `0..63`: Unmuted · `64..127`: Muted | Muting immediately clears VCO1 note and turns off VCO1 EG. |
| **`21`** | **VCO2 Mute** | `0..63`: Unmuted · `64..127`: Muted | Muting immediately clears VCO2 note and turns off VCO2 EG. |
| **`22`** | **VCO3 Mute** | `0..63`: Unmuted · `64..127`: Muted | Muting immediately clears VCO3 note and turns off VCO3 EG. |
| **`23`** | **Sequencer Swing** | `0..127` -> `50%..75%` | `0` (`50%`); shares `seq_swing` with `CC 86`. |
| **`102`** | **VCO1 Octave Shift** | `0..42`: `-1 Oct` · `43..84`: `0 Oct` · `85..127`: `+1 Oct` | `0 Oct`. |
| **`103`** | **VCO2 Octave Shift** | `0..42`: `-1 Oct` · `43..84`: `0 Oct` · `85..127`: `+1 Oct` | `0 Oct`. |
| **`104`** | **VCO3 Octave Shift** | `0..42`: `-1 Oct` · `43..84`: `0 Oct` · `85..127`: `+1 Oct` | `0 Oct`. |

### 1.2 Velocity Accent & LFO 2.0 (`CC 24..30`)

| CC # | Parameter | Range / Value Mapping | Default / Notes |
| :---: | :--- | :--- | :--- |
| **`24`** | **Velocity Accent Threshold** | `0..126`: 15 quantized levels (`q*8 + 4`) · `127`: Accent Off | `100` (`q=12`); active when Global Step 14 `VLo1` is On. |
| **`25`** | **Velocity -> Cutoff Depth** | `0`: Off · `1..127`: Quantized depth levels `1..3` | `1` (`1..42 -> 1`, `43..85 -> 2`, `86..127 -> 3`). |
| **`26`** | **Velocity -> Amp Depth** | `0`: Off · `1..127`: Quantized depth levels `1..3` | `1` (`1..42 -> 1`, `43..85 -> 2`, `86..127 -> 3`). |
| **`27`** | **LFO 2.0 Waveform** | `0..25`: Triangle · `26..51`: Saw Down · `52..76`: Saw Up · `77..101`: Square · `102..127`: Sample & Hold | `0` (Triangle). |
| **`28`** | **LFO 2.0 Clock Sync** | `0..20`: Free-run · `21..42`: `1/4` · `43..63`: `1/8` · `64..84`: `1/8T` · `85..106`: `1/16` · `107..127`: `1/32` | `0` (Free-run). |
| **`29`** | **LFO 2.0 -> Cutoff Depth** | `0..127` | `0`; bipolar modulation on filter PWM. |
| **`30`** | **LFO 2.0 -> VCA Amp Depth** | `0..127` | `0`; tremolo modulation on VCA. |

### 1.3 Sequencer, Filter & Dual ADSR (`CC 31, 70..79, 105..109, 118`)

| CC # | Parameter | Range / Value Mapping | Default / Notes |
| :---: | :--- | :--- | :--- |
| **`31`** | **Sequencer Default Step Vel** | `1..127` (`0` clamped to `1`) | `127`. |
| **`70`** | **Envelope Topology** | `0..63`: Shared Stock EG · `64..127`: Split Dual ADSR (`VCF != VCA`) | `0` (or `1` if Global Step 13 `dEn1` is On). |
| **`71`** | **Filter Resonance / Accent Trim** | `0..127` | `64`; scales Velocity-to-VCF Accent impulse. |
| **`72`** | **VCA Release** | `0..127` | `32`. |
| **`73`** | **VCA Attack** | `0..127` | `0`. |
| **`74`** | **Filter Cutoff** | `0..127` (`64` = center; `0x80` internal = pot-follow bypass) | Boots in `0x80` pot-follow bypass until `CC 74` is received. |
| **`75`** | **VCA Decay** | `0..127` | `48`. |
| **`76`** | **VCF Decay** | `0..127` | `48`. |
| **`77`** | **VCF Sustain** | `0..127` | `64`. |
| **`78`** | **VCF Release** | `0..127` | `32`. |
| **`79`** | **VCA Sustain** | `0..127` | `127`. |
| **`105`** | **Step Velocity Index** | `0..15` (`> 15` clamped to `15`) | Selects target step (`Step 1..16`) for `CC 106`. |
| **`106`** | **Step Velocity Value** | `1..127` (`0` clamped to `1`) | Writes velocity to selected step (`+0xD0 + step`). |
| **`107`** | **Active Step Low (Steps 1..7)** | Bitmask `b0..b6` (`0..127`) | Updates `active_step` bits `0..6` across all 3 parts. |
| **`108`** | **Active Step Mid (Steps 8..14)** | Bitmask `b0..b6` (`0..127`) | Updates `active_step` bits `7..13` across all 3 parts. |
| **`109`** | **Active Step High (Steps 15..16)** | Bitmask `b0..b1` (`0..3`) | Updates `active_step` bits `14..15` across all 3 parts. |
| **`118`** | **Deferred Flash Save** | `127`: Request save | Sets pending flag; safely committed in main loop (never in ISR). |

### 1.4 Arpeggiator (`CC 80..87, 119`)

| CC # | Parameter | Range / Value Mapping | Default / Notes |
| :---: | :--- | :--- | :--- |
| **`80`** | **Arp Enable** | `0..63`: Off · `64..127`: On | `0` (or `1` if Global Step 9 `ArP1` is On). |
| **`81`** | **Arp Mode** | `0..25`: `Up` · `26..51`: `Down` · `52..76`: `Up-Down` · `77..101`: `Order` · `102..127`: `Random` | `0` (`Up`). |
| **`82`** | **Arp Octaves** | `0..31`: `1 Oct` · `32..63`: `2 Oct` · `64..95`: `3 Oct` · `96..127`: `4 Oct` | `0` (`1 Oct`). |
| **`83`** | **Arp Clock Division** | `0..21`: `1/4` · `22..42`: `1/8` · `43..63`: `1/8T` · `64..84`: `1/16` · `85..106`: `1/16T` · `107..127`: `1/32` | `1/16` (`6` ticks at `24 PPQN`). |
| **`84`** | **Arp Latch / Hold** | `0..63`: Off · `64..127`: On | `0` (or `1` if Global Step 10 `Ltc1` is On). |
| **`85`** | **Arp Gate Length** | `0..127` -> `5%..100%` | `50%`. |
| **`86`** | **Arp Swing** | `0..127` -> `50%..75%` | `0` (`50%`); shares `seq_swing` with `CC 23`. |
| **`87`** | **Arp MIDI TX Echo** | `0..63`: Off · `64..127`: On | `0` (or `1` if Global Step 11 `AtX1` is On). |
| **`119`** | **Arp Flush / Panic** | `127`: Flush & All Notes Off | Clears arp queues, clears Latch, silences all VCOs. |

---

## 2. Preserved Stock CCs (Unchanged from Korg `v1.02`)

| CC # | Stock Parameter | Notes |
| :---: | :--- | :--- |
| **`5`** | Slide Time | Stock Volca Bass portamento/slide time |
| **`11`** | Expression | Stock expression control |
| **`40`** | Octave | Stock octave switch |
| **`41`** | LFO Rate | Stock analog LFO rate |
| **`42`** | LFO Int | Stock analog LFO intensity |
| **`43`** | VCO Pitch 1 | Stock VCO1 pitch detune |
| **`44`** | VCO Pitch 2 | Stock VCO2 pitch detune |
| **`45`** | VCO Pitch 3 | Stock VCO3 pitch detune |
| **`46`** | EG Attack | Stock EG Attack (also serves as VCF Attack in Split Dual ADSR) |
| **`47`** | EG Decay / Release | Stock EG Decay/Release |
| **`48`** | Cutoff EG Int | Stock EG depth to VCF cutoff |
| **`49`** | Gate Time | Stock sequencer gate time |
| **`120..122`** | Channel Mode (`All Sound Off`, `Reset All Ctrl`, `Local Control`) | Stock reserved Channel Mode numbers |
| **`123..127`** | `All Notes Off`, `Omni Off/On`, `Mono/Poly On` | Flushes `REWORKD` arp + silences all VCOs on Base `Ch N` and `Multi-3Ch` channels `N+1, N+2` |

---

## 3. Program Change, Aftertouch & Pitch Bend

| MIDI Message | Range | Behavior |
| :--- | :---: | :--- |
| **Program Change (`0xC0`)** | `0..7` | Loads User Pattern `1..8` from RAM bank (`0x200012B4 + pc * 0x100`). |
| **Program Change (`0xC0`)** | `8..15` | Loads Factory Preset `1..8` from Flash (`0x0000AF48 + (pc - 8) * 0x100`). |
| **Program Change (`0xC0`)** | `16..127` | Safe deterministic no-op (clamped via 7-bit guard). |
| **Channel Aftertouch (`0xD0`)** | `0..127` | Maps to `mod_wheel` (`CC 1`), scaling LFO 2.0 Cutoff modulation (`CC 29`). |
| **Pitch Bend (`0xE0`)** | 14-bit | Preserved stock Volca Bass pitch bend handler. |

---

## 4. `GLOB.flags` Bitfield (`0xFF00` — Steps `9..16`)

Stock Global bits `0..7` occupy `0x00FF`. `REWORKD v2.0` stores Steps `9..16` in the upper byte `0xFF00`:

| Bit | Mask | Step | Off / On Display | Parameter |
| :---: | :---: | :---: | :---: | :--- |
| `b8` | `0x0100` | Step 9 | `ArPo` / `ArP1` | Arp Enable at Boot |
| `b9` | `0x0200` | Step 10 | `Ltc0` / `Ltc1` | Arp Latch at Boot |
| `b10` | `0x0400` | Step 11 | `AtX0` / `AtX1` | Arp MIDI TX Echo |
| `b11` | `0x0800` | Step 12 | `PLy0` / `PLy1` | `Poly3` Paraphonic Default (`0`=Unison) |
| `b12` | `0x1000` | Step 13 | `dEn0` / `dEn1` | Split Dual ADSR (`VCF != VCA`) |
| `b13` | `0x2000` | Step 14 | `VLo0` / `VLo1` | Dynamic Velocity & VCF Accent |
| `b14` | `0x4000` | Step 15 | `drF0` / `drF1` | Analog VCO Drift (`depth = 32`) |
| `b15` | `0x8000` | Step 16 | `CCt0` / `CCt1` | MIDI TX Knob/CC Echo |
