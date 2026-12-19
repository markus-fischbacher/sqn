# SQN Host Test (Phase 0 prototype)

A throw-away test harness, **not** the synth. It checks what Ableton Live (and later Logic) do with the
things the plan depends on. Test identity (not the frozen product IDs): name "SQN Host Test",
AU `aumu SqHt Klrw`, bundle id `com.klirrwerk.sqn.hosttest`. Formats: VST3, AU, Standalone. Apple Silicon only.

What it does:

1. 79 parameters in the planned order: `m1`-`m8`, `xy_x`, `xy_y`, 5 fixed, `k1`-`k64`. A button renames
   `k1`-`k16` at runtime (`updateHostDisplay` with `withParameterInfoChanged`). The renamed state is saved in the project.
2. A scrollable slider panel (right side of the window) with one slider per parameter, so Live's Configure
   mode can pick them up (Live does not list the parameters on its own). Names follow the runtime rename.
3. Live readout of all values (6 decimals) to check automation.
4. Formula text field that logs every key that reaches it. Built-in right-click menu: cut/copy/paste/undo/redo.
5. Echo server on `127.0.0.1`, port 47800 (next free one up to 47899), own thread. Started on the first
   `prepareToPlay` or editor open, never in the constructor, so a plugin scan opens no port.
6. Transport readout from the play head: BPM, beats, bar, time signature, playing/recording/looping,
   with a yes/NO flag per field that tells whether the host reports it at all.

Audio: a quiet sine per MIDI note-on (no allocation, no locks in `processBlock`).

## Build

```sh
cmake -S prototypes/host-test -B build/host-test -G Ninja
cmake --build build/host-test
```

Outputs are in `build/host-test/sqn_host_test_artefacts/Release/`. Nothing is installed automatically
(`COPY_PLUGIN_AFTER_BUILD` is off). The German test protocol with copy commands is in
[TESTPROTOKOLL.md](TESTPROTOKOLL.md). JUCE 9.0.7 is fetched by CMake (AGPLv3).

The VST3, AU and Standalone bundles are re-signed ad hoc as the last build step (`../../cmake/SqnResignBundle.cmake`);
otherwise the seal is broken (Live rejects the VST3 as "not a plugin") and `codesign --verify --deep --strict` fails.

Install notes for the probe release: [INSTALL.md](INSTALL.md). The release workflow is `.github/workflows/release-probe.yml` (tag `probe-v*`).
