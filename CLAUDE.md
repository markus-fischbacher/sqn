# Sine Qua Non (SQN) – formula synthesizer

Read `docs/PLAN.md` (German, full project plan with all review decisions) before changing anything.
This file only holds the fixed rules. If the two disagree, ask Maxx and then fix the plan.

## Working agreement

- The owner (Maxx) has strong C++ skills but no math/DSP background. Explain math in plain words and always say why a rule exists.
- Talk to Maxx in German. Code, comments, commit messages, README, CONTRIBUTING, issue templates and MCP texts are English.
- Specifications and developer docs (formula language, block format, MCP) are written in German, because Maxx reviews and approves them. The German version is authoritative. Translate to English only when needed, at the latest before the first public release.
- Plan first: do not start implementing a phase before its gate in `PLAN.md` is understood. Current phase: 5 (release), see `docs/PLAN-phase5.md`.
- Build and test locally before every push or PR. CI on GitHub runs afterwards.
- No outside contributions (no contributor agreement yet). Do not add code from other projects without checking its license.

## Product

- Name: **Sine Qua Non**, abbreviation **SQN**, bundle ID `com.klirrwerk.sqn`. Always show the name with the addition "Formel-Synthesizer" (en: "formula synthesizer") where users first see it.
- VST3 plus AU (Mac), plus a standalone app and three own effects. JUCE, C++.
- Targets: macOS **Apple Silicon only** (no Intel, no Universal Binary, no Rosetta), Windows (later; 1.0 is Mac only, Windows ships as a marked preview, decision 2026-12-27). Linux is only built, not supported.
- Windows tests on the cheap Windows notebook are deferred for now (decision 2026-12-19); focus on Apple Silicon. Windows stays a target.
- Hosts that must work first: Ableton Live and Logic Pro. Test in Live during a phase, add Logic at the end of each phase (before the gate counts as passed). Exception: the Logic tests of phase 3 and the Live rows 2.1, 3.4 and 3.7 were skipped and stay "not tested" (decision 2026-12-27).
- Licence: AGPLv3, public repo in the personal GitHub account `markus-fischbacher` (no organization). The preset bank is under the AGPLv3 too (decision 2026-12-24).
- No AI code in the synth, no network requests, no API keys. AI access only through the MCP server (off by default).
- No automatic update check in v1. No telemetry.

## Engine rules

- One engine, 8 role slots (Osc, Pitch, Amp, Filter, Shaper, Gate, Note-Index). Instrument types are presets, not separate engines.
- Formula language: no loops, no recursion, round brackets only, decimal point always, power as `pow()` and `^`. Compiled to bytecode, swapped lock-free.
- Parameter pool: 64 knobs `k1`–`k64` and 8 macros `m1`–`m8`. Chaining is forward-only (slot n only reads slots below n). No feedback in v1.
- Audio thread: never block, never allocate, never lock. NaN or infinity must never reach the output.
- Phase is stored in turns (0–1). Use the project's own math library so the math functions return bit-identical values on Mac and Windows; full patch output must match within -100 dB.
- Aliasing: oversampling per slot **plus** ADAA where it applies. Plugin latency is fixed at 0 (minimum-phase oversampling).
- Voices: polyphony 1–32 (default 16), oldest voice yields with a 2 ms fade, modes Poly/Mono/Legato, pitch bend ±24 (default ±2). Unison voices count toward the limit.
- When the host transport is stopped, use the internal beat counter. Say "beat" = position in beats; the UI says "Rechenrate: schnell/langsam", never "Takt" for compute rate.

## Build and compiler rules

- `-ffp-contract=off`, no fast-math, no `-march=native`. The x86 baseline is fixed in Phase 0.
- Plugin IDs are frozen before the first beta: AU manufacturer `Klrw`, AU plugin `Sqn1`, fixed VST3 class ID.
- Windows signing: unsigned beta with a SmartScreen note. Apply to SignPath Foundation after the first release.
- macOS signing: betas are ad-hoc signed, not notarized, and ship with an install note. Maxx buys a paid Apple Developer account before 1.0 (decision 2026-12-27).
- A long run (8 h) is only tested locally when needed. It is not a gate criterion.

## UI and docs

- Canvas follows slot numbers left to right (no backward cables). Text = default value, knob = current value.
- Default window 960×600 logical, minimum 800×500. Signal types are also shown by line style and port shape.
- UI and user guides: German and English. Terminology table is mandatory in Phase 0. Error catalog with IDs, each with a help page. Help is Markdown shipped in the plugin. Address users with "Du".
- Reference, tooltips, editor help and MCP texts are generated from one metadata source.
