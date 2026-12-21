# Chiptune Drums

Original 8-bit-style drum one-shots for KANTAN Sampler. The WAV files are
16-bit PCM, mono, 48 kHz, and use intentional 8-bit amplitude quantization and
11.025 kHz sample-and-hold to give them a compact chip-style character.

These sounds are embedded in the firmware for the **Chiptune**
Pattern Beat kit. Open the Beat page, then select **Beat > Select Kit >
Chiptune**. The existing Pattern, tempo, and loop length remain untouched.

They may also be copied to the SD card's `/sampler/samples/` folder and assigned
to regular Sampler Pads. Filenames start with the drum role and end with
`_Chip.wav`. The factory Beat kit uses `Tom_Chip.wav` at three tunings for
Tom Low, Tom Mid, and Tom High. It uses shared Shaker, Crash, and Ride sounds
for the corresponding GM pads.

The files are generated solely from the deterministic synthesis script at
`tools/generate_chiptune_drums.mjs`; rerun it to recreate the exact kit.
