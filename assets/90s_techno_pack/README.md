# 90s Techno / Rave Sound Pack (Step 3 + Step 4: TR-909 + TB-303 + EP/90s + TR-808 + Rave FX)

Rights-clean DSP-synthesized sound pack for **KANTAN Sampler beta 0.9.36** (`Beat_Dance_StackChan_KANTAN_Play_core`), honoring the 4-Artist DNA (*The Chemical Brothers / Underworld / Denki Groove / Marc Rebillet*).

Zero internal Flash cost: all sounds load from microSD into CoreS3 PSRAM using KANTAN Sampler's native `.ktkit` (Beat Kit) and `.ktsynth` (`KTS2`) formats at native clean loudness (-12 dBFS drum peak / native `defaultGainQ8` mastering).

## Regenerate Pack

```bash
python tools/build_90s_techno_pack.py
```

## Included Contents

### 1. TR-909 Drum Kit (`sd_root/sampler/kits/90s_TR909.ktkit`, 48 kHz mono PCM16, ~256 KiB PSRAM)
Mapped to KANTAN Sampler's canonical `BEAT` pad layout (compatible with all built-in Drum Patterns & hi-hat choke; firmware also derives Tom Lo/Mid/Hi + Crash into PSRAM for 12/12 pads on the `TR-909` page):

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

### 3. Step 4: 90s EP / Poly Synth Set (`sd_root/sampler/samples/EP_*.ktsynth`, 32 kHz mono PCM16, root C4)
Preloaded into isolated PSRAM slots for the dedicated `EP/90s` dial page (`Fn2` instant 0ms switch):

1. `EP_01_Rhodes.ktsynth` — Warm bell-tine funky electric piano (*Marc Rebillet Loop Daddy*)
2. `EP_02_M1Piano.ktsynth` — Punchy, bright, percussive 90s house/rave piano (*Korg M1 / Underworld*)
3. `EP_03_JunoBrass.ktsynth` — Warm detuned analog saw/sub + chorus poly brass/pad (*Juno-106 / Underworld*)
4. `EP_04_JD800Bell.ktsynth` — Sparkling 2-layer digital Fantasia bell pad (*Denki Groove "Niji" / "Shangri-La"*)

### 4. Step 4: TR-808 Drum Kit (`sd_root/sampler/kits/90s_TR808.ktkit`, 48 kHz mono PCM16, ~206 KiB PSRAM)
Preloaded for the `EP/90s` bottom-row 808 drum toggles (and loadable as a full `BEAT` kit):

| Display Pad | Internal Slot | Sound | Notes |
|---|---|---|---|
| **P1** | `8` | `808 Kick` | Long booming TR-808 sub kick |
| **P2** | `9` | `808 Snare` | Dual-sine resonator + crispy snappy wire |
| **P3** | `10` | `808 Rim` | Woody TR-808 rimshot / claves |
| **P4** | `11` | `808 Clap` | Classic 4-tap TR-808 hand clap |
| **P5** | `4` | `808 Cowbell` | Iconic Denki Groove 540 Hz + 800 Hz cowbell |
| **P6** | `5` | `808 LoConga` | Warm TR-808 low conga / tom |
| **P8** | `7` | `808 CHH` | Crisp metallic 808 closed hi-hat (choke group with P12) |
| **P12** | `3` | `808 OHH` | Shimmering 808 open hi-hat (choked by P8) |

### 5. Step 4: 90s Rave FX Kit (`sd_root/sampler/kits/90s_RaveFX.ktkit`, 48 kHz mono PCM16, ~361 KiB PSRAM)
Loadable via `BEAT` → `MENU → BEAT KIT → Load Beat Kit → 90s_RaveFX`:

1. **P1** (`8`): `OrchHit Lng` — Dramatic stacked minor-chord orchestra hit (long)
2. **P2** (`9`): `OrchHit Sht` — Punchy short orchestra stab
3. **P3** (`10`): `Rave Stab` — Classic 90s warehouse detuned minor-7th chord stab
4. **P4** (`11`): `Hype Shout` — Formant-synthesized energetic `"HEY!"` rave vocal burst
5. **P5** (`4`): `Rave Siren` — Warehouse dub pitch-modulated siren
6. **P6** (`5`): `Uplifter` — Resonant bandpass white-noise uplifter sweep
7. **P7** (`6`): `Laser Zap` — Punchy retro techno laser zap
8. **P8** (`7`): `Sub Drop` — Massive club sub-bass drop (110 Hz → 34 Hz)

Individual auditionable WAV files are also generated under `wav/tr909/`, `wav/tb303/`, `wav/ep90s/`, `wav/tr808/`, and `wav/ravefx/`.

## How to Deploy to KANTAN Play core (2 Easy Methods)

> **Important**: KANTAN Sampler's hardware selectors scan `/sampler/kits/` and `/sampler/samples/` flat (non-recursively). Keep `.ktkit` directly inside `/sampler/kits/` and `.ktsynth` directly inside `/sampler/samples/`.

### Method A: microSD Card Copy (Fastest)
1. Copy the contents of `assets/90s_techno_pack/sd_root/sampler/` directly into `/sampler/` on the KANTAN Play core microSD card:
   - `sd_root/sampler/kits/*.ktkit` → `/sampler/kits/` (`90s_TR909.ktkit`, `90s_TR808.ktkit`, `90s_RaveFX.ktkit`)
   - `sd_root/sampler/samples/*.ktsynth` → `/sampler/samples/` (`TB303_01..05`, `EP_01..04`)
2. Re-insert the microSD card and power on KANTAN Play core.

### Method B: Wi-Fi File Editor (No SD Card Removal Needed)
1. On KANTAN Play core, open **MENU → File Editor** and connect via browser (ESP-NOW auto-suspends cleanly during File Editor and auto-resumes when closed; closing File Editor also reloads the isolated 90s PSRAM banks immediately).
2. Upload:
   - **Kits** tab (`/sampler/kits`): `90s_TR909.ktkit`, `90s_TR808.ktkit`, `90s_RaveFX.ktkit`
   - **Samples** tab (`/sampler/samples`): `TB303_01_Normal.ktsynth` .. `TB303_05_Dist.ktsynth` and `EP_01_Rhodes.ktsynth` .. `EP_04_JD800Bell.ktsynth`.

## How to Play on KANTAN Play core
- **Cross-Page Seamless Jam**: Toggle grooves/layers ON in `TR-909`, `TB-303`, or `EP/90s`, then turn `ENC2` to any other page — toggled layers keep playing in sync in the background! Press `Fn1` (Stop) on any page to cleanly stop all active layers.
- **`TR-909` Page**: 12-button Live Groove Matrix (bottom 4 toggle grooves, middle 4 hold fills, top 4 one-shot punches; `Fn3` toggles `FREE:ON` 12-pad hits).
- **`TB-303` Page**: 11+1 Marc Rebillet Acid Looper (`Pad 11` ALL MUTE / DROP! RESTORE, `Fn2` short tap tone cycle / long press Auto-Filter `[FLT]`, `Fn3` `FREE:ON` Legato Slide, `SIDE_1`/`SIDE_2` 8 acid patterns).
- **`EP/90s` Page**: Top/middle 8 buttons = funky minor-9th EP/90s synth (`Fn2` cycles `RHODES` → `M1 PIANO` → `JUNO` → `JD800`, `Fn3` toggles Toggle-Layer vs `FREE:ON` live keyboard), bottom 4 buttons = instant TR-808 Boom Kick / Snare+Clap / Hi-Hat / Cowbell toggles (with automatic TR-909 fallback if `90s_TR808.ktkit` is not yet uploaded).
