# SQN render probe (Phase 0)

> **Historical (noted 2026-12-29):** a Phase 0 measurement of 2026-12-19. Current plan: [`docs/PLAN.md`](../../docs/PLAN.md).

Gate: "Render probe holds 60 frames per second" (`docs/PLAN.md`, Phase 0). This probe measures it on the Apple M3 Pro. The Windows notebook is set aside for now.

## Build and run

```sh
cmake -S prototypes/render-probe -B build/render-probe      # Release, arm64, JUCE 9.0.7 via FetchContent
cmake --build build/render-probe -j
BIN="build/render-probe/sqn_render_probe_artefacts/Release/SQN Render Probe.app/Contents/MacOS/SQN Render Probe"

"$BIN" --path cg --scale 2 --size 960x600 --seconds 30        # one configuration, summary on stdout
prototypes/render-probe/run_matrix.sh "$BIN" 20 results.csv   # whole matrix (about 10 min)
```

Options: `--path sw|cg|gl`, `--scale 1|1.5|2`, `--size WxH`, `--seconds 30`, `--warmup 2`, `--hz 60` (`0` = every display refresh, shows headroom), `--csv file` (appends a row), `--audible` (default: audio is computed but output is silent), `--async` (see caveats).

The window must be visible and not covered (the vblank callback stops otherwise). Do not use the Mac while it runs.

## What it draws

One opaque component, repainted completely every frame (worst case; a real editor would repaint only what changed). Design size 960x600, scaled to the window:

- patch canvas: 8 slot nodes left to right by slot number plus macro, morph and output nodes, gradient fills, pre-blurred glow images (pulsing), ports with three shapes (circle, square, diamond);
- 18 cables as cubic curves with glow (3 strokes): solid (audio), dashed (control), dotted (modulation);
- 20 knobs (track arc, glow value arc, pointer, name, value text), values animated;
- 8 per-slot waveform thumbnails (96 points, filled);
- one oscilloscope, two channels with 1024 points each, graticule, zero-crossing trigger, glow;
- 48-bar gradient spectrum, two level meters, about 100 text labels (default and monospace font).

Audio data is real: the `sqn` interpreter (`../interpreter`) renders 16 voices of the pad patch (unison 4, notes retriggered every 3 s) on the audio thread. The mix goes to the UI through a lock-free `AbstractFifo`; the audio thread does not allocate, lock or wait. The engine only exposes the mixed output, so the 8 slot thumbnails are different zooms and offsets of that one tap (same drawing cost, not real per-slot signals).

## Rendering paths (checked in the JUCE 9.0.7 source)

| Path | What it is |
|---|---|
| `sw` | JUCE software renderer (`ComponentPeer::setCurrentRenderingEngine(0)`): rasterises on the CPU into an image, then blits. |
| `cg` | JUCE CoreGraphics renderer (engine 1, the macOS default). Apple's CoreGraphics through a layer-backed view (where the rasterising runs is not visible from JUCE). |
| `gl` | `juce::OpenGLContext` attached to the root component (GL 3.2 core; Apple has deprecated OpenGL on macOS, it runs on top of Metal). JUCE paints components into a GL framebuffer only when invalidated, so the probe still calls `repaint()` each vblank. |

JUCE 9.0.7 has no native Metal renderer. A Metal layer is used only by the compile-time option `JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS`, which still rasterises with CoreGraphics; it was **not measured**. The plan says "no OpenGL in the plugin" (multiple windows in hosts); `gl` is measured only to know what it would bring.

## Scaling

`scale` = physical pixels per logical unit (100 / 150 / 200 %). The Mac backing scale is fixed at 2, so the probe sets `Desktop::setGlobalScaleFactor(scale / 2)`. The pixel load is then the same as a Windows window at that scale (e.g. 960x600 at 150 % = 1440x900 pixels); on screen the window is smaller than at native 200 %. Window sizes: 960x600 and 1440x900 logical (same aspect ratio).

## Method

- Frames are driven by `VBlankAttachment` (display link), at 60 Hz target (every second refresh on this 120 Hz panel); `--hz 0` draws on every refresh.
- Per frame: the interval between two `paint()` starts and the time spent inside `paint()` (message thread, synchronous CoreGraphics, see caveats). Warm-up 2 s, then 20 s recorded. Also process CPU time (user + system, all threads) and the maximum audio callback time.
- Dropped frames: for an interval longer than 1.5 periods, `round(interval/period) - 1` frames count as dropped.
- Gate (60 Hz target): fps >= 59, p99 interval <= 1.5 periods (25 ms) and p99 paint <= 1 period (16.7 ms).

## Results (MacBook, Apple M3 Pro, built-in Liquid Retina XDR 120 Hz, macOS, AppleClang, Release, audio running, one run of 20 s each)

Target 60 fps:

| Path | Scale | Window | fps | dropped | interval p99 / max ms | paint mean / p99 / max ms | CPU % of 1 core | 60 fps gate |
|---|---|---|---|---|---|---|---|---|
| sw (JUCE software) | 100 % | 960x600 | 59.98 | 0 | 20.41 / 20.49 | 6.48 / 8.02 / 8.35 | 54 | PASS |
| sw (JUCE software) | 150 % | 960x600 | 60.01 | 0 | 20.41 / 20.88 | 10.24 / 12.09 / 12.43 | 77 | PASS |
| sw (JUCE software) | 200 % | 960x600 | 59.99 | 0 | 21.57 / 24.49 | 13.38 / 15.78 / 16.66 | 97 | PASS |
| sw (JUCE software) | 100 % | 1440x900 | 59.99 | 0 | 20.41 / 21.17 | 10.15 / 12.12 / 12.89 | 76 | PASS |
| sw (JUCE software) | 150 % | 1440x900 | 58.06 | 5 | 21.26 / 25.54 | 15.45 / 18.16 / 18.82 | 106 | FAIL |
| sw (JUCE software) | 200 % | 1440x900 | 42.51 | 220 | 27.03 / 27.80 | 21.94 / 25.31 / 25.73 | 110 | FAIL |
| cg (CoreGraphics) | 100 % | 960x600 | 60.00 | 0 | 20.37 / 21.09 | 3.01 / 4.17 / 4.79 | 44 | PASS |
| cg (CoreGraphics) | 150 % | 960x600 | 60.00 | 0 | 20.36 / 20.98 | 2.94 / 3.43 / 4.27 | 44 | PASS |
| cg (CoreGraphics) | 200 % | 960x600 | 60.02 | 0 | 20.39 / 20.77 | 2.90 / 4.19 / 4.98 | 43 | PASS |
| cg (CoreGraphics) | 100 % | 1440x900 | 60.00 | 0 | 20.38 / 21.33 | 2.42 / 3.48 / 4.22 | 39 | PASS |
| cg (CoreGraphics) | 150 % | 1440x900 | 60.01 | 0 | 20.37 / 20.85 | 3.32 / 4.95 / 5.54 | 49 | PASS |
| cg (CoreGraphics) | 200 % | 1440x900 | 60.02 | 0 | 20.21 / 21.39 | 4.11 / 5.17 / 5.94 | 58 | PASS |
| gl (OpenGL) | 100 % | 960x600 | 59.99 | 0 | 17.55 / 17.69 | 6.55 / 8.31 / 10.79 | 55 | PASS |
| gl (OpenGL) | 150 % | 960x600 | 59.99 | 0 | 17.42 / 18.48 | 7.88 / 9.66 / 15.99 | 62 | PASS |
| gl (OpenGL) | 200 % | 960x600 | 59.99 | 2 | 17.65 / 26.77 | 9.06 / 12.69 / 20.19 | 69 | PASS |
| gl (OpenGL) | 100 % | 1440x900 | 59.98 | 0 | 17.56 / 25.00 | 8.04 / 10.22 / 18.20 | 63 | PASS |
| gl (OpenGL) | 150 % | 1440x900 | 59.99 | 2 | 17.73 / 33.33 | 9.74 / 12.70 / 25.00 | 74 | PASS |
| gl (OpenGL) | 200 % | 1440x900 | 59.94 | 2 | 19.51 / 37.61 | 11.08 / 14.26 / 21.52 | 82 | PASS |

Uncapped (every display refresh, 200 %). The "display" rate is measured from the vblank callback and falls when the message thread is saturated:

| Path | Scale | Window | fps | dropped | interval p99 / max ms | paint mean / p99 / max ms | CPU % of 1 core | 60 fps gate |
|---|---|---|---|---|---|---|---|---|
| sw (JUCE software) | 200 % | 960x600 | 66.96 | 0 | 18.80 / 21.06 | 13.62 / 17.34 / 19.33 | 109 | n/a |
| sw (JUCE software) | 200 % | 1440x900 | 42.79 | 0 | 26.98 / 28.93 | 21.81 / 25.30 / 26.73 | 111 | n/a |
| cg (CoreGraphics) | 200 % | 960x600 | 120.03 | 0 | 8.45 / 8.87 | 1.65 / 2.27 / 2.55 | 49 | n/a |
| cg (CoreGraphics) | 200 % | 1440x900 | 120.02 | 0 | 8.60 / 11.59 | 1.62 / 2.13 / 2.37 | 49 | n/a |
| gl (OpenGL) | 200 % | 960x600 | 66.89 | 212 | 34.05 / 144.49 | 11.95 / 27.23 / 142.05 | 90 | n/a |
| gl (OpenGL) | 200 % | 1440x900 | 71.94 | 2 | 17.98 / 23.55 | 11.36 / 15.35 / 16.85 | 97 | n/a |

Raw data: `results-m3pro.csv` (includes the measured display rate and the audio callback maximum, 1.8 to 3.6 ms for 16 voices, no relation to the drawing path).

## Reading the results

- **`cg` (JUCE default on macOS) holds 60 fps everywhere**, with 2.4 to 4.1 ms of main-thread paint time per frame and 120 fps uncapped. This is the path the plugin editor will use.
- **`sw` is the problem path**: 13.4 ms per frame at 960x600/200 % (p99 15.8 ms, only just inside the 16.7 ms budget) and it fails the gate at 1440x900 with 150 % and 200 %. If the plugin must run with software rendering on a machine without a GPU (the cheap Windows notebook!), this load needs to be cut or drawn with caching. This is a Mac measurement of the JUCE software renderer, not a Windows result.
- **`gl` keeps the frame rate** but has occasional 2-frame hiccups at the larger sizes (p99 interval 33 to 38 ms, 2 dropped per 20 s) and a CPU cost of 55 to 97 % of one core, more than `cg`. The one uncapped 960x600 run with 212 dropped frames shows it is not steady at the limit. Not recommended anyway (hosts and several windows).
- **Gate on the M3 Pro: holds for the path in question (`cg`) at 100/150/200 % and both sizes.** Worst case here is deliberately heavy (everything repainted each frame, glow strokes everywhere).

## Caveats

- Frames are counted at `paint()`/repaint time, not at the moment they hit the screen. For `cg` and `gl` part of the work happens after `paint()` returns (CoreGraphics backing store, GL thread, WindowServer), so `paint()` times understate the cost; CPU % covers all threads and the uncapped 120 fps for `cg` shows there is headroom, but real on-screen latency or tearing was not measured. `--async` switches the window to JUCE's default asynchronous CoreGraphics mode (paint times then become even smaller and less meaningful).
- The display is 120 Hz ProMotion, but JUCE reports 60 Hz for it; the probe takes the real rate from the vblank callback. ProMotion can lower its refresh rate by itself; a 60 Hz target on a 120 Hz panel means every second refresh.
- Single 20 s runs; the table is not repeated. The `gl` hiccups and the `sw` 1440x900/150 % result (display rate dropped to 60 Hz) vary from run to run. Background load (indexing, other apps) was not controlled.
- Not measured: Windows, an external 60 Hz display, a plugin host, the Metal-layer variant, GPU frame times, thermal throttling over minutes.
- Real UI will repaint less than this probe (dirty regions, cached nodes), so the load here is an upper bound on drawing, but a real plugin also shares the host's CPU.

The app bundle is re-signed ad hoc as the last build step (`../../cmake/SqnResignBundle.cmake`) so `codesign --verify --deep --strict` passes.
