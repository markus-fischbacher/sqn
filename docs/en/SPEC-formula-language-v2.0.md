# SQN formula language – Language version 2: new built-in operators

English translation of `docs/SPEC-formelsprache-v2.0.md` as of commit 9a1dd54, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status: Approved by Maxx on 23.12.2026.** As of 29.12.2026 (on 29.12.2026 only brought in line with the code, editorial changes, no rule changed). Supplements `SPEC-formelsprache-v1.0.md`. What is written there stays valid unless something else is written here. Built from 23.12.2026 on (`PLAN-phase3.md`).

What is marked **(decided Lx)** was decided by Maxx on 23.12.2026 (L18 and L19 on 24.12.2026). Question, options and reason are at the end under “Decisions”.

## 1. Scope

Decided on 23.12.2026 (`PLAN-phase3.md`, question 1): **noise, Lorenz, logistic map and band-limited waves**. Prime number table and Collatz do **not** belong to it. In addition there is the phase counter `phasor(f)` **(decided L14)**: Maxx thereby extended the scope of question 1 personally.

The four groups cannot be written as a block file: They need randomness, a memory of their own or long sums, and the language has no loops. `phasor` needs a memory of its own that starts again at 0 when it overflows.

| Name | Delivers | Range | Roles | Memory per voice |
| --- | --- | --- | --- | --- |
| `noise()` | white noise (decided L1) | −1 to just below 1 | Osc, Shaper | counter |
| `pink()` | pink noise (decided L1) | −1 to 1 | Osc, Shaper | counter and filter |
| `randstep(rate)` | random steps, `rate` new values per second (decided L2) | −1 to just below 1 | all | two numbers |
| `logistic(r, rate)` | chaotic step sequence | −1 to 1 | all | two numbers |
| `lorenz(freq)` | chaotic, soft oscillation | −1 to 1 | all | five numbers |
| `blsaw(ph)` | sawtooth without aliasing | about −1.18 to 1.18 | Osc, Shaper | last phase |
| `blsqr(ph, width)` | square and pulse without aliasing | about −1.35 to 1.35 | Osc, Shaper | last phase |
| `bltri(ph)` | triangle without aliasing | −1 to 1 | Osc, Shaper | last phase |
| `phasor(f)` | phase that runs from 0 to 1 `f` times per second (decided L14) | 0 to just below 1 | all | one number |

“All” also means Note-Index, control formulas of morph nodes and parameter morph. “Osc, Shaper” are the roles with compute rate “fast”. In a slow role (about 1500 values per second), noise and band-limited waves are a validator error (`SQN-P041`). The error text names the replacement: `randstep` or `saw`.

**Why:** Noise with “one value per computation step” would depend on the sample rate in slow roles. And a band-limited wave as an LFO is of no use.

## 2. Common rules

### 2.1 Memory

All nine functions are **stateful operators** like `integ`: never computed in advance, in `select` both branches run, they count towards the limit of 16 per slot (`SQN-P026`), and a slot with them never sleeps at a morph end.

| Event | Behaviour |
| --- | --- |
| New note | Everything begins at the start value |
| Legato transition | Keeps running, it is not a new note |
| Mono retrigger | Begins anew |
| Voice stealing | The old voice keeps its state during the 2 ms, the new one begins fresh |
| Slot off (bypass) | State stands still and continues from there when switched on (existing rule 2) |
| Release, sustain pedal | No effect |

The memory block per operator has grown for Lorenz (five `double`) and pink (filter, seven `double`) and is 120 bytes today. It is allocated in advance. The audio thread requests no memory.

### 2.2 Seeds: same patch, same notes, same sound

A **seed** is the start number of a random generator. Same seed, same sequence. SQN uses no randomness from the operating system, no clock time and no counter of “how many notes have already come”. Otherwise a bounce would sound different from playback.

The mixing function is the final part of SplitMix64 (published in the public domain), only unsigned integers with 64 bits, overflow counts modulo 2^64:

```text
mix(z):  z = z + 0x9E3779B97F4A7C15
         z = (z XOR (z >> 30)) * 0xBF58476D1CE4E5B9
         z = (z XOR (z >> 27)) * 0x94D049BB133111EB
         return z XOR (z >> 31)

seed = mix( mix( mix( mix(slot_id) XOR aufruf_nr ) XOR note ) XOR unison_nr )
```

| Component | Meaning | Why |
| --- | --- | --- |
| `slot_id` | Fixed slot number from the patch, not the position. Control formula of a morph node: 0x100 plus node number | Moving a slot does not change the sound. Two slots make noise independently |
| `aufruf_nr` | 0, 1, 2 … for every call with randomness in the formula, from left to right (without `bl…` and `phasor`) | `noise() - noise()` is thus not simply 0 |
| `note` | Played key at the start of the voice (Legato: the first) | Otherwise the notes of a chord add up in phase: three notes would be 9.5 dB louder instead of 4.8 dB |
| `unison_nr` | 0 to 7 | Otherwise unison would only be the same noise, louder |

Velocity does **not** go in. **Consequence (decided L3):** The same key sounds exactly the same at every key press. Good for kick click and tests, with fast hi-hats you hear the repetition (“machine gun”).

A newly inserted call further to the left shifts the numbers behind it. If you want to use **the same** noise twice, put it into a slot and read `s1`. In the parameter morph the node computes with the `slot_id` of slot A.

### 2.3 Equality on arm64 and x86

- Only `+ − × ÷` in `float`/`double` and integers, no system math functions, `-ffp-contract=off`, no fast-math (rules from v1).
- The order of computation steps in this document is binding. Floating-point numbers are not interchangeable: `(a*b)*c` can differ in the last bit from `a*(b*c)`.
- Block and single-sample evaluation call the same function. The block size changes nothing.
- Every argument is checked first: NaN or infinity becomes 0, after that it is limited to the allowed range. NaN never arises.

**Sample rate:** The sound is bit-identical at the **same** sample rate. Between 44.1 and 96 kHz it should sound **comparable** (same loudness, same timbre). The time steps are therefore always defined in seconds, never “per sample”.

## 3. Noise

### 3.1 `noise()`

**White noise** contains all pitches equally strongly. The values are uniformly distributed between −1 and 1.

```text
n     = counter of calls since note start (integer, begins at 0)
i     = (n * 48000) / sr_slot          (integer division, sr_slot as an integer)
k     = mix(seed + i * 0x9E3779B97F4A7C15) >> 40      (24 Bit)
wert  = (k - 8388608) / 8388608                        (exact in float)
```

So the values come from a fixed **grid with 48,000 values per second**, no matter how fast the slot computes. `sr_slot` is the rate after oversampling.

**Why a grid:** A new value per sample spreads the same power over twice the frequency range at 96 kHz. In the audible range it would then be about 3 dB quieter. With the grid the deviation is (calculated, formula for holding a value):

| Rate of the slot | 1 kHz | 10 kHz | 20 kHz |
| --- | --- | --- | --- |
| 44.1 kHz | +0.4 dB | +0.4 dB | +0.4 dB |
| 48 kHz | 0 | 0 | 0 |
| 96 kHz | 0 dB | −0.5 dB | −2.0 dB |
| 192 kHz | 0 dB | −0.6 dB | −2.5 dB |

At 44.1 kHz every grid value is used at most once (checked for 100,000 samples), the noise stays white. **Level:** RMS (mean strength) 0.577, that is −4.8 dBFS.

**Test values:** `seed = 0`, `i = 0 … 4`, as `k − 8388608`: 6430888, −1148770, −7945123, 7900088, −6604407.

### 3.2 `pink()`

**Pink noise** gets quieter towards high tones, by 3 dB per octave. It therefore sounds equally loud in every octave and softer than white noise.

**Method:** The grid noise from 3.1 runs through a fixed filter: six simple low-passes side by side, plus a direct part and a part delayed by one grid step. Everything is added. The structure is known as Paul Kellet's method. **We do not use those published numbers:** All filter values are computed by ourselves **(decided L5)**. **Why:** This way no number carries someone else's terms of use.

The filter computes **on the grid**, not at the sample rate: per sample as many steps as the grid index has advanced (at 96 kHz often none, at 44.1 kHz sometimes two). In between the value is held.

**Target:**

| Quantity | Requirement |
| --- | --- |
| Slope | −3.01 dB per octave (power proportional to 1/frequency) |
| Range | 20 Hz to 20 kHz |
| Deviation of the filter at 48 kHz | at most 0.1 dB up and down |
| Sample rates | 44.1, 48, 88.2, 96, 176.4 and 192 kHz: up to 8 kHz at most 0.5 dB, above that only the known damping by holding on the grid (table in 3.1) |
| Loudness | RMS (mean strength) 0.18, that is −15 dBFS **(decided L4)** |
| Limit | never above 1 |

**Filter values (computed 23.12.2026, to be confirmed when building).** `w` is the noise value from 3.1, all states are `double` and start at 0. The order is binding:

```text
b0 = 0.99812100*b0 + w*0.07260166
b1 = 0.99051735*b1 + w*0.08375607
b2 = 0.96389146*b2 + w*0.15303775
b3 = 0.86967900*b3 + w*0.29020443
b4 = 0.58338401*b4 + w*0.55258918
b5 = -0.92218048*b5 + w*(-0.08682029)
y  = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w*0.61615585      afterwards: b6 = w*0.14028770
wert = clamp(y * 0.1, -1, 1)
```

**This is how the values were determined:** A throwaway script in Python shifted the 14 numbers (six feedbacks, six strengths, direct, delayed) until the largest deviation from −3 dB per octave at 241 frequencies between 20 Hz and 20 kHz was as small as possible (method of least squares, afterwards the worst places weighted more). The start was own values, distributed evenly over the pitches, not Kellet's. Five different starts ended at the same result. Finally the strength was set so that `y` has the RMS 1.8.

**Measured (computed 23.12.2026, to be confirmed when building):**

| What | Result |
| --- | --- |
| Deviation of the filter at 48 kHz, 20 Hz to 20 kHz | at most 0.011 dB |
| Outside | 10 Hz: −0.7 dB, 5 Hz: −2.7 dB, 22 kHz: −0.1 dB |
| Trial run with the real noise generator, third-octave bands, 44.1 kHz | at most 0.1 dB up to 16 kHz, in the band around 20 kHz −0.2 dB |
| Trial run 48 kHz | at most 0.05 dB |
| Trial run 88.2 and 96 kHz | at most 0.5 dB up to 10 kHz, around 20 kHz −2.1 dB (holding on the grid) |
| Trial run 176.4 and 192 kHz | at most 0.6 dB up to 10 kHz, around 20 kHz −2.6 dB (holding on the grid) |
| RMS of the output | 0.180 (−14.9 dBFS), the same at all sample rates |
| Largest peak in 960 million values (16 seeds) | 0.976 |

**About the limit, honestly:** The 0.976 is measured, not proven. Mathematically, a very particular, practically never occurring random sequence could drive up to 5.6. That is what the `clamp` is for: It guarantees “never above 1” and would cap a value in such a case. `noise()` with RMS 0.577 lies about 10 dB above that.

In the first milliseconds the lows are missing, because all filter values start at 0. This is the same for every note.

**Tests when building:** Compute the curve from the filter values (limit 0.1 dB at 48 kHz), third-octave band levels per sample rate from a long playback, peak and RMS, plus bit test values. The fitting code then goes into the repository as a tool, so that the values can be recomputed.

**Test values** for `y` (before the factor 0.1), `seed = 0`, grid steps 0, 1, 2, 3, 4, 999 and 9999: 0x1.4a02016303e8cp+0, 0x1.39180efdf37f1p-1, −0x1.427c25f06be19p+0, 0x1.eceae93c6d4adp-1, −0x1.42e21192bf10ep-1, −0x1.45b9dab9033e1p+1, −0x1.4081a1f47a1a5p-2 (computed 23.12.2026, to be confirmed when building).

### 3.3 `randstep(rate)`

A new random value `rate` times per second, held in between. This is the random source for Pitch, Amp, Filter and Gate.

```text
Start:  u = 0, j = 0
per sample or tick:   wert = random value(seed, j)  as in 3.1 with j instead of i
                      u = u + rate * dt
                      while u >= 1:  u = u - 1,  j = j + 1
```

`rate` is limited to 0 to 48,000, in slow roles to 0 to 1000 **(decided L6)**, so that at most one step occurs per tick. `rate = 0` holds the first value. **Why a counter instead of `floor(t * rate)`:** If you turn `rate`, the sequence would otherwise jump wildly, because the whole past shifts along.

## 4. Chaos

**Chaos** means: The sequence is completely computed, so always the same, but tiny differences grow quickly. Therefore “almost the same” is not enough, every bit has to be right. Both operators compute in `double` (`PLAN.md`, math review).

### 4.1 `logistic(r, rate)`

The **logistic map** computes the next value from the last: `x = r * x * (1 − x)`.

| Part | Definition |
| --- | --- |
| `r` | limited to 3.57 to 4. Determines how wild it is |
| `rate` | steps per second, limits as for `randstep` |
| Start value | `x = 0.1 + 0.8 * z` with `z = (mix(seed) >> 11) * 2^-53`, a number from 0 to 1 |
| Step | `x = (r * x) * (1.0 - x)`, then limited to 1e-6 to 1 − 1e-6 |
| Sequence | as in 3.3: output value, raise `u` by `rate * dt`, one step per full 1 |
| Output | `2 * x − 1`, that is −1 to 1 (decided L7) |

The limiting prevents the sequence from getting stuck at 0 or 1. A fixed start value 0.5 would be bad at `r = 4`: The sequence immediately falls almost to 0 and slowly crawls out.

**Checked** (200,000 steps each after 1000 steps of lead-in):

| r | Range of x | Mean of the output | RMS | Pattern |
| --- | --- | --- | --- | --- |
| 3.57 | 0.34 to 0.89 | 0.30 | 0.52 | no exact one |
| 3.7 | 0.26 to 0.93 | 0.34 | 0.53 | no exact one |
| 3.83 | 0.16 to 0.96 | 0.08 | 0.66 | repeats every 3 steps |
| 4.0 | 0 to 1 | 0.00 | 0.71 | no exact one |

So there are “windows” such as at 3.83, in which chaos turns into a tone. That is intended. The mean unequal to 0 (**DC offset**) is removed in the sound path by the DC filter, in Amp or Filter formulas it stays. The hard steps create aliasing. That belongs to this sound. It becomes softer with `smooth(…)`.

**Test values** (`r = 3.9`, start `x = 0.3`), x after 1, 2, 3 and 10,000 steps: 0x1.a353f7ced9168p-1, 0x1.2800ee3c891d6p-1, 0x1.e702a2049f51fp-1, 0x1.c61e10d02edc6p-1.

### 4.2 `lorenz(freq)`

The **Lorenz system** consists of three numbers `x, y, z` that drive each other. `x` swings around two centres and changes unpredictably between them. SQN outputs `x` **(decided L8)**.

| Part | Definition |
| --- | --- |
| Equations | `dx = 10*(y − x)`, `dy = x*(28 − z) − y`, `dz = x*y − (8.0/3.0)*z` |
| Method | Runge-Kutta 4: four trial steps per step, then averaged. Fixed step `h = 0.02` (decided L9, unchangeable later) |
| `freq` | roughly oscillations per second, 0 to 2000, in slow roles 0 to 100 (decided L10) |
| Tempo | `u = u + 37.5 * freq * dt`, one step per full 1. 37.5 = 0.75 time units per oscillation, divided by h |
| Output | `clamp((x_alt + (x_neu − x_alt) * u) / 20, −1, 1)`: linear between two steps |
| Start | Point `P_j` with `j = mix(seed) mod 64`. `P_j` is the state after 1000 + 500·j steps from (1, 1, 1). The 64 points are computed on loading |
| Safeguard | If a value becomes infinite, NaN or the magnitude of `x` larger than 1000, the sequence starts again at `P_j` |

A Runge-Kutta step, in exactly this order: `a = d(s)`, `b = d(s + 0.5*h*a)`, `c = d(s + 0.5*h*b)`, `e = d(s + h*c)`, `s_neu = s + h/6*(a + 2*b + 2*c + e)`.

The tempo only changes **how often** is computed. The sequence of values is the same at every sample rate.

**Checked:**

- Stable: Up to `h = 0.1` the computation stayed bounded. With `h = 0.02` over 2000 time units: magnitude of `x` at most 19.0, `z` from 2.8 to 46.7. With `h = 0.01` over 200 million steps never above 19.7. The divisor 20 fits.
- Level: RMS of the output 0.40 (−8 dBFS), mean practically 0.
- Tempo: `z` reaches 1.33 maxima per time unit, hence the factor 0.75.
- Spectrum of `x` (at h = 0.01): Above about six times `freq` only −68 dB of the power remain. Up to 2000 Hz aliasing is therefore no issue. The straight lines between the steps (about 37 points per oscillation) lie roughly at −60 dB, this is estimated and to be measured with the code.

**Test values** (`h = 0.02`, start (1, 1, 1)), x after 1, 1000 and 10,000 steps: 0x1.0c828005149c9p+0, 0x1.7d16f90fdcb22p+2, −0x1.f5db46327d40fp+2.

### 4.3 Chaos and sample rate

`lorenz` with fixed `freq` runs through the same curve everywhere. If `r` of `logistic` changes during playing (envelope, knob), every sample rate reads `r` at minimally different times, and the sequences diverge after a few dozen steps. The same sample rate stays bit-identical. Between sample rates only loudness and timbre are comparable.

## 5. Band-limited waves

**Aliasing:** A sawtooth has overtones without end. What lies above half the sample rate folds back as a wrong tone. **Band-limited** means: The wave contains from the start only overtones that have room. Osc slots have no oversampling, so only this helps.

Phase position like the naive functions: `blsaw(ph)` replaces `saw(ph)` directly.

### 5.1 Method (decided L11)

1. **Measure the frequency.** `d` is the wrapped distance between `ph` and the `ph` of the last sample, `f = Betrag(d) * sr_slot`. At the first sample the input `freq` applies. This way it is also right with pitch bend, FM or `frac(2*ph)`.
   **Hard phase jumps are bridged** (decided L18, Maxx, 24.12.2026, by ear): If `f` is more than twice as high as the last used frequency **and** higher by more than `0.1 * sr_slot`, the last used frequency applies for this one sample. Never twice in a row, and not at the second sample of a note (the first value is not a measurement). **Why:** A jump of the phase (hard sync, stepped phase modulation) is not a high tone. Without bridging, the wave would become dull for this moment. Normal playing, gliding and pitch bend do not reach the threshold and sound bit for bit as before. The downside: With very strong, fast phase modulation of high tones the sound changes. Compute time: about 4 to 7 % more per wave (measured on Apple Silicon).
2. **Limit.** `grenze = min(20000, 0.45 * sr_slot)`, `q = grenze / max(f, 1e-6)`, at most 1280. If `q` is smaller than 1, the output is 0.
3. **Tables.** One finished wave each with N overtones, N from 1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64, 80, 96, 128, 160, 192, 256, 320, 384, 512, 640, 768, 1024.
4. **Crossfade.** `i` is the largest level with `N_i ≤ q`, `w = clamp((q − N_i) / (N_(i+1) − N_i), 0, 1)`. Output = `T_(i−1) + w * (T_i − T_(i−1))`, where `T_(−1)` is silent. For `q` from 1024 on, a crossfade goes from the table with 768 to the one with 1024 overtones, `w = (q − 1024) / 256`; from `q = 1280` (below about 15.6 Hz) only the last table sounds (decided L19, Maxx, 24.12.2026; before, the wave jumped at `q = 1024`, about 19.5 Hz, audibly measurably to the last table). Both tables lie below the limit, and nothing jumps when gliding. The price is that one level of overtones is missing at the top.
5. **Read.** 4096 values per table in `float`, linear in between, position `frac(ph)`.

The series (`n` = number of the overtone, `s(n)` = damping of this overtone, see below):

```text
blsaw:  (2/π)  * sum over n = 1..N   of (-1)^(n+1)     * s(n) * sin(2π n ph) / n
bltri:  (8/π²) * sum over odd n      of (-1)^((n-1)/2) * s(n) * sin(2π n ph) / n²
blsqr(ph, width) = blsaw(ph + 0.5 - width) - blsaw(ph + 0.5) + 2*width - 1
```

**Damping (decided L12, confirmed by ear on 24.12.2026):** Only the top quarter is damped.

```text
n0 = floor(3 * N / 4)
n <= n0:  s(n) = 1
n >  n0:  s(n) = sin(a) / a   with   a = π * (n - n0) / (N + 1 - n0)
```

`sin(a)/a` is the Lanczos factor from `PLAN.md`, here applied only to the top quarter. **Why only there:** Over all overtones the wave sounds audibly duller. The damping at the top mitigates the overshoot at the jump, but does not remove it. **Finally decided after listening comparison (Maxx, 24.12.2026):** It stays at the top quarter.

`width` is limited to 0 to 1. `blsqr` has one phase history, not two.

The tables are built once on loading, outside the audio thread, for all voices together (about 1 MiB for sawtooth and triangle). For this 4096 sine values in `double` from own computation are needed, the sums are then only look-up, multiplication and addition. The `double` sine for this comes from the own math library (`sinTurnD`).

### 5.2 Checked

Aliasing as the sum of all wrong tones below 20 kHz relative to the fundamental, 48 kHz, DFT over 4096 values:

| Fundamental | naive `saw` | PolyBLEP (cheap smoothing only at the jump) | Tables (here 2048 values) |
| --- | --- | --- | --- |
| 434 Hz | −19 dB | −39 dB | −88 dB |
| 2496 Hz | −11 dB | −32 dB | −109 dB |
| 9996 Hz | −4 dB | −21 dB | below −110 dB |

Only a single table at fixed pitch was checked, without gliding and crossfading, and still with the Lanczos factor over all overtones. The damping according to L12 changes the loudness of the overtones, not their number. The measurement is to be repeated when building.

With the damping according to L12 (computed 23.12.2026, to be confirmed when building):

| Overtones N | 1 | 2 | 10 | 48 | 192 | 1024 |
| --- | --- | --- | --- | --- | --- | --- |
| Peak `blsaw` | 0.41 | 0.73 | 1.07 | 1.15 | 1.17 | 1.16 |
| Peak pulse, width 0.1 | 1.05 | 1.12 | 1.33 | 1.17 | 1.17 | 1.16 |
| Peak pulse, least favourable width | 1.08 | 1.28 | 1.34 | 1.22 | 1.18 | 1.16 |

Three consequences you should know:

- **Very high tones get quieter** (with N = 1 about 4 dB below the pure fundamental).
- **The waves overshoot 1 at the jump** (sawtooth up to about 1.17, pulse up to about 1.34). That is the price for the brighter sound.
- **It stays bright:** With 45 overtones (about A4) the 34th is only 0.1 dB quieter than with the ideal sawtooth, the 40th by 4.6 dB, the last by 22 dB. With Lanczos over all it would already be 3.6 dB at the 22nd and 10 dB at the 34th.

**Test values** `blsaw` per table (computed 23.12.2026, to be confirmed when building): N = 1, ph = 0.25: 0.405285 (that is 4/π²). N = 2, ph = 0.25: 0.636620. N = 8, ph = 0.125: 0.244790. N = 46, ph = 0.25: 0.500431.

## 6. Phase counter `phasor(f)`

**(decided L14)** A **phase** is the position in an oscillation, from 0 (start) to 1 (end, then from the beginning). `phasor(f)` delivers its own phase that runs through `f` times per second, independent of the played note.

| Part | Definition |
| --- | --- |
| Signature | `phasor(f)`, one argument: frequency in Hz |
| Range | Output 0 to just below 1. `f` is limited to −20,000 to 20,000 (built this way). Negative values run backwards |
| Roles | all, also Note-Index and control formulas |
| Memory | one `double` number `p` per voice and call, no seed |
| Start | `p = 0` |
| Reset | as in 2.1: new note and mono retrigger begin at 0, Legato keeps running, a switched-off slot stops |

Per sample or tick, in exactly this order:

```text
wert = float(p);  if wert >= 1, then wert = 0x1.fffffep-1   (largest float number below 1)
p    = p + f * dt
p    = p - floor(p)
if p >= 1, then p = 0
```

- **Output first, then advance**, as with `integ`: The first value is exactly 0.
- The two safeguards catch rounding: Otherwise exactly 1 could exceptionally come out.
- **NaN protection:** `f` is checked first (NaN or infinity becomes 0, then limited, rule from 2.3). `p` therefore always stays finite and between 0 and 1.
- **Exact computation:** only `+`, `−`, `×` in `double` and `floor`, so bit-identical on arm64 and x86.
- **Sample rate:** `dt` is 1 divided by the rate of the slot, `f` is hertz. With fixed `f` the phase is at the same place after the same time at every sample rate (except for rounding). If `f` changes during playing, different sample rates read it at slightly different times. The same sample rate stays bit-identical.
- **Aliasing:** `phasor` itself smooths nothing. `sin(tau * phasor(f))` is clean, `saw(phasor(f))` folds like `saw(ph)`. For clean edges: `blsaw(phasor(f))`, the frequency is measured from the phase there (5.1).
- **Oversampling automatic:** `phasor` counts like `integ` with the same argument.
- **Cost:** measured with `sqn_bench --cost-ops`, weight 4.6 ns per voice and sample in fast slots (section 8).

**Relation to `ph` and `integ`:**

| | `ph` | `integ(f)` | `phasor(f)` |
| --- | --- | --- | --- |
| Frequency | that of the played note | free | free |
| Roles | Osc, Shaper | all | all |
| Value | 0 to 1 | grows up to 10,000 and stays there | 0 to 1, runs endlessly |
| Precision after a long time | stays | becomes coarse | stays |

Example bell with a fractional ratio, without a jump on pitch bend and without a limit: `sin(tau * ph + 2 * sin(tau * phasor(freq * 1.4142)))`.

**Tests:** The first value is 0, the output always stays below 1, also with tiny negative `f`. 10 million steps bit-identical against a Python replica. Extreme values as in the row “Totality” in section 10.

## 7. Interaction

| Topic | Rule | Why |
| --- | --- | --- |
| Oversampling automatic | Noise, `randstep` and chaos do not count as audio signal. `bl…` counts like its argument but does not itself raise the factor | `tanh(noise())` needs no oversampling: Wrong tones drown in the noise |
| ADAA | Unchanged: `tanh` and `clamp` in the Shaper with a changing argument get ADAA | ADAA averages neighbouring samples and makes noise in a 1x slot somewhat duller (estimated about 2 dB at 10 kHz and 48 kHz). With `adaa` off this does not happen |
| NaN and infinity | Arguments as in 2.3, outputs clamped or limited by construction, plus the existing emergency brake | Never NaN at the output |
| Level | No new automatism, limiter as today | Known levels are given for each operator |
| Curve preview | Same code, fresh state, seed of the example note (unison 0). `bl…` measures `d` as in the sound | The curve shows what the first key press plays. Long time axes stay fast due to the limits for `rate` and `freq` |
| Constants | Numbers in the arguments stay numbers, they do not become knobs by themselves (decision Maxx, 24.12.2026) | No special case |
| Blocks | May use the new functions, with `languageVersion` 2 and `maxFrequencyHz`. The nine names are reserved | A block `lorenz` would no longer be possible, a `lorenz_wobble` would |

## 8. Compute cost

The rule from v1 applies: The estimate is never below the measurement and **never depends on knob positions**. Every operator therefore counts with the worst case.

Measured on 23.12.2026 on the M3 Pro with a throwaway loop in C++ (`-O2 -ffp-contract=off`, **not** in the engine):

| Computation step | ns per step | At most per sample at 48 kHz | Preliminary weight (ns per voice and sample) |
| --- | --- | --- | --- |
| Noise value | 1.3 | 1 | 2 |
| Pink: value and filter | 9.4 | 1 | 14 |
| Logistic (with limiting) | 8.2 | 1 | 12 |
| Lorenz, one Runge-Kutta step | 41 | 1.6 at `freq` 2000 | 100 |
| `randstep`, `bl…`, `phasor` | not measured | | 3 to 10, estimate |

The weights in this table were placeholders. Binding are the values measured with `sqn_bench --cost-ops` in the real engine, with 50 percent surcharge as with the other stateful operators (`core/src/cost.cpp`). For slow roles the value per tick counts.

| Operator | fast (ns per voice and sample) | slow (ns per voice and tick) |
| --- | --- | --- |
| `noise` | 1.2 | not allowed |
| `pink` | 7.7 | not allowed |
| `randstep` | 1.9 | 3.2 |
| `logistic` | 4.4 | 3.5 |
| `lorenz` | 48 | 66 |
| `phasor` | 4.6 | 2.0 |
| `blsaw`, `bltri` | 9.1 | not allowed |
| `blsqr` | 13.7 | not allowed |

**Consequence:** `lorenz` in a fast slot is the most expensive instruction of the language (for comparison: `pow` 9.5). A patch whose only expensive part is `lorenz` keeps the full 32 voices with one or two calls, still 22 with four and 11 with eight. Below the set number of voices the existing message `SQN-P034` takes effect.

## 9. Language version 2 in the patch

| Rule | Definition | Why |
| --- | --- | --- |
| When is 2 written? | Only when a formula, a control formula or a block copy uses one of the nine names. Otherwise `"languageVersion": 1` stays | Old patches stay the same byte for byte and still open in older SQN versions |
| Older SQN versions | Report `SQN-F011`, load nothing and keep the original bytes on saving | Existing rule, `SPEC-patchformat` |
| `formatVersion` | Does not rise because of this | `languageVersion` already says all that is needed |
| Loading a patch with version 1 | The new names are unknown (`SQN-P015`) as before. Only when you enter a formula with a new name does the patch become version 2 (decided L13) | Otherwise an old patch with a typo could suddenly sound different |
| Migration | None. No text, no number and no computation step of existing functions changes | **Every existing patch sounds bit-identical** |

The function data (`core/reference/functions.json`) contain the nine entries. As today, reference, tooltips in German and English, editor help and MCP texts are generated from them.

## 10. Tests

| Test | Checks |
| --- | --- |
| Reference values | The test values above exactly (bit for bit), on arm64 and x86 |
| Pink filter | Curve, third-octave band levels per sample rate, peak and RMS as in 3.2 |
| Phase counter | as in section 6 |
| Python replica | Every operator in Python with high precision, comparison with C++ |
| Chaos | The first 10,000 values of both sequences exactly equal, each also for the 64 start points or several `r` |
| Totality | All arguments with 0, ±1e30, ±1e-30, NaN, infinity: always finite, state stays finite |
| Repeatability | Same patch and same notes: same output at block size 1, 128, 2048 and random, real time equals bounce |
| Seeds | Two calls, two slots, two notes, two unison voices are different. Moving a slot changes nothing |
| Voices | Legato keeps running, voice stealing and bypass as in 2.1 |
| Sample rate | 44.1, 48, 96 kHz: third-octave band levels within a limit that is set from measurements with the code |
| Aliasing | Sine sweep measure from Phase 1 for `bl…`, target −60 dB, also when gliding |
| Cost | Weights measured, estimate never below the measurement |
| Old patches | Archive `v1` to `v5`, templates and factory presets: same render hashes, same bytes on saving. New archive folder for patches with language version 2 |
| Real time and fuzzing | RealtimeSanitizer, parser and patch fuzzers with the new names |

## 11. Limits of the language from the science pack prototype

PR #127 found gaps while writing blocks. This is how they were decided:

- **Fractional frequency ratios** (bells): `freq * ratio * t` jumps on pitch bend. `integ(freq * ratio)` does not jump, but grows up to the limit 10,000 (reached after a good 8 s at 1200 Hz) and becomes coarse before that. **Solved** by `phasor(f)` (section 6, decided L14).
- **No tempo input:** `bpm` comes later **(decided L15)**. For risers, `hold(beat, gate)` helps until then.
- **No stereo position:** A formula delivers one number, the voice is mono up to the unison pan. Pan from the formula comes later **(decided L16)**, that would be a new role in the engine.
- **No loops:** Stays so (v1, basic rule).

## 12. Contradictions between the documents

1. **Done (23.12.2026):** `SPEC-formelsprache-v1.0.md` said “band-limited waves come later as a block”. `PLAN-phase3.md` and `SPEC-bausteine` say they have to be built-in operators. This spec follows the second, the sentence in v1.0 is adjusted.
2. **Clarified:** `PLAN.md` (math review) names “Rössler instead of Lorenz”. For Phase 3 Lorenz is decided. Rössler is missing here. Noted in `PLAN.md`.
3. **Clarified (L11, L12):** `PLAN.md` describes the band-limited series with `N = floor(0.45·sr/f)`, tables only above 64 and Lanczos over all overtones. Here: tables always, upper limit 20 kHz, damping only at the top. Noted in `PLAN.md`.
4. **Done (23.12.2026):** `SPEC-formelsprache-v1.0.md` said “every formula stores the language version”. Patch format and code store one version per patch. Section 9 follows the code, the sentence in v1.0 is adjusted.
5. **Consequence of the decision on question 1:** `PLAN.md` lists Lorenz and logistic map as **blocks**. As built-in functions they occupy the names; blocks built around them need others.
6. **Partly clarified (L17):** `PLAN.md` names aftertouch as a formula input (“must be in version 1”). It gets its own addendum and is not part of package 2. **Decided (Maxx, 24.12.2026):** Aftertouch as a formula input comes after the beta.

## Decisions (Maxx, 23.12.2026)

Maxx decided all open questions on 23.12.2026. Where nothing else is written, the recommendation of the draft applies. The column “Options” shows what was up for choice.

| No. | Question | Options | Decided and reason |
| --- | --- | --- | --- |
| L1 | What are white and pink noise called? | (a) `noise()` and `pink()`; (b) `noise(farbe)` with 0 = white, 1 = pink; (c) only `noise()`, pink later | (a). Short and without a numeric code. `PLAN.md` wants both |
| L2 | Randomness for slow roles? | (a) own function `randstep(rate)`; (b) `noise(rate)` with an optional argument; (c) not at all, only `hold(noise(), …)` | (a). Every function today has a fixed number of arguments. (c) does not work in slow roles |
| L3 | Should the same key make the same noise every time? | (a) yes; (b) additionally the song position at the key press into the seed; (c) switch per patch | (a). Bounce equals playback is certain. (b) depends on rounded beat values and on the internal counter when stopped. (c) can be added later |
| L4 | How loud is `pink()`? | (a) factor 0.1, never above 1; (b) equally loud as `noise()`, peaks are capped | (a). No capping. You can make it louder in the formula |
| L5 | Where do the filter values for pink come from? | (a) Kellet after checking the terms; (b) fit own values of the same structure; (c) Voss-McCartney method without filter (about ±1 dB inaccurate, about twelve noise values per sample) | **Own values of the same structure, computed by us (b).** Deviating from the recommendation in the draft. Kellet's numbers are not used, values and measurement are in 3.2 |
| L6 | Highest `rate` in slow roles? | (a) 1000; (b) 48,000 as everywhere | (a). Faster cannot be seen there, but costs |
| L7 | Output of `logistic`? | (a) −1 to 1; (b) 0 to 1 | (a). Like all waves and like `lorenz` |
| L8 | Which coordinate does `lorenz` deliver? | (a) only x; (b) second argument for x, y, z; (c) additionally `lorenzz(freq)` | (a). Most useful, the rest is later a pure addition |
| L9 | Lorenz step size `h`? Unchangeable later | (a) 0.02; (b) 0.01 (double cost, even smoother) | (a). Stable, same level, half the cost |
| L10 | Highest `freq` for `lorenz`? | (a) 2000 Hz; (b) 1000 Hz (about half the cost in the worst case); (c) 8000 Hz | (a). Enough for rough textures; higher it sounds like noise, and there is `noise()` for that |
| L11 | Method for band-limited waves? | (a) tables with frequency measurement; (b) PolyBLEP; (c) tables with frequency as a second argument | (a). (b) clearly misses the target of −60 dB. (c) makes mistakes easy |
| L12 | Damping of the upper overtones (how bright do the clean waves sound)? | (a) Lanczos over all, like `PLAN.md`; (b) damp only the top quarter; (c) none | (b) only the top quarter, as a **starting value**. The final choice is made after a listening comparison, once built. **Confirmed by ear (24.12.2026)** |
| L13 | Old patch with one of the new names? | (a) stays an error until you change the formula; (b) sounds after the update | (a). Existing patches never change by themselves |
| L14 | Additionally `phasor(f)`, a phase counter from 0 to 1? | (a) in version 2; (b) later; (c) not | (a). `phasor(f)` is in version 2 (section 6). Extends the scope from question 1 in `PLAN-phase3.md`, decided so by Maxx |
| L15 | Tempo input `bpm`? | (a) in version 2; (b) later | (b). Pure addition without a break, `hold` and `beat` are enough for now |
| L16 | Pan from the formula? | (a) in version 2; (b) later; (c) not | (b). That is a new role in the engine, not an operator |
| L17 | Take aftertouch along now? | (a) yes, as an input in version 2; (b) own addendum | (b). Has nothing to do with these operators, but should be decided before M3 |
| L18 | Hard phase jumps in the band-limited waves (listening folder 24.12.2026)? | (a) as before: the jump counts as a very high tone; (b) bridged: the last frequency applies one sample longer | (b), by ear (Maxx, 24.12.2026), rule in 5.1 |
| L19 | Very slow gliding: jump to the last table at about 19.5 Hz? | (a) as before; (b) crossfaded over `q` = 1024 to 1280 | (b), by ear (Maxx, 24.12.2026), rule in 5.1 |
