# Dice

The dice build sounds for you by fixed rules. It is chance, not AI. One roll is **one** step: undo brings the old sound back.

You find it in the **Simple** view below the curves and in the **Expert** view in the **Dice** tab.

## The two buttons

- **Roll new** builds the sound anew for the chosen instrument (kick, bass, arp, pad, stab or FX). An arp plays a pattern while you hold a key: it follows the song, the held key is its home note, and it stays in the key as long as your key is in the key. An FX sound ends by itself.
- **Mutate** changes the current sound a little.

Each button has its own **strength**, from similar (0) to wild (100).

Every candidate is checked before it is taken. If none passes, nothing changes and the line at the bottom says why.

## Keeping something

In the expert view every slot and every knob has a lock. The simple view has five locks for parts of the sound: pitch, volume, tone, filter and rhythm.

A pale lock means: locked along, because something locked reads this part. "Unlock all" opens every lock. The master always stays where you put it.

## Seed, history and keep

- The **seed** is the number of a roll. "Copy" gives you the full code. Type a number or a code, then click one of the two buttons.
- **Previous roll** and **Next roll** page through the last rolls. The history lasts only as long as the plugin is loaded.
- **Keep** saves the roll at once as your own preset and favourite, without asking.
- A roll is a new sound: "Save" never overwrites the preset you had loaded before. "Undo" brings it back.

## Automation in your DAW

While your DAW plays automation on a knob, it overwrites the rolled value right away. Your automation wins.
