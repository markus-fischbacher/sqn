# AI access

With AI access, an AI program on your computer can read and operate SQN. It is **off** until you switch it on. You find it in the gear menu under "AI access …". While it is on, the bottom of the window also has a button for it.

SQN contains no AI and sends nothing to the internet. Only programs on this computer can reach it. Your AI program, however, sends what it reads to its provider.

## Setting up the connection

1. Open "AI access …", page "Connection", and switch AI access on.
2. In your AI program, add an MCP server of type "HTTP".
3. Enter the address SQN shows. It starts with `http://127.0.0.1:`.
4. Add a header: name `Authorization`, value `Bearer`, one space and the token. "Copy with Bearer" copies the whole value.
5. Ask your AI which SQN instances it sees.

The token is like a password. If you think somebody knows it, press "Renew token". Waiting proposals then expire.

**Claude Desktop and Claude in the browser** cannot connect to SQN directly. Claude Code and LM Studio can.

## What to watch out for in your AI program

SQN checks everything that reaches it. What your AI program does by itself, SQN can neither see nor control.

- **Its own questions:** many programs ask before the AI uses a tool. Leave that on for tools that change or save something, especially if you switch off asking in SQN.
- **Other MCP servers:** the AI sees all servers of your program at once. Hidden instructions in a text, for example in someone else's preset or block, could make it do something there too. Connect only servers you trust.
- **Token:** your AI program stores it in its settings, often unencrypted. Do not pass that file on. After copying, the token is also in the clipboard.
- **What goes to the provider:** everything the AI reads. That includes formulas, track name, patch name, author and the names of your presets and blocks.
- **After an update of SQN** the tools may change. If your program asks again because of that, look at them.

## Proposals

From the start the AI changes nothing without you. Every change waits on the page "Proposals": you see old and new and press "Accept" or "Reject". SQN never opens the panel by itself and does not interrupt your playing.

If you change something yourself first, the proposal expires, because it no longer fits. Then ask the AI again. You may turn the master: the proposal stays. A proposal you do not decide expires too: a change after 10 minutes, a new preset after 60 minutes.

The AI can also invent new presets, for example "build me five dark basses". Your sound stays as it is, and you listen to them in the preset browser afterwards. Such proposals do not expire when you go on playing and change something. Without confirmation the AI saves them entirely on its own. Every preset the AI saves carries the mark "by AI": you see it in the details, and the "by AI" button of the preset browser shows only those.

You can switch "Ask before every change" off. The AI then changes your sound at once and saves presets without asking. Every change is one step you take back with Undo. Saved presets stay.

You can only accept once everything has been shown ("Show all") and SQN has checked the loudness. The AI cannot change your master control or the limiter. If a sound gets clearly louder than your last own one, the proposal says so. The check does not find everything: turn the master down a little while you try things out.

## Guard and "Keep sound"

While the sound holds changes of the AI that you have not kept, the limiter is on and lets through at most 5 dB above your master. This also applies if you switched the limiter off. Your settings stay as they are.

If you like the sound, press **"Keep sound"** in the status line or on the "Proposals" page. If it says "louder", keeping the sound makes it louder: turn the master down first. It also ends when nothing of the AI's changes is left in the sound, for example when you load a preset or roll a new one. "Mutate", a new roll that keeps locked parts of the AI, copying A to B and turning knobs leave it on, and so does saving. The AI cannot end it.

When the guard ends without "Keep sound", for example through undo or a new preset, SQN fades out everything that is sounding, echoes included. A held key drops out briefly and strikes again with the new sound.

Keeping applies to exactly the sound you hear at that moment, and to what you make of it afterwards. If you go to another state of the AI, for example with undo, the guard is on again.

On keeping, only what the kept sound itself plays gets louder. A held note goes on if nothing has changed since you struck it, otherwise it strikes again. SQN fades echoes and reverb out briefly.

With "Keep sound" the sound is yours. From then on SQN compares warnings and the limit for the patch level with it. Proposals that are still waiting expire; the AI can make them again.

One thing to know: a preset the AI saved, or one you save while the guard is on, plays **without** the guard when you load it later.

## Send sound to the AI

This switch is off too. When it is on, the AI gets a 4 second sample of your sound. Some AI programs cannot use the sound. The AI always gets the measured values and, if it asks, a picture (level and frequencies over time) of the same sample, never of your playing.

## Basic tools only

For small AI models that run on your computer, for example in LM Studio. You find the switch on the page "Connection". It is off.

When it is on, the AI gets 10 instead of 26 tools. Small models then answer faster and lose their way less often. The AI can still read the sound, set formulas, knobs and macros, undo, load and save presets and look up the formula language. Dice, blocks, effects, rebuilding slots and previews are not possible. "Send sound to the AI" has no effect then.

If you switch while your AI program is connected, reconnect it. Otherwise it often still knows the old list.

If SQN asks before every change, the AI does not learn what you decided. Tell it.

## Log

The log shows every request with time, program and result, refused ones too. It is kept in memory only and never contains the token.

## If it does not work

- **No free port:** quit programs you do not need. SQN tries again by itself.
- **Another program holds the usual port:** enter the new address in your AI program and renew the token. Otherwise the other program receives your old token.
- **Refused (401) in the log:** the token in the AI program is wrong.
