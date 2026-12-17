import unittest

import numpy as np
from sound import HOP, RATE, Coach, Focus, train


class SoundTest(unittest.TestCase):
    def test_quiet_reference_rejected(self):
        with self.assertRaises(ValueError):
            train(np.zeros(4 * RATE, dtype="f"))

    def test_mixture_filter_selects_enrolled_spectrum(self):
        # Disjoint spectra verify mask direction and overlap-add alignment.
        time = np.arange(5 * RATE) / RATE
        signals = [
            (0.1 * np.sin(2 * np.pi * hz * time)).astype("f") for hz in (310, 900)
        ]
        target, other = [train(x) for x in signals]
        engine = Focus(target, other)
        mixture = signals[0] + signals[1]
        frames = mixture[: len(mixture) // HOP * HOP].reshape(-1, HOP)
        output = np.concatenate([engine.process(frame) for frame in frames])[HOP:]
        reference = signals[0][: len(output)]
        interior = slice(HOP, -HOP)
        residual = output[interior] - reference[interior]
        self.assertLess(np.mean(residual**2), 0.1 * np.mean(signals[1] ** 2))

    def test_pause_feedback_excludes_initial_silence(self):
        coach = Coach()
        quiet = np.zeros(HOP, dtype="f")
        voice = np.full(HOP, 0.04, dtype="f")
        for block in [quiet] * 90 + [voice] * 20 + [quiet] * 90 + [voice] * 20:
            coach.add(block)
        self.assertEqual(coach.pauses, 1)


if __name__ == "__main__":
    unittest.main()
