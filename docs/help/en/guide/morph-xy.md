# Morph and XY pad

Both blend smoothly between sounds. Why: two formulas become a whole range of sounds that you can travel through while playing.

## A morph node

In the **Expert** view:

1. Make two Osc slots, slot 1 with `sin(tau * ph)`, slot 2 with `saw(ph)`.
2. In the **Morph** tab choose slot 1 as A and slot 2 as B of Morph 1.
3. Make a third Osc slot with the formula `morph1`. Why: a morph node is not an output, only a slot makes it audible.
4. Move the position: 0 is only A, 1 is only B.

You can only mix slots of the same kind (for example two Osc or two Filter slots). Gate and Note-Index cannot be blended.

**Crossfade** calculates both slots and mixes their sound. **Parameter morph** needs the same formula twice with different knobs and blends the knob values.

## The XY pad

The pad mixes four targets, A to D, by the position of the dot. Choose all four targets in the **Morph** tab, otherwise it does not blend. A formula reads the result as `xy`. The position itself it reads as `xy_x` and `xy_y`, both from 0 to 1.

In the **Simple** view you only see the pad when the sound uses it.

[First steps](first-steps.md)
