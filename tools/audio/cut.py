"""Cuts the horse and voice recordings the game plays out of their Freesound sources.

Usage: python3 tools/audio/cut.py <source directory> [output directory, default assets/audio]

The source directory holds <freesound id>.ogg for every id in SOURCES (the page's high-quality preview). Needs ffmpeg and
numpy. Sources and licences are listed in assets/audio/README.md.
"""

import subprocess
import sys
from pathlib import Path

import numpy as np

RATE = 44100
ROOT = Path(__file__).resolve().parents[2]

# name: (freesound id, start s, end s, speed); speed below 1 is lower and longer.
CUTS = {
    "neigh_1": ("347036", 1.22, 3.75, 1.0),
    "neigh_2": ("347036", 1.22, 3.30, 0.9),
    "cry_1": ("325548", 1.02, 2.95, 1.0),
    "cry_2": ("325548", 10.27, 12.05, 1.0),
    "cry_3": ("325548", 15.00, 16.40, 1.0),
    "cry_4": ("442288", 0.62, 1.12, 1.0),
    "cry_5": ("442288", 3.87, 4.36, 1.0),
    "cry_6": ("442288", 4.47, 5.12, 1.0),
    "cry_7": ("442288", 5.32, 6.08, 1.0),
    "cry_8": ("442288", 6.77, 7.45, 1.0),
    "cry_9": ("413183", 0.00, 0.60, 1.0),
    "cry_10": ("413178", 0.00, 0.50, 1.0),
}
SOURCES = sorted({cut[0] for cut in CUTS.values()} | {"527430", "438414"})


def load(folder: Path, sound: str, start: float, end: float) -> np.ndarray:
    raw = subprocess.run(
        ["ffmpeg", "-loglevel", "error", "-i", str(folder / f"{sound}.ogg"), "-af", "highpass=f=90:p=2", "-ac", "1", "-ar",
         str(RATE), "-f", "f32le", "-"], check=True, capture_output=True).stdout
    wave = np.frombuffer(raw, "<f4").astype(np.float64)
    return wave[int(start * RATE):int(end * RATE)].copy()


def respeed(wave: np.ndarray, speed: float) -> np.ndarray:
    places = np.arange(0, len(wave) - 1, speed)
    return np.interp(places, np.arange(len(wave)), wave)


def fade(wave: np.ndarray, head: float, tail: float) -> np.ndarray:
    a, b = int(head * RATE), int(tail * RATE)
    wave[:a] *= np.linspace(0.0, 1.0, a)
    wave[-b:] *= np.linspace(1.0, 0.0, b) ** 1.5
    return wave


def steady(wave: np.ndarray, seconds: float) -> np.ndarray:
    """Evens out a sound that comes near and goes away again."""
    size = int(seconds * RATE)
    padded = np.pad(wave**2, size // 2, mode="reflect")
    total = np.cumsum(np.insert(padded, 0, 0.0))
    power = (total[size:] - total[:-size])[: len(wave)] / size
    return wave / np.sqrt(power + 1e-7)


def seamless(wave: np.ndarray, seconds: float) -> np.ndarray:
    """Runs the end into the beginning."""
    over = int(seconds * RATE)
    body = len(wave) - over
    t = np.linspace(0.0, 1.0, over)
    wave[:over] = wave[:over] * np.sqrt(t) + wave[body:] * np.sqrt(1.0 - t)
    return wave[:body]


def level(wave: np.ndarray, rms: float, peak: float) -> np.ndarray:
    """Sets the loudness and rounds off the peaks above it."""
    wave = wave * (rms / np.sqrt(np.mean(wave**2)))
    return np.tanh(wave / peak) * peak


def save(folder: Path, name: str, wave: np.ndarray) -> None:
    data = (np.clip(wave, -1.0, 1.0) * 32767).astype("<i2").tobytes()
    subprocess.run(
        ["ffmpeg", "-y", "-loglevel", "error", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", "-", "-c:a", "libvorbis",
         "-q:a", "5", "-map_metadata", "-1", "-fflags", "+bitexact", str(folder / f"{name}.ogg")], input=data, check=True)
    print(f"{name}: {len(wave) / RATE:.2f} s, rms {np.sqrt(np.mean(wave**2)):.3f}, peak {np.abs(wave).max():.2f}")


def main() -> None:
    source = Path(sys.argv[1])
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "assets/audio"
    for name, (sound, start, end, speed) in CUTS.items():
        wave = respeed(load(source, sound, start, end), speed)
        save(out, name, level(fade(wave, 0.008, min(0.3, len(wave) / RATE * 0.3)), 0.13, 0.62))
    # Six horses pass the microphone; a second pass laid over the first makes them a squadron.
    near = steady(load(source, "527430", 5.6, 11.6), 0.7)
    second = respeed(near, 0.93)
    near += 0.8 * np.roll(second[: len(near)], int(2.4 * RATE))
    save(out, "hooves", level(seamless(near, 0.8), 0.17, 0.85))
    save(out, "crowd", level(seamless(steady(load(source, "438414", 6.2, 19.9), 2.5), 1.2), 0.13, 0.7))


if __name__ == "__main__":
    main()
