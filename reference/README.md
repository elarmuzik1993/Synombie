# AI sound-design synth: sandbox prototypes

Prototypes of the riskiest mechanisms from the implementation plan. These are a
reference and a test bed, not plugin code. The plugin itself is C++/JUCE (see plan).

## Layout

| Path | What it is |
| --- | --- |
| `synthproto/schema.py` | Parameter schema: dotted ids, units, ranges, log/linear, modulatable flags, compact LLM schema |
| `synthproto/patch.py` | Patch model: validation, clamping, atomic batches, mod routes, transactions, diff, undo/redo, sparse JSON presets |
| `synthproto/wavescript.py` | Sandboxed one-line wavetable expressions (whitelisted AST) |
| `synthproto/engine.py` | Offline numpy reference engine (2 wavetable oscs + unison, biquad filter, envelopes, LFOs, drive, delay) |
| `synthproto/analysis.py` | The AI's "ears": brightness, attack, release, width, movement rate, pitch, one-line summary |
| `synthproto/tools.py` | One tool registry (7 tools) + system prompt with reference patch |
| `synthproto/providers.py` | Anthropic Messages + OpenAI Chat Completions adapters (pure, no network), basic-schema mode, text tool-call fallback |
| `synthproto/agent.py` | Agent loop with step / tool-call / time budgets; leaves the transaction open for Accept / Reject |
| `synthproto/mcp_server.py` | MCP server over the same registry (Python MCP SDK low-level Server) |
| `rt/rt_handoff.cpp` | C++17 real-time handoff test: atomics + smoothing, SPSC pointer swap, garbage returned off the audio thread, allocation tripwire. Also built and run by the main build's ctest (`stress:`), in every preset including `asan` and `tsan` |
| `tests/` | 71 pytest tests (patch/tools, wavescript sandbox, ears and their accuracy on known signals, agent + providers + MCP) |
| `experiments/` | Sweeps and metrics that produce `results/*.json` |
| `results/` | Measured results quoted in the plan |

## Run

```bash
pip install numpy scipy pytest mcp     # Python 3.11+
python -m pytest -q                     # 71 tests (2 marked xfail: a known pitch bug)
python experiments/ears.py              # writes results/ears.json
python experiments/llm_metrics.py       # writes results/llm_metrics.json

cd rt
g++ -O2 -std=c++17 -pthread rt_handoff.cpp -o rt_O2 && ./rt_O2 paced 10
g++ -O1 -g -std=c++17 -pthread -fsanitize=thread rt_handoff.cpp -o rt_tsan && ./rt_tsan paced 6
g++ -O1 -g -std=c++17 -pthread -fsanitize=address,undefined rt_handoff.cpp -o rt_asan && ./rt_asan paced 6
```

`paced` runs the audio thread in real time (128 frames at 48 kHz); `flat` runs callbacks back to back.
The program exits non-zero if the audio callback allocates, a structure arrives out of order, or the garbage queue overflows.

## Not covered here

Real LLM calls (no network or keys in the sandbox: the fake LLM in the tests checks each request against the
provider's conversation rules instead), a C++ MCP SDK inside a plugin, DAW hosting and the GUI.
