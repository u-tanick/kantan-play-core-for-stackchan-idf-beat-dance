#!/usr/bin/env python3
"""Create compact 48 kHz mono Pattern Beat assets from the raw drum sources."""

from pathlib import Path
import subprocess
import wave


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "docs" / "Sample_Sound"
DESTINATION = SOURCE / "Acoustic_Drums"

# Keep just enough of the sampled attack/body for a playable acoustic Kit.
# The 12-pad layout needs three toms plus a short crash and open hat, so none
# of these factory assets needs the long tails of the original recordings.
SOURCES = (
    ("Tom_Low_Acc.wav", "Tom_Low_Acoustic.wav", 460),
    ("Tom_Mid_Acc.wav", "Tom_Mid_Acoustic.wav", 450),
    ("Tom.wav", "Tom_High_Acoustic.wav", 260),
    ("Snare_Rim_Acc.wav", "Side_Stick_Acoustic.wav", 250),
    ("Crash.wav", "Crash_Acoustic.wav", 450),
    ("Ride_Acc.wav", "Ride_Acoustic.wav", 450),
    ("Saker.wav", "Shaker_Acoustic.wav", 80),
    ("Acoustic_Drums/HiHat_Open_Acoustic.wav", "HiHat_Open_Acoustic_Short.wav", 350),
    ("Acoustic_Drums/Cowbell_Acoustic.wav", "Cowbell_Acoustic_Short.wav", 280),
)


def convert(source_name: str, destination_name: str, milliseconds: int) -> None:
    source = SOURCE / source_name
    destination = DESTINATION / destination_name
    temporary = destination.with_suffix(".full.wav")
    subprocess.run(
        ["afconvert", str(source), "-o", str(temporary), "-f", "WAVE",
         "-d", "LEI16@48000", "-c", "1", "--no-filler"],
        check=True,
    )
    with wave.open(str(temporary), "rb") as decoded:
        frame_count = min(decoded.getnframes(), decoded.getframerate() * milliseconds // 1000)
        frames = decoded.readframes(frame_count)
        with wave.open(str(destination), "wb") as output:
            output.setnchannels(1)
            output.setsampwidth(2)
            output.setframerate(48000)
            output.writeframes(frames)
    temporary.unlink()


def main() -> None:
    DESTINATION.mkdir(exist_ok=True)
    for source, destination, milliseconds in SOURCES:
        convert(source, destination, milliseconds)


if __name__ == "__main__":
    main()
