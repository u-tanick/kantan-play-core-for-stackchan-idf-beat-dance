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
        out[i] = math.tanh(1.35 * (0.95 * tone + 0.85 * snappy + crack))

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.01)
    out = apply_tail_fade(out, int(sr * 0.012))
    return normalize_to_pcm16(out, 0.92)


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
        sig = (1.15 * bp_mid[i] + 0.55 * bp_hi[i]) * env
        out[i] = math.tanh(1.45 * sig)

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.01)
    out = apply_tail_fade(out, int(sr * 0.015))
    return normalize_to_pcm16(out, 0.92)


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
        out[i] = math.tanh(1.25 * (0.72 * bright[i] + 0.52 * shimmer[i]) * env)

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.008)
    out = apply_tail_fade(out, int(sr * (0.028 if is_open else 0.008)))
    return normalize_to_pcm16(out, 0.90)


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
        out[i] = math.tanh(1.2 * (bell + stick + tail))

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.008)
    out = apply_tail_fade(out, int(sr * 0.040))
    return normalize_to_pcm16(out, 0.90)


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
        out[i] = math.tanh(1.6 * (0.72 * k1 + 0.65 * k2 + 0.35 * k3 + click))

    out = remove_dc(out)
    out = trim_leading_silence(out, 0.01)
    out = apply_tail_fade(out, int(sr * 0.008))
    return normalize_to_pcm16(out, 0.92)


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
# PART C: Step 4 — 90s EP / Synth Presets (4 KTS2 .ktsynth @ 32 kHz, root C4)
# ---------------------------------------------------------------------------

def _bake_periodic_loop(samples: list[float], loop_start: int, loop_end: int) -> list[float]:
    loop_frames = loop_end - loop_start
    xf = min(192, loop_frames // 4, loop_start)
    for i in range(xf):
        w = 0.5 * (1.0 - math.cos(math.pi * (i + 1) / (xf + 1)))
        samples[loop_end - xf + i] = (
            (1.0 - w) * samples[loop_end - xf + i]
            + w * samples[loop_start - xf + i]
        )
    return samples


def synth_ep_rhodes(sr: int = 32000, root_note: int = 60) -> tuple[bytes, dict]:
    """Warm, bell-tine funky electric piano (Marc Rebillet Loop Daddy!)."""
    f0 = 440.0 * (2.0 ** ((root_note - 69) / 12.0))  # C4 = 261.6256 Hz
    loop_cycles = 16
    loop_frames = int(round(loop_cycles * sr / f0))  # ~1957 frames
    total_frames = 18523 + loop_frames  # ~0.64 s
    loop_start = total_frames - loop_frames
    loop_end = total_frames
    loop_t = loop_start / sr

    samples = [0.0] * total_frames
    for i in range(total_frames):
        t = i / sr
        t_eff = min(t, loop_t)
        # Warm fundamental + subtle bark 2nd/3rd + crisp Rhodes tine bell (7th/14th)
        env_bark = math.exp(-t_eff / 0.14) if t < loop_t - 0.03 else 0.0
        env_tine = math.exp(-t_eff / 0.038) if t < loop_t - 0.03 else 0.0
        if loop_t - 0.08 < t < loop_t - 0.03:
            fade = max(0.0, (loop_t - 0.03 - t) / 0.05)
            env_bark *= fade
            env_tine *= fade

        w = TWO_PI * f0 * t
        # Classic FM tine index decays quickly into glassy warm sine-dyad body
        fm_idx = 1.65 * env_tine + 0.18 * env_bark
        body = math.sin(w + fm_idx * math.sin(w * 1.0))
        second = 0.24 * (0.35 + 0.65 * env_bark) * math.sin(2.0 * w + 0.3)
        third = 0.09 * (0.20 + 0.80 * env_bark) * math.sin(3.0 * w)
        tine = (0.34 * math.sin(7.0 * w) + 0.16 * math.sin(14.0 * w)) * env_tine
        sig = math.tanh((body + second + third + tine) * 1.12)
        samples[i] = sig

    samples = biquad_filter(samples, sr, "lpf", 7200.0, 0.70)
    samples = remove_dc(samples)
    samples = _bake_periodic_loop(samples, loop_start, loop_end)
    pcm = normalize_to_pcm16(samples, 0.88)
    return pcm, {
        "sampleRate": sr,
        "frames": len(samples),
        "rootNote": root_note,
        "loopStartFrame": loop_start,
        "loopEndFrame": loop_end,
        "loopCrossfadeFrames": 128,
        "sustainMode": "loop",
    }


def synth_ep_m1_piano(sr: int = 32000, root_note: int = 60) -> tuple[bytes, dict]:
    """Punchy, bright, percussive 90s house/rave piano (Korg M1 / Underworld!)."""
    f0 = 440.0 * (2.0 ** ((root_note - 69) / 12.0))
    loop_cycles = 16
    loop_frames = int(round(loop_cycles * sr / f0))
    total_frames = 18523 + loop_frames
    loop_start = total_frames - loop_frames
    loop_end = total_frames
    loop_t = loop_start / sr

    rng = random.Random(40201)
    harmonics = [
        (1, 1.00, 0.60),
        (2, 0.68, 0.36),
        (3, 0.48, 0.24),
        (4, 0.34, 0.16),
        (5, 0.24, 0.11),
        (6, 0.18, 0.08),
        (7, 0.12, 0.055),
        (8, 0.09, 0.042),
    ]
    samples = [0.0] * total_frames
    for i in range(total_frames):
        t = i / sr
        fade = 1.0
        if t >= loop_t - 0.03:
            fade = 0.0
        elif t > loop_t - 0.08:
            fade = max(0.0, (loop_t - 0.03 - t) / 0.05)

        sig = 0.0
        w = TWO_PI * f0 * t
        for h, amp, dec in harmonics:
            # Keep fundamental + 2nd harmonic alive in sustain loop; upper brightness decays briskly
            sustain_floor = 0.32 if h == 1 else (0.14 if h == 2 else (0.06 if h == 3 else 0.0))
            env = sustain_floor + (1.0 - sustain_floor) * math.exp(-t / dec) * fade
            # Slight M1 bright metallic ping on attack
            sig += amp * env * math.sin(h * w + 0.15 * h)
        # Crisp wooden hammer thump transient (0..12ms)
        if t < 0.018:
            noise = rng.uniform(-1.0, 1.0)
            sig += (0.45 * noise + 0.35 * math.sin(TWO_PI * 1950.0 * t)) * math.exp(-t / 0.0045)
        samples[i] = math.tanh(sig * 0.72)

    samples = biquad_filter(samples, sr, "hpf", 95.0, 0.70)
    samples = biquad_filter(samples, sr, "lpf", 9500.0, 0.75)
    samples = remove_dc(samples)
    samples = _bake_periodic_loop(samples, loop_start, loop_end)
    pcm = normalize_to_pcm16(samples, 0.88)
    return pcm, {
        "sampleRate": sr,
        "frames": len(samples),
        "rootNote": root_note,
        "loopStartFrame": loop_start,
        "loopEndFrame": loop_end,
        "loopCrossfadeFrames": 128,
        "sustainMode": "loop",
    }


def synth_ep_juno_brass(sr: int = 32000, root_note: int = 60) -> tuple[bytes, dict]:
    """Warm detuned analog saw/sub + chorus poly brass/pad (Juno-106 / Underworld!)."""
    f0 = 440.0 * (2.0 ** ((root_note - 69) / 12.0))
    loop_cycles = 16
    loop_frames = int(round(loop_cycles * sr / f0))
    total_frames = 18523 + loop_frames
    loop_start = total_frames - loop_frames
    loop_end = total_frames
    loop_t = loop_start / sr

    # Exact integer-cycle harmonics for chorus warmth inside loop + subtle detune on attack
    samples = [0.0] * total_frames
    s1 = s2 = 0.0
    p0 = 0.10
    p1 = 0.37
    p2 = 0.71
    psub = 0.0
    for i in range(total_frames):
        t = i / sr
        env_fade = 1.0 if t < loop_t - 0.08 else max(0.0, (loop_t - 0.03 - t) / 0.05)
        if t >= loop_t - 0.03:
            env_fade = 0.0
        # Slight detune during brass attack settles smoothly to phase-locked chorus in sustain loop
        det = 0.0055 * env_fade
        p0 = (p0 + f0 / sr) % 1.0
        p1 = (p1 + (f0 * (1.0 + det)) / sr) % 1.0
        p2 = (p2 + (f0 * (1.0 - det)) / sr) % 1.0
        psub = (psub + (f0 * 0.5) / sr) % 1.0

        saw0 = 2.0 * p0 - 1.0
        saw1 = 2.0 * p1 - 1.0
        saw2 = 2.0 * p2 - 1.0
        sub = 1.0 if psub < 0.5 else -1.0
        osc = 0.42 * saw0 + 0.24 * saw1 + 0.24 * saw2 + 0.22 * sub

        # Classic Juno brass filter swell: quick open + warm settle
        f_env = (1.0 - math.exp(-t / 0.012)) * math.exp(-t / 0.24) * env_fade
        fc = min(720.0 + 3400.0 * f_env, sr * 0.40)
        g = math.tan(math.pi * fc / sr)
        gn = g / (1.0 + g)
        v1 = (osc - 0.22 * s2 - s1) * gn
        y1 = v1 + s1
        s1 = y1 + v1
        v2 = (y1 - s2) * gn
        y2 = v2 + s2
        s2 = y2 + v2
        samples[i] = math.tanh(y2 * 1.35)

    samples = biquad_filter(samples, sr, "hpf", 70.0, 0.70)
    samples = remove_dc(samples)
    samples = _bake_periodic_loop(samples, loop_start, loop_end)
    pcm = normalize_to_pcm16(samples, 0.88)
    return pcm, {
        "sampleRate": sr,
        "frames": len(samples),
        "rootNote": root_note,
        "loopStartFrame": loop_start,
        "loopEndFrame": loop_end,
        "loopCrossfadeFrames": 128,
        "sustainMode": "loop",
    }


def synth_ep_jd800_bell(sr: int = 32000, root_note: int = 60) -> tuple[bytes, dict]:
    """Sparkling digital Fantasia bell pad (JD-800 / Denki Groove Niji & Shangri-La!)."""
    f0 = 440.0 * (2.0 ** ((root_note - 69) / 12.0))
    loop_cycles = 16
    loop_frames = int(round(loop_cycles * sr / f0))
    total_frames = 18523 + loop_frames
    loop_start = total_frames - loop_frames
    loop_end = total_frames
    loop_t = loop_start / sr

    samples = [0.0] * total_frames
    for i in range(total_frames):
        t = i / sr
        fade = 1.0 if t < loop_t - 0.08 else max(0.0, (loop_t - 0.03 - t) / 0.05)
        if t >= loop_t - 0.03:
            fade = 0.0
        w = TWO_PI * f0 * t
        # Layer A: Sparkling crystalline bell attack (inharmonic shimmer partials)
        bell_env = math.exp(-t / 0.16) * fade
        bell = (
            0.48 * math.sin(2.0 * w + 1.2 * math.exp(-t / 0.06) * math.sin(4.0 * w))
            + 0.30 * math.sin(3.0 * w)
            + 0.22 * math.sin(5.42 * w)
            + 0.14 * math.sin(8.15 * w)
        ) * bell_env
        # Layer B: Lush airy Fantasia pad (fundamental + octave + sparkling 3rd/4th)
        pad_atk = min(1.0, t / 0.045)
        pad = (
            0.55 * math.sin(w)
            + 0.32 * math.sin(2.0 * w + 0.5)
            + 0.16 * math.sin(3.0 * w + 1.1)
            + 0.10 * math.sin(4.0 * w + 0.2)
        ) * (0.45 + 0.55 * pad_atk)
        samples[i] = math.tanh((bell + pad) * 0.92)

    samples = biquad_filter(samples, sr, "hpf", 110.0, 0.70)
    samples = remove_dc(samples)
    samples = _bake_periodic_loop(samples, loop_start, loop_end)
    pcm = normalize_to_pcm16(samples, 0.88)
    return pcm, {
        "sampleRate": sr,
        "frames": len(samples),
        "rootNote": root_note,
        "loopStartFrame": loop_start,
        "loopEndFrame": loop_end,
        "loopCrossfadeFrames": 128,
        "sustainMode": "loop",
    }


# ---------------------------------------------------------------------------
# PART D: Step 4 — TR-808 Drum Kit (8 sounds @ 48 kHz) & 90s Rave FX (8 sounds)
# ---------------------------------------------------------------------------

def synth_808_kick(sr: int = 48000) -> bytes:
    """Iconic long booming TR-808 sub kick."""
    n = int(sr * 0.62)
    samples = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        f = 46.0 + 96.0 * math.exp(-t / 0.018)
        phase += TWO_PI * f / sr
        env = math.exp(-t / 0.24)
        click = math.sin(TWO_PI * 1400.0 * t) * math.exp(-t / 0.0022) * 0.32
        samples[i] = math.tanh((math.sin(phase) * env + click) * 1.25)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.025)))
    return normalize_to_pcm16(samples, 0.92)


def synth_808_snare(sr: int = 48000) -> bytes:
    """Classic TR-808 snare: dual sine resonators + crisp high-passed snappy wire."""
    rng = random.Random(80802)
    n = int(sr * 0.24)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    snappy = biquad_filter(noise, sr, "hpf", 2400.0, 0.75)
    samples = [0.0] * n
    for i in range(n):
        t = i / sr
        body = (
            0.72 * math.sin(TWO_PI * 182.0 * t) * math.exp(-t / 0.055)
            + 0.45 * math.sin(TWO_PI * 332.0 * t) * math.exp(-t / 0.038)
        )
        wire = snappy[i] * math.exp(-t / 0.072) * 0.92
        samples[i] = math.tanh((body + wire) * 1.20)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.015)))
    return normalize_to_pcm16(samples, 0.90)


def synth_808_clap(sr: int = 48000) -> bytes:
    """Classic TR-808 4-tap metallic hand clap."""
    rng = random.Random(80803)
    n = int(sr * 0.26)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    bp = biquad_filter(noise, sr, "bpf", 1180.0, 1.35)
    samples = [0.0] * n
    taps = (0.0, 0.010, 0.020, 0.030)
    for i in range(n):
        t = i / sr
        env = 0.0
        for idx, onset in enumerate(taps):
            dt = t - onset
            if dt >= 0.0:
                dec = 0.068 if idx == 3 else 0.0085
                amp = 1.0 if idx == 3 else 0.95
                env += amp * math.exp(-dt / dec)
        samples[i] = math.tanh(bp[i] * env * 2.2)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.018)))
    return normalize_to_pcm16(samples, 0.88)


def synth_808_hihat(sr: int = 48000, is_open: bool = False) -> bytes:
    """TR-808 6-square Schmitt-trigger metallic hi-hat."""
    freqs = (205.3, 304.4, 369.6, 522.7, 540.0, 800.0)
    dur = 0.34 if is_open else 0.065
    dec = 0.13 if is_open else 0.018
    n = int(sr * dur)
    raw = [0.0] * n
    for i in range(n):
        t = i / sr
        s = 0.0
        for f in freqs:
            s += 1.0 if math.sin(TWO_PI * f * t) >= 0.0 else -1.0
        raw[i] = (s / 6.0) * math.exp(-t / dec)
    hp = biquad_filter(raw, sr, "hpf", 7200.0, 0.85)
    hp = biquad_filter(hp, sr, "bpf", 10200.0, 1.1)
    samples = remove_dc(apply_tail_fade(hp, int(sr * (0.025 if is_open else 0.006))))
    return normalize_to_pcm16(samples, 0.85)


def synth_808_cowbell(sr: int = 48000) -> bytes:
    """Iconic TR-808 Cowbell (Denki Groove signature 540 Hz + 800 Hz dual square)."""
    n = int(sr * 0.32)
    raw = [0.0] * n
    for i in range(n):
        t = i / sr
        sq1 = 1.0 if math.sin(TWO_PI * 540.0 * t) >= 0.0 else -1.0
        sq2 = 1.0 if math.sin(TWO_PI * 800.0 * t) >= 0.0 else -1.0
        env = 0.65 * math.exp(-t / 0.018) + 0.55 * math.exp(-t / 0.115)
        raw[i] = (0.55 * sq1 + 0.45 * sq2) * env
    bp = biquad_filter(raw, sr, "bpf", 760.0, 2.2)
    samples = [math.tanh(x * 2.4) for x in bp]
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.015)))
    return normalize_to_pcm16(samples, 0.90)


def synth_808_conga(sr: int = 48000) -> bytes:
    """Warm TR-808 Low Conga / Tom."""
    n = int(sr * 0.28)
    samples = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        f = 114.0 + 58.0 * math.exp(-t / 0.022)
        phase += TWO_PI * f / sr
        env = math.exp(-t / 0.088)
        samples[i] = math.tanh(math.sin(phase) * env * 1.18)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.015)))
    return normalize_to_pcm16(samples, 0.90)


def synth_808_rim(sr: int = 48000) -> bytes:
    """Classic TR-808 woody Rimshot / Claves."""
    n = int(sr * 0.075)
    samples = [0.0] * n
    for i in range(n):
        t = i / sr
        s = (
            0.72 * math.sin(TWO_PI * 1680.0 * t) * math.exp(-t / 0.012)
            + 0.48 * math.sin(TWO_PI * 485.0 * t) * math.exp(-t / 0.016)
        )
        samples[i] = math.tanh(s * 1.4)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.008)))
    return normalize_to_pcm16(samples, 0.88)


def synth_rave_orch_hit(sr: int = 48000, short: bool = False) -> bytes:
    """90s Rave dramatic stacked minor-chord orchestra hit."""
    rng = random.Random(95002 if short else 95001)
    dur = 0.20 if short else 0.52
    dec = 0.075 if short else 0.21
    n = int(sr * dur)
    # C minor stacked brass/strings chord (C3, G3, C4, Eb4, G4, C5)
    notes = (130.81, 196.0, 261.63, 311.13, 392.0, 523.25)
    samples = [0.0] * n
    for i in range(n):
        t = i / sr
        env = math.exp(-t / dec) * min(1.0, t / 0.004)
        s = 0.0
        for idx, f in enumerate(notes):
            # Bright saw-like harmonic stack per voice
            w = TWO_PI * f * t
            s += (math.sin(w) + 0.55 * math.sin(2 * w) + 0.35 * math.sin(3 * w) + 0.20 * math.sin(4 * w)) / (idx * 0.15 + 1.0)
        # Timpani + cymbal impact at onset
        imp = (math.sin(TWO_PI * 98.0 * t) + 0.5 * rng.uniform(-1.0, 1.0)) * math.exp(-t / 0.032)
        samples[i] = math.tanh((s * 0.22 + imp * 0.45) * env * 1.6)
    samples = biquad_filter(samples, sr, "hpf", 85.0, 0.70)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.018)))
    return normalize_to_pcm16(samples, 0.90)


def synth_rave_stab(sr: int = 48000) -> bytes:
    """Classic 90s warehouse detuned minor-7th rave chord stab."""
    n = int(sr * 0.30)
    freqs = (261.63, 311.13, 392.0, 466.16, 263.1, 394.2)
    samples = [0.0] * n
    s1 = s2 = 0.0
    for i in range(n):
        t = i / sr
        osc = 0.0
        for f in freqs:
            p = (f * t) % 1.0
            osc += (2.0 * p - 1.0)
        osc /= len(freqs)
        fc = 420.0 + 4800.0 * math.exp(-t / 0.085)
        g = math.tan(math.pi * min(fc, sr * 0.40) / sr)
        gn = g / (1.0 + g)
        v1 = (osc - 0.35 * s2 - s1) * gn
        y1 = v1 + s1
        s1 = y1 + v1
        v2 = (y1 - s2) * gn
        y2 = v2 + s2
        s2 = y2 + v2
        samples[i] = math.tanh(y2 * 1.8) * math.exp(-t / 0.12)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.015)))
    return normalize_to_pcm16(samples, 0.90)


def synth_rave_hype_shout(sr: int = 48000) -> bytes:
    """Formant-synthesized energetic 'HEY!' rave hype vocal burst."""
    rng = random.Random(95004)
    n = int(sr * 0.26)
    # Excitation: pitched glottal pulse (215->185 Hz) + breathy H onset noise
    exc = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        f = 225.0 - 45.0 * (t / 0.26)
        phase = (phase + f / sr) % 1.0
        glottal = (2.0 * phase - 1.0) * min(1.0, max(0.0, (t - 0.018) / 0.012))
        breath = rng.uniform(-1.0, 1.0) * math.exp(-t / 0.025) * 0.85
        exc[i] = (glottal + breath) * math.exp(-t / 0.12)
    f1 = biquad_filter(exc, sr, "bpf", 680.0, 4.5)
    f2 = biquad_filter(exc, sr, "bpf", 1850.0, 5.5)
    f3 = biquad_filter(exc, sr, "bpf", 2650.0, 6.0)
    samples = [math.tanh((f1[i] * 1.4 + f2[i] * 1.1 + f3[i] * 0.65) * 2.2) for i in range(n)]
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.018)))
    return normalize_to_pcm16(samples, 0.88)


def synth_rave_siren(sr: int = 48000) -> bytes:
    """Warehouse dub / 90s rave pitch-modulated siren."""
    n = int(sr * 0.68)
    samples = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        lfo = math.sin(TWO_PI * 5.8 * t)
        f = 680.0 + 360.0 * lfo
        phase += TWO_PI * f / sr
        env = min(1.0, t / 0.015) * math.exp(-t / 0.36)
        samples[i] = math.tanh((math.sin(phase) + 0.35 * math.sin(3.0 * phase)) * env * 1.4)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.025)))
    return normalize_to_pcm16(samples, 0.88)


def synth_rave_uplifter(sr: int = 48000) -> bytes:
    """Resonant bandpass white-noise uplifter sweep for drop buildups."""
    rng = random.Random(95006)
    n = int(sr * 0.85)
    samples = [0.0] * n
    s1 = s2 = 0.0
    for i in range(n):
        t = i / sr
        u = t / 0.85
        fc = 260.0 * (24.0 ** u)  # 260 Hz -> 6.2 kHz exponential sweep
        g = math.tan(math.pi * min(fc, sr * 0.40) / sr)
        gn = g / (1.0 + g)
        x = rng.uniform(-1.0, 1.0)
        v1 = (x - 1.35 * (s1 - s2) - s1) * gn
        y1 = v1 + s1
        s1 = y1 + v1
        v2 = (y1 - s2) * gn
        y2 = v2 + s2
        s2 = y2 + v2
        band = y1 - y2
        env = (0.18 + 0.82 * (u * u)) * (1.0 if u < 0.94 else max(0.0, (1.0 - u) / 0.06))
        samples[i] = math.tanh(band * env * 2.5)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.020)))
    return normalize_to_pcm16(samples, 0.86)


def synth_rave_laser(sr: int = 48000) -> bytes:
    """Punchy retro techno laser zap."""
    n = int(sr * 0.22)
    samples = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        f = 160.0 + 3600.0 * math.exp(-t / 0.032)
        phase += TWO_PI * f / sr
        env = math.exp(-t / 0.075)
        samples[i] = math.tanh((math.sin(phase) + 0.25 * math.sin(2.0 * phase)) * env * 1.35)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.012)))
    return normalize_to_pcm16(samples, 0.88)


def synth_rave_sub_drop(sr: int = 48000) -> bytes:
    """Massive club sub-bass drop (110 Hz -> 34 Hz)."""
    n = int(sr * 0.82)
    samples = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        f = 34.0 + 78.0 * math.exp(-t / 0.19)
        phase += TWO_PI * f / sr
        env = min(1.0, t / 0.008) * math.exp(-t / 0.38)
        samples[i] = math.tanh((math.sin(phase) + 0.18 * math.sin(2.0 * phase)) * env * 1.30)
    samples = remove_dc(apply_tail_fade(samples, int(sr * 0.030)))
    return normalize_to_pcm16(samples, 0.92)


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
    wav_ep_dir = out_dir / "wav" / "ep90s"
    wav_808_dir = out_dir / "wav" / "tr808"
    wav_rave_dir = out_dir / "wav" / "ravefx"
    sd_kits_dir = out_dir / "sd_root" / "sampler" / "kits"
    sd_samples_dir = out_dir / "sd_root" / "sampler" / "samples"
    for d in (wav_909_dir, wav_303_dir, wav_ep_dir, wav_808_dir, wav_rave_dir, sd_kits_dir, sd_samples_dir):
        d.mkdir(parents=True, exist_ok=True)

    # 1. Build TR-909 Drum Kit (8 curated sounds mapped to canonical KANTAN Sampler BEAT pads)
    #    Display Pad = order + 1; internalPad = display_order_to_pad(order)
    tr909_specs = [
        # (asset_id, order, pad_label, file_stem, volume_q8, choke, synth_fn)
        (1, 0,  "909 Kick",     "01_909_Kick",     310, False, lambda: synth_909_kick(48000, False)),
        (2, 4,  "909 KickDist", "02_909_KickDist", 320, False, lambda: synth_909_kick(48000, True)),
        (3, 1,  "909 Snare",    "03_909_Snare",    285, False, lambda: synth_909_snare(48000)),
        (4, 3,  "909 Clap",     "04_909_Clap",     275, False, lambda: synth_909_clap(48000)),
        (5, 7,  "909 CHH",      "05_909_CHH",      215, True,  lambda: synth_909_hihat(48000, False)),
        (6, 11, "909 OHH",      "06_909_OHH",      225, True,  lambda: synth_909_hihat(48000, True)),
        (7, 10, "909 Ride",     "07_909_Ride",     210, False, lambda: synth_909_ride(48000)),
        (8, 2,  "909 Rim",      "08_909_Rim",      250, False, lambda: synth_909_rim(48000)),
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
            "env": dict(attackMs=1, holdMs=0, decayMs=950, sustainLevelQ15=19000, releaseMs=85, defaultGainQ8=128),
        },
        {
            "stem": "TB303_02_AcidMid",
            "name": "TB303 AcidMid",
            "synth": dict(base_cutoff_hz=310.0, env_cutoff_hz=3400.0, env_decay_s=0.135,
                          resonance_k=3.15, drive=2.00, square_mix=0.12, dist_mode=False, staccato=False),
            "env": dict(attackMs=1, holdMs=0, decayMs=850, sustainLevelQ15=17500, releaseMs=75, defaultGainQ8=112),
        },
        {
            "stem": "TB303_03_Scream",
            "name": "TB303 Scream",
            "synth": dict(base_cutoff_hz=880.0, env_cutoff_hz=5600.0, env_decay_s=0.170,
                          resonance_k=3.55, drive=2.40, square_mix=0.28, dist_mode=False, staccato=False),
            "env": dict(attackMs=1, holdMs=0, decayMs=1200, sustainLevelQ15=24500, releaseMs=100, defaultGainQ8=92),
        },
        {
            "stem": "TB303_04_Accent",
            "name": "TB303 Accent",
            "synth": dict(base_cutoff_hz=200.0, env_cutoff_hz=5200.0, env_decay_s=0.048,
                          resonance_k=3.25, drive=2.30, square_mix=0.15, dist_mode=False, staccato=True),
            "env": dict(attackMs=0, holdMs=0, decayMs=240, sustainLevelQ15=0, releaseMs=40, defaultGainQ8=215),
        },
        {
            "stem": "TB303_05_Dist",
            "name": "TB303 Dist",
            "synth": dict(base_cutoff_hz=360.0, env_cutoff_hz=4200.0, env_decay_s=0.140,
                          resonance_k=3.30, drive=4.60, square_mix=0.22, dist_mode=True, staccato=False),
            "env": dict(attackMs=1, holdMs=0, decayMs=950, sustainLevelQ15=21000, releaseMs=70, defaultGainQ8=88),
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

    # 3. Step 4: Build 90s EP / Poly Synth Set (4 KTS2 .ktsynth @ 32 kHz, root C4)
    ep_specs = [
        {
            "stem": "EP_01_Rhodes",
            "name": "EP Rhodes",
            "fn": synth_ep_rhodes,
            "env": dict(attackMs=1, holdMs=0, decayMs=1100, sustainLevelQ15=15000, releaseMs=160, defaultGainQ8=92),
        },
        {
            "stem": "EP_02_M1Piano",
            "name": "M1 Piano",
            "fn": synth_ep_m1_piano,
            "env": dict(attackMs=0, holdMs=0, decayMs=780, sustainLevelQ15=11500, releaseMs=110, defaultGainQ8=165),
        },
        {
            "stem": "EP_03_JunoBrass",
            "name": "Juno Brass",
            "fn": synth_ep_juno_brass,
            "env": dict(attackMs=6, holdMs=0, decayMs=1300, sustainLevelQ15=22000, releaseMs=180, defaultGainQ8=156),
        },
        {
            "stem": "EP_04_JD800Bell",
            "name": "JD800 Bell",
            "fn": synth_ep_jd800_bell,
            "env": dict(attackMs=2, holdMs=0, decayMs=1450, sustainLevelQ15=20500, releaseMs=240, defaultGainQ8=150),
        },
    ]

    ep_report = []
    for spec in ep_specs:
        stem = spec["stem"]
        pcm, meta = spec["fn"]()
        wav_path = wav_ep_dir / f"{stem}.wav"
        write_wav_pcm16(wav_path, pcm, meta["sampleRate"])
        layer = {
            "wav": wav_path.name,
            "startFrame": 0,
            "endFrame": meta["frames"],
            "sustainMode": meta["sustainMode"],
            "rootNote": meta["rootNote"],
            "tuneCents": 0,
            "loopStartFrame": meta["loopStartFrame"],
            "loopEndFrame": meta["loopEndFrame"],
            "loopCrossfadeFrames": meta["loopCrossfadeFrames"],
            **spec["env"],
        }
        manifest = {"name": spec["name"], "layers": [layer]}
        manifest_path = wav_ep_dir / f"{stem}.ktsynth.json"
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        kts_blob = build_ktsynth.build(manifest_path)
        kts_path = sd_samples_dir / f"{stem}.ktsynth"
        kts_path.write_bytes(kts_blob)
        if verify:
            info = verify_ktsynth_strict(kts_blob)
            assert info["name"] == spec["name"]
        peak, rms, lead_sil = pcm_stats(pcm)
        eff_rms = round(rms * spec["env"]["defaultGainQ8"] / 256.0, 1)
        s_arr = struct.unpack(f"<{len(pcm) // 2}h", pcm)
        seam_delta = abs(s_arr[meta["loopEndFrame"] - 1] - s_arr[meta["loopStartFrame"]])
        ep_report.append({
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

    # 4. Step 4: Build TR-808 Drum Kit & 90s Rave FX Kit (.ktkit v1 @ 48 kHz)
    def build_ktkit_set(specs, wav_dir: Path, ktkit_filename: str):
        pads_manifest = []
        assets = []
        rep = []
        total_pcm = 0
        for asset_id, order, name, stem, vol_q8, choke, fn in specs:
            pcm = fn()
            frames = len(pcm) // 2
            total_pcm += len(pcm)
            write_wav_pcm16(wav_dir / f"{stem}.wav", pcm, 48000)
            internal_pad = display_order_to_pad(order)
            assets.append((asset_id, pcm, 48000, frames))
            pads_manifest.append({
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
            rep.append({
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
        manifest = {
            "formatVersion": 1,
            "kind": "beat-kit",
            "drumKit": "dance",
            "pads": pads_manifest,
        }
        blob = ktkit_fmt.build_package(2, manifest, assets)
        out_path = sd_kits_dir / ktkit_filename
        out_path.write_bytes(blob)
        if verify:
            pm, pa = ktkit_fmt.parse_package(blob, expected_kind=2, budget=BEAT_POOL_BUDGET_BYTES)
            assert pm["kind"] == "beat-kit"
            assert len(pa) == len(specs)
            up = [p["internalPad"] for p in pm["pads"]]
            assert len(up) == len(set(up)) == len(specs)
        return out_path, len(blob), total_pcm, rep

    tr808_specs = [
        (1, 0,  "808 Kick",    "01_808_Kick",    300, False, synth_808_kick),
        (2, 1,  "808 Snare",   "02_808_Snare",   275, False, synth_808_snare),
        (3, 3,  "808 Clap",    "03_808_Clap",    270, False, synth_808_clap),
        (4, 7,  "808 CHH",     "04_808_CHH",     215, True,  lambda: synth_808_hihat(48000, False)),
        (5, 11, "808 OHH",     "05_808_OHH",     220, True,  lambda: synth_808_hihat(48000, True)),
        (6, 4,  "808 Cowbell", "06_808_Cowbell", 275, False, synth_808_cowbell),
        (7, 5,  "808 LoConga", "07_808_LoConga", 265, False, synth_808_conga),
        (8, 2,  "808 Rim",     "08_808_Rim",     250, False, synth_808_rim),
    ]
    ravefx_specs = [
        (1, 0, "OrchHit Lng", "01_OrchHit_Long",  260, False, lambda: synth_rave_orch_hit(48000, False)),
        (2, 1, "OrchHit Sht", "02_OrchHit_Short", 265, False, lambda: synth_rave_orch_hit(48000, True)),
        (3, 2, "Rave Stab",   "03_Rave_Stab",     260, False, synth_rave_stab),
        (4, 3, "Hype Shout",  "04_Hype_Shout",    270, False, synth_rave_hype_shout),
        (5, 4, "Rave Siren",  "05_Rave_Siren",    240, False, synth_rave_siren),
        (6, 5, "Uplifter",    "06_Uplifter",      245, False, synth_rave_uplifter),
        (7, 6, "Laser Zap",   "07_Laser_Zap",     250, False, synth_rave_laser),
        (8, 7, "Sub Drop",    "08_Sub_Drop",      285, False, synth_rave_sub_drop),
    ]

    ktkit_808_path, ktkit_808_bytes, total_808_pcm, tr808_report = build_ktkit_set(
        tr808_specs, wav_808_dir, "90s_TR808.ktkit"
    )
    ktkit_rave_path, ktkit_rave_bytes, total_rave_pcm, ravefx_report = build_ktkit_set(
        ravefx_specs, wav_rave_dir, "90s_RaveFX.ktkit"
    )

    return {
        "ktkit_path": str(ktkit_path),
        "ktkit_bytes": len(ktkit_blob),
        "tr909_pcm_bytes": total_909_pcm,
        "tr909_budget_pct": round(total_909_pcm * 100.0 / BEAT_POOL_BUDGET_BYTES, 1),
        "tr909": tr909_report,
        "tb303": tb303_report,
        "ep90s": ep_report,
        "tr808_path": str(ktkit_808_path),
        "tr808_bytes": ktkit_808_bytes,
        "tr808_pcm_bytes": total_808_pcm,
        "tr808_budget_pct": round(total_808_pcm * 100.0 / BEAT_POOL_BUDGET_BYTES, 1),
        "tr808": tr808_report,
        "ravefx_path": str(ktkit_rave_path),
        "ravefx_bytes": ktkit_rave_bytes,
        "ravefx_pcm_bytes": total_rave_pcm,
        "ravefx_budget_pct": round(total_rave_pcm * 100.0 / BEAT_POOL_BUDGET_BYTES, 1),
        "ravefx": ravefx_report,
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

    print("\n=== Step 4: 90s EP / Synth Set (32 kHz mono PCM16, C4 -> KTS2 .ktsynth) ===")
    total_ep = 0
    for item in report["ep90s"]:
        total_ep += item["bytes"]
        print(
            f"  {item['file']:26s} {item['ms']:5.1f} ms  {item['bytes']:6d} B  "
            f"sustain={item['sustain']:4s}  gainQ8={item['gainQ8']:3d}  "
            f"effRms={item['effRms']:6.1f}  seam={item['seamDelta']:4d}  leadSil={item['leadSilent']}"
        )
    print(f"  -> Total 4 EP/90s .ktsynth files: {total_ep:,} B")

    for title_lbl, key, path_key, bytes_key, pcm_key, pct_key in (
        ("TR-808 Drum Kit (48 kHz mono PCM16 -> 90s_TR808.ktkit)", "tr808", "tr808_path", "tr808_bytes", "tr808_pcm_bytes", "tr808_budget_pct"),
        ("90s Rave FX Kit (48 kHz mono PCM16 -> 90s_RaveFX.ktkit)", "ravefx", "ravefx_path", "ravefx_bytes", "ravefx_pcm_bytes", "ravefx_budget_pct"),
    ):
        print(f"\n=== Step 4: {title_lbl} ===")
        for item in report[key]:
            print(
                f"  {item['pad']:3s} (slot {item['internalPad']:2d}) {item['name']:13s} "
                f"{item['ms']:5.1f} ms  {item['bytes']:6d} B  peak={item['peak']:5d} "
                f"rms={item['rms']:6.1f}  leadSil={item['leadSilent']}"
            )
        print(
            f"  -> {report[path_key]} ({report[bytes_key]:,} B, "
            f"PSRAM={report[pcm_key]:,} B / 1,572,864 B = {report[pct_key]}%)"
        )
    if not args.no_verify:
        print("\n[OK] Strict KTKIT v1 + KTS2 binary & CRC32 validation passed for ALL Step 3 + Step 4 files.")


if __name__ == "__main__":
    main()
