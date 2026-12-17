"""Local 16 kHz analysis and reference-trained spectral separation."""

import os
from pathlib import Path

import numpy as np

RATE, FFT, HOP, ATOMS = 16000, 512, 256, 24
WINDOW = np.sin(np.pi * (np.arange(FFT) + 0.5) / FFT).astype("f")
ROOT = (
    Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    / "pajee-voice"
)


def train(samples):
    samples = np.asarray(samples, dtype="f")
    if len(samples) < RATE * 3:
        raise ValueError("Supply at least three seconds of clear solo speech.")
    frames = np.lib.stride_tricks.sliding_window_view(samples, FFT)[::HOP]
    power = np.mean(frames**2, axis=1)
    top = np.percentile(power, 95)
    frames = frames[power > max(1e-7, top * 0.035)]
    if len(frames) < 80:
        raise ValueError(
            "Too little audible speech. Speak again nearer the microphone."
        )
    spectra = np.abs(np.fft.rfft(frames * WINDOW)).astype("f")
    spectra /= np.linalg.norm(spectra, axis=1, keepdims=True) + 1e-8
    rng = np.random.default_rng(42)
    centers = spectra[rng.choice(len(spectra), ATOMS, replace=False)].copy()
    for _ in range(12):
        owners = np.argmax(spectra @ centers.T, axis=1)
        for k in range(ATOMS):
            cluster = spectra[owners == k]
            if len(cluster):
                centers[k] = cluster.mean(axis=0)
        centers /= np.linalg.norm(centers, axis=1, keepdims=True) + 1e-8
    return centers.T.copy()


def save_reference(role, samples):
    import tempfile

    centers = train(samples)
    ROOT.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=ROOT, delete=False) as f:
        np.save(f, centers, allow_pickle=False)
    os.replace(f.name, ROOT / (role + ".npy"))


class Focus:
    """Two supervised spectral dictionaries, multiplicative NNLS and an overlap-add mask."""

    def __init__(self, target, other):
        for x in (target, other):
            if (
                x.shape != (FFT // 2 + 1, ATOMS)
                or not np.isfinite(x).all()
                or (x < 0).any()
            ):
                raise ValueError("Invalid voice reference. Enroll again.")
        self.d = np.ascontiguousarray(np.column_stack((target, other)), dtype="f")
        self.dt = np.ascontiguousarray(self.d.T)
        self.gram = self.dt @ self.d
        self.previous = np.zeros(HOP, dtype="f")
        self.tail = self.previous.copy()

    def process(self, samples):
        frame = np.concatenate((self.previous, samples))
        self.previous = samples.copy()
        spectrum = np.fft.rfft(frame * WINDOW)
        projection = self.dt @ np.abs(spectrum).astype("f")
        h = np.maximum(projection, 1e-9)
        for _ in range(12):
            h *= projection / (self.gram @ h + 1e-9)
        wanted = self.d[:, :ATOMS] @ h[:ATOMS]
        unwanted = self.d[:, ATOMS:] @ h[ATOMS:]
        mask = wanted**2 / (wanted**2 + unwanted**2 + 1e-10)
        filtered = np.fft.irfft(spectrum * mask).astype("f") * WINDOW
        output = filtered[:HOP] + self.tail
        self.tail = filtered[HOP:].copy()
        return output


class Coach:
    def __init__(self):
        self.frames = self.active = self.pauses = self.silence = self.clips = 0
        self.heard = False
        self.noise = 0.001
        self.voice_run = 0

    def add(self, frame):
        level = float(np.sqrt(np.mean(frame**2)))
        self.frames += 1
        self.clips += int(np.max(np.abs(frame)) > 0.985)
        if level < self.noise * 2.5:
            self.noise = 0.98 * self.noise + 0.02 * level
        speaking = level > max(0.008, self.noise * 3)
        if speaking:
            self.active += 1
            self.voice_run += 1
            if self.voice_run >= 3:
                if self.heard and self.silence * HOP / RATE >= 1.2:
                    self.pauses += 1
                self.heard = True
                self.silence = 0
        else:
            self.voice_run = 0
            self.silence += 1
        return level

    def summary(self):
        seconds = self.frames * HOP / RATE
        speech = self.active * HOP / RATE
        suggestion = "Speak for a few seconds to measure your level."
        if self.clips > max(2, self.frames * 0.01):
            suggestion = "Your input is clipping. Lower the microphone level."
        elif seconds > 20 and speech > seconds * 0.86:
            suggestion = "Try a short pause between points."
        elif self.heard:
            suggestion = "Your input is audible."
        return f"{seconds:.0f} s measured · {speech:.0f} s voice activity · {self.pauses} pauses ≥1.2 s. {suggestion}"
