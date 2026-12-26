# Change a formula

You need the **Expert** view for this. To practise, take the smallest sound: click the name at the top, then **More**, **Templates and instruments …** and there **Empty**. It has two slots: **Amp** (the loudness over time) and **Osc** (the oscillation you hear).

## Swap the oscillation

Click into the formula field of the Osc slot. It says:

```
sin(tau * ph)
```

That is a sine, the roundest tone there is. `ph` says where the oscillation is at this moment; SQN counts it up by itself to match the key you play. Replace the formula with:

```
saw(ph)
```

Play a note: the tone is now bright and sharp (a sawtooth). A short moment without typing is enough, then the new formula counts. A note that is already sounding keeps the old sound, the next one gets the new one.

One more try, a sine that is overdriven:

```
tanh(3 * sin(tau * ph))
```

## When something turns red

A typo breaks nothing. The slot shows a red mark, a line below the formula says what is wrong, and the last working sound keeps playing. The **Help** button explains the message. **Undo** in the header brings the old formula back.

## Use a knob

A number you type stays fixed. If you want to turn it while playing, write a knob into the formula, `k1` to `k64`:

```
sin(tau * ph) + k1 * sin(3 * tau * ph)
```

`k1` appears in the **Knobs** tab. It starts at 0, so for now everything still sounds like a sine. Turn it up: a second tone, three times as high, mixes in and the sound gets brighter. Double-click the name to give the knob a name of your own, for example **Cutoff**. In the formula it is still `k1`: the name is only a label. That is why the knob reads **Cutoff (k1)**. Point at `k1` in the formula to see its name and value; the knob is highlighted. If you type the start of the name (`cut`), completion offers `k1`.

A knob that starts at 0 can make a formula silent, for example when it multiplies everything. Then turn the knob up first.

## Turn a number into a knob

Right-click a number and choose **Turn number … into a knob**. Without a mouse: put the cursor into the number and press **Shift+F10**.

SQN replaces the number with the next free knob, for example `k3`. The knob has the value of the number and the sound stays exactly the same. **Undo** takes both back. The range of the knob runs from 0 to 1, 10, 100 and so on, depending on the size of the number (for some numbers up to the next power of two, such as 512). A minus in front of the number stays in the formula: `-0.5` becomes `-k3`.

Sometimes the entry is grey and the line below says why. Most often: an exponent from 0 to 4, as in `x^2`. SQN multiplies it out, and a knob would give a slightly different sound. In a Shaper, SQN may fix the oversampling so that nothing changes.

## Find out what there is

- Rest the mouse on a word in the formula: a short sentence explains it. F1 or Cmd-click opens the whole page. On `k1`, `m1`, `s2`, `morph1`, `xy_x` and `xy_y`, Cmd-click goes there instead: to the knob, the macro or the formula of the slot. F1 opens their help page.
- The **Functions** tab lists everything, a click writes the name into the formula.
- The [reference](../reference/index.md) shows an example for every word.

Next: [Macros](macros.md) · [First steps](first-steps.md)
