# 90s Techno Initial Prototype Pack (Step 3: TR-909 + TB-303)

Rights-clean DSP-synthesized sound pack for **KANTAN Sampler beta 0.9.36** (`Beat_Dance_StackChan_KANTAN_Play_core`), honoring the 4-Artist DNA (*The Chemical Brothers / Underworld / Denki Groove / Marc Rebillet*).

Zero internal Flash cost: all sounds load from microSD into CoreS3 PSRAM using KANTAN Sampler's native `.ktkit` (Beat Kit) and `.ktsynth` (`KTS2`) formats.

## Regenerate Pack

```bash
python tools/build_90s_techno_pack.py
```

## Included Contents

### 1. TR-909 Drum Kit (`sd_root/sampler/kits/90s_TR909.ktkit`, 48 kHz mono PCM16, ~256 KiB PSRAM)
Mapped to KANTAN Sampler's canonical `BEAT` pad layout (compatible with all built-in Drum Patterns & hi-hat choke):

| Display Pad | Internal Slot | Sound | Notes |
|---|---|---|---|
| **P1** | `8` | `909 Kick` | Standard punchy 909 4-on-the-floor kick (MIDI 36) |
| **P2** | `9` | `909 Snare` | Dual-body + snappy high-passed noise snare (MIDI 40) |
| **P3** | `10` | `909 Rim` | Snappy metallic techno rimshot accent (MIDI 37) |
| **P4** | `11` | `909 Clap` | Classic 3-tap staggered 909 hand clap + tail (MIDI 39) |
| **P5** | `4` | `909 KickDist` | Heavy overdriven Big Beat / Chemical Brothers kick (MIDI 41) |
| **P8** | `7` | `909 CHH` | Crisp metallic Closed Hi-Hat (MIDI 42, choke group with P12) |
| **P11** | `2` | `909 Ride` | Bright shimmering 90s Techno Ride Cymbal (MIDI 51) |
| **P12** | `3` | `909 OHH` | Driving Underworld Open Hi-Hat (MIDI 46, choked by P8) |

### 2. TB-303 Acid Synth Set (`sd_root/sampler/samples/TB303_*.ktsynth`, 32 kHz mono PCM16, root C3)
2x-oversampled 4-pole diode-ladder resonant synthesis with clickless cycle-locked sustain loops:

1. `TB303_01_Normal.ktsynth` — Filter closed, punchy warm analog bass
2. `TB303_02_AcidMid.ktsynth` — Classic resonant squelch
3. `TB303_03_Scream.ktsynth` — Filter wide open, high-resonance screaming lead
4. `TB303_04_Accent.ktsynth` — Short snappy staccato TB-303 accent pluck
5. `TB303_05_Dist.ktsynth` — Aggressive overdriven Chemical Brothers Big Beat acid

Individual auditionable WAV files are also generated under `wav/tr909/` and `wav/tb303/`.

## How to Deploy to KANTAN Play core (2 Easy Methods)

> **Important**: KANTAN Sampler's hardware selectors scan `/sampler/kits/` and `/sampler/samples/` flat (non-recursively). Keep `.ktkit` directly inside `/sampler/kits/` and `.ktsynth` directly inside `/sampler/samples/`.

### Method A: microSD Card Copy (Fastest)
1. Copy the contents of `assets/90s_techno_pack/sd_root/sampler/` directly into `/sampler/` on the KANTAN Play core microSD card:
   - `sd_root/sampler/kits/90s_TR909.ktkit` → `/sampler/kits/90s_TR909.ktkit`
   - `sd_root/sampler/samples/TB303_*.ktsynth` → `/sampler/samples/TB303_*.ktsynth`
2. Re-insert the microSD card and power on KANTAN Play core.

### Method B: Wi-Fi File Editor (No SD Card Removal Needed)
1. On KANTAN Play core, open **MENU → File Editor** and connect via browser (ESP-NOW auto-suspends cleanly during File Editor and auto-resumes when closed).
2. Upload:
   - **Kits** tab (`/sampler/kits`): `90s_TR909.ktkit`
   - **Samples** tab (`/sampler/samples`): all 5 `TB303_01_Normal.ktsynth` .. `TB303_05_Dist.ktsynth` files.

## How to Play on KANTAN Play core
- **TR-909 Drums**: Switch to `BEAT` page → `MENU → BEAT KIT → Load Beat Kit → 90s_TR909`.
- **TB-303 Acid**: Switch to `BASS` (or `MELODY`) page → `MENU → BASS → KANTAN Synth → TB303_01_Normal .. TB303_05_Dist` (hold audition button to preview each filter/drive stage).
