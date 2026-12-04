# Flashing, Verification & Returning to Stock (`REWORKD v2.0`)

> [!CAUTION]
> **BETA / WIP (`FIRST LIVE HARDWARE TESTED`) — NO WARRANTY — FLASH AT YOUR OWN RISK.**
> `REWORKD v2.0` ("**Volca Bass mk2**") is a **single rolling version** (`2.00`) undergoing live hardware testing. FSK flashing (`SYNC IN`), `POWER + REC` verification (`2.00` / `P0.08`), Global Menu, sequencer playback, the 16-key touch strip (with anti-stuck & `STEP REC` hardening), the Arpeggiator (`Latch-on-Play`, `HOLD REC + TAP PLAY`, `Arp-Rec-16`), and touch `Poly3` have been **verified live on hardware**, while **external MIDI DIN IN / OUT has still NOT been tested on physical hardware (`UNTESTED LIVE`)**. Read [`DISCLAIMER.md`](./DISCLAIMER.md) before proceeding.

> [!WARNING]
> **NEVER play the firmware `.wav` through speakers, studio monitors, or headphones!**
> The FSK audio stream uses high-amplitude digital pulses that can damage speaker drivers or injure your hearing. Plug your audio interface or computer line-out **directly** into the Volca Bass **`SYNC IN`** jack before pressing play.

---

## 1. Before You Start Checklist

Run through these four quick checks before flashing—99% of Volca update errors come from low batteries or computer sound enhancements:

- **Stable Power:** Use an official Korg **KA-350** 9V DC power supply *(recommended)* or **6 fresh alkaline / freshly charged NiMH AA batteries**. The Volca Bass bootloader refuses update mode on low batteries.
- **Cable:** Use a reliable **3.5 mm stereo TRS audio cable** plugged into **`SYNC IN`** (the **left** jack of `SYNC IN - OUT`).
- **Clean Audio Path:**
  1. Disable **all** EQ, bass boost, volume normalization, crossfade, limiters, and spatial sound (Dolby / Windows Sonic / Spatial Audio).
  2. Close browsers, chat apps, and email clients, and enable **Do Not Disturb** / mute OS notification chimes so no popup interrupts the transfer.
  3. Set your computer or interface output volume to **`75% – 85%`** (loud enough for clean `SYNC IN` detection, below `100%` to avoid clipping).
- **Zero Speakers / Headphones:** Confirm nothing audible is routed to monitors or headphones.

---

## 2. Flashing the Ready-to-Use `.wav` (~3 Minutes)

### Step 1: Download `volca_bass_reworkd_v2.0.wav`
Download **`volca_bass_reworkd_v2.0.wav`** (and **`SHA256SUMS.txt`**) from the [`v2.0` GitHub Release](https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0).

<details>
<summary>Optional: Verify the SHA-256 checksum before flashing</summary>

```bash
# Linux / macOS
sha256sum -c SHA256SUMS.txt --ignore-missing

# Windows PowerShell (compare output hash against SHA256SUMS.txt)
Get-FileHash .\volca_bass_reworkd_v2.0.wav -Algorithm SHA256
```

</details>

### Step 2: Enter Bootloader Update Mode (`FUNC + PLAY + Power`)
1. Power **OFF** your Volca Bass.
2. Connect the 3.5 mm audio cable from your computer/audio interface to **`SYNC IN`**.
3. Hold **`FUNC` + `PLAY`** simultaneously while powering the unit **ON**.
4. Release the buttons as soon as the 7-segment display reads **`"UPdt"`**.

### Step 3: Play the `.wav` into `SYNC IN` (~3 Minutes)
1. Play **`volca_bass_reworkd_v2.0.wav`** from **`0:00`** without touching the computer or synth.
2. As the bootloader programs Flash, **`STEP LEDs 1..16`** blink and light up progressively from left to right.
3. When all blocks pass verification, the display shows **`"End"`**.
4. Power **OFF** the Volca Bass and unplug the `SYNC IN` cable.

---

## 3. Verify It Worked (`POWER + REC` -> `2.00` / `P0.08`)

1. Hold **`REC`** while powering the Volca Bass **ON** (**`POWER + REC`**).
2. Confirm the 7-segment display alternates **`2.00`** (REWORKD firmware) and **`P0.08`** (intact stock `PSoC 1` touch controller).
3. Power off and turn on normally! Your Volca Bass boots with stock behavior until you enable mk2 features in **`FUNC + Power`** (`Steps 9..16`, press **`REC`** to save).

> [!NOTE]
> **Single Rolling `v2.0` (`2.00`) Policy:** Future bugfix builds remain on `2.00` and can be flashed right over an earlier `REWORKD v2.0` install because the version-downgrade lock is unlocked.

---

## 4. Returning to Official Korg `v1.02` Anytime

In stock firmware, an internal version guard prevents flashing an older version number. **`REWORKD v2.0`** leaves that check unlocked so you can always revert to official Korg `v1.02` with just an audio cable—no SWD/JTAG programmer required.

```mermaid
flowchart LR
    RW["Volca Bass on REWORKD v2.0 (Downgrade Guard Unlocked)"] -->|"FUNC + PLAY + Power -> UPdt"| UPD["FSK Updater Mode"]
    WAV102["Official Korg volcabass_sys_0102.wav"] -->|"Audio to SYNC IN (~3 min)"| UPD
    UPD -->|"Transfer Complete -> Display End"| V102["Stock Korg v1.02 (POWER + REC -> 1.02 / P0.08)"]
```

### Downgrade Steps
1. Prepare the same clean audio setup (KA-350 or fresh batteries, no EQ/notifications, `75% – 85%` volume).
2. Power **OFF** the Volca Bass and connect your 3.5 mm cable to **`SYNC IN`**.
3. Hold **`FUNC` + `PLAY`** while powering **ON** until the display reads **`"UPdt"`**.
4. Play the official **`volcabass_sys_0102.wav`** (from Korg Support) from `0:00` until **`STEP LEDs 1..16`** finish and **`"End"`** appears.
5. Power **OFF**, unplug `SYNC IN`, and verify with **`POWER + REC`** that it alternates **`1.02`** and **`P0.08`**.

> [!IMPORTANT]
> Once back on stock `v1.02`, Korg's standard version check is active again—which means you can still re-flash `REWORKD v2.0` anytime because `2.00` is newer than `1.02`.

---

## 5. Advanced: Building From Source & Troubleshooting

<details>
<summary>🛠️ Building From Source (BYO-ROM)</summary>

Because the `vbassreworkd` git repository contains **zero proprietary Korg firmware or audio updater binaries** (clean-room source and patcher only), local builds use **BYO-ROM** (`v1.02`):

### Prerequisites
1. Download the official **Korg Volca Bass System Update `v1.02`** (`volcabass_sys_0102.wav`) from Korg Support.
2. Install **Node.js `>= 20.0.0`** and **Zig `0.17.1+`**.
3. *(Optional, for `.wav` encoding/decoding)* Place `volca_fw_encode` and `volca_fw_decode` on your `PATH` or pass `--tools-dir`.

### Build Command

```bash
# Build directly from the official Korg v1.02 .wav
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.wav --tools-dir path/to/tools
```

If encoding manually with `volca_fw_encode`, use the `Bass` target and rolling `2.00` version string:

```bash
volca_fw_encode -n Bass -v 2.00 <local-patched-image>
```

### Automatic Build Guardrails
Before outputting your local updater, `build-reworkd.mjs` automatically verifies:
- Valid Korg Volca Bass baseline `v1.02` image and `2.00` version header
- Code and SRAM overlay bounds stay strictly within free headroom
- Exact SHA-256 preservation of the Cypress `PSoC 1` sub-MCU image (`P0.08`)
- Downgrade lock unlocked for one-cable return to stock `v1.02`
- Bit-exact round-trip verification (`roundTripMatch: true`) when `volca_fw_encode` and `volca_fw_decode` are available

</details>

<details>
<summary>🔧 Troubleshooting (<code>dcod</code> / <code>Err</code> / Volume / Sync Errors)</summary>

If the bootloader detects a framing, decoding, or checksum mismatch, the display may show **`dcod`** or **`Err`** (or **knob/step LEDs blink in an error loop**) and Flash is left untouched so you can safely retry.

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| **Will not enter `"UPdt"` on `FUNC + PLAY + Power`** | Low batteries or buttons released too early | Switch to a KA-350 AC adapter or fresh batteries; hold `FUNC + PLAY` firmly before flipping power ON. |
| **Displays `dcod` / `Err` or LEDs blink immediately** | Volume too low, clipping at `100%`, mono/bad cable, or plugged into `SYNC OUT` | Verify the cable is in **`SYNC IN`** (left jack); set output volume to `75% – 85%`; try a different 3.5 mm stereo TRS cable. |
| **Fails partway through `STEP LEDs 1..16`** | OS notification chime, sleep mode, EQ, or spatial audio active | Disable all OS audio DSP/enhancements, turn off sleep/screen lock, close background apps, and restart from `0:00`. |
| **Transfer hangs or repeats without reaching `"End"`** | Player crossfade, gapless/trim silence, or weak headphone output | Use a plain WAV player (e.g., VLC/Audacity/QuickTime) with zero DSP and a dedicated line-out / headphone jack at `75% – 85%`. |

</details>
