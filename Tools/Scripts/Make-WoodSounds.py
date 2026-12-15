"""Synthesizes placeholder wood sounds for M6c (blows on boards and fences, a layer breaking).

Run with a normal Python that has numpy:   python Tools/Scripts/Make-WoodSounds.py
Writes 16 bit mono WAV files to SourceArt/Building/Sounds/. Provenance: generated procedurally by this script (noise
bursts, decaying sines), no recordings, no AI audio model. Meant to be replaced by recorded sounds in the polish pass.
Import and wiring into the data assets: Tools/Scripts/Make-BreakFeedback.py (run inside the editor).
"""
import os
import wave

import numpy as np

SAMPLE_RATE = 44100
OUT_DIR = os.path.join(os.path.dirname(__file__), "..", "..", "SourceArt", "Building", "Sounds")


def env(t, attack, decay):
    return np.minimum(t / attack, 1.0) * np.exp(-t / decay)


def band_noise(rng, count, low_hz, high_hz):
    spectrum = np.fft.rfft(rng.standard_normal(count))
    freqs = np.fft.rfftfreq(count, 1.0 / SAMPLE_RATE)
    spectrum[(freqs < low_hz) | (freqs > high_hz)] = 0.0
    noise = np.fft.irfft(spectrum, count)
    return noise / (np.max(np.abs(noise)) + 1e-9)


def thud(t, base_hz, drop_hz, drop_rate, decay):
    freq = base_hz + drop_hz * np.exp(-t * drop_rate)
    phase = 2.0 * np.pi * np.cumsum(freq) / SAMPLE_RATE
    return np.sin(phase) * np.exp(-t / decay)


def place(target, sound, start_seconds, gain):
    start = int(start_seconds * SAMPLE_RATE)
    end = min(start + len(sound), len(target))
    if start < end:
        target[start:end] += sound[: end - start] * gain


def hit(seed):
    """A blow on boards: a dull knock with a short crack."""
    rng = np.random.default_rng(seed)
    count = int(0.42 * SAMPLE_RATE)
    t = np.arange(count) / SAMPLE_RATE
    base = rng.uniform(55.0, 80.0)
    body = thud(t, base, rng.uniform(70.0, 110.0), 18.0, 0.08)
    knock = band_noise(rng, count, 450.0, 2600.0) * env(t, 0.001, 0.035)
    crack = band_noise(rng, count, 1800.0, 6500.0) * env(t, 0.0004, 0.012)
    return 0.9 * body + 0.7 * knock + 0.35 * crack


def snap(seed):
    """A layer gives way: a heavy crack, a low thump, then splinters falling."""
    rng = np.random.default_rng(seed)
    count = int(1.3 * SAMPLE_RATE)
    t = np.arange(count) / SAMPLE_RATE
    sound = np.zeros(count)
    sound += 1.0 * thud(t, rng.uniform(40.0, 55.0), 80.0, 14.0, 0.16)
    sound += 0.8 * band_noise(rng, count, 250.0, 4200.0) * env(t, 0.001, 0.14)
    sound += 0.5 * band_noise(rng, count, 2500.0, 8000.0) * env(t, 0.0004, 0.03)
    for _ in range(rng.integers(7, 12)):   # splinters and boards clattering down
        start = rng.uniform(0.06, 0.85)
        length = int(0.12 * SAMPLE_RATE)
        click_t = np.arange(length) / SAMPLE_RATE
        click = band_noise(rng, length, rng.uniform(900.0, 2500.0), rng.uniform(3500.0, 7500.0)) * env(click_t, 0.0005, rng.uniform(0.01, 0.03))
        place(sound, click, start, rng.uniform(0.15, 0.4) * (1.0 - start * 0.6))
    return sound


def write(name, samples):
    peak = np.max(np.abs(samples)) + 1e-9
    data = np.int16(np.clip(samples / peak * 0.85, -1.0, 1.0) * 32767)
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name + ".wav")
    with wave.open(path, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(data.tobytes())
    print("wrote", os.path.normpath(path))


if __name__ == "__main__":
    for index in range(1, 4):
        write("SW_Wood_Hit_%02d" % index, hit(100 + index))
    for index in range(1, 3):
        write("SW_Wood_Break_%02d" % index, snap(200 + index))
