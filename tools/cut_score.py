"""Cut the game cues from the original 102-second stereo performance."""

import wave
from pathlib import Path

import numpy as np
from scipy.signal import resample_poly

RATE = 48000
MUSIC = Path(__file__).resolve().parents[1] / "assets/music"


def write(name, data):
    assert np.max(np.abs(data)) < 1
    with wave.open(str(MUSIC / (name + ".wav")), "wb") as output:
        output.setparams((2, 2, RATE, 0, "NONE", "uncompressed"))
        output.writeframes(np.rint(data * 32767).astype("<i2").tobytes())


def splice(source, start, end):
    """Join the two room tails before each downbeat, preserving the attacks."""
    # Start 150 ms before the attack. The loop wraps through a continuous
    # stretch of the original recording, with the edit inside the new file.
    overlap = round(RATE * 0.095)
    first = round((start - 0.15) * RATE)
    last = round((end - 0.15) * RATE)
    loop = source[max(0, first) : last].copy()
    if first < 0:
        loop = np.pad(loop, ((-first, 0), (0, 0)))
    angle = np.linspace(0, np.pi / 2, overlap)[:, None]
    loop[:overlap] *= np.sin(angle)
    loop[:overlap] += np.cos(angle) * source[last : last + overlap]
    return loop


def main():
    with wave.open(str(MUSIC / "The-Twenty-Squares.wav"), "rb") as src:
        if src.getparams()[:4] != (2, 2, RATE, RATE * 102):
            raise ValueError("Expected 102 seconds of stereo PCM16 at 48 kHz")
        pcm = np.frombuffer(src.readframes(src.getnframes()), dtype="<i2")
    stereo = pcm.reshape(-1, 2) / 32768.0
    for name, start, end in [
        ("courtyard", 0, 24),
        ("opening", 24, 48),
        ("crossing", 48, 72),
        ("homeward", 72, 90),
    ]:
        write(name, splice(stereo, start, end))

    # Leave enough lead-in for a fast crossfade before the winning strike.
    victory = stereo[round(89.85 * RATE) :].copy()
    victory[:2400] *= np.linspace(0, 1, 2400)[:, None]
    victory[-2400:] *= np.linspace(1, 0, 2400)[:, None]
    write("victory", victory)

    # The last four exposed lyre notes, heard an octave higher and twice
    # as fast. Keep their natural decay clear of the tabletop clatter.
    rake = resample_poly(
        stereo[round(97.06 * RATE) : round(100.36 * RATE)], 1, 2, axis=0
    )
    rake[:720] *= np.linspace(0, 1, 720)[:, None]
    rake[-9600:] *= np.linspace(1, 0, 9600)[:, None]
    write("cast", rake * 0.56)


if __name__ == "__main__":
    main()
