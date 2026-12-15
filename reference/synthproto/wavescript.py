"""Safe wavetable expressions (Surge-XT-style scripting, sandboxed).

The LLM writes ONE expression, evaluated over
    x  = phase within a cycle, 0..1
    t  = position in the table (frame), 0..1
e.g.  "sin(tau*x) + 0.5*t*sin(tau*3*x)"   (sine growing a 3rd harmonic)

Only arithmetic, whitelisted functions and the names above are allowed.
Anything else (attributes, imports, lambdas, subscripts, comprehensions)
is rejected before evaluation. Power is capped so '9**9**9' can't hang.

Output frames are DC-removed and peak-normalised; band-limiting happens per
note in the engine, so scripts can be naive (hard edges are fine).
"""
from __future__ import annotations

import ast

import numpy as np

FRAME_SIZE = 2048
MAX_LEN = 400
MAX_NODES = 120


def _saw(p):
    return 2.0 * (np.mod(p, 1.0)) - 1.0


def _square(p, duty=0.5):
    return np.where(np.mod(p, 1.0) < duty, 1.0, -1.0)


def _tri(p):
    return 1.0 - 4.0 * np.abs(np.mod(p + 0.25, 1.0) - 0.5)


def _noise(seed=0):
    rng = np.random.default_rng(int(seed) & 0xFFFF)
    return rng.uniform(-1, 1, FRAME_SIZE)


FUNCS = {
    "sin": np.sin, "cos": np.cos, "tanh": np.tanh, "abs": np.abs,
    "sign": np.sign, "exp": lambda v: np.exp(np.clip(v, -50, 50)),
    "sqrt": lambda v: np.sqrt(np.abs(v)),
    "clip": lambda v, lo=-1.0, hi=1.0: np.clip(v, lo, hi),
    "min": np.minimum, "max": np.maximum,
    "saw": _saw, "square": _square, "tri": _tri, "noise": _noise,
    "fold": lambda v: np.sin(np.pi / 2 * v),
}
CONSTS = {"pi": np.pi, "tau": 2 * np.pi, "e": np.e}
ALLOWED_NODES = (
    ast.Expression, ast.BinOp, ast.UnaryOp, ast.Call, ast.Name, ast.Load,
    ast.Constant, ast.Add, ast.Sub, ast.Mult, ast.Div, ast.Mod, ast.Pow,
    ast.USub, ast.UAdd, ast.IfExp, ast.Compare, ast.Lt, ast.Gt, ast.LtE, ast.GtE,
)


class ScriptError(ValueError):
    pass


def validate(src: str) -> ast.Expression:
    if not isinstance(src, str) or not src.strip():
        raise ScriptError("empty script")
    if len(src) > MAX_LEN:
        raise ScriptError(f"script longer than {MAX_LEN} chars")
    try:
        tree = ast.parse(src, mode="eval")
    except SyntaxError as e:
        raise ScriptError(f"syntax error: {e.msg}") from None
    nodes = list(ast.walk(tree))
    if len(nodes) > MAX_NODES:
        raise ScriptError("script too complex")
    for n in nodes:
        if not isinstance(n, ALLOWED_NODES):
            raise ScriptError(f"'{type(n).__name__}' is not allowed")
        if isinstance(n, ast.Name) and n.id not in FUNCS and n.id not in CONSTS and n.id not in ("x", "t"):
            raise ScriptError(f"unknown name '{n.id}'. Use x, t, {', '.join(sorted(CONSTS))} or functions {', '.join(sorted(FUNCS))}")
        if isinstance(n, ast.Call):
            if not isinstance(n.func, ast.Name) or n.func.id not in FUNCS:
                raise ScriptError("only whitelisted functions can be called")
            if n.keywords:
                raise ScriptError("keyword arguments are not allowed")
        if isinstance(n, ast.Compare) and len(n.ops) > 1:
            raise ScriptError("chained comparisons are not allowed")
        if isinstance(n, ast.Constant) and (isinstance(n.value, bool) or not isinstance(n.value, (int, float))):
            raise ScriptError("only numeric constants are allowed")
        if isinstance(n, ast.BinOp) and isinstance(n.op, ast.Pow):
            if not (isinstance(n.right, ast.Constant) and abs(n.right.value) <= 16):
                raise ScriptError("exponent must be a constant with |value| <= 16")
    return tree


def _eval(node, env):
    if isinstance(node, ast.Expression):
        return _eval(node.body, env)
    if isinstance(node, ast.Constant):
        return float(node.value)
    if isinstance(node, ast.Name):
        return env[node.id] if node.id in env else CONSTS[node.id]
    if isinstance(node, ast.UnaryOp):
        v = _eval(node.operand, env)
        return -v if isinstance(node.op, ast.USub) else v
    if isinstance(node, ast.BinOp):
        a, b = _eval(node.left, env), _eval(node.right, env)
        op = node.op
        if isinstance(op, ast.Add): return a + b
        if isinstance(op, ast.Sub): return a - b
        if isinstance(op, ast.Mult): return a * b
        if isinstance(op, ast.Div): return np.divide(a, np.where(np.abs(b) < 1e-9, 1e-9, b))
        if isinstance(op, ast.Mod): return np.mod(a, np.where(np.abs(b) < 1e-9, 1e-9, b))
        if isinstance(op, ast.Pow): return np.sign(a) * np.abs(a) ** b if b != int(b) else a ** b
    if isinstance(node, ast.Compare):
        left = _eval(node.left, env)
        right = _eval(node.comparators[0], env)
        op = node.ops[0]
        r = {ast.Lt: np.less, ast.Gt: np.greater, ast.LtE: np.less_equal, ast.GtE: np.greater_equal}[type(op)](left, right)
        return r.astype(float) if isinstance(r, np.ndarray) else float(r)
    if isinstance(node, ast.IfExp):
        return np.where(_eval(node.test, env) > 0, _eval(node.body, env), _eval(node.orelse, env))
    if isinstance(node, ast.Call):
        return FUNCS[node.func.id](*[_eval(a, env) for a in node.args])
    raise ScriptError(f"cannot evaluate {type(node).__name__}")


def render(src: str, frames: int = 64) -> np.ndarray:
    """Returns float32 array (frames, FRAME_SIZE)."""
    tree = validate(src)
    x = np.arange(FRAME_SIZE) / FRAME_SIZE
    out = np.zeros((frames, FRAME_SIZE), dtype=np.float64)
    with np.errstate(all="ignore"):
        for i in range(frames):
            t = i / max(1, frames - 1)
            v = _eval(tree, {"x": x, "t": t})
            v = np.broadcast_to(np.asarray(v, dtype=np.float64), x.shape).copy()
            v[~np.isfinite(v)] = 0.0
            v -= v.mean()
            peak = np.max(np.abs(v))
            out[i] = v / peak if peak > 1e-9 else 0.0
    return out.astype(np.float32)


def builtin(name: str, frames: int = 64) -> np.ndarray:
    scripts = {
        "sine": "sin(tau*x)",
        "saw": "saw(x)",
        "square": "square(x)",
        "pwm": "square(x, 0.5 - 0.45*t)",
        "formant": "sin(tau*x) * sin(tau*x*(1 + 8*t))",
        # morph sine -> triangle -> saw -> square across the table
        "basic_shapes": ("(1-min(3*t,1))*sin(tau*x) + max(0, 1-abs(3*t-1))*tri(x)"
                         " + max(0, 1-abs(3*t-2))*saw(x) + max(0, 3*t-2)*square(x)"),
    }
    return render(scripts[name], frames)
