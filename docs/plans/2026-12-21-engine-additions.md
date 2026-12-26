# Engine additions: noise, more modulators, a third oscillator

Wanted by the user on 2026-12-21; planned for the product phase (ENG-12 to ENG-14 in the RDD),
not scheduled yet.

**Why.** The MVP engine has 2 oscillators, 2 envelopes and 2 LFOs, enough to judge sound
quality. Many sounds need noise (breathy pads, pluck and snare transients, wind, risers), and
bigger patches need more modulators.

**What.**
- **Noise generator (ENG-12):** a noise source per voice with its own on/off and level, mixed
  with the oscillators before the filter, and a colour knob (white to darker). Its level is a
  mod target, so env2 can shape a noise burst on a pluck.
- **More modulators (ENG-13):** four LFOs in the finished engine (lfo3 and lfo4 join lfo1 and
  lfo2) and env3, each a new mod source.
- **Third oscillator (ENG-14):** osc3, like osc1 and osc2.

**How it fits what is built.**
- Each addition is new parameters in the schema (`src/schema/Schema.cpp`); host parameters, the
  knob page and the LLM's list are generated from it. New mod sources and targets join the lists
  in `Schema.cpp` and `dsp::ModRoutes`; the modulation panel and the MCP tools pick them up.
- Only new ids: existing ones are never renamed or renumbered. Presets are sparse, so old ones
  load with the new parts at their defaults (noise off).
- The prototype in `reference/` gets each addition first, as for the rest of the engine.

**Costs to check when building.**
- CPU: noise, LFOs and envelopes are cheap; a third oscillator with up to 16 unison voices is
  not. The CPU test (NFR-03) runs at 7 to 9% of its 10% budget on Windows today, so osc3 waits
  for the profiling on the M1 Mac or a new budget.
- The MCP instructions are cut at 4096 characters and the parameter list fills 2323 of them;
  past a few more sections the list moves behind a tool (ENG-09's `describe_params`).
- The generated knob page gets crowded; the Vital-style editor (UX-05) replaces it.
