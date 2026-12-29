# Specification of the effects v1.0 (Phase 2, package 11)

English translation of `docs/SPEC-effekte-v1.0.md` as of commit 9a1dd54, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status:** approved by Maxx on 21.12.2026 (“Adopt all proposals”); addendum on 21.12.2026: macro binding to effect knobs and logarithmic cutoff frequencies (sections 9a, 9b). The rules come from `PLAN.md` (“Own effects”, “Sound and signal processing”, section “Tail and idle”). Decisions that the plan left open are marked as “Approved (Maxx, 21.12.2026)”. The default values of the sound can still be changed after Maxx's listening test.
**Editorial correction (29.12.2026):** Statements brought in line with the code (format versions, number of host parameters, factory presets, patch change), no rule changed.
**Applies to:** plugin (VST3, AU) and standalone app on macOS Apple Silicon. Windows remains a target, is deferred.
**Code:** `core/include/sqn/effects.h`, `core/src/effects.cpp`; integration in `engine.cpp` (`Synth::renderChunk`), cost rule in `cost.cpp`, settings in `document.h`, host parameters in `host_params.h`, user interface `SidePanels.cpp` (class `EffectsPanel`, tab “Effects”). **Tests:** `core/tests/effects_tests.cpp`, `sqn_host_tests`, `sqn_ui_tests`, fuzzer (`core/fuzz`). **Measurements:** `docs/messwerte-phase2.md`.

## 1. What was added

Three fixed effects behind the voice mix, before the limiter: **chorus**, **delay** and **reverb**. Nothing more (no EQ, no compressor in version 1). They have no formula language; they are fixed, named knobs (section 3).

```
Voices → Chorus → Delay → Reverb → Master level, DC filter, Limiter → Output
```

## 2. Basic rules and why

| Rule | Why |
| --- | --- |
| The order is fixed: chorus, delay, reverb, then the existing limiter. | According to the plan. A fixed chain needs no user interface for repatching, and the limiter remains the last thing the signal sees: it also protects against peaks that an echo or the reverb builds up. |
| Every effect has dry/wet and on/off. Dry/wet is an **equal-power crossfade** (dry · cos, wet · sin, quarter circle): at 100 % you hear only the effect, in the middle the loudness stays about the same. **Approved (Maxx, 21.12.2026).** | According to the plan. A linear crossfade would have had an audible gap of 3 dB at 50 % for independent signals. Measured (`docs/messwerte-phase2.md`): with the default values, switching on changes the level by less than 1 dB. |
| **Off costs no computing time.** If all three are off, the engine does not touch a single sample (the sound is then bit-identical to a synth without effects). | According to the plan. The first five factory presets and the templates have the effects off: their checksums (`sqn_bench`, `sqn_render`) do not change (many presets of the bank use effects). |
| **Switching off fades out in 50 ms** instead of cutting off. The effect keeps running during the fade and stops afterwards. Switching on fades in in 50 ms, also the input of the effect; the effect starts with empty state. **(Input fade: approved by Maxx on 23.12.2026.)** | A hard switch-off would click, especially in the middle of a reverb tail. |
| **The tail keeps running after the notes are released.** The effects stand behind the voices, not inside them. | According to the plan. |
| **A preset change cuts nothing off:** The knobs run smoothly (mix, feedback, reverb time 20 to 50 ms), a new delay time is **crossfaded** (50 ms, two sample points), a change of the reverb quality fades out and in again in 30 ms. An effect that the new preset switches off rings out naturally (section 5). The effect states belong to the synth, not to the patch: they survive the patch change. | According to the plan (“crossfaded”, not cut off). |
| **Everything computes per sample with state, never per block.** Parameters are taken over once at the start of every `process()` call (like all settings) and then smoothed per sample. | Same samples for every block size (1, 7, 64, 4096): the same rule as for the voices (`core/README.md`, “block size equality”). Real time and offline bounce therefore sound the same. |
| **Fixed start values for every modulation.** The LFOs of chorus and reverb start with fixed phases at every (re)start of the effect, there is no randomness. | Offline rendering must be reproducible (plan, section “Stability”). |
| The feedback of the delay **always stays below 100 %**: the knob ends at 0.95, and the engine clamps once more. | Plan: so that nothing builds up. |
| The effects only see finite inputs (`NaN` and infinity become 0, huge values are clamped to ±1e30). If a value becomes non-finite nevertheless, it is replaced by 0 and the effect is restarted at the end of the block. | According to the rule “NaN or infinity never reach the output”. A NaN in a feedback loop would otherwise stay forever. |
| Nothing in the audio thread blocks, allocates memory or locks. All memory is created in `prepare()`. | Hard rule of the project; `sqn_rtsan_tests` switches effects over under RealtimeSanitizer. |
| The math comes from the own library (`math.h`: `sin`, `exp`), roots from the IEEE function `sqrt`. | Same values on Mac and Windows. |
| **Mono bass:** For chorus and reverb, the stereo width of the effect part below 120 Hz is pulled to the middle. | Plan (“mono bass”): the bass shall not cancel out in the mono sum. Not for the delay, because it does not change the input width (only with ping-pong, see 4.2; **proposal**, there too in case of doubt). |
| **Idle:** A switched-on effect that receives only silence (level below −140 dB, 1e-7) for longer than its tail computes nothing until sound arrives again. | Plan (“without voices and without tail the plugin computes nothing”). The CPU display stays at zero when idle. |

## 3. The knobs

All 19 knobs are at the same time **patch settings** (`settings` in the file, undo, command `SetSetting`) and **host parameters** (automation, MIDI learn of the standalone app). The keys are stable like all settings.

| Effect | Setting (file) | Host ID | Name in the host | Range | Default | Meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Chorus | `chorus_on` | `fx_chorus_on` | Chorus On | 0 / 1 | 0 | Switch |
| | `chorus_mix` | `fx_chorus_mix` | Chorus Mix | 0 … 1 | 0.30 | Dry/wet |
| | `chorus_rate_hz` | `fx_chorus_rate` | Chorus Rate | 0.05 … 5 Hz | 0.6 | Speed of the modulation |
| | `chorus_depth` | `fx_chorus_depth` | Chorus Depth | 0 … 1 | 0.50 | Depth of the modulation (up to ±6 ms) |
| Delay | `delay_on` | `fx_delay_on` | Delay On | 0 / 1 | 0 | Switch |
| | `delay_mix` | `fx_delay_mix` | Delay Mix | 0 … 1 | 0.25 | Dry/wet |
| | `delay_sync` | `fx_delay_sync` | Delay Sync | 0 / 1 | 1 | 0 = free time in ms, 1 = tempo-synced |
| | `delay_time_ms` | `fx_delay_time` | Delay Time | 1 … 2000 ms | 350 | free time (applies with `delay_sync` 0) |
| | `delay_note` | `fx_delay_note` | Delay Note | 0 … 12 | 5 (1/8) | note value (applies with `delay_sync` 1), list below |
| | `delay_feedback` | `fx_delay_fb` | Delay Feedback | 0 … 0.95 | 0.35 | Feedback |
| | `delay_pingpong` | `fx_delay_pp` | Delay PingPong | 0 / 1 | 0 | Ping-pong |
| | `delay_lowcut_hz` | `fx_delay_lowcut` | Delay LowCut | 20 … 1000 Hz | 20 | High-pass in the feedback |
| | `delay_highcut_hz` | `fx_delay_highcut` | Delay HighCut | 1000 … 20 000 Hz | 6000 | Low-pass in the feedback |
| Reverb | `reverb_on` | `fx_reverb_on` | Reverb On | 0 / 1 | 0 | Switch |
| | `reverb_mix` | `fx_reverb_mix` | Reverb Mix | 0 … 1 | 0.20 | Dry/wet |
| | `reverb_decay_s` | `fx_reverb_decay` | Reverb Decay | 0.2 … 10 s | 2.0 | Decay time of the lows (time down to −60 dB) |
| | `reverb_damping` | `fx_reverb_damp` | Reverb Damp | 0 … 1 | 0.5 | Damping of the highs |
| | `reverb_predelay_ms` | `fx_reverb_pre` | Reverb PreDly | 0 … 100 ms | 10 | Pre-delay |
| | `reverb_quality` | `fx_reverb_qual` | Reverb Quality | 0 … 2 | 1 | 0 Low (4 lines), 1 Normal (8), 2 High (16) |

**Note values** (`delay_note`, in quarter notes, ascending): 0 = 1/32, 1 = 1/16T, 2 = 1/16, 3 = 1/8T, 4 = 1/16., 5 = 1/8, 6 = 1/4T, 7 = 1/8., 8 = 1/4, 9 = 1/2T, 10 = 1/4., 11 = 1/2, 12 = 1/1. T = triplet, a dot = one and a half times.

**Default values, approved (Maxx, listening kit effects, 22.12.2026):** The amounts of chorus, delay and reverb fit, the reverb sounds natural, “Normal” remains the default quality, no level jump when switching on. All effects **off**, moderate mixes (chorus 30 %, delay 25 %, reverb 20 %), reverb 2 s, delay 1/8 with feedback 35 %. The default values are like this in the table and in `effects.cpp`; changing the numbers changes no saved file (values that equal the default are not written, section 7).

**Why almost all linear:** The host knobs map linearly onto the range (like `master` and `glide`). **Decided (Maxx, 21.12.2026):** The two cutoff frequencies (`delay_lowcut_hz` 20 … 1000 Hz, `delay_highcut_hz` 1000 … 20 000 Hz) map **logarithmically**, because the ear hears pitch in ratios: with a linear mapping, almost the whole knob travel would lie in the range above 5 kHz, and the range 20 … 200 Hz would be one millimetre wide. The formula is in section 9a.

## 4. How they work

### 4.1 Chorus

A modulated delay, two taps per channel. Centre 14 ms, deflected by up to ±6 ms times depth. The two taps of a channel swing in opposite directions, the channels are a quarter turn apart: that gives width. Reading uses **cubic interpolation** (Catmull-Rom). **Why cubic:** A linear interpolation is audibly noisy with modulated times (plan: “at least cubic”). The LFO is a sine that starts with phase 0 at every start.

### 4.2 Delay

Two delay lines (left, right, up to 4 s). **Time:** free (`delay_time_ms`) or from tempo and note value: `time = note value in quarters · 60 / tempo`. The tempo is that of the host, with the transport stopped and in the app the internal counter (the same source as `beat`). Times longer than 4 s are limited to 4 s (at 40 BPM, 1/1 would already be 6 s; **proposal**).

**Time changes crossfade:** If the time changes (tempo change, knob, other note value), it is not retuned gradually (that would give pitch jumps), but **crossfaded** from the old to the new time in 50 ms (two read heads, cubically interpolated). The tempo is taken over once per `process()` call.

**Filters in the feedback:** a high-pass (`delay_lowcut_hz`, first order) and a low-pass (`delay_highcut_hz`, first order). Every echo therefore sounds duller and thinner than the one before, as with a tape echo. **Proposal:** first order is enough for version 1.

**Ping-pong:** The input signal goes (as a mono sum) only into the left line; each line feeds the other. So the echoes jump from left to right. The switch crossfades in 20 ms (no click). The effect part is then very wide; the mono bass protection (2) does **not** apply to the delay (proposal).

**Feedback below 100 %:** at most 0.95; that is 0.45 dB loss per echo. The tail after the last sound: at 0.35 and 350 ms about 3.4 s down to −80 dB; at 0.95 a hundred and twenty echoes and more, the upper limit for the host is 10 s (section 6).

### 4.3 Reverb

A **Feedback Delay Network (FDN)**: 4, 8 or 16 delay lines with prime lengths (between 30 and 84 ms, distributed logarithmically, so that no lengths have a common divisor), mixed through a **Hadamard matrix**. The matrix loses no energy; the decay time comes only from the gain per line (`g = 10^(−3 · length / (sample_rate · decay_time))`). **Damping:** a low-pass in every line (`reverb_damping` 0 … 1 corresponds to 18 kHz … 1 kHz, exponential); the highs decay faster than the lows. In addition, **slowly modulated read positions** (±0.5 ms, fixed phases, from quality “Normal”), so that the reverb does not sound metallic, the **pre-delay** (0 … 100 ms) and 1 to 3 **all-pass diffusers** (Low 1, Normal 2, High 3) at the input. Even lines go to the left output, odd ones to the right.

**Quality level (plan: “it gets a quality level”):** Low (4 lines, without modulation), Normal (8), High (16). More lines sound denser and cost more computing time, the reverb counts in the cost rule (section 8). **Proposal:** default “Normal”. A change of the quality fades out and in again in 30 ms, the reverb starts empty.

**The reverb does not replace the JUCE reverb:** `juce::Reverb` (Freeverb) sounds metallic (plan); it does not occur.

## 5. On, off, preset change and the tail

- **Preset change (rule from `PLAN.md`: tails are not cut off):** The change of a whole patch (choosing a preset, loading a file, undo of a patch change; `ChangeAll` in the code) is reported to the synth (`Synth::markEffectsPatchSwap`).
  - **The new preset leaves the effect on:** Mix, time, feedback, reverb time and everything else run smoothly to the new values (section 2). The tail keeps sounding without interruption.
  - **The new preset switches the effect off:** The input of the effect fades out in 50 ms (a hard cut would come back later as a click from the buffers) **(Input fade: approved by Maxx on 23.12.2026.)**, then it gets **no more input**, and its settings are **frozen**. Its tail **rings out naturally** with the old settings; the dry signal returns to full loudness in about 20 ms (otherwise a jump at mix 100 %). When the tail has faded (at least 200 ms), the effect is bypassed and costs nothing any more. If the next preset switches it on again before that, it simply keeps running; input and dry signal return smoothly to their values.
  - The tail that `getTailLengthSeconds()` reports comes from the **new** settings; an effect that is ringing out no longer counts there. This only concerns an offline bounce that changes the preset in the middle of the export, and is intended.
  - Tested in `sqn_effects_tests` (“preset change”): the tail keeps sounding after the change (not below 30 % in the first 300 ms), then falls below −130 dB, no click; also the path via the `Session` (`SetPatch`).
- **Off with its own switch is a 50 ms fade-out**, then the effect stands (zero computing time, section 2). So a sounding reverb that is switched off with the on/off switch of the effect (or by automation) ends after 50 ms. **Approved (Maxx, 21.12.2026):** A switch that you operate yourself shall act at once. A “let it ring out” here too would be the alternative.
- The **voices** of an old patch keep running at a patch change (as before); the effect hears them like any other voice. *(From Phase 3 on, the change of a whole patch follows `SPEC-preset-management-v0.1.md`, 9.1 instead: the old voices fade out in about 10 ms, the effect tails keep ringing.)*
- **Note-off commands** (CC 123 and CC 120) only concern the voices. “All Sound Off” (CC 120) does **not** cut the reverb tail either. **Proposal:** leave it like this. The **Panic button** (SPEC-oberflaeche, section 2), however, also clears the tails: it fades out the effect output in about 30 ms and then empties the buffers. **Approved (Maxx, 21.12.2026).**

## 6. Tail length for the host

`getTailLengthSeconds()` reports the time until the **switched-on** effects have fallen below −80 dB after the end of the input, at most **10 seconds**. All three run in series, the times add up:

| Effect | Contribution |
| --- | --- |
| Chorus | 30 ms |
| Delay | time · (repeats + 1), repeats = `ln(10⁻⁴) / ln(feedback)` (with feedback 0: only the first echo) |
| Reverb | pre-delay + decay time · 80 / 60 (the decay time counts down to −60 dB) |

All effects off: 0 s. The number comes from the settings and the last known tempo (atomics, readable from every thread). It tracks **only the effects**; a long ring-out of the voices (amp formula) is still not reported by the plugin (plan: “computed from the current effect settings”).

## 7. Patch file: format 3

The effect settings are in `settings`. The format is an **extension** that an older program cannot ignore without a change in sound (it would leave out the reverb). By the rule of the patch specification (section 5) that means: **format version 3, but only if necessary**.

- An effect setting is **only written if it differs from the default**. All files without a changed effect setting stay byte-identical (saving, loading, saving changes nothing), and their render checksums stay the same.
- If **any** effect setting differs from the default **or** a macro binds an effect knob (section 9b), SQN writes `"formatVersion": 3`. Otherwise it stays at 1 or 2 (morph, XY, macro binding). Higher numbers take precedence: 4 (blocks) and 5 (macro on the filter resonance or a varying start of the oscillation), see the patch specification, section 5.
- Older files (format 1 and 2) load unchanged, the effects are off, the sound is bit-identical.
- This program does not load a newer file (format 6 and higher) (`SQN-F010`). The error message then says, for example, “version 6, up to 5”.

Range and type of the settings are checked on loading as for every setting (switches and choices must be integers; range errors are `SQN-F014`).

## 8. Computing budget

The effects need computing time regardless of the number of voices. It is **subtracted from the budget** before the voices are counted:

`voices = floor((budget · 48000 / sample_rate − cost of the switched-on effects) / cost per voice)`, at least 1.

The cost (model, reference computer Apple M3 Pro, ns per output sample, with safety factor, measured with `sqn_bench --cost-effects`): chorus 32, delay 11, reverb Low 21 / Normal 57 / High 140. All three with reverb “Normal”: 100 ns, about 2 % of the budget of 5208 ns. The rejection of a patch that is too expensive (`SQN-P033`) does **not** depend on the effects (it is defined at 48 kHz for one voice and must not change with a knob). Switching an effect on or off changes the voice limit, and `SQN-P034` reports it as before.

## 9. Parameter list: deviation from the plan

`PLAN.md` says: the effect knobs stand “in the parameter list directly behind the macros”. **That is not possible** without re-sorting released parameters: the list has been frozen since Phase 1 (decision 15, test `host_param_ids.txt`), and AU sorts by the version hint, which is the position in the list. A reordering would make old projects lose their automation.

**Ruling (Decided, Maxx, 21.12.2026):** The 19 effect knobs stand **at the end**, behind the morph positions (positions 81 to 99), with the version hints 81 to 99 (since the slot bypass the 8 switches “Slot n On” follow at 100 to 107). Old projects keep their automation. The order in the user interface is independent of that (own tab “Effects”).

Consequence: Live shows the parameters only after “Configure” (Phase 1 finding); the effect knobs must therefore be operable in SQN's own window (they are, tab “Effects”).

**MIDI learn:** The effect knobs are host parameters like `master`. The **MIDI learn assignment of the standalone app** (package 10) binds every host parameter and therefore also applies to them.

**Macros: Decided (Maxx, 21.12.2026).** Macros also control the effect knobs, all 19, so also the switches and the choices (see 9b). The binding has the same meaning as for the pool knobs (UI spec, section 3): range `min` to `max`, the macro takes precedence over the automation of the knob.

### 9a. Logarithmic cutoff frequencies (Decided, Maxx, 21.12.2026)

- **Mapping:** The normalised host value `n` (0 … 1) becomes `Hz = min · (max / min)^n`, the reverse direction is `n = ln(Hz / min) / ln(max / min)`. `n = 0` is exactly `min`, `n = 1` exactly `max` (the ends are exact, not computed). For the whole audible range 20 … 20 000 Hz the middle (`n = 0.5`) would be at about 632 Hz; the two knobs have their own ranges (low cut 20 … 1000 Hz: middle 141 Hz; high cut 1000 … 20 000 Hz: middle 4472 Hz), because the two cuts shall not cross over. The range of the setting stays unchanged, a patch or preset does not change because of this.
- **What stays:** The **value** is still Hz: in the patch file (`delay_lowcut_hz`, `delay_highcut_hz`), in the display (host text and user interface) and in the command `SetSetting`. Only the mapping **normalised host value ↔ Hz** is logarithmic. The host parameter IDs, their order and their number (107) do not change (test against `host_param_ids.txt`).
- **Consequence for automation (deliberate, no consideration for previews):** An automation of these two knobs recorded in the DAW means other Hz values after this change than before (at `n = 0.5`, for example, 141 Hz instead of 510 Hz for the low cut). This is acceptable because there is no release yet, only previews. Before the first beta the mapping is frozen, just like the IDs.
- **User interface:** The slider in the tab “Effects” uses the same mapping (`fxFromNorm` / `fxToNorm`, `core/include/sqn/effects.h`), so it feels just like the host knobs. The range of a macro binding of these knobs is **also swept geometrically** (`from · (to / from)^m`), otherwise almost the whole macro travel would lie at the top of the range.
- **Computing:** With the own math library (`math::exp`, `math::log`), so the same on Mac and Windows; without lock and without memory, so it can also be used in the audio thread (the host automation is converted there).

### 9b. Macro binding to effect knobs (Decided, Maxx, 21.12.2026)

- **Commands:** `BindEffectMacro` (`fx`, `macro`, `lo`, `hi`) and `UnbindEffectMacro` (`fx`) (`core/docs/commands.md`). `fx` is the number of the knob in the table of section 3 (0 = Chorus On). There is at most one binding per knob, one macro may control many knobs. `lo` and `hi` lie within the range of the knob (`SQN-C011` otherwise), in any order (`lo` > `hi` reverses the direction). Undo and redo work as with `BindMacro`. It is a pure value change: no recompilation of the patch.
- **Meaning:** The knob reads `lo + m · (hi − lo)` (`m` = value of the macro, 0 … 1), for the two Hz knobs geometrically (9a). The own value and host automation of the knob do not count as long as the binding exists (“Automation paused while M… controls this.”). The document keeps the own value (it comes back when the binding is removed).
- **Switches and choices:** The value is rounded to the nearest integer. A switch from 0 to 1 is therefore **off below 0.5 and on from 0.5**; a choice (note value 0 … 12, quality 0 … 2, sync, ping-pong) snaps to integers. The existing binding model (value and range in the units of the knob) carries this without a special case; only the rounding is added. A switch that a macro turns on and off fades in and out in 50 ms like one operated by hand (section 2).
- **Audio thread:** The synth gets the binding as atomics (`Synth::setEffectMacro`) and recomputes the value once per `process()` call, after that the effect chain smooths per sample as before. No lock, no memory. A macro movement is quantised to block boundaries like any host automation. Tail length, cost rule and voice limit compute with the value that the macro is currently producing.
- **User interface:** In the tab “Effects”, a right-click on a knob opens the same menu as in the tab “Knobs”: “Connect to macro” → M1 to M8, “Disconnect from macro” (UI spec, section 3). A bound knob shows, like a bound pool knob, “← M1 Name” on the right, a range bar with two handles and a mark for the macro position below the line, its slider (or the choice) locked and the note “Automation paused while M1 controls this.” as a tooltip. This makes the tab taller by the height of the bar.
- **Patch file:** see `SPEC-patch-format-v1.0.md`, section 3a (“Macro binding to effect knobs”): an entry with `"setting"` instead of `"knob"`, **format 3**.

## 10. Verification

- `sqn_effects_tests`: tables and default values, **off = bypass** (the chain touches nothing, `active()` is false), **block sizes 1, 7, 64, 333, 4096 bit-identical** for every effect, with and without host tempo, finite output under randomness (all knobs, invalid values, NaN, infinity, huge inputs, silence), feedback at the maximum stays bounded and decays, **tail** below −80 dB after the reported length, **idle** (exact zeros after the tail), **switching without clicks** (13 changes, largest jump after switching at most twice the one before), **tempo sync** equal to the free time in ms and tempo change without a jump, level, patch file (format 3, round trip, byte-identical without effects, older formats, error cases), no recompilation when an effect knob changes, cost rule.
- Macro binding and log mapping: `sqn_effects_tests` (“macros”: commands, value, precedence over automation, switches, file round trip, old files, error cases), `sqn_host_params_tests` (0 → min, 1 → max, middle, strictly increasing, inverse, the number and order of the IDs, all other settings linear), `sqn_ui_tests` (menu, display, band, switches, slider with log feel).
- `sqn_host_tests` (VST3 and AU): 107 parameters, names, default values, switches as two-step parameters, display texts, **tail length** (off: 0 s, reverb 2 s: 2.68 s, 10 s capped), the reverb keeps sounding after the note ends, three sample rates, block size equality through the host.
- Fuzzer (`core/fuzz`): effect setters in the event scripts, random documents with effects are saved and loaded.
- `sqn_rtsan_tests`: effects are switched over in the real-time context (runs only with clang ≥ 20, in the CI job “RealtimeSanitizer”).
- Preset change: the tail keeps sounding and rings out, no click, the user switch fades out in 50 ms (`sqn_effects_tests`).
- By hand (`TESTPROTOKOLL-phase2.md`, section 7): listening to chorus, delay, reverb; tail in the Live bounce.
