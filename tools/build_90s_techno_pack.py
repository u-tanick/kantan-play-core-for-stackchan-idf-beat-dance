#!/usr/bin/env python3
"""Reproducible DSP generator for the Kanpure-chan 90s Techno Initial Pack (Step 3).

Synthesizes rights-clean 90s Techno / Big Beat / Rave sounds honoring the 4-Artist DNA
(Chemical Brothers / Underworld / Denki Groove / Marc Rebillet) and packages them into
native KANTAN Sampler 0.9.36 formats ready for microSD or Wi-Fi File Editor upload:

  1. TR-909 Drum Kit (8 sounds @ 48 kHz mono PCM16) -> sd_root/sampler/kits/90s_TR909.ktkit
  2. TB-303 Acid Synth Set (5 sounds @ 32 kHz mono PCM16, root C3) ->
     sd_root/sampler/samples/TB303_01_Normal.ktsynth .. TB303_05_Dist.ktsynth

Zero external dependencies (Python 3 standard library only). Deterministic seeded PRNG.
"""

from __future__ import annotations

import argparse
import array
import binascii
import json
import math
import random
import struct
import sys
import wave
import zlib
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import build_ktsynth  # noqa: E402
from migrate_ktsynth_v2 import chunks as kts_chunks  # noqa: E402
import test_ktkit_format as ktkit_fmt  # noqa: E402

TWO_PI = 2.0 * math.pi
BEAT_POOL_BUDGET_BYTES = 1536 * 1024
DEFAULT_OUT_DIR = REPO_ROOT / "assets" / "90s_techno_pack"


# ---------------------------------------------------------------------------
# Basic DSP helpers (pure stdlib, fast, deterministic)
# ---------------------------------------------------------------------------

def remove_dc(samples: list[float]) -> list[float]:
    if not samples:
        return samples
    mean = sum(samples) / len(samples)
    return [x - mean for x in samples]


def trim_leading_silence(samples: list[float], threshold: float = 0.008) -> list[float]:
    for idx, val in enumerate(samples):
        if abs(val) >= threshold:
            return samples[idx:]
    return samples


def apply_tail_fade(samples: list[float], fade_frames: int) -> list[float]:
    n = len(samples)
    if fade_frames <= 0 or n == 0:
        return samples
    k = min(fade_frames, n)
    start = n - k
    for i in range(k):
        # Smooth cosine fade to exact zero
        gain = 0.5 * (1.0 + math.cos(math.pi * (i + 1) / k))
        samples[start + i] *= gain
    return samples


def normalize_to_pcm16(samples: list[float], peak_target: float = 0.92) -> bytes:
    if not samples:
        return b""
    peak = max(abs(x) for x in samples)
    scale = (peak_target * 32767.0 / peak) if peak > 1e-9 else 0.0
    pcm = array.array("h")
    for x in samples:
        v = int(round(x * scale))
        if v > 32767:
            v = 32767
        elif v < -32768:
            v = -32768
        pcm.append(v)
    if sys.byteorder != "little":
        pcm.byteswap()
    return pcm.tobytes()


def write_wav_pcm16(path: Path, pcm_bytes: bytes, sample_rate: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(pcm_bytes)


def biquad_filter(samples: list[float], sr: float, kind: str, freq: float, q: float) -> list[float]:
    w0 = TWO_PI * min(max(freq, 20.0), sr * 0.45) / sr
    cw = math.cos(w0)
    sw = math.sin(w0)
    alpha = sw / (2.0 * max(q, 0.1))

    if kind == "lpf":
        b0 = (1.0 - cw) * 0.5
        b1 = 1.0 - cw
        b2 = (1.0 - cw) * 0.5
    elif kind == "hpf":
        b0 = (1.0 + cw) * 0.5
        b1 = -(1.0 + cw)
        b2 = (1.0 + cw) * 0.5
    elif kind == "bpf":
        b0 = alpha
        b1 = 0.0
        b2 = -alpha
    else:
        raise ValueError(f"Unknown biquad kind: {kind}")

    a0 = 1.0 + alpha
    a1 = -2.0 * cw
    a2 = 1.0 - alpha

    b0 /= a0
    b1 /= a0
    b2 /= a0
    a1 /= a0
    a2 /= a0

    out = [0.0] * len(samples)
    x1 = x2 = y1 = y2 = 0.0
    for i, x0 in enumerate(samples):
        y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        out[i] = y0
        x2, x1 = x1, x0
        y2, y1 = y1, y0
    return out


# ---------------------------------------------------------------------------
# PART A: TR-909 Drum Kit Synthesis (8 curated sounds @ 48 kHz mono PCM16)
# ---------------------------------------------------------------------------

def synth_909_kick(sr: int = 48000, distorted: bool = False) -> bytes:
    """Classic TR-909 Kick (standard punch OR heavy Chemical Brothers Big Beat overdrive)."""
    rng = random.Random(90902 if distorted else 90901)
    dur = 0.42 if distorted else 0.38
    n = int(sr * dur)
    out = [0.0] * n
    phase = 0.0
    click_phase = 0.0

    for i in range(n):
        t = i / sr
        if distorted:
            freq = 46.0 + 225.0 * math.exp(-t / 0.0135) + 150.0 * math.exp(-t / 0.0024)
            body_env = math.exp(-t / 0.165)
        else:
            freq = 48.0 + 190.0 * math.exp(-t / 0.0115) + 100.0 * math.exp(-t / 0.0026)
            body_env = math.exp(-t / 0.145)

        phase += TWO_PI * freq / sr
        body = math.sin(phase) * body_env

        # Classic 909 beater click transient (0..5 ms)
        click_phase += TWO_PI * (2200.0 + 1200.0 * math.exp(-t / 0.0015)) / sr
        click_env = math.exp(-t / 0.0018)
        click = (0.55 * math.sin(click_phase) + 0.45 * rng.uniform(-1.0, 1.0)) * click_env

        if distorted:
            raw = 1.05 * body + 0.55 * click
            # Asymmetric Big Beat overdrive pedal saturation
            driven = math.tanh(3.9 * raw + 0.30 * raw * raw)
            out[i] = driven
        else:
            raw = 1.0 * body + 0.38 * click
            out[i] = math.tanh(1.55 * raw)

    if distorted:
        # Warm analog cabinet roll-off so distortion stays fat and speaker-safe
        out = biquad_filter(out, sr, "lpf", 4800.0, 0.72)

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.01)
    out = apply_tail_fade(out, int(sr * 0.015))
    return normalize_to_pcm16(out, 0.94)


def synth_909_snare(sr: int = 48000) -> bytes:
    """TR-909 Snare: dual pitched triangle/sine drum shells + crisp snappy noise."""
    rng = random.Random(90903)
    n = int(sr * 0.28)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    noise_hp = biquad_filter(noise, sr, "hpf", 1750.0, 0.75)
    noise_air = biquad_filter(noise, sr, "bpf", 4200.0, 1.1)

    out = [0.0] * n
    p1 = p2 = 0.0
    for i in range(n):
        t = i / sr
        f1 = 182.0 + 55.0 * math.exp(-t / 0.008)
        f2 = 332.0 + 70.0 * math.exp(-t / 0.006)
        p1 += TWO_PI * f1 / sr
        p2 += TWO_PI * f2 / sr

        tone_env = math.exp(-t / 0.052)
        tone = (0.65 * math.sin(p1) + 0.35 * math.sin(p2)) * tone_env
        snappy_env = math.exp(-t / 0.095)
        snappy = (0.72 * noise_hp[i] + 0.45 * noise_air[i]) * snappy_env
        crack = rng.uniform(-1.0, 1.0) * math.exp(-t / 0.0014) * 0.45
        out[i] = math.tanh(1.75 * (0.95 * tone + 0.90 * snappy + crack))

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.01)
    out = apply_tail_fade(out, int(sr * 0.012))
    return normalize_to_pcm16(out, 0.95)


def synth_909_clap(sr: int = 48000) -> bytes:
    """Classic TR-909 Hand Clap: 3 staggered micro-bursts + diffused reverb tail."""
    rng = random.Random(90904)
    n = int(sr * 0.32)
    raw_noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    bp_mid = biquad_filter(raw_noise, sr, "bpf", 1220.0, 1.45)
    bp_hi = biquad_filter(raw_noise, sr, "bpf", 2650.0, 1.2)

    out = [0.0] * n
    taps = (0.0, 0.0105, 0.0210)
    for i in range(n):
        t = i / sr
        env = 0.0
        for tap in taps:
            if t >= tap:
                dt = t - tap
                if dt < 0.0105:
                    env = max(env, math.exp(-dt / 0.0036))
        if t >= 0.0310:
            env = max(env, 0.82 * math.exp(-(t - 0.0310) / 0.075))
        sig = (1.25 * bp_mid[i] + 0.65 * bp_hi[i]) * env
        out[i] = math.tanh(2.25 * sig)

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.01)
    out = apply_tail_fade(out, int(sr * 0.015))
    return normalize_to_pcm16(out, 0.95)


def synth_909_hihat(sr: int = 48000, is_open: bool = False) -> bytes:
    """TR-909 Hi-Hat (Closed or driving Underworld Open): 6 metallic square oscillators + sizzle."""
    rng = random.Random(90906 if is_open else 90905)
    dur = 0.42 if is_open else 0.085
    decay = 0.165 if is_open else 0.022
    n = int(sr * dur)

    # Classic Roland 6-oscillator inharmonic cluster scaled into crisp cymbal shimmer band
    freqs = (862.3, 1278.5, 1552.3, 2195.4, 2268.0, 3360.0)
    phases = [0.0] * len(freqs)
    metal = [0.0] * n
    for i in range(n):
        acc = 0.0
        for k, f in enumerate(freqs):
            phases[k] += TWO_PI * f / sr
            acc += 1.0 if math.sin(phases[k]) >= 0.0 else -1.0
        metal[i] = (acc / len(freqs)) * 0.58 + rng.uniform(-1.0, 1.0) * 0.42

    hp_cut = 5800.0 if is_open else 6800.0
    bright = biquad_filter(metal, sr, "hpf", hp_cut, 0.85)
    shimmer = biquad_filter(metal, sr, "bpf", 9800.0, 1.1)

    out = [0.0] * n
    for i in range(n):
        t = i / sr
        env = math.exp(-t / decay)
        if not is_open:
            # Extra snap on closed hat transient
            env = 0.78 * env + 0.22 * math.exp(-t / 0.004)
        out[i] = math.tanh(1.95 * (0.78 * bright[i] + 0.58 * shimmer[i]) * env)

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.008)
    out = apply_tail_fade(out, int(sr * (0.028 if is_open else 0.008)))
    return normalize_to_pcm16(out, 0.94)


def synth_909_ride(sr: int = 48000) -> bytes:
    """Bright 90s Techno TR-909 Ride Cymbal: metallic bell partials + shimmering wash."""
    rng = random.Random(90907)
    n = int(sr * 0.72)
    partials = (
        (2840.0, 0.24, 0.22),
        (3415.0, 0.20, 0.26),
        (4920.0, 0.18, 0.30),
        (6340.0, 0.14, 0.32),
        (7890.0, 0.11, 0.25),
    )
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    wash = biquad_filter(noise, sr, "hpf", 4600.0, 0.8)
    ping = biquad_filter(noise, sr, "bpf", 3200.0, 2.2)

    out = [0.0] * n
    for i in range(n):
        t = i / sr
        bell = 0.0
        for f, amp, tau in partials:
            bell += amp * math.sin(TWO_PI * f * t) * math.exp(-t / tau)
        stick = ping[i] * math.exp(-t / 0.007) * 0.75
        tail = wash[i] * math.exp(-t / 0.26) * 0.55
        out[i] = math.tanh(1.70 * (bell + stick + tail))

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.008)
    out = apply_tail_fade(out, int(sr * 0.040))
    return normalize_to_pcm16(out, 0.94)


def synth_909_rim(sr: int = 48000) -> bytes:
    """Snappy TR-909 Rimshot / Techno accent: dual resonant knock + crisp transient."""
    rng = random.Random(90908)
    n = int(sr * 0.11)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        k1 = math.sin(TWO_PI * 468.0 * t) * math.exp(-t / 0.016)
        k2 = math.sin(TWO_PI * 1685.0 * t) * math.exp(-t / 0.011)
        k3 = math.sin(TWO_PI * 3180.0 * t) * math.exp(-t / 0.005)
        click = rng.uniform(-1.0, 1.0) * math.exp(-t / 0.0012) * 0.45
        out[i] = math.tanh(2.05 * (0.72 * k1 + 0.65 * k2 + 0.35 * k3 + click))

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.01)
    out = apply_tail_fade(out, int(sr * 0.008))
    return normalize_to_pcm16(out, 0.95)


# ---------------------------------------------------------------------------
# PART B: TB-303 Acid Synth Synthesis (5 variations @ 32 kHz mono PCM16, C3)
# ---------------------------------------------------------------------------

def synth_tb303_tone(
    *,
    sr: int = 32000,
    root_note: int = 48,
    base_cutoff_hz: float,
    env_cutoff_hz: float,
    env_decay_s: float,
    resonance_k: float,
    drive: float,
    square_mix: float = 0.0,
    dist_mode: bool = False,
    staccato: bool = False,
) -> tuple[bytes, dict]:
    """2x-oversampled 4-pole diode-ladder resonant TB-303 synthesis tuned to C3 (MIDI 48)."""
    f0 = 440.0 * (2.0 ** ((root_note - 69) / 12.0))  # C3 = 130.81278265 Hz
    # Exact 8-cycle sustain loop at 32 kHz: 8 * (32000 / 130.81278) = 1956.995 -> 1957 frames
    loop_cycles = 8
    loop_frames = int(round(loop_cycles * sr / f0))  # 1957 frames (~61.16 ms)
    total_frames = int(sr * 0.30) if staccato else (18523 + loop_frames)  # 20480 frames (~0.64 s)
    loop_start = 0 if staccato else (total_frames - loop_frames)
    loop_end = 0 if staccato else total_frames

    # Synthesize at 2x oversampling (64 kHz) for crisp, stable high-resonance ladder filter
    os_sr = sr * 2
    os_n = total_frames * 2
    os_out = [0.0] * os_n

    # 4-pole ladder state
    s1 = s2 = s3 = s4 = 0.0
    phase = 0.0
    # Warm-up 1 cycle silently at initial filter state? No — start on attack transient!
    # Use phase=0.25 so sample 0 starts cleanly with immediate energy and zero leading silence.
    phase = 0.15

    # Freeze filter envelope cleanly before loop_start so the sustain loop is 100% periodic
    loop_start_t = (loop_start / sr) if not staccato else 10.0

    for i in range(os_n):
        t = i / os_sr
        phase += f0 / os_sr
        if phase >= 1.0:
            phase -= 1.0

        # Band-limited-ish PolyBLEP sawtooth + optional 303 square blend
        dt = f0 / os_sr
        saw = 2.0 * phase - 1.0
        if phase < dt:
            u = phase / dt
            saw -= (u + u - u * u - 1.0)
        elif phase > 1.0 - dt:
            u = (phase - 1.0) / dt
            saw -= (u * u + u + u + 1.0)

        if square_mix > 0.0:
            sq = 1.0 if phase < 0.48 else -1.0
            osc = (1.0 - square_mix) * saw + square_mix * sq
        else:
            osc = saw

        # Authentic TB-303 exponential filter envelope (clamped to steady-state in loop zone)
        if not staccato and t >= loop_start_t - 0.030:
            env = 0.0
        else:
            env = math.exp(-t / env_decay_s)
            if not staccato and t > loop_start_t - 0.080:
                # Smoothly taper remaining filter env tail to 0 before loop_start
                blend = max(0.0, (loop_start_t - 0.030 - t) / 0.050)
                env *= blend

        fc = min(base_cutoff_hz + env_cutoff_hz * env, os_sr * 0.36)
        g = math.tan(math.pi * fc / os_sr)
        g_norm = g / (1.0 + g)

        # Diode-ladder feedback with soft saturation inside feedback path (classic 303 squelch)
        fb = resonance_k * math.tanh(s4 * 1.15)
        u_in = math.tanh((osc - fb) * (1.05 + 0.12 * resonance_k))

        v1 = (u_in - s1) * g_norm
        y1 = v1 + s1
        s1 = y1 + v1

        v2 = (y1 - s2) * g_norm
        y2 = v2 + s2
        s2 = y2 + v2

        v3 = (y2 - s3) * g_norm
        y3 = v3 + s3
        s3 = y3 + v3

        v4 = (y3 - s4) * g_norm
        y4 = v4 + s4
        s4 = y4 + v4

        # Gain compensation for ladder resonance bass drop + analog drive
        sig = y4 * (1.0 + 0.38 * resonance_k)
        if dist_mode:
            # Chemical Brothers asymmetric acid overdrive pedal + symmetric ceiling
            x = sig * drive
            asym = math.tanh(x + 0.32 * x * x)
            sig = math.tanh(1.45 * (asym - 0.12))
        else:
            sig = math.tanh(sig * drive)

        if staccato:
            sig *= math.exp(-t / 0.082)

        os_out[i] = sig

    # Simple 2-tap averaging decimation (64 kHz -> 32 kHz)
    samples = [0.5 * (os_out[2 * i] + os_out[2 * i + 1]) for i in range(total_frames)]

    if dist_mode:
        # Warm post-distortion cabinet tame + tight soft limiter for fat Big Beat growl
        samples = biquad_filter(samples, sr, "hpf", 55.0, 0.70)
        samples = biquad_filter(samples, sr, "lpf", 6200.0, 0.78)
        samples = remove_dc(samples)
        samples = [math.tanh(1.65 * x) for x in samples]

    samples = remove_dc(samples)
    if staccato:
        samples = apply_tail_fade(samples, int(sr * 0.012))
    else:
        # Bake seamless Hann pre-loop crossfade so wrap loop_end-1 -> loop_start is clickless
        xf = min(192, loop_frames // 4, loop_start)
        for i in range(xf):
            w = 0.5 * (1.0 - math.cos(math.pi * (i + 1) / (xf + 1)))
            samples[loop_end - xf + i] = (
                (1.0 - w) * samples[loop_end - xf + i]
                + w * samples[loop_start - xf + i]
            )

    pcm_bytes = normalize_to_pcm16(samples, 0.90)
    meta = {
        "sampleRate": sr,
        "frames": len(samples),
        "rootNote": root_note,
        "loopStartFrame": loop_start,
        "loopEndFrame": loop_end,
        "loopCrossfadeFrames": 0 if staccato else 128,
        "sustainMode": "off" if staccato else "loop",
    }
    return pcm_bytes, meta


# ---------------------------------------------------------------------------
# Packaging & Strict Format Verification (matching firmware C++ byte-for-byte)
# ---------------------------------------------------------------------------

def display_order_to_pad(order: int) -> int:
    """Exact mirror of sampler_app.cpp display_order_to_pad(order)."""
    return (2 - order // 4) * 4 + (order % 4)


def verify_ktsynth_strict(blob: bytes) -> dict:
    """Strict Python mirror of sampler_ktsynth.hpp::parse_ktsynth()."""
    if len(blob) < 44 or len(blob) > 2 * 1024 * 1024:
        raise ValueError("KTS2 size out of bounds")
    parts = dict(kts_chunks(blob))
    if b"fmt " not in parts or b"KNTN" not in parts or b"data" not in parts:
        raise ValueError("KTS2 missing required RIFF chunks")
    audio_fmt, ch, rate, _br, _ba, bps = struct.unpack_from("<HHIIHH", parts[b"fmt "], 0)
    if audio_fmt != 1 or ch != 1 or bps != 16 or not (8000 <= rate <= 48000):
        raise ValueError("KTS2 invalid fmt chunk")
    meta = parts[b"KNTN"]
    pcm0 = parts[b"data"]
    if len(meta) < 128 or meta[:4] != b"KTS2":
        raise ValueError("KTS2 bad magic/header")
    ver, minor, hbytes, nbytes, _res, stored_crc, lcnt = struct.unpack_from("<HHHHIIB", meta, 4)
    if ver != 2 or minor != 1 or hbytes < 128 or nbytes > 63 or lcnt not in (1, 2):
        raise ValueError("KTS2 bad header fields")
    # Zero CRC field [16:20] and verify CRC32 across KNTN + PCM
    meta_zero = bytearray(meta)
    meta_zero[16:20] = b"\x00\x00\x00\x00"
    crc = binascii.crc32(meta_zero)
    crc = binascii.crc32(pcm0, crc)
    if b"KT2D" in parts:
        crc = binascii.crc32(parts[b"KT2D"], crc)
    if (crc & 0xFFFFFFFF) != stored_crc:
        raise ValueError("KTS2 CRC32 mismatch")
    l0 = struct.unpack_from("<7IHHhHBBBB4H", meta, 24)
    l_rate, l_frames, start, end, lstart, lend, xfade = l0[0:7]
    if l_rate != rate or l_frames != len(pcm0) // 2 or not (0 <= start < end <= l_frames):
        raise ValueError("KTS2 layer 0 frame/rate mismatch")
    sustain = l0[12]
    if sustain == 1:
        if not (start <= lstart < lend <= end) or xfade > (lend - lstart) // 4:
            raise ValueError("KTS2 invalid sustain loop")
    return {
        "name": meta[hbytes:hbytes + nbytes].decode("utf-8"),
        "rate": l_rate,
        "frames": l_frames,
        "sustain": sustain,
        "gain_q8": l0[10],
        "root": l0[11],
        "bytes": len(blob),
    }


def pcm_stats(pcm_bytes: bytes) -> tuple[int, float, int]:
    samples = struct.unpack(f"<{len(pcm_bytes) // 2}h", pcm_bytes)
    peak = max(abs(x) for x in samples)
    rms = math.sqrt(sum(x * x for x in samples) / len(samples))
    # Count leading near-silent samples (< 1% FS)
    lead_silent = 0
    for x in samples:
        if abs(x) >= 320:
            break
        lead_silent += 1
    return peak, rms, lead_silent


def build_pack(out_dir: Path, verify: bool = True) -> dict:
    wav_909_dir = out_dir / "wav" / "tr909"
    wav_303_dir = out_dir / "wav" / "tb303"
    sd_kits_dir = out_dir / "sd_root" / "sampler" / "kits"
    sd_samples_dir = out_dir / "sd_root" / "sampler" / "samples"
    for d in (wav_909_dir, wav_303_dir, sd_kits_dir, sd_samples_dir):
        d.mkdir(parents=True, exist_ok=True)

    # 1. Build TR-909 Drum Kit (8 curated sounds mapped to canonical KANTAN Sampler BEAT pads)
    #    Display Pad = order + 1; internalPad = display_order_to_pad(order)
    tr909_specs = [
        # (asset_id, order, pad_label, file_stem, volume_q8, choke, synth_fn)
        (1, 0,  "909 Kick",     "01_909_Kick",     320, False, lambda: synth_909_kick(48000, False)),
        (2, 4,  "909 KickDist", "02_909_KickDist", 330, False, lambda: synth_909_kick(48000, True)),
        (3, 1,  "909 Snare",    "03_909_Snare",    305, False, lambda: synth_909_snare(48000)),
        (4, 3,  "909 Clap",     "04_909_Clap",     305, False, lambda: synth_909_clap(48000)),
        (5, 7,  "909 CHH",      "05_909_CHH",      250, True,  lambda: synth_909_hihat(48000, False)),
        (6, 11, "909 OHH",      "06_909_OHH",      260, True,  lambda: synth_909_hihat(48000, True)),
        (7, 10, "909 Ride",     "07_909_Ride",     240, False, lambda: synth_909_ride(48000)),
        (8, 2,  "909 Rim",      "08_909_Rim",      275, False, lambda: synth_909_rim(48000)),
    ]

    beat_pads_manifest = []
    beat_assets = []
    tr909_report = []
    total_909_pcm = 0

    for asset_id, order, name, stem, vol_q8, choke, fn in tr909_specs:
        pcm = fn()
        frames = len(pcm) // 2
        total_909_pcm += len(pcm)
        wav_path = wav_909_dir / f"{stem}.wav"
        write_wav_pcm16(wav_path, pcm, 48000)

        internal_pad = display_order_to_pad(order)
        beat_assets.append((asset_id, pcm, 48000, frames))
        beat_pads_manifest.append({
            "internalPad": internal_pad,
            "name": name,
            "assetId": asset_id,
            "volume": vol_q8,
            "pitch": 256,
            "overlap": not choke,
            "start": 0,
            "end": frames,
            "reverse": False,
            "hold": False,
            "choke": choke,
            "loop": False,
            "loopWholeSample": False,
            "loopGridHalfSteps": 8,
        })
        peak, rms, lead_sil = pcm_stats(pcm)
        tr909_report.append({
            "pad": f"P{order + 1}",
            "internalPad": internal_pad,
            "name": name,
            "frames": frames,
            "ms": round(frames * 1000.0 / 48000.0, 1),
            "bytes": len(pcm),
            "peak": peak,
            "rms": round(rms, 1),
            "leadSilent": lead_sil,
        })

    beat_manifest = {
        "formatVersion": 1,
        "kind": "beat-kit",
        "drumKit": "dance",
        "pads": beat_pads_manifest,
    }
    ktkit_blob = ktkit_fmt.build_package(2, beat_manifest, beat_assets)
    ktkit_path = sd_kits_dir / "90s_TR909.ktkit"
    ktkit_path.write_bytes(ktkit_blob)

    if verify:
        parsed_manifest, parsed_assets = ktkit_fmt.parse_package(
            ktkit_blob, expected_kind=2, budget=BEAT_POOL_BUDGET_BYTES
        )
        assert parsed_manifest["kind"] == "beat-kit"
        assert len(parsed_assets) == 8
        used_pads = [p["internalPad"] for p in parsed_manifest["pads"]]
        assert len(used_pads) == len(set(used_pads)) == 8

    # 2. Build TB-303 Acid Synth Set (5 sounds -> native KTS2 .ktsynth via tools/build_ktsynth.py)
    tb303_specs = [
        {
            "stem": "TB303_01_Normal",
            "name": "TB303 Normal",
            "synth": dict(base_cutoff_hz=240.0, env_cutoff_hz=920.0, env_decay_s=0.110,
                          resonance_k=1.65, drive=1.35, square_mix=0.0, dist_mode=False, staccato=False),
            "env": dict(attackMs=1, holdMs=0, decayMs=950, sustainLevelQ15=19000, releaseMs=85, defaultGainQ8=195),
        },
        {
            "stem": "TB303_02_AcidMid",
            "name": "TB303 AcidMid",
            "synth": dict(base_cutoff_hz=310.0, env_cutoff_hz=3400.0, env_decay_s=0.135,
                          resonance_k=3.15, drive=2.00, square_mix=0.12, dist_mode=False, staccato=False),
            "env": dict(attackMs=1, holdMs=0, decayMs=850, sustainLevelQ15=17500, releaseMs=75, defaultGainQ8=165),
        },
        {
            "stem": "TB303_03_Scream",
            "name": "TB303 Scream",
            "synth": dict(base_cutoff_hz=880.0, env_cutoff_hz=5600.0, env_decay_s=0.170,
                          resonance_k=3.55, drive=2.40, square_mix=0.28, dist_mode=False, staccato=False),
            "env": dict(attackMs=1, holdMs=0, decayMs=1200, sustainLevelQ15=24500, releaseMs=100, defaultGainQ8=145),
        },
        {
            "stem": "TB303_04_Accent",
            "name": "TB303 Accent",
            "synth": dict(base_cutoff_hz=200.0, env_cutoff_hz=5200.0, env_decay_s=0.048,
                          resonance_k=3.25, drive=2.30, square_mix=0.15, dist_mode=False, staccato=True),
            "env": dict(attackMs=0, holdMs=0, decayMs=240, sustainLevelQ15=0, releaseMs=40, defaultGainQ8=256),
        },
        {
            "stem": "TB303_05_Dist",
            "name": "TB303 Dist",
            "synth": dict(base_cutoff_hz=360.0, env_cutoff_hz=4200.0, env_decay_s=0.140,
                          resonance_k=3.30, drive=4.60, square_mix=0.22, dist_mode=True, staccato=False),
            "env": dict(attackMs=1, holdMs=0, decayMs=950, sustainLevelQ15=21000, releaseMs=70, defaultGainQ8=145),
        },
    ]

    tb303_report = []
    for spec in tb303_specs:
        stem = spec["stem"]
        pcm, meta = synth_tb303_tone(**spec["synth"])
        wav_path = wav_303_dir / f"{stem}.wav"
        write_wav_pcm16(wav_path, pcm, meta["sampleRate"])

        layer = {
            "wav": wav_path.name,
            "startFrame": 0,
            "endFrame": meta["frames"],
            "sustainMode": meta["sustainMode"],
            "rootNote": meta["rootNote"],
            "tuneCents": 0,
            **spec["env"],
        }
        if meta["sustainMode"] == "loop":
            layer["loopStartFrame"] = meta["loopStartFrame"]
            layer["loopEndFrame"] = meta["loopEndFrame"]
            layer["loopCrossfadeFrames"] = meta["loopCrossfadeFrames"]

        manifest = {"name": spec["name"], "layers": [layer]}
        manifest_path = wav_303_dir / f"{stem}.ktsynth.json"
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

        kts_blob = build_ktsynth.build(manifest_path)
        kts_path = sd_samples_dir / f"{stem}.ktsynth"
        kts_path.write_bytes(kts_blob)

        if verify:
            info = verify_ktsynth_strict(kts_blob)
            assert info["name"] == spec["name"]

        peak, rms, lead_sil = pcm_stats(pcm)
        eff_rms = round(rms * spec["env"]["defaultGainQ8"] / 256.0, 1)
        seam_delta = 0
        if meta["sustainMode"] == "loop":
            s_arr = struct.unpack(f"<{len(pcm) // 2}h", pcm)
            seam_delta = abs(s_arr[meta["loopEndFrame"] - 1] - s_arr[meta["loopStartFrame"]])
        tb303_report.append({
            "file": kts_path.name,
            "name": spec["name"],
            "frames": meta["frames"],
            "ms": round(meta["frames"] * 1000.0 / meta["sampleRate"], 1),
            "bytes": len(kts_blob),
            "sustain": meta["sustainMode"],
            "gainQ8": spec["env"]["defaultGainQ8"],
            "peak": peak,
            "rms": round(rms, 1),
            "effRms": eff_rms,
            "seamDelta": seam_delta,
            "leadSilent": lead_sil,
        })

    return {
        "ktkit_path": str(ktkit_path),
        "ktkit_bytes": len(ktkit_blob),
        "tr909_pcm_bytes": total_909_pcm,
        "tr909_budget_pct": round(total_909_pcm * 100.0 / BEAT_POOL_BUDGET_BYTES, 1),
        "tr909": tr909_report,
        "tb303": tb303_report,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description="Build Kanpure-chan 90s Techno Pack (TR-909 + TB-303)")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT_DIR, help="Output directory")
    parser.add_argument("--no-verify", action="store_true", help="Skip strict KTKIT/KTS2 verification")
    args = parser.parse_args()

    report = build_pack(args.out, verify=not args.no_verify)

    print("=== TR-909 Drum Kit (48 kHz mono PCM16 -> 90s_TR909.ktkit) ===")
    for item in report["tr909"]:
        print(
            f"  {item['pad']:3s} (slot {item['internalPad']:2d}) {item['name']:13s} "
            f"{item['ms']:5.1f} ms  {item['bytes']:6d} B  peak={item['peak']:5d} "
            f"rms={item['rms']:6.1f}  leadSil={item['leadSilent']}"
        )
    print(
        f"  -> {report['ktkit_path']} ({report['ktkit_bytes']:,} B, "
        f"PSRAM beat_pool={report['tr909_pcm_bytes']:,} B / 1,572,864 B = {report['tr909_budget_pct']}%)"
    )

    print("\n=== TB-303 Acid Synth Set (32 kHz mono PCM16, C3 -> KTS2 .ktsynth) ===")
    total_303 = 0
    for item in report["tb303"]:
        total_303 += item["bytes"]
        print(
            f"  {item['file']:26s} {item['ms']:5.1f} ms  {item['bytes']:6d} B  "
            f"sustain={item['sustain']:4s}  gainQ8={item['gainQ8']:3d}  "
            f"effRms={item['effRms']:6.1f}  seam={item['seamDelta']:4d}  leadSil={item['leadSilent']}"
        )
    print(f"  -> Total 5 TB-303 .ktsynth files: {total_303:,} B (only ~41 KiB resident in PSRAM per active synth part)")
    if not args.no_verify:
        print("\n[OK] Strict KTKIT v1 + KTS2 binary & CRC32 validation passed.")


if __name__ == "__main__":
    main()
