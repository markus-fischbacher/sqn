# Sine Qua Non (SQN), formula synthesizer

SQN is a synthesizer whose sound is described by formulas. Each voice is built from a small chain of formula slots
(oscillator, pitch, amplitude, filter, shaper, gate, note index), compiled to bytecode and played in real time.

**Status: Phase 0, prototypes and measurements. Not usable yet.** There is no release and no plugin to download.

## Targets

- macOS, **Apple Silicon only** (VST3 and AU, plus a standalone app)
- Windows (VST3)
- Linux: only built in CI, not tested and not supported

First hosts: Ableton Live and Logic Pro.

## Repository layout

| Path | Content |
| --- | --- |
| `docs/` | Planning documents and the formula language spec (German, authoritative) |
| `core/` | JUCE-free language core: formula compiler, interpreter, own math, engine, tests, benchmark ([README](core/README.md)) |
| `prototypes/` | Phase 0 prototypes (historical), e.g. the [interpreter prototype](prototypes/interpreter/README.md) |

## Build

See [core/README.md](core/README.md). It needs CMake 3.22+ and a C++20 compiler.

## Licence

SPDX-License-Identifier: `AGPL-3.0-only`. See [LICENSE](LICENSE) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

## Contributing

Outside contributions are not accepted yet, see [CONTRIBUTING.md](CONTRIBUTING.md). Bug reports are welcome.
To report a security problem, see [SECURITY.md](SECURITY.md).
