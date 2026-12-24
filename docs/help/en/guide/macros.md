# Macros

A **macro** is a big handle, `M1` to `M8`, that can move several things in the sound at once. Why: while playing you do not want to hunt for ten knobs. In a DAW the macros also stay the same parameters with every preset, so automation and controllers always reach `M1` to `M8`.

## Play the macros

In the **Simple** view the macros are at the top. A faded one does nothing in this sound. Double-click the name to rename it.

## Connect a macro to a knob

This works in the **Expert** view, in two ways:

- **Knobs** tab: right-click the knob, **Connect to macro**, then `M1` to `M8`.
- **Sound** tab: click **Learn** below the macro, then move the knob.

A bar appears below the knob. Its two ends say which range the macro sweeps. While they are connected, the macro decides the value. **Disconnect from macro** in the right-click menu separates them.

## Write a macro into a formula

A formula can also read a macro directly. Write into an Osc slot:

```
sin(tau * ph) + m1 * sin(2 * tau * ph)
```

`M1` starts at 0. Turn it up: a tone one octave higher joins in. A macro always runs from 0 to 1. If you need another range, calculate it, for example `1 + 10 * m1` for 1 to 11.

## Macros on effects

The knobs of the effects can be connected to a macro too: right-click the knob.

[First steps](first-steps.md)
