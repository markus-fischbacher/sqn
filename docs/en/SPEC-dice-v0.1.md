# Specification of the dice v0.1 (“Roll new” and “Mutate”)

English translation of `docs/SPEC-wuerfel-v0.1.md` as of commit 3298a77, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status: approved by Maxx on 23.12.2026.** Document version 0.1, 23.12.2026. Makes packages 6 to 8 of `PLAN-phase3.md` concrete. Built; Phase 3 has been closed since 25.12.2026 (`PLAN-phase3.md`; at closing, the hand tests for it in Live and Logic had not been done).

**As of 25.12.2026, after listening:** Stab and FX (section 19) are approved. The melody type has been dropped. The Arp recipe (section 5.3) has been rewritten and has also been approved since 25.12.2026.

What is marked **(decided Wn)** was decided by Maxx on 23.12.2026. Question and reason are in section 18. The numbers of the recipes and limits are starting values: they are adjusted with the run of 10,000 rolls and with your ears. Every change to them raises the dice version.

## 1. What the dice are for, and what is fixed

The dice create new sounds by rules. It is classic randomness, not AI.

| Word | Meaning |
| --- | --- |
| **Roll** | One click and its result: a complete patch |
| **Roll new** | Builds the sound anew from the recipe of an instrument type |
| **Mutate** | Changes the present sound a little |
| **Strength** | 0 to 100, from “similar” to “wild”. One slider per button |
| **Seed** | The start number of the randomness. The same number and the same circumstances give the same roll |
| **Attempt** | A candidate within one roll. If it fails the safety net, the next one comes |
| **Safety net** | A test playback in the background that sorts out bad candidates |

Already decided (`PLAN.md`, `PLAN-phase3.md`, 23.12.2026):

- Changes only through the command layer, one roll is **one** undo step.
- Types first: Kick, Bass, Arp, Pad. Stab and FX were added later (section 19).
- The limits of the safety net are fixed in the code. Starting values: silent below −50 LUFS, too loud if the limiter is permanently at work before the levelling, afterwards −18 LUFS.
- The dice may change slots, knobs, filter and unison, “Roll new” also the voice mode per type **(decided W6, extends decision 4 of `PLAN-phase3.md`)**. Key, scale, master and effects stay.
- Locks and seed are in the patch, the history is per instance, the heart saves a user preset.
- The test playback runs in the background on a copy, never in the audio thread. The dice are also in the simple view.

**LUFS** is a loudness measure that follows the ear. **dBFS** measures the swing: 0 dBFS is the highest value a file can hold.

## 2. The random generator

### 2.1 Method

Own code, only whole numbers with 64 bits. The mixing function is that of **SplitMix64** (a published, public-domain method). Overflow in the arithmetic is intended and is precisely defined in C++ for unsigned numbers, so arm64 and x86 deliver the same bits.

```cpp
constexpr uint64_t kGamma = 0x9E3779B97F4A7C15u;
uint64_t mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}
// tag: dice version, type (Kick 1, Bass 2, Arp 3, Pad 4, Stab 5, FX 7), kind (0 new, 1 mutate), attempt 0..7
uint64_t tag = (uint64_t(diceVersion) << 32) | (uint64_t(type) << 24) | (uint64_t(mode) << 16) | attempt;
uint64_t key = mix64(mix64(seed) ^ mix64(tag + kGamma));
uint32_t draw(uint32_t id)            { return mix64(key + (uint64_t(id) + 1) * kGamma) >> 32; }
uint32_t pick(uint32_t id, uint32_t n) { return uint32_t((uint64_t(draw(id)) * n) >> 32); }  // 0 .. n-1
```

**The dice version counts per type.** If only the recipe of one type changes, only its version goes up, so that the seeds of the other types stay the same. As of today: **Arp 2**, all others 1. With **Mutate** the number 1 always goes into the randomness, because its rules have not changed.

**Old Arp seeds:** A patch stores all formulas and knobs, so an old Arp patch sounds unchanged. If you enter its code (`ARP1-…`) again, SQN reports `SQN-D005` and rolls with the new recipe, which gives a different arp. “Mutate” no longer recognises the old Arp formulas as a recipe and treats them like hand-built ones: it moves knobs but swaps no variants.

**Why every decision has a fixed number `id`:** The randomness is not a chain in which every draw shifts the next one. Every decision takes its value straight from key and number. So a lock changes nothing about the other values, and the code may change the order.

| `id` | What for |
| --- | --- |
| 1 to 64 | Value of knob k1 to k64 with Roll new |
| 100 to 199 | Variant per role: 100 Note-Index, 101 Gate, 102 Pitch, 103 Amp, 104 Osc, 105 Shaper, 106 Filter, 107 rhythm (Arp), 108 figure (Arp) |
| 200 to 299 | Unison, detune, width, resonance (in this order) |
| 1000 + k, 2000 + k | Mutate: selection and amount for knob k |
| 3000 to 3099 | Mutate: swapping variants |

Check values for the test (seed 1, version 1, Kick, new, attempt 0): `key` = `0x0CAD5EFEC44BEC1D`. `draw(0)` = 3883202188, `draw(1)` = 1578393388, `draw(2)` = 2489949393. `pick(0, 3)` = 2.

### 2.2 From the number to the value

- **Choice with weights:** Add the weights, `r = pick(id, sum)`, take the first variant whose running sum is above `r`. A **rare** variant has the weight `weight × strength / 50` (in whole numbers): at strength 0 it never comes, at 100 twice as often.
- **Values:** Every range is two whole numbers `lo`, `hi` and a divisor `div`. The strength pulls it together around the middle: `mid = (lo + hi) / 2`, `half = (hi − lo) / 2`, `w = half × (40 + 60 × strength / 100) / 100`, result `mid − w + pick(id, 2w + 1)`, all in whole numbers. Only at the very end: `float(double(n) / double(div))`.
- **Why:** Whole numbers and a single division are the same on every processor.
- **Forbidden:** In the dice code no `std::` distributions, no `std::` math apart from `floor`, no iteration over unordered containers. `-ffp-contract=off` applies as everywhere.

### 2.3 What together gives the same patch

These must be the same: dice version, seed, type, kind, strength, start patch (with locks, scale, effects, polyphony, macro values) and the language of the knob names: they are in the language of the user interface **(decided W1)**. So the same seed in the other language gives the same sound with different names.

| Level | Guarantee |
| --- | --- |
| Candidate of an attempt (before measuring) | Byte-identical on arm64 and x86 |
| Finished patch (after the safety net) | Byte-identical with the same program build on the same processor family |
| Between Mac and Windows | Almost always byte-identical, see section 9 |

**Roll new without locks** does not depend on the start sound as far as the sound goes. **Mutate** depends on it entirely: there the seed alone is not enough. To pass a sound on, use the patch file.

### 2.4 Showing and entering the seed

- 40 bits, that is 8 characters from `0123456789ABCDEFGHJKMNPQRSTVWXYZ` (Crockford Base32: without I, L, O, U, so that nothing gets mixed up), shown as `7K3M-9QXD` **(decided W2)**.
- Input: upper or lower case, hyphens and blanks do not matter, `I` and `L` count as 1, `O` as 0. Anything else is `SQN-D004`.
- The copy button delivers the full code `BASS1-050-7K3M-9QXD` (type, dice version, strength, seed). Pasted, it also sets type and strength. An unknown version reports `SQN-D005`.
- New seeds come from `std::random_device` on the click. Only this one place is true randomness.
- If you type in a seed, it applies to the next click on one of the two buttons.

## 3. Course of a roll

1. Message thread: fix the seed, **copy** the start patch, job with a running number to the dice thread.
2. Dice thread: build the candidate for attempt 0 (section 4 or 6), check it (section 8), if rejected attempt 1, at most **8 attempts** **(decided W3)**.
3. Message thread: run the result as one `SetPatch`, inside a host gesture.

**Cancelling:** Every new click raises the job number. The dice thread checks it between the attempts and every 4096 samples and gives up old jobs. Only the result of the newest click counts. If you have changed something yourself in the meantime, loaded a preset, or the host loads a state, the result is discarded. **Movements from host automation do not count for this:** `Session::revision()` today also goes up with them, the dice need a counter of their own, otherwise no roll would ever arrive while automation is running.

**All 8 attempts rejected:** Nothing changes, no history entry, message `SQN-D001` with the most frequent reason. The same seed then fails in the same way again.

## 4. Roll new: common rules

- **Slot order** (only the roles the recipe uses): Note-Index, Gate, Pitch, Amp, Osc, Shaper, Filter. Slot `id` 1, 2, 3 … in this order. The Shaper reads `x`, the Osc reads the Pitch slot as its pitch source.
- **Fixed knob places per type:** k1 means the same thing in every Kick roll, even if a variant does not need it (then it stays empty). **Why:** Your automation in the DAW keeps its meaning.
- All pool knobs that are not locked are reset first (value 0, no name, 0 to 1, no binding). Knob range = recipe range, value = default = drawn value.
- **Macros** have the same names in all types: M1 Helligkeit (Brightness), M2 Länge (Length), M3 Härte (Hardness), M4 Bewegung (Movement). After “Roll new” they are at 0.5 **(decided W4)**. A macro that controls an effect knob or drives a locked knob keeps value and name. Macros M5 to M8 are not touched.
- **Macro binding:** Every bound knob has a span. It is shortened so that `value ± span` stays inside the recipe range: `lo = value − span`, `hi = value + span`. At 0.5 exactly the drawn value sounds, and even at the stops no macro leaves the checked range. “inverted” means: `lo` and `hi` swapped.
- **Settings:** `filter_type` = low-pass. Unison, resonance and `voice_mode` by recipe: Kick, Arp and Pad poly, Bass mono **(decided W6)**. **Why:** A bass with overlapping notes gets muddy. `patch_gain_db` is set by the safety net. Everything else stays, also `polyphony`, glide and limiter. Mutate does not change the voice mode.
- **Morph and XY:** Morph nodes that are not locked and the corners of the XY pad are removed, because they point to old slots **(decided W5)**. Undo brings them back.
- **Name:** `Bass 7K3M-9QXD`. `meta` is cleared.
- **Unison and polyphony:** Unison voices count towards the voice limit. Unison is shortened until `unison × 4 ≤ polyphony` holds (at least 1), so that a four-note chord stays playable.

In the tables `REL(k)` stands for the fade after letting go: `(gate + (1 - gate) * exp(-t_off * k))`. Without this part a note would never fade out.

## 5. The four recipes

The column “Range” is `lo … hi`, the step size is `1 / div`. “rare” means rare (section 2.2). `{kN}` is replaced by the knob name `kN`.

### 5.1 Kick

| Role | Variant (weight) | Formula |
| --- | --- | --- |
| Pitch | Bell (3) | `{k1} * exp(-(t * {k2})^2)` |
| Pitch | Curve (2) | `{k1} * exp(-t * {k2})` |
| Amp | (1) | `exp(-max(t - {k3}, 0) * {k4}) * REL(60)` |
| Osc | Sine (3) | `sin(tau * ph)` |
| Osc | Click (2) | `sin(tau * ph + {k5} * exp(-t * 40) * sin(2 * tau * ph))` |
| Osc | Body (1) | `0.85 * sin(tau * ph) + 0.15 * tri(ph)` |
| Shaper | soft (3) | `tanh({k6} * x) / tanh({k6})` |
| Shaper | hard (1, rare) | `clamp({k6} * x, -1, 1)` |
| Shaper | none (1, rare) | no slot |

| Knob | Name de / en | Range, step | Macro, span |
| --- | --- | --- | --- |
| k1 | Drop-Tiefe / Drop depth | 18 … 48, 1 (semitones) | M4, 10 |
| k2 | Drop-Tempo / Drop speed | Bell 15 … 45, Curve 20 … 60, 1 | none |
| k3 | Haltezeit / Hold | 0 … 0.08, 0.001 s | none |
| k4 | Abfall / Decay | 5.0 … 14.0, 0.1 | M2, 4 inverted |
| k5 | Klick / Click | 0.2 … 2.0, 0.1 | M1, 1 |
| k6 | Drive | soft 1.0 … 8.0, hard 1.0 … 3.0, 0.1 | M3, 3 |

Shaper with `oversample` 2. Unison 1, detune 0, width 0, resonance 0.2. Voices: poly. Only the variant “Click” uses M1 and only a Shaper uses M3, otherwise the macro is greyed out.

### 5.2 Bass

| Role | Variant (weight) | Formula |
| --- | --- | --- |
| Pitch | none (2) | no slot |
| Pitch | Vibrato (1) | `{k1} * sin(tau * {k2} * t) * min(t, 1)` |
| Pitch | Push (1) | `{k3} * exp(-t * {k4})` |
| Amp | held (1) | `min(t * {k5}, 1) * REL({k6})` |
| Amp | plucked (1) | `min(t * 500, 1) * ({k7} + (1 - {k7}) * exp(-t * {k8})) * REL({k6})` |
| Osc | Saw (3) | `{k9} * saw(ph) + (1 - {k9}) * sin(tau * ph)` |
| Osc | Pulse (2) | `0.6 * sqr(ph, {k10}) + 0.4 * sin(tau * ph)` |
| Osc | FM 1 (1) and FM 2 (1) | `sin(tau * ph + {k11} * exp(-t * {k12}) * sin(tau * ph * 1.0))`, FM 2 with `2.0` |
| Osc | Organ (1) | `0.55 * sin(tau * ph) + 0.3 * sin(2 * tau * ph) + 0.15 * sin(3 * tau * ph)` |
| Shaper | (1) | `tanh({k13} * x)` |
| Filter | (1) | `{k14} + {k15} * vel + {k16} * exp(-t * {k17})` |

| Knob | Name de / en | Range, step | Macro, span |
| --- | --- | --- | --- |
| k1, k2 | Vibrato, Vib-Tempo / Vibrato, Vib rate | 0.03 … 0.15, 0.001; 4.0 … 6.0, 0.1 | none |
| k3, k4 | Anschub, Anschub-Zeit / Push, Push time | 3 … 12, 1; 30 … 60, 1 | none |
| k5 | Anstieg / Attack | 100 … 500, 1 | none |
| k6 | Loslassen / Release | 15 … 40, 1 | M2, 10 inverted |
| k7, k8 | Sockel / Floor, Abfall / Decay | 0.20 … 0.70, 0.01; 3.0 … 12.0, 0.1 | k8: M2, 4 inverted |
| k9, k10 | Sägeanteil / Saw mix, Pulsbreite / Width | 0.30 … 0.80, 0.01; 0.25 … 0.50, 0.01 | none |
| k11, k12 | FM-Stärke / FM amount, FM-Abfall / FM decay | 0.3 … 2.5, 0.1; 1.0 … 8.0, 0.1 | k11: M4, 0.8 |
| k13 | Drive | 1.0 … 4.0, 0.1 | M3, 1 |
| k14 | Grundfilter / Base cutoff | 6 … 24, 1 (semitones above the note) | M1, 9 |
| k15, k16, k17 | Anschlag / Velocity, Filterhub / Env depth, Filterzeit / Env time | 0 … 18, 1; 6 … 42, 1; 3.0 … 12.0, 0.1 | none |

Shaper with `oversample` 2. Unison 1, detune 0, width 0, resonance 0.10 … 0.55. **Voices: mono (decided W6).** “Stays low”: no recipe part shifts the fundamental upwards, and section 8 checks it as well.

### 5.3 Arp

**Status: approved** (Maxx, after listening, 25.12.2026). After listening, the first Arp recipe was “not usable”: no clear attack, no drive, unmusical tones. This one replaces it. So Arp has dice version 2 (section 2.1).

Sixteenth notes, two bars in 4/4, tied to the song position. `S` stands for `mod(floor(beat * 4), 16)`, the sixteenth within the bar (0 to 15).

**Rhythm** (weight 1 each, number 107). The formula language has no loops and no memory. So the rhythms are chosen such that a single calculation says how many steps of the bar have already sounded: `floor((A * S + B) / D)`. A step sounds if this number goes up by one after it.

| Rhythm | One bar | Sounding steps | A, B, D |
| --- | --- | --- | --- |
| Sixteenths | `xxxx xxxx xxxx xxxx` | 16 | 1, 0, 1 |
| Gallop | `x.xx x.xx x.xx x.xx` | 12 | 3, 1, 4 |
| Offbeat | `.xxx .xxx .xxx .xxx` | 12 | 3, 0, 4 |
| 3-3-2 | `x..x ..x. x..x ..x.` | 6 | 3, 5, 8 |
| Dotted | `x..x ..x. .x.. x..x` | 6 | 1, 2, 3 |

| Role | Formula |
| --- | --- |
| Note-Index | `Tone(figure) + N * (mod(floor(beat * 4), 32) > 31.5 - 4 * min(round({k8}), 3))` |
| Gate | `floor((A * (S + 1) + B) / D) - floor((A * S + B) / D)` |
| Amp | `0.5 * min(frac(beat * 4) * 200, 1) * clamp(({k2} - frac(beat * 4)) * 30, 0, 1) * exp(-frac(beat * 4) * {k3}) * (1 - {k9} * (1 - Accent)) * REL(30)` |
| Osc | Saw (3): `0.6 * blsaw(ph) + 0.25 * sin(tau * ph)`; Double saw (3): `0.4 * (blsaw(ph) + blsaw(phasor(freq * 1.007) + 0.5))`; Square (2): `0.5 * blsqr(ph, {k4})`; Saw with octave (2): `0.45 * blsaw(ph) + 0.3 * blsqr(phasor(freq * 2.0), 0.5)`; Organ (1, rare): `0.5 * (sin(tau * ph) + 0.5 * sin(2 * tau * ph) + 0.33 * sin(3 * tau * ph))` |
| Shaper | soft (3): `tanh({k11} * x) / tanh({k11})`; none (1) |
| Filter | `{k5} + {k6} * exp(-frac(beat * 4) * {k7}) + {k10} * Accent` |

**Figure and bar.** `c` is the number of steps already sounded in this bar (the formula above). Every sounding step gets the **next** tone of the figure, and every bar starts with the root, that is with the held key. So the figure stays whole in every rhythm. With Offbeat the one stays free for the kick, the root is on the second sixteenth.

The figures play four chord tones 0 to 3 (weight 1 each):

| Figure | Tones | Formula for the chord tone |
| --- | --- | --- |
| Up | 0 1 2 3 | `mod(c, 4)` |
| Up and down | 0 1 2 3 2 1 | `3 - abs(mod(c, 6) - 3)` |
| Octave jump | 0 3 2 3 | `select(mod(c, 2) < 0.5, mod(c, 4), 3)` |
| 1-5-8-5 | 0 2 3 2 | `select(mod(c, 4) < 0.5, 0, 3 - abs(mod(c, 4) - 2))` |
| Top note stays | 0 3 1 3 2 3 | `select(mod(c, 2) < 0.5, floor(mod(c, 6) / 2), 3)` |

**Chord tones per scale.** The dice must not change the scale, they convert the chord tone `i` into steps of the set scale. `N` is the number of tones of the scale and so one octave.

| Scale | Steps for 0, 1, 2, 3 | Formula |
| --- | --- | --- |
| Chromatic (12 tones) | 0, 7, 12, 19 | `7 * i - 2 * floor(i / 2)` |
| 7 tones | 0, 2, 4, 7 | `floor(i * 7 / 3)` |
| Pentatonic (5) | 0, 2, 3, 5 | `round(i * 5 / 3)` |
| Triad (3) | 0, 1, 2, 3 | `i` |

**Why chromatic has no third:** There SQN knows no key. If you hold a chord, every key plays its own pattern; a built-in third would give major and minor at the same time. Root, fifth and octave fit both.

**Arc over two bars:** In the second bar the last `{k8}` beats (1 to 3) are one octave higher.

**Accents** repeat with the bar and apply to level and filter (`{k1}`): on the beats (`mod(S, 4) < 0.5`), 3-3-2 (`mod(mod(S, 8), 3) < 0.5`) or on the offbeat (`abs(mod(S, 4) - 2) < 0.5`).

| Knob | Name de / en | Range, step | Macro, span |
| --- | --- | --- | --- |
| k1 | Akzent-Muster / Accent pattern | 0.0 … 4.0, 0.1 (thresholds 1.5 and 2.5) | none |
| k2 | Notenlänge / Note length | 0.50 … 0.90, 0.01 | M2, 0.2 |
| k3 | Abfall / Decay | 1.5 … 4.0, 0.1 | none |
| k4 | Pulsbreite / Width | 0.20 … 0.50, 0.01 | none |
| k5 | Grundfilter / Base cutoff | 8 … 24, 1 | M1, 8 |
| k6, k7 | Filterhub / Env depth, Filterzeit / Env time | 24 … 48, 1; 5.0 … 14.0, 0.1 | none |
| k8 | Bogen / Arc | 0.5 … 3.5, 0.1 (beats, rounded, at most 3) | none |
| k9 | Akzent / Accent | 0.25 … 0.60, 0.01 | M3, 0.15 |
| k10 | Akzent-Filter / Accent cutoff | 6 … 18, 1 | M4, 6 |
| k11 | Drive | 1.0 … 3.0, 0.1 | M3, 1 |

**Why k1 and k8 are in tenths:** Below strength 100 section 2.2 pulls a range towards the middle. With the whole numbers 1 … 3 only the 2 would be left.

Shaper with `oversample` 2. Unison 1, resonance 0.20 … 0.60. Voices: poly (every held key plays the pattern from its own tone).

**Locks with Arp:** Figure and gate must count the same rhythm. A locked Note-Index or Gate slot gives the new roll its rhythm, a locked Amp or Filter slot its knob `Accent pattern`. **Mutate** keeps the rhythm.

**No delay:** Effects stay as they are when rolling (section 1). You set an echo in tempo yourself.

### 5.4 Pad

| Role | Variant (weight) | Formula |
| --- | --- | --- |
| Pitch | (1) | `{k1} * sin(tau * {k2} * t)` |
| Amp | (1) | `0.35 * clamp(t * {k3}, 0, 1) * REL({k4})` |
| Osc | Full (3) | `0.5 * sin(tau * ph) + 0.3 * sin(2 * tau * ph) + 0.2 * saw(ph)` |
| Osc | Soft (2) | `0.7 * tri(ph) + 0.3 * sin(2 * tau * ph)` |
| Osc | Beating (2) | `0.5 * sqr(ph, 0.5 + {k5} * sin(tau * {k6} * t)) + 0.3 * sin(tau * ph)` |
| Osc | Glass (1, rare) | `sin(tau * ph + {k7} * (0.5 + 0.5 * sin(tau * {k8} * t)) * sin(2 * tau * ph))` |
| Filter | (1) | `{k9} + {k10} * sin(tau * {k11} * t)` |

| Knob | Name de / en | Range, step | Macro, span |
| --- | --- | --- | --- |
| k1, k2 | Vibrato, Vib-Tempo / Vibrato, Vib rate | 0 … 0.08, 0.001; 0.2 … 5.0, 0.1 | none |
| k3 | Anstieg / Attack | 0.5 … 3.0, 0.1 (higher is faster) | none |
| k4 | Loslassen / Release | 1.5 … 4.0, 0.1 | M2, 1 inverted |
| k5, k6 | Schweb-Tiefe / PWM depth, Schweb-Tempo / PWM rate | 0.05 … 0.35, 0.01; 0.1 … 1.0, 0.1 | none |
| k7, k8 | Glanz / Shine, Glanz-Tempo / Shine rate | 0.2 … 1.5, 0.1; 0.05 … 0.50, 0.01 | none |
| k9 | Grundfilter / Base cutoff | 30 … 54, 1 | M1, 10 |
| k10, k11 | Filterwelle / Sweep, Wellentempo / Sweep rate | 0 … 18, 1; 0.05 … 0.60, 0.01 | k10: M4, 9 |

The factor 0.35 is necessary: four notes times four unison voices otherwise add up far above the limiter ceiling (section 17). Unison 2, 3 or 4 (weight 1 each), detune 6 … 20 cents, width 0.50 … 1.00, resonance 0.05 … 0.35. Voices: poly.

### 5.5 Blocks and noise

- The dice use **only pure formulas**, no blocks. Kick, Bass, Pad, Stab and FX do not need language version 2, their patches stay in format 2 (or 3, if the start patch uses effects, `SPEC-effects-v1.0.md`). The Arp (version 2) uses the band-limited waves `blsaw` and `blsqr` and `phasor`, its patches need language version 2.
- As soon as there are blocks, they can come in as variants (for example `softclip` for the Kick shaper). That comes only with dice version 2 **(decided W7)**, and such patches need format 4. *(As of 29.12.2026: blocks exist, but no recipe uses them.)*
- **Noise would improve:** the attack noise of the Kick, breath in Pad and Bass, the pluck noise in the Arp. Snare and hi-hat as types of their own make no sense without noise.

## 6. Mutate

Mutate takes the **current** patch. Slot count, roles and order, macro values and morph stay.

**Knobs.** Candidates are all knobs that are not locked and that a formula that is not locked reads, sorted ascending, `C` of them. `1 + strength × (C − 1) / 100` of them are changed: those with the smallest `draw(1000 + k)`. The amount is `(pick(2000 + k, 2001) − 1000) / 1000 × d`, with `d = span × (5 + 45 × strength / 100) / 100`. Afterwards it is limited to the range.

- **Span** is the recipe range if the formula still literally matches a variant of the type noted in the patch.
- Otherwise (hand-built patch) the knob range, and `d` at most `magnitude of the value × (10 + 90 × strength / 100) / 100 + 0.02 × knob range`. **Why:** Factory knobs have wide ranges, a value of 3 in 0 to 100 must not jump to 50.
- **Knob on a macro:** Its own value does not count. `lo` and `hi` of the binding are mutated by the same amount.

**Swapping variants** (only for recognised recipe formulas): strength below 40 no swap, 40 to 74 one role, from 75 two roles. Chosen among the roles that are not locked and have at least two variants. The new variant is a different one from the old one, its missing knobs are drawn as in section 4.

**Unison and resonance** change only from strength 75, by at most a quarter of the recipe range, unison by at most one voice. A resonance that a macro controls is not touched by “Mutate” (Maxx, 24.12.2026).

Numbers that stand in a formula without a knob stay **(decided W8)**. Calculate only with plus, minus, times and divided on `double` (bit-identical on both processor families). If there is nothing to change: `SQN-D003`.

## 7. Locks

| Lock | Stays unchanged |
| --- | --- |
| **Slot** | Formula, role, name, options (pitch source, oversampling, ADAA, bypass), bound numbers and all knobs it reads (value, range, name, macro binding) |
| **Knob** | Value, default, range, name, macro binding. The formula that reads it may change |

- **Locked along:** If a locked slot reads `sN`, a morph node, the XY pad, or has a pitch source, these slots and nodes are locked too (also over several steps). The interface shows the pale padlock with “Locked along by slot 3”. **Why:** Otherwise the locked slot would read something else.
- **Macro of a locked knob:** The macro keeps value and name. If a new recipe knob reads the same macro, it is bound to it as well.
- **Roll new with locks:** A locked slot replaces the recipe slot of the same role. Locked slots of other roles (or a second Osc) come in their old order at the end of their role group. If positions shift, the `sN` references are moved along with `remapSlotReads`.
- **Recipe needs a locked knob:** It takes the next free one from k18 on.
- A locked Filter slot also holds filter type and resonance, a locked Osc slot also unison, detune and width **(decided W9)**.
- Start of the oscillation (Maxx, 24.12.2026): “Roll new” always delivers “same” (a locked Osc slot keeps the setting like unison), “Mutate” leaves it as it is.
- If a macro controls the resonance (Maxx, 24.12.2026): without a locked Filter slot “Roll new” releases the binding, otherwise the rolled resonance would have no effect. With a locked Filter slot the binding, name and value of the macro stay.
- If not everything fits (more than 8 slots, no free knob): `SQN-D002`, nothing changes.
- Locks do not change the sound. Setting and removing is a command and can therefore be undone.

## 8. Safety net

### 8.1 Test playback

48 kHz, blocks of 128, own math library, 120 BPM from beat 0, master at default (−6 dB), **effects off**, **limiter off**, `patch_gain_db` 0, macros of the candidate. **Why without effects and your own master:** The result should not depend on how loud you happen to be listening. The notes are the phrases of the factory presets (in the core, `core/include/sqn/phrases.h`): Kick eight strikes of C2, Bass a line around C2, Arp a triad of 4 s, Pad a four-note chord of 4.5 s. When mutating without a noted type, the chosen type applies.

### 8.2 Checks in this order

The cheap ones first. The first one that fails ends the attempt. All thresholds except −50 and −18 LUFS are starting values **(decided W17)**: they are adjusted after the run of 10,000 rolls with the numbers and your listening folder.

**What “limiter permanently at work” means here:** The soft limiter already bends from half the ceiling (−7 dBFS). Still, counting starts only above −1 dBFS, that is when it would really have to push a lot away. Counted from −7 dBFS, many healthy sounds would fail.

| No. | Check | Rejected if (starting value) |
| --- | --- | --- |
| 1 | Document and compiling | an error, a replacement sound, the warning “Amp never falls” |
| 2 | Compute cost | fewer voices possible than `min(polyphony, notes × unison)` with notes = 4 (effects of the start patch counted in) |
| 3 | Outliers | a value is NaN or infinite, or the peak is above +24 dBFS |
| 4 | Silent | below −50 LUFS |
| 5 | Gaps | in the first 0.5 s after the start of the phrase (Pad: 1.5 s) no peak above −40 dBFS |
| 6 | Too loud | in more than half of the audible 10 ms pieces the peak is above the limiter ceiling of −1 dBFS |
| 7 | Noise only | flatness above 0.35 |
| 8 | Bass stays low (Bass only) | less than half of the energy below 300 Hz |
| 9 | Fade-out | 1 s (Pad: 4 s) after the last release still peaks above −60 dBFS |
| 10 | Levelling | −18 LUFS only reachable with a shortfall of more than 3 dB |

**NaN:** The engine already replaces NaN at the output with 0, and all formula functions deliver finite numbers. So check 3 is a second fence, not an expected reason.

**“Noise only” in words:** A short piece of sound is split into its pitches (Fourier analysis: how much energy sits at which frequency). A tone has a few high peaks, noise is about equally strong everywhere. The **flatness** is the geometric mean of these energies divided by the ordinary mean: close to 0 for tones, measured 0.56 for pure noise. Calculation: windows of 4096 samples (Hann), step 2048, 40 Hz to 16 kHz, only windows louder than −50 dBFS, of these the median.

**Levelling:** `g = −18 − L` (L = measured loudness), but never so much that the peak rises above −1.5 dBFS (rule of the factory presets). Then a second playback **with** limiter and at most two corrections as in `sqn_levels`. `g` is rounded to steps of 0.25 dB, limited to −24 to +24 and stored as `patch_gain_db`.

The check runs with macros in the position of the candidate. Section 4 makes sure that the stops 0 and 1 stay inside the recipe range **(decided W10)**. The recipe test checks the ends.

## 9. Accepting or rejecting near the limit

On the same processor family the engine calculates bit-identically, so every decision comes out the same. Between Mac and Windows the sound may differ minimally (below −100 dB). A measured value that lies almost exactly on a limit can then come out differently.

- Every measured value is rounded before the comparison (LUFS and dB to 0.1, shares to 1 %, flatness to 0.01).
- The measurement uses only basic arithmetic, square root and the own math library, no `std::log10`, `std::pow`, `std::tan`. The filter values of the loudness measurement at 48 kHz are fixed numbers from the standard in the code.
- **Honestly:** Rounding moves the edge, it does not remove it. So between the systems “same seed, same bytes” is very likely but cannot be proven. What is required is “byte-identical per processor family” **(decided W11)**. The gate is checked on Apple Silicon (Windows is deferred).

## 10. New sound while you play, and automation

**(decided K1)** A roll changes the whole patch. The same rule as for a preset change applies to it. It is written down once, in `SPEC-preset-management-v0.1.md`, section 9.1. It applies to “Roll new”, “Mutate” (even if only one knob changes), “Previous roll”, “Next roll” and to undo and redo of these steps.

For you this means: a held pad or a running arpeggio starts again at the roll and plays the new sound at once. Setting and removing locks changes no sound and restarts nothing.

The engine work for this comes **before** the dice interface (`PLAN-phase3.md`, package 7a).

**Host automation:**

- The roll runs as a gesture (`beginEdit`/`endEdit`). The DAW records only if it is recording at that moment.
- If the DAW is playing automation on a knob, it overwrites the rolled value at once. That stays so: your automation wins. The dice help says so.
- Knob names and ranges change with the roll, the plug-in reports this to the host. The host IDs stay.
- Whether the transport is stopped or running changes nothing about the roll (the test playback has a counter of its own).

## 11. History and heart

- **History:** per plug-in instance, not in the project, at most 50 entries (whole patch with dice data) **(decided W13)**. Before the first roll the start sound goes in as entry 0, so it is never lost.
- “Previous roll” and “Next roll” set the entry as `SetPatch` (one undo step). Your **current** locks stay.
- A new roll is appended at the end, even if you have just paged back. Nothing is cut off. The oldest entry from number 1 on drops out.
- The history is something different from undo: it only jumps between rolls, undo takes back every step, also your manual changes.
- **Heart:** saves the current patch without a dialog as a new user preset and marks it as a favourite **(decided V13)**. Name, category, folder and the behaviour with existing names are set by `SPEC-preset-management-v0.1.md`, section 7. The category keys are the same words as the dice types (`kick`, `bass`, `arp`, `pad`, `stab`, `fx`). The heart is then filled. A second click does nothing, deleting is done in the preset management **(decided W14)**.

**The panel follows the loaded preset (Maxx, 24.12.2026).** When a preset is loaded (browser, arrows, preset list of the DAW, drag and drop) and it has the field `dice`, the dice panel sets type and both strengths to it, as when loading a project. Without the field the panel stays as it is. The locks are, as with a project, those of the loaded patch. **Why:** Otherwise the next click would mutate a pad sound with the settings for Kick.

## 12. Additions to the patch format

The fields are also in `SPEC-patch-format-v1.0.md`, section 6a. Two new optional fields at the top level:

```json
"dice":  {"version": 1, "type": "bass", "seed": "7K3M9QXD", "mode": "new", "strengthNew": 50, "strengthMutate": 30},
"locks": {"slots": [2, 5], "knobs": ["k3", "k14"]}
```

| Field | Meaning | Effect on older versions |
| --- | --- | --- |
| `dice` | What the roll came from, and the position of type and strength. `mode`: `new` or `mutate`. Missing before the first roll | Warning `SQN-F015`, same sound, the field is missing on saving |
| `locks` | Slot `id`s and knob names. Empty lists are not written | likewise: the locks get lost there |

- **No new format version**, because the sound does not change (rule from section 5 of the patch spec, as with `layout`).
- Unknown type, foreign slot `id` or `k65`: `SQN-F014`, wrong type `SQN-F013`. A **higher** `dice.version` is not an error.
- `patch_gain_db` already exists.
- New commands: `SetDiceLocks`, `SetDiceInfo` (both do not recompile). The roll itself is `SetPatch`.

## 13. User interface

All texts come from `texts.json`, form of address “Du” in German.

| Element | Deutsch | English | Simple | Expert |
| --- | --- | --- | --- | --- |
| Area | Würfel | Dice | own line | tab “Dice” |
| Type | Instrument: Kick, Bass, Arp, Pad, Stab, Effekt-Klang | Instrument | yes | yes |
| Button | Neu würfeln | Roll new | yes | yes |
| Button | Mutieren | Mutate | yes | yes |
| Two sliders | Stärke (ähnlich … wild) | Strength (similar … wild) | yes | yes |
| Lock on the part | Tonhöhe, Lautstärke, Klang, Filter, Rhythmus behalten | Keep pitch, volume, tone, filter, rhythm | yes | no |
| Lock | am Slot und am Regler | on slot and knob | no | yes |
| Counter | 2 gesperrt, Alle lösen | 2 locked, Unlock all | yes | yes |
| Field | Seed, Kopieren | Seed, Copy | yes | yes |
| Buttons | Voriger Wurf, Nächster Wurf | Previous roll, Next roll | yes | yes |
| Heart | Merken | Keep | yes | yes |
| Display | Würfle … (Versuch 2 von 8) | Rolling … (try 2 of 8) | from 0.3 s | from 0.3 s |

- Default: strength of Roll new 50, of Mutate 30. Changing the type does nothing until you click.
- **Simple view without slots:** The five locks lock the slots of the role: pitch = Pitch, volume = Amp, tone = Osc and Shaper, filter = Filter, rhythm = Gate and Note-Index **(decided W15)**.
- Dice only on a click, never on loading. Must fit at 800×500 and in all themes. A help page “Dice” in both languages.

## 14. Error IDs

New area `SQN-D`, file `errors_dice.json`, numbers from 5000 (`SQN-B` takes 4000, `SQN-R` of the preset management 6000). Built like the other catalogs.

| ID | Case | Consequence |
| --- | --- | --- |
| `SQN-D001` | No attempt passed (with reason; with locks: “maybe a locked slot is silent”; for “does not die away” with a locked Amp the reason names its slot) | nothing changes |
| `SQN-D002` | No room beside the locks (slots, knobs) | nothing changes |
| `SQN-D003` | Nothing to mutate (everything locked or no knobs) | nothing changes |
| `SQN-D004` | Seed input invalid | field red |
| `SQN-D005` | Seed comes from another dice version | notice, rolled with the own one |

## 15. Interface

Module `Dice` in the core, without JUCE: `DiceResult roll(const Document& start, const DiceRequest&, const std::atomic<uint64_t>& newestJob, const DiceJudge& judge = {})`. The `judge` is the safety net (section 8, `diceSafetyNet()`); without it only checks 1 and 2 run. Result: patch or error, number of attempts, reason per rejection. No access to `Session`, no global states. One thread per instance with low priority. The MCP server (`roll_dice`) calls the same function.

For the test playback `core/tools/render_lib.h` needed two corrections (both built, as of 29.12.2026):

- Honour the patch setting `limiter`. At the time `sqn_render` and `sqn_levels` ignored it and always rendered with the limiter; today they read the setting from the patch file.
- Set levels without a run-up (option `settled`, otherwise off). At the time the master glided at the start from the default to the value of the file (measured: at −30 dB a peak of −12.5 dBFS in the first 10 ms, then −32.7).

The safety net itself renders in the core (`diceRender` in `core/src/dice_net.cpp`): there everything is fixed before the engine starts.

## 16. Tests

| Test | Content |
| --- | --- |
| Generator | Check values from 2.1, seed text there and back, invalid input |
| Equality | Same input twice: byte-identical, also after saving and loading. Golden checksums per type and kind. If one changes without the dice version going up, the test fails |
| Locks | Random locks: what is locked stays byte-identical, every roll passes the document check |
| Recipes | Every variant of every role forced once, compiles without errors. All knobs at both ends of the range: not silent, no outlier |
| Net | One patch per check that fails at exactly this one. Cancelling, all attempts rejected |
| **10,000 rolls (gate)** | Fixed seeds, 2000 “new” per type and 2000 “mutate” (500 each, as a chain) **(decided W16)**. Report as CSV: rejections per reason and type, attempts per roll, number of `SQN-D001`, knobs used, time. All delivered patches are measured again **independently**: none silent, none above the limits. Second run: the same bytes |
| CI | 25 rolls per type plus 24 mutations, target under 1 minute |
| Interface and host | Change while a note is held, per K1 (no click, new sound audible), automation, undo, saving and loading a project, both languages. Live, at the end Logic |
| Listened to | Listening folder (HTML) with 10 rolls per type and strength 20, 50, 90: you choose good or not good for each sound |

Target for the rejection rate per type: under 20 % of the attempts, `SQN-D001` without locks never.

## 17. Measured on 23.12.2026, and contradictions

### 17.1 Measurement of the recipes

Setup: `sqn_render` from `build/coreonly` (Apple Silicon), per type **40 hand-made random candidates** from the ranges in section 5 (a script outside the repository, not the generator from section 2). Master at default, effects off, limiter practically out of play (Amp lowered by 24 dB and calculated back up). Phrases from `level_target.h`. All four role formulas of the tables occurred, but not every combination.

| Type | Loudness before (LUFS) | Peak before (dBFS) | Levelling (dB) | Loudness after (LUFS) | Largest flatness | Smallest low share |
| --- | --- | --- | --- | --- | --- | --- |
| Kick | −20.3 … −14.2 | −9.0 … −7.0 | −3.8 … +2.3 | −18.0 … −17.9 | 0.000002 | 0.53 |
| Bass | −21.2 … −9.4 | −10.6 … −5.2 | −8.6 … +3.2 | −18.0 | 0.0000002 | 0.95 |
| Arp | −24.3 … −13.6 | −5.2 … −1.7 | −4.4 … +3.7 | −20.9 … −18.0 | 0.0004 | 0.56 |
| Pad | −17.9 … −12.1 | −8.4 … −1.6 | −5.9 … −0.1 | −18.2 … −18.0 | 0.0012 | 0.64 |

- **Result:** None of the 160 candidates would have been rejected by checks 4 to 7, 9 and 10 (quietest −24.3 LUFS, quietest start peak −12 dBFS, no tail above −60 dBFS).
- **Pad without the factor 0.35:** peaks up to +7.5 dBFS, 21 of 40 would have been “too loud”.
- **Arp:** Short tones do not always reach −18 LUFS, because the peak hits −1.5 dBFS first (shortfall up to 2.9 dB, just within the allowed 3 dB).
- **Flatness for comparison:** sine 0.0000000000001, saw 0.005, FM with an odd ratio 0.00001, sine with as much noise 0.18, almost only noise 0.55, pure noise 0.56. The limit 0.35 lies in between.
- **Time:** 0.35 s (Kick) to 1 s (Pad) per candidate with two program calls and evaluation in Python. Roughly, 10,000 rolls would take one to three hours this way. In the core it should be much faster, that is not measured.

### 17.2 Measurement of the behaviour with a held note

A small test program against `libsqn_core` (synth with `PatchExchange`). That was the state **before** K1 and is the reason for the engine work:

1. Held notes keep their old formula, the new sound applies only to new strikes.
2. Knob and macro values are shared by all voices, the old formula reads the new values. Note held with k1 = 0.1 (peak 0.07), k1 set to 0.8: peak 0.57.
3. There is only one old generation. Whoever rolls twice while a note is held hears the first roll on new notes until the old note ends.

### 17.3 Not checked

Mutate, locks, the cost rule for the recipes, the range ends of all knobs, the rejection rate of the finished generator, x86 and Windows, Live and Logic. Whether the rolls **sound good** nobody has heard.

### Contradictions and gaps

1. **Simple view:** `PLAN.md` wants the “dice with locks” there, at the same time “no formulas, no slots”. Locks exist only for slots and knobs. **Settled (W15):** five locks for parts of the sound.
2. **Voice mode:** A recipe per type suggests that Bass is mono. Decision 4 names only slots, knobs, filter, unison. **Settled (W6):** decision 4 is extended by the voice mode.
3. **“Running voices keep their old patch”** (`engine.h`, formula language) is true for formulas, not for knob values. **Settled for the change of whole patches (K1).** Open: `SPEC-formula-language-v1.0.md` (“running voices keep the old node, new notes the new one”) described the change without this exception. *(As of 29.12.2026: the note is there in section 5, no. 14; the sentence for the morph node (“NaN, infinity and errors”) is unchanged.)*
4. **“Same seeds give same patches”:** The countermeasure in `PLAN-phase3.md` (distance and rounding) lowers the risk between systems but does not guarantee it. Section 9. **Settled (W11):** equality per processor family is required.
5. **Mutate according to `PLAN.md`** changes “constants”. Here these are only numbers that hang on a knob. **Settled (W8).** Noted in `PLAN.md`.
6. **Morph and XY** are not in the list of what the dice may change, but must give way on Roll new when their slots disappear. **Settled (W5).**
7. **The seed alone** does not describe a mutation. `PLAN.md` says “every roll has a number with which it can be found again exactly and shared”. That is true only for Roll new without locks. **Open** as a wording in `PLAN.md`; noted there.
8. **Open:** “Roll new” clears `meta`, so the licence field too. If a locked slot from a factory preset stays, its licence information is lost, although “Save as” keeps it (V14). To be clarified before M3; the bank is under the AGPLv3 (Maxx's decision, 24.12.2026).

## 18. Decisions (Maxx, 23.12.2026)

Maxx decided all open questions on 23.12.2026. Unless stated otherwise, the recommendation of the draft applies. The column “Options” shows what was up for choice.

| No. | Question | Options | Decided and reason |
| --- | --- | --- | --- |
| W1 | In which language are the knob names of a roll? | (a) language of the interface; (b) always English; (c) always German | (a). Same rule as for blocks (F7). Consequence: same seed, other language, other names with the same sound |
| W2 | How long is the seed? | (a) 8 characters; (b) 6 characters; (c) decimal number | (a). Short enough to type off, over a trillion rolls |
| W3 | How many attempts per roll? | (a) 8; (b) 3; (c) 32 | (a). With 20 % rejection practically never without success, and the worst case stays at a few seconds |
| W4 | What happens to the macro values on “Roll new”? | (a) M1 to M4 to 0.5; (b) stay | (a). Every roll starts in the middle and sounds as checked. The DAW overwrites automated macros anyway |
| W5 | Morph and XY on “Roll new”? | (a) remove, except locked along; (b) refuse the dice while they exist | (a). Undo brings everything back |
| W6 | May “Roll new” set the voice mode (Bass mono)? | (a) no, stays; (b) yes, per type; (c) only legato for Bass | **(b) yes, per type:** Bass mono, Kick, Arp and Pad poly. An explicit extension of the earlier decision 4 of `PLAN-phase3.md` |
| W7 | Do the dice use blocks? | (a) only in dice version 2; (b) at once, as soon as package 3 is finished | (a). Version 1 can be checked independently, patches stay readable for older programs |
| W8 | Does Mutate also change numbers without a knob? | (a) no; (b) yes, carefully | (a). Formulas contain values like 2.0 or 200 whose change destroys the sound |
| W9 | Do slot locks also hold filter and unison settings? | (a) yes, Filter and Osc; (b) own locks; (c) no | (a). No further button, and it matches what you expect |
| W10 | Does the net also check macros at the stops? | (a) no, the recipe limits ensure that; (b) yes, two more playbacks | (a), and the recipe test checks the ends. (b) triples the waiting time |
| W11 | Is “byte-identical per processor family” enough? | (a) yes; (b) do not store the level, measure it on loading; (c) without levelling | (a). (b) and (c) contradict the levelling in the patch. Windows is deferred |
| W12 | Engine corrections for held notes? | (a) both before the dice interface; (b) only the waiting chain; (c) leave it | **Replaced by K1**, together with V15 of the preset management: when a whole patch changes, sounding voices fade out in about 10 ms, held keys start anew. The waiting chain is fixed. Frozen knob values are not needed for this (`SPEC-preset-management-v0.1.md`, 9.1) |
| W13 | History: how many rolls, stored in the project? | (a) 50, not stored; (b) 20, in the project | (a). “Per instance” is decided, the heart secures hits |
| W14 | What does a second click on the heart do? | (a) nothing; (b) delete the file | (a). A click should never delete a file |
| W15 | Locks in the simple view? | (a) five locks for parts of the sound; (b) a lock per macro; (c) only display and “Unlock all” | (a). Understandable without slots and without a new format |
| W16 | What do the 10,000 gate rolls consist of? | (a) 8000 new, 2000 mutated; (b) all new | (a). Mutation chains must be safe too |
| W17 | Are the starting values of the limits from 8.2 right (apart from the decided −50 and −18 LUFS)? | (a) start like this and adjust after the run of 10,000; (b) fix them beforehand with listening samples | (a). Numbers from the run and your listening folder decide better than guessing |

## 19. Two more types: Stab and FX

**Status: approved by Maxx on 24.12.2026** (after listening, including “Mutate”).

The numbers in the random generator are **Stab 5, FX 7** (in German Stab, Effekt-Klang). The old numbers 1 to 4 stay. New types are only appended at the end. In the patch file they are called `stab` and `fx` (the same words as the preset categories), in the code `STAB1-…`, `FX1-…`.

**Dropped: melody.** The draft had a melody type as number 6. Maxx dropped it on 24.12.2026 after listening. It was never released. The number 6 stays empty.

**For the four old types no seed changes because of the new ones.** Since the approval, the rule from section 5 also applies to Stab and FX.

**Older program versions** do not know the two words: they do not load a patch with `"type": "stab"` at all (`SQN-F014`). That is fine (Maxx, 24.12.2026).

Everything from sections 4, 6, 7 and 8 also applies here: macros M1 Brightness, M2 Length, M3 Hardness, M4 Movement, fixed knob places per type, locks, mutate, safety net. Additions:

- **Slot order** stays Note-Index, Gate, Pitch, Amp, Osc, Shaper, Filter.
- **No blocks, no noise:** here too only pure formulas.

### 19.1 Stab

A short, bright hit. **You play the chord:** the dice build in no fixed chord, because fixed intervals would lead out of the key. Only octaves are in the formulas.

| Role | Variant (weight) | Formula |
| --- | --- | --- |
| Pitch | none (2) | no slot |
| Pitch | Push (1) | `{k1} * exp(-t * {k2})` |
| Amp | Decaying (3) | `0.4 * min(t * 500, 1) * exp(-t * {k3}) * REL({k4})` |
| Amp | cut off (2) | `0.35 * min(t * 500, 1) * clamp(({k5} - t) * 40, 0, 1) * REL({k4})` |
| Osc | Saw with octave (3) | `{k6} * saw(ph) + (1 - {k6}) * saw(ph * 2)` |
| Osc | Pulse (2) | `0.6 * sqr(ph, {k7}) + 0.4 * saw(ph)` |
| Osc | Organ (2) | `0.4 * (sin(tau * ph) + 0.7 * sin(2 * tau * ph) + 0.5 * sin(4 * tau * ph) + 0.3 * sin(8 * tau * ph))` |
| Osc | FM (2) | `sin(tau * ph + {k8} * exp(-t * {k9}) * sin(tau * ph * 2.0))` |
| Osc | Saw (1) | `0.7 * saw(ph)` |
| Shaper | soft (3) | `tanh({k10} * x) / tanh({k10})` |
| Shaper | none (1) | no slot |
| Filter | (1) | `{k11} + {k12} * vel + {k13} * exp(-t * {k14})` |

| Knob | Name de / en | Range, step | Macro, span |
| --- | --- | --- | --- |
| k1, k2 | Anschub, Anschub-Zeit / Push, Push time | 3 … 12, 1; 40 … 90, 1 | none |
| k3 | Abfall / Decay | 4.0 … 11.0, 0.1 | M2, 2 inverted |
| k4 | Loslassen / Release | 20 … 50, 1 | none |
| k5 | Dauer / Duration | 0.10 … 0.35, 0.01 s | M2, 0.08 |
| k6, k7 | Oktav-Anteil / Octave blend, Pulsbreite / Width | 0.40 … 0.90, 0.01; 0.20 … 0.50, 0.01 | none |
| k8, k9 | FM-Stärke / FM amount, FM-Abfall / FM decay | 1.0 … 4.0, 0.1; 3.0 … 12.0, 0.1 | none |
| k10 | Drive | 1.0 … 4.0, 0.1 | M3, 1 |
| k11 | Grundfilter / Base cutoff | 18 … 40, 1 | M1, 10 |
| k12 | Anschlag / Velocity | 0 … 18, 1 | none |
| k13, k14 | Filterhub / Env depth, Filterzeit / Env time | 12 … 48, 1; 5.0 … 20.0, 0.1 | k13: M4, 12 |

Shaper with `oversample` 2. Unison 2 … 4, detune 10 … 30 cents, width 0.50 … 1.00, resonance 0.10 … 0.60. Voices: poly.

### 19.2 FX

Rise, fall, zap, alarm or stairs. **It ends by itself,** even if you hold the key: every Amp formula is at zero after `{k3}` seconds (at most 4). There is no key here, the pitch glides freely.

| Role | Variant (weight) | Formula |
| --- | --- | --- |
| Pitch | Rise (1) | `{k1} * clamp(t / {k3}, 0, 1)^2` |
| Pitch | Fall (1) | `{k1} * (1 - clamp(t / {k3}, 0, 1))^2` |
| Pitch | Zap (1) | `{k1} * exp(-t * {k2})` |
| Pitch | Alarm (1) | `{k1} * sin(tau * {k4} * t)` |
| Pitch | Stairs (1) | `{k1} * floor(clamp(t / {k3}, 0, 1) * {k5}) / {k5}` |
| Amp | Swell (2) | `0.6 * min(t * 200, 1) * (0.15 + 0.85 * clamp(t / {k3}, 0, 1)) * clamp(({k3} - t) * 8, 0, 1) * REL(12)` |
| Amp | Fade out (2) | `0.6 * min(t * 500, 1) * exp(-t * 3 / {k3}) * clamp(({k3} - t) * 4, 0, 1) * REL(12)` |
| Amp | Pulsing (1) | `0.6 * min(t * 200, 1) * (0.55 + 0.45 * sin(tau * {k6} * t)) * clamp(({k3} - t) * 4, 0, 1) * REL(12)` |
| Osc | Sine (1) | `0.7 * sin(tau * ph) + 0.3 * sin(3 * tau * ph)` |
| Osc | Saw (2) | `0.6 * saw(ph) + 0.3 * saw(ph * 2)` |
| Osc | Pulse (1) | `0.6 * sqr(ph, {k7})` |
| Osc | Metal (2) | `sin(tau * ph + {k8} * sin(tau * {k9} * t))` |
| Osc | Ring (1) | `sin(tau * ph) * sin(tau * {k10} * t)` |
| Shaper | soft (2) | `tanh({k11} * x) / tanh({k11})` |
| Shaper | Fold (1) | `sin({k11} * x)` |
| Shaper | none (1) | no slot |
| Filter | Opening (2) | `{k12} + {k13} * clamp(t / {k3}, 0, 1)` |
| Filter | Closing (2) | `{k12} + {k13} * (1 - clamp(t / {k3}, 0, 1))` |
| Filter | Wobble (1) | `{k12} + {k13} * (0.5 + 0.5 * sin(tau * {k14} * t))` |

| Knob | Name de / en | Range, step | Macro, span |
| --- | --- | --- | --- |
| k1 | Hub / Range | 12 … 48, 1 (semitones) | M4, 12 |
| k2 | Tempo / Speed | 4.0 … 20.0, 0.1 | none |
| k3 | Dauer / Duration | 1.0 … 4.0, 0.1 s | M2, 1 |
| k4, k5 | Wackeltempo / Wobble rate, Stufen / Steps | 1.0 … 12.0, 0.1; 4 … 16, 1 | none |
| k6, k7 | Puls-Tempo / Pulse rate, Pulsbreite / Width | 2.0 … 16.0, 0.1; 0.20 … 0.50, 0.01 | none |
| k8, k9, k10 | FM-Stärke / FM amount, FM-Tempo / FM rate, Ring-Tempo / Ring rate | 1.0 … 6.0, 0.1; 30 … 600, 1; 30 … 400, 1 | none |
| k11 | Drive | 1.0 … 4.0, 0.1 | M3, 1 |
| k12 | Grundfilter / Base cutoff | 18 … 42, 1 | M1, 10 |
| k13, k14 | Filterhub / Env depth, Wellentempo / Sweep rate | 24 … 60, 1; 0.5 … 8.0, 0.1 | none |

Shaper with `oversample` 2. Unison 1 … 3, detune 5 … 30 cents, width 0.30 … 1.00, resonance 0.10 … 0.70. Voices: poly.

### 19.3 Safety net for the new types

Checks and limits as in section 8.2. The test notes:

| Type | Notes |
| --- | --- |
| Stab | five triad hits in 3.5 s (C minor, once B-flat major), the last one 0.75 s long |
| FX | **one** key C3, held for 6 s |

One rule is new: for **FX** number 9 already checks **from second 4.5 on, while the key is still held**: no peak above −60 dBFS (rejection “does not die away”). **Why:** So not even a locked or mutated part can create an effect that never stops.

### 19.4 Listening sentences

| Type | Listen for |
| --- | --- |
| Stab | Is this a short, clear hit that you would put into a track as a chord stab? |
| FX | Would you use this as a transition or accent, and does it end cleanly? |

### 19.5 Decided (Maxx, 24.12.2026)

| No. | Question | Decided |
| --- | --- | --- |
| T1 | Should the Stab also sound as a chord with just one key? | No, you play the chord. Otherwise it leaves the key |
| T2 | Does mono fit the melody? | Obsolete, the melody is dropped |
| T3 | Are at most 4 s enough for effects? | Yes |
