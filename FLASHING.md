# Flashing, Verification & Downgrade Runbook (`REWORKD v2.0` — "Volca Bass mk2")

> [!CAUTION]
> **BETA / WIP (`FIRST LIVE HARDWARE TESTED`) — NO WARRANTY — FLASH AT YOUR OWN RISK.**
>
> `REWORKD v2.0` ("**Volca Bass mk2**") is a **single rolling version** (`2.00` / `0x0200` BE header) undergoing live hardware testing. FSK flashing (`SYNC IN`), `POWER + REC` verification (`2.00` / `P0.08`), Global Menu, sequencer playback, touch keyboard (with Touch BugHunt hardening), Arpeggiator (`Latch-on-Play`, `HOLD REC + TAP PLAY`, `Arp-Rec-16`), and touch `Poly3` have been verified on a physical unit, while **external MIDI DIN IN / OUT has still NOT been tested on physical hardware (`UNTESTED LIVE`)**. Ensure you understand the risks in [`DISCLAIMER.md`](./DISCLAIMER.md) before proceeding.
>
> **NEVER play `volca_bass_reworkd.wav` or `volcabass_sys_0102.wav` through speakers, studio monitors, or headphones!** The FSK update audio uses high-amplitude pulses that can destroy transducers or injure your hearing. Connect your audio interface/line-out directly to the Volca Bass **`SYNC IN`** jack before starting playback.

---

## 1. Obtaining the Firmware `.wav`

### Option A: Flash the Pre-Built `volca_bass_reworkd_v2.0.wav` from GitHub Releases

The easiest way to flash `REWORKD v2.0` is to use the pre-built FSK audio updater attached to the [`v2.0` GitHub Release](https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0):

1. Download **`volca_bass_reworkd_v2.0.wav`** and **`SHA256SUMS.txt`** from [`https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0`](https://github.com/labestiaroot/vbassreworkd/releases/tag/v2.0).
2. Verify the SHA-256 checksum against `SHA256SUMS.txt` before flashing:

```bash
# Linux / macOS
sha256sum -c SHA256SUMS.txt --ignore-missing

# Windows PowerShell (compare output hash against SHA256SUMS.txt)
Get-FileHash .\volca_bass_reworkd_v2.0.wav -Algorithm SHA256
```

3. Once verified, skip directly to [Section 2 (`SYNC IN` Flashing)](#2-flashing-reworkd-v20-via-sync-in-func--play).

### Option B: Build From Source (BYO-ROM)

Because the `vbassreworkd` git repository itself contains zero proprietary Korg binaries (clean-room source + patcher only), building locally uses **BYO-ROM** (`v1.02`):

#### Prerequisites
1. Download the official **Korg Volca Bass System Update `v1.02`** from Korg Support (`volcabass_sys_0102.wav` or decoded `.bin`).
2. Install **Node.js `>= 20.0.0`** and **Zig `0.17.1+`**.
3. *(For `.wav` encoding/decoding)* Obtain `volca_fw_encode` and `volca_fw_decode` (standard Volca FSK audio firmware encoder/decoder utilities) and place them on your `PATH` or in a `--tools-dir` folder.

#### Build `volca_bass_reworkd.bin` and `.wav` (`v2.0` / `2.00`)

Run the build script from the repository root:

```bash
# Build from a decoded official v1.02 .bin
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.bin --tools-dir path/to/tools

# Or build directly from the official Korg v1.02 .wav
node scripts/build-reworkd.mjs --input path/to/volcabass_sys_0102.wav --tools-dir path/to/tools
```

If you encode the `.wav` manually with `volca_fw_encode`, use the `Bass` target and rolling `2.00` version string:

```bash
volca_fw_encode -n Bass -v 2.00 build/volca_bass_reworkd.bin
```

#### What `build-reworkd.mjs` Verifies Automatically
Before writing outputs to `build/`, the build pipeline enforces:
- Valid Korg `KORG` header and device ID (`0xFF002FB2`) on the `65,536 B` baseline `v1.02` image
- Version header at `0x01FC..0x01FD` patched from `0x0102` (`1.02`) to **`0x0200`** (`2.00` BE)
- Code cave usage strictly within `0xB800..0xDFFF` (`8,792 / 10,240 B`, `1,448 B` free headroom)
- Exact `76 B` SRAM overlay at `0x20001BB4..0x20001BFF` (zero extra SRAM bytes)
- Bit-exact SHA-256 preservation of the Cypress `PSoC 1` sub-MCU region (`0xE000..0xFFFF`)
- `0x3800..0x3801` patched to `0x00 0xBF` (`nop`) to guarantee downgrade capability
- Bit-exact SHA-256 round-trip match (`roundTripMatch: true`) when `volca_fw_encode -n Bass -v 2.00` and `volca_fw_decode` are present

Check `build/reworkd-build-receipt.json` after building to inspect your exact generated SHA-256 hashes.

---

## 2. Flashing `REWORKD v2.0` via `SYNC IN` (`FUNC + PLAY`)

### Step 1: Hardware & Audio Playback Hygiene
- **Stable Power:** Use an official Korg **KA-350** 9V DC adapter (recommended) or **6 fresh alkaline / freshly charged NiMH AA batteries**. The Volca Bass bootloader refuses update mode on low battery.
- **Audio Cable:** Use a good-quality `3.5 mm` stereo TRS cable.
- **OS & Player Settings:**
  1. Disable **all** EQ, bass boost, volume normalization, crossfade, limiters, and spatial audio (Dolby / Windows Sonic / Spatial Sound).
  2. Close browsers, chat apps, and email clients, and enable **Do Not Disturb** / mute OS notification sounds so no chime corrupts the FSK stream.
  3. Set output volume to **`75% – 85%`** (high enough for reliable `SYNC IN` comparator detection, below `100%` to avoid DAC/headphone-amp clipping).

### Step 2: Enter Bootloader Update Mode
1. Ensure the Volca Bass is **powered OFF**.
2. Connect your audio output (`line out` / `headphone out`) to the Volca Bass **`SYNC IN`** jack (the left jack of `SYNC IN - OUT`).
3. Hold **`FUNC` + `PLAY`** simultaneously while powering the unit **ON**.
4. Release the buttons once the 7-segment display reads **`"UPdt"`**.

### Step 3: Transmit the FSK Audio (~3 Minutes)
1. Play **`volca_bass_reworkd_v2.0.wav`** (Option A) or **`build/volca_bass_reworkd.wav`** (Option B) from **`0:00`** without touching the computer or synth.
2. As the bootloader erases and programs `256` pages of `256 B` (`64 KB`), **`STEP LEDs 1..16`** blink and light up progressively (one LED per 16 pages).
3. When all **64 CRC-16** blocks (`0x8408` polynomial) pass verification, the display shows **`"End"`**.
4. Power **OFF** the Volca Bass and unplug the `SYNC IN` cable.

### Step 4: Verify Installed Version (`POWER + REC`)
1. Hold **`REC`** while powering **ON** (`POWER + REC`).
2. Confirm the 7-segment display alternates **`2.00`** (MCU firmware version `0x0200` BE at `0x01FC..0x01FD`) and **`P0.08`** (intact stock `PSoC 1` touch firmware).
3. Power off and turn on normally. You can now open `FUNC + Power` to configure Global Steps `9..16` (`ArPo..CCt0`) and press `REC` to save.

> [!NOTE]
> Because `REWORKD v2.0` ("Volca Bass mk2") uses a single rolling `2.00` version header (`0x0200`), future bugfix builds remain on `2.00` and can be flashed directly over an earlier `REWORKD v2.0` install because the `0x3800` version guard is bypassed (`0x00 0xBF` `nop`).

---

## 3. Guaranteed Downgrade Back to Stock `v1.02`

In stock Korg `v1.02`, bytes `0x3800..0x3801` contain `0xE5 0xD9` (`bls 0x37ce`), which blocks any FSK update whose version is `<=` the currently installed version. `REWORKD v2.0` patches `0x3800..0x3801` to `0x00 0xBF` (`nop`), keeping the return path to stock `v1.02` open via `SYNC IN` without needing an external SWD/JTAG programmer.

```mermaid
flowchart LR
    RW["Volca Bass on REWORKD v2.0 (0x3800 = 0x00 0xBF NOP)"] -->|"FUNC + PLAY + Power -> UPdt"| UPD["FSK Updater (Version <= 0x0200 guard bypassed)"]
    WAV102["Official Korg volcabass_sys_0102.wav"] -->|"Audio to SYNC IN (~3 min)"| UPD
    UPD -->|"64 CRC-16 OK -> Display End"| V102["Volca Bass Stock v1.02 (POWER + REC -> 1.02 / P0.08)"]
```

### Downgrade Steps
1. Prepare the same clean audio playback setup (no EQ, no notifications, `75% – 85%` volume).
2. Power OFF the Volca Bass and connect the `3.5 mm` cable to **`SYNC IN`**.
3. Power ON while holding **`FUNC` + `PLAY`** until the display shows **`"UPdt"`**.
4. Play your official `volcabass_sys_0102.wav` from `0:00` until **`STEP LEDs 1..16`** complete and **`"End"`** appears.
5. Power OFF, unplug `SYNC IN`, and verify with **`POWER + REC`** that it alternates **`1.02`** and **`P0.08`**.

> [!IMPORTANT]
> After restoring stock `v1.02`, the `0x3800` anti-downgrade check returns to stock behavior—meaning you can still re-flash `REWORKD v2.0` anytime because `2.00 > 1.02`.

---

## 4. FSK / CRC-16 Troubleshooting

If the bootloader detects a header, framing, or CRC-16 mismatch, **knob/step LEDs blink in an error loop** and Flash is not finalized.

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| **Will not enter `"UPdt"` on `FUNC + PLAY + Power`** | Low batteries or buttons released too early | Use KA-350 AC adapter or fresh batteries; hold `FUNC + PLAY` before flipping power ON. |
| **LEDs blink error immediately on playback** | Volume too low, clipping at `100%`, or plugged into `SYNC OUT` | Verify cable is in **`SYNC IN`**; set output volume to `75% – 85%`; swap TRS cable. |
| **Fails partway through `STEP LEDs 1..16` (CRC-16 error)** | OS notification sound, power saving/sleep, EQ, or spatial audio active | Disable all audio DSP/enhancements, prevent sleep, close background apps, retry from `0:00`. |
| **Want to verify `.wav` integrity before flashing** | Possible file corruption | Re-run `volca_fw_decode` on `build/volca_bass_reworkd.wav` and compare its SHA-256 against `build/volca_bass_reworkd.bin`. |
