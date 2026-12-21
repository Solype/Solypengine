#!/usr/bin/env python3
"""Makes the game's sounds, from noise and sines: nothing recorded, no rights
to ask for. Replace any of the .wav with a better one (mono) of the same name.

usage: make_sounds.py [-h | --help] [directory]

  directory  where the .wav go (default: next to this script)

No environment variable is read.
Example: python3 tactical/sounds/make_sounds.py
"""
import math
import random
import struct
import sys
import wave
from pathlib import Path

RATE = 22050


def noise(seconds, fade, cutoff, seed):
    """Low-passed noise dying in about `fade` seconds."""
    source, level, out = random.Random(seed), 0.0, []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        level += (source.uniform(-1, 1) - level) * cutoff
        out.append(level * math.exp(-t / fade))
    return out


def tone(seconds, fade, start, end):
    """A sine going from one frequency to the other."""
    phase, out = 0.0, []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        phase += 2 * math.pi * (end + (start - end) * math.exp(-t / fade)) / RATE
        out.append(math.sin(phase) * math.exp(-t / fade))
    return out


def mix(*parts):
    """(samples, volume, delay) added up."""
    out = [0.0] * max(len(s) + int(d * RATE) for s, _, d in parts)
    for samples, volume, delay in parts:
        for i, value in enumerate(samples):
            out[i + int(delay * RATE)] += value * volume
    return out


SOUNDS = {
    "shot": lambda: mix((noise(0.35, 0.05, 0.7, 1), 1.0, 0), (noise(0.35, 0.1, 0.12, 2), 1.6, 0), (tone(0.2, 0.05, 220, 50), 0.8, 0)),
    "impact": lambda: mix((noise(0.18, 0.025, 0.5, 3), 1.0, 0), (noise(0.18, 0.05, 0.15, 4), 1.0, 0)),
    "hit": lambda: mix((tone(0.2, 0.05, 1500, 900), 0.8, 0), (noise(0.1, 0.01, 0.9, 5), 0.6, 0)),
    "breach": lambda: mix((noise(1.4, 0.3, 0.06, 6), 3.0, 0), (noise(0.5, 0.06, 0.6, 7), 1.0, 0), (tone(0.9, 0.2, 130, 32), 1.2, 0)),
    "smash": lambda: mix((noise(0.4, 0.06, 0.25, 14), 1.5, 0), (tone(0.2, 0.05, 120, 45), 1.0, 0), (noise(0.3, 0.03, 0.6, 15), 0.5, 0.05)),
    "hurt": lambda: mix((tone(0.25, 0.06, 190, 70), 1.0, 0), (noise(0.2, 0.04, 0.2, 13), 1.2, 0)),
    "reload": lambda: mix(*((noise(0.08, 0.012, 0.8, 8 + k), 0.9, at) for k, at in enumerate((0.1, 0.2, 1.0, 1.45, 1.55)))),
}


def main():
    if any(a in ("-h", "--help") for a in sys.argv[1:]):
        print(__doc__.strip())
        return
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent
    for name, make in SOUNDS.items():
        samples = make()
        loudest = max(map(abs, samples))
        with wave.open(str(directory / f"{name}.wav"), "wb") as out:
            out.setnchannels(1)
            out.setsampwidth(2)
            out.setframerate(RATE)
            out.writeframes(b"".join(struct.pack("<h", int(s / loudest * 30000)) for s in samples))
        print(f"{name}.wav: {len(samples) / RATE:.2f} s")


if __name__ == "__main__":
    main()
