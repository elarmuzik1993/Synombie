"""Does the AI's 'ears' feature set actually respond to the knobs?
Sweeps one parameter at a time through the tool layer (exactly what the LLM
would call) and records the measurements. Writes results/ears.json."""
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from synthproto import tools as T  # noqa: E402


def measure(setup, mods=(), hold=1.0, note=48):
    s = T.Session()
    base = [{"id": "osc1.wt_pos", "value": 0.66}]  # saw-ish: harmonically rich
    s.patch.set_params(base + setup)
    for m in mods:
        s.patch.add_modulation(*m)
    t = time.perf_counter()
    res, err = T.call(s, "render_and_analyze", {"note": note, "hold_s": hold})
    assert not err, res
    res["_ms"] = round(1000 * (time.perf_counter() - t), 1)
    return res


def run():
    out = {}
    out["cutoff_vs_centroid"] = [
        {"cutoff_hz": c, "centroid_hz": measure([{"id": "filter.cutoff_hz", "value": c}])["centroid_hz"]}
        for c in (250, 500, 1000, 2000, 4000, 8000)]
    out["attack_vs_measured"] = [
        {"attack_ms": a, "measured_attack_ms": measure([{"id": "env1.attack_ms", "value": a}], hold=1.5)["attack_ms"]}
        for a in (2, 50, 200, 800)]
    out["release_vs_measured_-40dB"] = [
        {"release_ms": r, "measured_ms": measure([{"id": "env1.release_ms", "value": r}])["release_ms"]}
        for r in (50, 300, 1500)]
    out["unison_vs_width"] = [
        {"voices": v, "width": measure([{"id": "osc1.unison_voices", "value": v},
                                         {"id": "osc1.unison_detune", "value": 25}])["stereo_width"]}
        for v in (1, 3, 7)]
    out["lfo_rate_vs_measured_movement"] = []
    for r in (0.5, 2, 6):
        f = measure([{"id": "lfo1.rate_hz", "value": r}, {"id": "filter.cutoff_hz", "value": 1500}],
                    mods=[("lfo1", "filter.cutoff_hz", 0.3)], hold=4.0)
        out["lfo_rate_vs_measured_movement"].append(
            {"lfo_hz": r, "measured_hz": f["movement_rate_hz"], "depth": f["brightness_movement"]})
    out["wt_pos_vs_centroid_unfiltered"] = [
        {"wt_pos": p, "centroid_hz": measure([{"id": "osc1.wt_pos", "value": p}, {"id": "filter.enabled", "value": False}])["centroid_hz"]}
        for p in (0.0, 0.33, 0.66, 1.0)]
    out["drive_vs_centroid"] = [
        {"drive": d, "centroid_hz": measure([{"id": "fx.drive", "value": d}, {"id": "filter.cutoff_hz", "value": 1500}])["centroid_hz"]}
        for d in (0.0, 0.5, 1.0)]
    f = measure([])
    out["pitch_check"] = {"note": 48, "expected_hz": 130.8, "measured_hz": f["pitch_hz"]}
    out["example_summary"] = measure([{"id": "osc1.unison_voices", "value": 7}, {"id": "filter.cutoff_hz", "value": 1500},
                                      {"id": "lfo1.rate_hz", "value": 2}], mods=[("lfo1", "filter.cutoff_hz", 0.3)], hold=2.0)["summary"]
    times = [measure([{"id": "osc1.unison_voices", "value": 16}], hold=1.0)["_ms"] for _ in range(5)]
    out["render_analyze_ms_1s_note_16_voices"] = {"median": sorted(times)[2], "max": max(times)}
    return out


if __name__ == "__main__":
    r = run()
    os.makedirs("results", exist_ok=True)
    json.dump(r, open("results/ears.json", "w"), indent=1)
    print(json.dumps(r, indent=1))
