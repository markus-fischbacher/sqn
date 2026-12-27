# Macros

A **macro** is a big handle, `M1` to `M8`, that can move several things in the sound at once. Why: while playing you do not want to hunt for ten knobs. In a DAW the macros also stay the same parameters with every preset, so automation and controllers always reach `M1` to `M8`.

## Play the macros

In the **Simple** view the macros are at the top. A faded one does nothing in this sound. Double-click the name to rename it. Behind a name of your own the name for formulas stands small, for example **Brightness (m1)**.

## Connect a macro to a knob

This works in the **Expert** view, in two ways:

- **Knobs** tab: right-click the knob, **Connect to macro**, then `M1` to `M8`.
- **Sound** tab: right-click the macro, **Connect a knob (learn)**, then move the knob. **Esc** cancels.

A bar appears below the knob. Its two ends say which range the macro sweeps. While they are connected, the macro decides the value. **Disconnect from macro** in the right-click menu separates them.

## Write a macro into a formula

A formula can also read a macro directly. Write into an Osc slot:

```
sin(tau * ph) + m1 * sin(2 * tau * ph)
```

`M1` starts at 0. Turn it up: a tone one octave higher joins in. A macro always runs from 0 to 1. If you need another range, calculate it, for example `1 + 10 * m1` for 1 to 11.

## Macros on effects

The knobs of the effects can be connected to a macro too: right-click the knob.

## A macro on the resonance

The **resonance** says how strongly the filter emphasises its cutoff frequency. You can hang it on a macro, in both views: right-click **Resonance**, **Connect to macro**, then `M1` to `M8`. In the Expert view it is on the **Sound** tab.

A bar with two ends appears there. They say from where to where the macro turns the resonance. Turn the macro while you hold a note: you hear the change at once. Near the top the sound gets much sharper than further down. Your own value stays stored and counts again after **Disconnect from macro**. In a DAW you automate the macro.

A new dice throw removes the connection. Lock the filter first and it stays.

Two factory presets already have the connection: on **Bass** and **Pad**, **Brightness (m1)** also turns the resonance, on Pad only a little. As long as you turn nothing, both sound the same as without the connection.

[First steps](first-steps.md)
