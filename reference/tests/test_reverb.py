"""The reverb (RDD ENG-15) in the prototype's render."""
import numpy as np
import pytest

from synthproto import engine


def fall_db(wet, start_s, end_s, sr=engine.SR):
    level = lambda at: np.sqrt(np.mean(wet[:, int(at * sr):int((at + 0.2) * sr)] ** 2))  # noqa: E731
    return 20 * np.log10(level(start_s) / level(end_s))


@pytest.mark.parametrize("size", [0.0, 0.5, 1.0])
def test_the_decay_knob_is_the_time_to_fall_60_db(size):
    x = np.zeros((2, 4 * engine.SR))
    x[:, :engine.SR // 5] = np.random.default_rng(1).uniform(-0.5, 0.5, (2, engine.SR // 5))
    # The dampers take their share too, so with little damping it falls a little faster than asked.
    fall = fall_db(engine.reverb(x, 3000, size, 0.0), 0.5, 3.5)
    assert 54 < fall < 75


def test_damping_takes_the_highs_first():
    x = np.zeros((2, engine.SR))
    x[:, 0] = 1
    def highs(damping):
        spectrum = np.abs(np.fft.rfft(engine.reverb(x, 2000, 0.5, damping)[0][engine.SR // 2:])) ** 2
        return spectrum[len(spectrum) // 4:].sum() / spectrum.sum()
    assert highs(0.8) < 0.3 * highs(0.1)
