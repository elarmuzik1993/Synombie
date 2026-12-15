import numpy as np
import pytest

from synthproto import wavescript as W


@pytest.mark.parametrize("src", [
    "sin(tau*x)",
    "sin(tau*x) + 0.5*t*sin(tau*3*x)",
    "saw(x) if t < 0.5 else square(x)",
    "tanh(4*t*sin(tau*x)) + 0.1*noise(3)",
    "fold((1+6*t)*sin(tau*x))",
    "square(x, 0.5 - 0.45*t)",
])
def test_valid_scripts_render_normalised(src):
    w = W.render(src)
    assert w.shape == (64, W.FRAME_SIZE)
    assert np.all(np.isfinite(w))
    peaks = np.max(np.abs(w), axis=1)
    assert np.all((peaks > 0.99) | (peaks == 0))
    assert np.all(np.abs(w.mean(axis=1)) < 1e-4)  # DC removed


@pytest.mark.parametrize("src,msg", [
    ("__import__('os').system('rm -rf /')", "not allowed|unknown name|whitelisted"),
    ("x.__class__", "not allowed"),
    ("(lambda: 1)()", "not allowed|whitelisted"),
    ("[i for i in x]", "not allowed"),
    ("9**9**9", "exponent"),
    ("x**t", "exponent"),
    ("open('f')", "unknown name|whitelisted"),
    ("sin(x" , "syntax"),
    ("'a'*10", "numeric"),
    ("x" * 500, "longer"),
    ("0 < x < 1", "chained"),
])
def test_malicious_or_bad_scripts_rejected(src, msg):
    with pytest.raises(W.ScriptError, match=msg):
        W.render(src)


def test_division_by_zero_and_nan_are_safe():
    w = W.render("1/(x-0.5) + sqrt(-1) + exp(1000)")
    assert np.all(np.isfinite(w))


def test_builtin_morph_changes_harmonics():
    tab = W.builtin("basic_shapes")
    spec = np.abs(np.fft.rfft(tab, axis=1))
    h_first = spec[0, 2:50].sum() / spec[0, 1]
    h_last = spec[-1, 2:50].sum() / spec[-1, 1]
    assert h_first < 0.01 < h_last  # sine at t=0, rich square at t=1
