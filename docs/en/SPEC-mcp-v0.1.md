# MCP server specification v0.1

English translation of `docs/SPEC-mcp-v0.1.md` as of commit eea514b, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status: approved by Maxx on 23.12.2026.** Phase 4. Built; where the build differs from the text, section 13 says so. The check against the OWASP guide and the MCP security notes is in [`mcp-sicherheits-checkliste.md`](../mcp-sicherheits-checkliste.md) (German). The decisions are in section 11 (O1, O2, …).

**State of the protocol research:** MCP revision **2026-07-28** (“current” according to the [versioning page](https://modelcontextprotocol.io/specification/versioning)), read on 23.12.2026.

**About the name:** We simply say **MCP** (decided, O1). Where the version matters technically, the date of the revision is given, 2026-07-28. **Why:** MCP revisions are named after their date; there is no specification with a version number in its name. The messages themselves are JSON-RPC 2.0.

## 1. Goal and non-goals

**Goal:** An external AI client reads patches, changes them and checks the result, with measured values and, on request, with a sample to listen to (section 5.2). It uses the same commands as the user interface. **Why:** Then checking, undo and redo exist only once.

**Non-goals:**

- No AI code, no API key and no outgoing network connection in the synth. **Why:** project rule; the synth sends nothing.
- No access from other computers. No tunnel.
- No remote control of the DAW (transport, saving, tracks).
- `render_preview` does not play a waiting proposal, only the current patch, or a draft that the request itself brings along, or a saved preset (5.2, since 26.12.2026).
- No notes to the live output. **Why:** A client should never produce sound by surprise.
- Never sound from the live output to the client, no recording. **Why:** Your playing may be in it. Sound exists only as a separate sample playback of the patch.
- No file system tool. The only file a client can cause to exist is a new preset (`save_preset`).

## 2. Transport and lifecycle

### 2.1 Protocol

Streamable HTTP, one endpoint `/mcp`, only `POST` ([Transport](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http)). The revision is stateless: no session, no `initialize` ([Changelog](https://modelcontextprotocol.io/specification/2026-07-28/changelog)).

| Required | Content |
| --- | --- |
| Methods | `server/discover`, `tools/list`, `tools/call`, `resources/list`, `resources/read`, `resources/templates/list` |
| In every request | `_meta` with protocol version and `clientCapabilities`, otherwise 400 with `-32602` |
| Headers | `MCP-Protocol-Version`, `Mcp-Method`, for tools and resources `Mcp-Name`. If a header differs from the content: 400 with `-32020` |
| Foreign version | 400 with `-32022` and the list of supported versions |
| Unknown method | 404 with `-32601` |
| `GET`, `DELETE` | 405 |
| In every result | `resultType`; for `discover`, lists and `resources/read` also `ttlMs` and `cacheScope` |

The server always answers with a single JSON object. It offers no change notifications (`subscriptions/listen`). **Why:** The plan says “no push”, and open data streams cost connections and threads. How to refuse this method correctly (404, or an empty acknowledgement and close) we check at the start with the Inspector and target clients (decided, O2).

Older clients speak revisions with `initialize`. Since 27.12.2026 SQN also serves 2025-11-25 and 2025-06-18, because LM Studio needs them (O3: only when a target client needs it). What is different there:

- `initialize` names the common revision (for a foreign one: 2025-11-25). After that the header `MCP-Protocol-Version` is enough; `_meta`, `Mcp-Method` and `Mcp-Name` are dropped.
- There is no session in the server. The `Mcp-Session-Id` only carries the name of the client, so that SQN can show it. It grants no right: SQN checks key, address and limits with every request as always.
- `ping` answers empty, an unknown method comes with 200 and `-32601` (404 would mean there: session ended), `resultType`, `ttlMs` and `cacheScope` are dropped.

Claude Code speaks 2026-07-28 ([docs](https://code.claude.com/docs/en/mcp)). The Inspector is set to “legacy” out of the box ([Protocol eras](https://modelcontextprotocol.io/docs/2026-07-28/tools/inspector/protocol-eras)): the gate test must set it to `modern`.

Some clients start local servers only through stdio. Then a bridge between stdio and HTTP is needed. We do not build our own: we check the need at the start, and at most we name a foreign one in the guide (decided, O4).

### 2.2 Address and port

- Only `127.0.0.1` is bound, never `0.0.0.0`. **Why:** Otherwise the synth would be reachable on the Wi-Fi. There is no `::1` (IPv6) (decided, O5): less attack surface, and we write the address down ourselves.
- One server per DAW process (decided in the plan). It holds the list of instances.
- Port: a fixed preferred port 47800, if occupied the next free one (decided, O6). **Why fixed:** The client holds an address that should still be right tomorrow. The socket test in Phase 0 ran from 47800 in Live and Logic without a firewall dialog.
- The user interface always shows the port that is really used.
- A second process (a second DAW, standalone app, a host with plug-ins in separate processes) has its own server and port. VST3 and AU are separate binaries and each have a server in the same process (decided, O7). No server forwards to another.

### 2.3 Lifecycle

| Case | Behaviour | Why |
| --- | --- | --- |
| Plug-in scan | No port, no thread | Otherwise every scan opens a port |
| Switch off (default) | No port, no thread | What does not run cannot be attacked |
| Switch on | The server starts at the first timer run of an instance, not in the constructor | Starting the plug-in stays fast |
| Instance is created | Registers with a new random `instance_id`; it is not saved | A duplicated track would otherwise have the same ID |
| Instance is deleted | Deregisters first. Waiting jobs end with `SQN-M005` | No access to freed memory |
| Last instance gone / project closed | Close the port, end the threads and wait for them before the binary is unloaded | A thread running in unloaded code crashes the DAW |
| Port occupied | Next port, note in the settings; if none is found, the server stays off and says so | Never fail silently |
| Offline bounce | Reading yes, writing `SQN-M009` (decided, O8) | A change in the middle of the bounce ends up in the file |
| Standalone app | Same server, exactly one instance | One behaviour, one test path |

The list of instances also exists as a file in the user folder (plan): process, port, instances, never the token. Entries of dead processes are removed at start.

## 3. Security

The server runs in the process of the DAW with your rights. It is the only connection of the plug-in to the outside. Basis: [security notes](https://modelcontextprotocol.io/specification/2026-07-28/basic/security_best_practices) and the security review in the plan.

### 3.1 Authentication

MCP authorization (OAuth 2.1) is **optional**. HTTP servers *should* use it; client and server *may* also agree on their own method ([Authorization](https://modelcontextprotocol.io/specification/2026-07-28/basic/authorization), [Overview](https://modelcontextprotocol.io/specification/2026-07-28/basic#auth)). That answers the open question from the plan: a fixed token is allowed. We deliberately deviate from the “should” rule. **Why:** An OAuth server in the plug-in would be a lot of attack surface without benefit on a single computer.

- `Authorization: Bearer <token>` in every request, also for `server/discover`. Otherwise 401 without content.
- At least 128 bits from the random generator of the operating system, one per installation.
- A file in the user folder, readable only by you. Never in logs, addresses, patches, projects or in the repository.
- Comparison in constant time. **Why:** Otherwise the response time reveals how many characters are right.
- Button “Renew token”: the old one stops working at once, in all processes. Proposals that came with the old token expire: in the same process at once, in others at the latest at the click on “Accept” (decision by Maxx, 26.12.2026). **Why:** You usually renew the token because you no longer trust a program.
- If the token file was readable or writable for others, SQN creates a new token. SQN locks the folder `mcp` at every start. **Why:** Whoever could read or change the file may already know the old value.

### 3.2 Checks before any processing (in this order)

1. Size of headers and body.
2. `Host` is exactly `127.0.0.1:<port>`, otherwise 403, also for `localhost:<port>` (**decision by Maxx, 24.12.2026**). **Why:** `localhost` can also mean `[::1]`. SQN does not listen there, but another program can listen exactly there and would receive the token without SQN noticing anything. So enter `127.0.0.1` in your AI program.
3. `Origin` present: 403. If it is missing, processing goes on. The specification requires 403 for an invalid `Origin`. **Why so strict:** Our clients are not web pages; we know no valid one. This is how DNS rebinding fails.
4. Token.
5. Only now is JSON read, with the strict reader of the core (`sqn/json.h`).

No CORS headers, `OPTIONS` is refused.

### 3.3 Limits (starting values, to be measured, decided O9)

| Limit | Value |
| --- | --- |
| Headers / body of a request | 16 KiB / 2 MiB (a patch may be 1 MiB, as JSON text it grows) |
| Body of a response with sound | at most 1.5 MiB (calculation in 5.2) |
| Concurrent connections | 4 |
| Requests / of which changes | 20 per s / 5 per s |
| Reading a request / waiting for the message thread | 5 s / 2 s |
| Render | 1 at a time, at most 4 s of sound and 16 notes, at most 10 s of computing time (with the macro test, for all together) |
| Commands in a group | 1024, depth 4 (`kMaxBatchCommands`, `kMaxBatchDepth`) |
| Saving a preset | at most 1 per s, file at most 1 MiB, folder at most 2000 files |

### 3.4 What a client can never do

- Read or name files or paths. **Why:** no path traversal possible if there is no path.
- Overwrite, rename or delete an existing file. `save_preset` only creates new ones.
- Start programs, go onto the network.
- Change the token, the MCP switch, the confirmation mode or the switch “Send sound to the AI”.
- Change the limiter (decided, O10). **Careful:** `limiter` and `limiter_ceiling_db` are normal patch settings; `SetSetting` and `SetPatch` would accept both. The server needs a lock of its own:
  - `set_setting` and `set_effect` both refuse with `SQN-M011`.
  - `load_patch` and `load_preset` load the patch but keep **your** limiter settings. The result contains the warning `SQN-M014`.
- Change your volume (**decision by Maxx, 24.12.2026**). **Why:** Together with the patch level an AI could raise the sound by about 45 dB. That can damage ears and speakers.
  - The **master knob** (`master_gain_db`) is locked like the limiter, on every path: `set_setting` refuses (`SQN-M011`), `load_patch`, `load_preset`, the dice and `undo` keep your value.
  - The **patch level** (`patch_gain_db`) may go down as far as you like. Upwards the AI may go at most **6 dB** above the value that you last **set**, loaded or kept with “Keep sound” **yourself**. Accepting a proposal does not raise this reference value, and neither do undo, redo or A/B between steps of the AI. Several steps count together, not one by one. Your value belongs to the state of the sound: if you undo or redo a change of your own, it goes along. **Decision by Maxx, 24.12.2026:** the 6 dB are confirmed.
  - `set_setting` and `undo` refuse above it. `load_patch` lowers the level from the file to this limit and says so as a warning.
  - `load_preset` and the dice keep their level: presets and throws are levelled to about -18 LUFS, and a quiet sound needs a lot of level for that. **Why:** The factory presets and sounds lie between -8.8 and +21.8 dB, the start patch at -6.3 dB. 13 of 27 would be above the limit and otherwise too quiet. A proposal that raises the level says so.
  - Louder is also possible through formula, knob, macro or effect. SQN does not forbid that, but it **measures**, not on the audio thread and not audibly:
    - The comparison is with the **last sound you made yourself**, not with the previous step of the AI, and with the master you set. **Why:** Otherwise many small steps would never stand out. Your own sound only changes if you change something yourself, load something or press “Keep sound”. Undo, redo, A/B and the history of the dice do not count as long as changes of the AI are in the sound.
    - It is measured at the sample rate the host is running at (without a host 48 kHz). **Why:** A formula with `sr` can be much louder at 44.1 kHz than at 48 kHz. If the rate changes, waiting proposals expire.
    - A low, a middle and a high note are played, a hard-struck chord, a long note (6 s), and once all knobs and macros fully down and fully up. The loudest 0.4 s count. If time runs short (8 s), the long note and the knobs are dropped.
    - From 3 dB more, the proposal says so and the answer has it as `louder_db`. While measuring is going on, you cannot accept. If the measurement fails, the proposal says so. The hint texts tell the AI that `louder_db` counts against your last own sound, that is all steps since then together. A rejected proposal also tells it not to send the same change again unasked.
    - **“Keep sound” resets the comparison** (decision by Maxx, 24.12.2026): the kept sound is your own from then on. `louder_db`, the warnings and the 6 dB for the patch level count against it. A displayed warning disappears. Proposals still waiting expire (except “save preset”), because they were measured against the old sound; the AI can propose them again. If you then go back with undo to a step of the AI that you never kept, the kept sound stays the reference, and the guard is on again. A saved and reloaded project is your own sound again.
    - **Without confirmation**, a clear rise is shown in the panel, in the status line and in the log until you press “Got it” or change something yourself (undo between steps of the AI does not count).
    - **Limit:** A sound that only gets loud at a place that is not played (another note, the mod wheel, a later song position) does not stand out. That is what the guard is for (next point).
- **Guard, as long as you have not kept changes of the AI** (decision by Maxx, 24.12.2026):
  - **What it does:** The limiter is on, even if you switched it off, and its ceiling is the smaller of your ceiling and **master + 5 dB**. It follows the master while you or the host move it, and for that it also reaches below the −24 dB of your own setting. It glides: down within a few milliseconds, up more slowly, so that nothing clicks. Your saved limiter values are never overwritten. Patches without changes of the AI sound bit for bit as without a guard.
  - **Why 5 dB:** With the master at the factory setting (−6 dB) it costs nothing, because your ceiling of −1 dB is below that anyway. With a quiet master (−30 dB) the worst measured rise is capped from 49.5 to 25.8 LU. Of 46 sounds (factory, built-in, drafts), none changes on one note and 6 change by more than 1 LU on a hard chord, at most by 2.5 LU.
  - **Limit:** It limits peaks, not loudness. A very quiet sound can still get about 25 LU louder. That is why the warning stays necessary.
  - **When it is on:** after every change of the AI to the sound, also after an accepted proposal, `load_preset` or `roll_dice` of the AI. Pure changes of names or of the position in the canvas do not count. Undo, redo, A/B and the history of the dice bring it back as it belonged to the state.
  - **What “Keep sound” releases:** exactly the sound you hear at that moment, and what you make of it afterwards. No other state of the AI: an earlier, parallel or later sound is under the guard again. If exactly the kept sound comes back by your own hand (undo, redo, A/B, “Back to original”), it is free. Names, positions on the canvas, dice locks, master and limiter do not count as part of the sound. If a load of the host is waiting at the click, only that is carried out and nothing is kept. **Why:** You have only heard what you kept.
  - **When it ends:** by your button **“Keep sound”** (status line and page “Proposals”, also when AI access is switched off), or when **nothing of the changes of the AI is in the sound any more**: you load a preset, a template, a file or a project, set to “Initialise”, take the changes back, or roll anew without parts of the AI staying. Turning knobs and saving do not end it. **No tool of the AI** can end it.
  - **What does not end it:** “Mutate”. A new throw in which a **locked** part of the AI stays (slot, knob, morph, XY pad), or in which something stays that every throw takes over and that the AI changed (effects, voice settings, macros, positions). Also everything that only moves parts: inserting blocks, changing a morph, copying A to B. **Why:** The guard applies as long as unkept changes of the AI are in the sound.
  - **What you hear when the guard ends** (except with “Keep sound”): what is sounding was under the guard and must never be heard without it. SQN takes over the new patch, fades out all voices and clears the effects, and only when nothing old sounds any more does the ceiling go up again (after about 0.1 s). A **held key** drops out briefly and strikes again with the new sound. New notes sound at once, until the end of the fade-out still under the guard; if effects are on, the first 30 ms are lost in the fade-out. This applies on every path: undo, redo, new throw, preset, program change of the host, loading a project, A/B.
  - **What you hear with “Keep sound”:** only what the kept sound itself plays may get louder. **Why:** Otherwise the AI could first work loud and then quiet, and a click on a harmless-looking dB number would pull up the old loud echoes or tones.
    - A **held note** that was struck **after the last change** to the sound goes on without a gap and without a new strike.
    - All other voices are faded out, held ones too. A key that is still pressed strikes again at once with the kept sound. “Change” is everything that can change the sound: patch, knobs, macros, morph, XY pad, effects, settings. Your own changes and the host's automation count too. **Why:** A voice can remember what was before (for example with `integ`), even when the knob has long been back.
    - **Echoes and reverb:** SQN fades out the effect share in 30 ms and clears the effects. The dry signal stays untouched, after that echoes and reverb build up again. At 100 % effect share there is no dry signal: then the held note is briefly gone too.
    - Only when the old is silent does the ceiling go up.
  - **How SQN knows this:** With every change of the AI it remembers which parts it wrote. That includes the bindings it sets (macro to knob, to effect or to the filter resonance, number to knob). What the dice writes anew itself does not belong to it. **After reopening a project** this list is gone. Then everything that differs from the init patch counts as written by the AI: rather one button press too many.
  - **Before the first click:** SQN plays the sound with and without the guard. If it gets 3 dB or more louder when kept, the number is on the button. While measuring is going on, the button is locked, and for half a second after that still has no effect.
  - **Saving the project:** Whether the guard is on is in the state of the plug-in and of the app, **not** in the `.sqnpatch` file. A state without this information loads without a guard.
  - **Gap of the measurement:** Only certain notes, velocities and times are measured. A sound that only gets loud at a velocity that is not played, or later than the measured time after the strike, does not stand out. The guard itself still works then.
  - **When switching on,** the ceiling for what is already sounding goes down within a few milliseconds. A note that starts then is limited from the first sample.
  - **Gap:** A preset that the AI saved and that you load later plays without the guard. The file does not say that it comes from the AI, and the format is not changed for that. The same applies to a preset that **you** save while the guard is on.
- Get the sound of the live output.
- Blow the compute budget or push audio values past the NaN guard (same checker, same cost rule).

### 3.5 Prompt injection

Texts from files end up at the AI client and can contain instructions: patch name, `meta` (author, description, licence, tags), slot, knob and macro names and **formula texts**. A faulty formula is saved as it is. It can contain any text. Error messages also quote from it. The same applies to names from your preset folder, to block files and to the track name from the host.

- These texts stand only in named fields under `structuredContent`, under `untrusted`. Never in tool descriptions, `instructions` or hint texts.
- Limit lengths, remove or mask control characters and invisible Unicode characters.
- That also applies in the other direction: text that the AI writes (names, description) is limited and cleaned before it lands in a patch or file (5.3).
- MCP has no binding marking for “untrusted”. A field name does not protect. The real protection is: few tools, all changes checked, visible, reversible, confirmation.
- `clientInfo` is a self-description. Showing it yes, attaching rights to it no.

### 3.6 Robustness

No exception leaves a server thread. Writing to a closed connection must not end the process (Mac: switch off `SIGPIPE`). Parser and HTTP layer are fuzzed, with AddressSanitizer and UndefinedBehaviorSanitizer.

## 4. Threading

| Thread | Task | Rule |
| --- | --- | --- |
| Audio | as before | The server never calls `Synth`. Changes come only through `Session` and `PatchExchange` |
| Server | connections, HTTP, checks, JSON, response | Never touches `Session` |
| Message | runs jobs, the only access to `Session` | Never waits for a server thread |
| Worker | render, dry run, dice | Works only on copies |
| Preset library | reads and writes preset files (`SPEC-preset-management`, section 9) | Never touches `Session` |

**Job:** The server thread puts a job into a queue and waits at most 2 s. The message thread picks it up. Both sides “claim” the job atomically: if the time runs out, it is dropped and **never carried out later** (`SQN-M007`). If execution has already started, the server waits for the result. **Why:** Otherwise it reports an error and the change happens anyway. A modal dialog or a busy host thus leads to a clear message instead of a hang.

At teardown the message thread never waits for a server thread that is waiting for it (deadlock). First all jobs are cancelled.

**Model:** `src/plugin/DevMailbox.cpp` shows “only the message thread, from the timer, claimed atomically”. It is no model for security (no token, no checks, developer build only).

**Way into the session:**

- Changes go through `SqnProcessor::execute()`, so that the host sees gestures. Several commands of one request become a `Batch`: all or nothing, one undo step. *(As of 29.12.2026: the server does not call `SqnProcessor::execute()`. `McpLink::execute` closes an open mouse wheel gesture and runs the command directly on the `Session`, so that a waiting load of the host does not overtake the request that has already been checked.)*
- If someone is dragging a knob (`Session::inGesture()`), writing is refused with `SQN-M009`. **Why:** Otherwise the change of the AI merges with your undo step.
- A patch is loaded with `parsePatch` and `makeSetPatch`, as in `SqnEditor::loadFile`. **Not** with `Session::loadFromBytes`: that clears the history.

**Revision number:** Every change names `revision`. If it does not match: `SQN-M006` with the current number. But `Session::revision()` also counts host automation (`executeFromHost`). With running automation every change would be a conflict. The server therefore gets its own number in the core that does not count host values (decided, O11). `SPEC-dice` needs the same counter. Together with `instance_id` and revision every request is complete in itself.

## 5. Tools

Tools that concern an instance require `instance_id`; whoever changes or saves something also needs `revision`. Without `instance_id` work `list_instances`, `get_reference`, `list_presets`, `get_preset`, `list_blocks` and `get_block`, in addition `render_preview` with `draft`, `draft_id` or `preset_id` (5.2) and `save_preset` with `draft` or `draft_id` (5.3). Changes answer with `{revision, changed, problems[], warnings[]}`; `problems` comes from `Session::status()`. Knobs are named as in formulas (`k1`, `m1`), internally the command counts from 0. Slots are addressed by `SlotId`, never by position. The list is sorted and always the same (requirement of the [tools page](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)). Reading tools carry the hint `readOnlyHint`; it is only a hint and no protection.

| Name | Input | Result | Existing command / function | Errors |
| --- | --- | --- | --- | --- |
| `list_instances` | – | ID, display name, revision | new (instance list) | – |
| `get_patch` | `if_revision?` | patch JSON, revision or “unchanged” | `serializePatch(Session::document())` | M005 |
| `get_status` | – | errors per slot, cost, voices | `Session::status()` | M005 |
| `validate_formula` | `slot`, `text` | errors with position, warnings; changes nothing | dry run: `Session` without exchange on a copy, `makeFormulaEdit`; `boundConstantWarnings` | P, C001, C013 |
| `set_formula` | `slot`, `text` | change; a faulty formula is refused (O12) | dry run, then `makeFormulaEdit` (`SetFormula` + `RebindConstants`) | P, C001, C007, C013, C024 |
| `edit_slots` | list: add, remove, move, role, name, option | change | `AddSlot`, `RemoveSlot`, `MoveSlot`, `SetRole`, `SetSlotName`, `SetSlotOption` | C001–C009, C021, C027, P027–P031 |
| `set_knob` | list: `knob`, `value?`, `default?`, `range?`, `name?` | change | `SetParam`, `SetParamDefault`, `SetParamRange`, `RenameParam` | C008–C012, C022 |
| `set_macro` | `macro`, `value?`, `name?`, `bind?`/`unbind?` (target: knobs or filter resonance) | change | `SetParam`, `RenameParam`, `BindMacro`, `UnbindMacro`, `BindResonanceMacro`, `UnbindResonanceMacro` | C008–C012 |
| `set_constant_binding` | `slot`, `ordinal`, `knob` or `id` | change | `BindConstant`, `UnbindConstant` | C014–C017 |
| `number_to_knob` | `slot`, `ordinal` | change, plus knob, value, range | `planNumberKnob` (“number to knob”, one undo step) | C001, C015, C017, M019, M020 |
| `set_setting` | `name`, `value` (names from `settingInfo`) | change | `SetSetting`, `SetPatchName` | C010, C011, M011 |
| `set_effect` | effect control, `value?`, macro binding | change | `SetSetting`, `BindEffectMacro`, `UnbindEffectMacro` | C011, M011 |
| `set_morph` | node or XY pad, position | change | `SetMorph`, `SetXy`, `SetParam` | C025, C026, P036–P039 |
| `list_blocks` | `role?`, `category?` | blocks: `id`, version, names, tooltip, roles, origin; plus load errors | `BlockLibrary`: `list`, `diagnostics` | B |
| `get_block` | `id` | the whole checked definition | `BlockLibrary`: `get` | M016 |
| `insert_block` | `slot`, `id`, `update_versions?` | change (one undo step) | `BlockLibrary`: `makeInsertCommand` | M016, M017, C, P |
| `roll_dice` | `mode` (`new` or `mutate`), `type` (`kick`, `bass`, `arp`, `pad`, `stab`, `fx`), `strength` 0–100, `seed?` | change, plus seed code and number of attempts | `Dice`: `roll`, then `SetPatch` | D001–D005, M009 |
| `undo` | – | change | `Session` undo, own steps only (O16) | M015 |
| `list_presets` | `category?`, `text?`, `limit?`, `offset?` | presets (factory and yours) as well as templates and whole sounds, each with `id`, name, category, tags; what is shipped, in a narrowed list also with description | `PresetLibrary`, `builtinTemplates()` | R001, R008 |
| `get_preset` | `id` from the list | the whole patch of this entry without loading it (13.11) | `PresetLibrary`, `serializePatch` | M010 |
| `load_preset` | `id` from the list | change (can be undone) | `makeSetPatch` | M010, M014 |
| `load_patch` | patch JSON | change (can be undone) | `parsePatch`, `makeSetPatch` | F001–F016, C, P, M014 |
| `save_preset` | `name`, `category?`, `tags?`, `description?`, `draft?`, `draft_id?`, `changes?` | saved name and `clicks`, for a draft also level and `draft_id` | `PresetLibrary`, `serializePatch`, `diceProbe` | R001–R004, R008, M004, M009, M011, M021, M022 |
| `get_proposal` | `proposal_id` | waiting, accepted, rejected or expired | new (section 7) | M005, M008 |
| `render_preview` | `note?`, `velocity?`, `hold_seconds?`, `notes?`, `bpm?`, `macro_test?`, `include_picture?`, `include_audio?` (default `false`), `draft?`, `draft_id?`, `changes?`, `category?`, `preset_id?` | measured values always, picture and sound only on request (5.2) | new, from `core/tools/render_lib.h` (`measure`) | M005, M009, M010, M011, M012, M018, M022 |
| `get_reference` | `name?` | reference entry or list | `functions.json` | M013 |

**Measured values (decided, O14):** peak, true peak, LUFS, RMS, DC, number of NaN/Inf values. These already exist in `render_lib.h` and come in version 1. Brightness and attack (plan) come later. (Since 26.12.2026 they exist, with further values, see 5.2.) Rendering uses its own `Synth` on a copy, outside the audio and message thread.

**Blocks.** The server uses exactly the four calls from `SPEC-blocks`, section 11, and names blocks only by `id`. Everything else follows section 6 there: free knobs, names in the language of your user interface, everything as one step. If the patch holds another version of the same block, the user interface asks “Switch every call in the patch to the new version?”. Without `update_versions: true` the server therefore refuses (`SQN-M017`).

**Dice.** The server calls the same function as the buttons (`SPEC-dice`, section 15). It runs on the worker thread and may take longer than the 2 s from section 4; only the finished result goes to the message thread as a job. Locks, safety net, history and the rules for discarding apply unchanged: if you have changed something in the meantime, the throw expires (`SQN-M006`). A click by you has priority (`SQN-M009`). The server does not set or release locks.

**Loading presets.** `id` is the key from the list (`factory:<id>`, `user:<file name>`, plus the templates and whole sounds). The server compares it with the file names of the list and never builds a path from it. For that it reads only the file that corresponds to the `id`, for what is shipped none at all (**why:** a full folder with large files takes seconds to read). Names, tags, descriptions and keys of your own presets are under `untrusted`. With `load_preset` and `load_patch` the master knob stays (V16 in `SPEC-preset-management`; for `load_patch` decided by Maxx on 23.12.2026, unlike “Load patch file” by hand). **Why:** Otherwise it could suddenly get louder through the AI. Both leave the limiter as it is (3.4). `load_patch` also refuses a patch with a faulty formula (O12, the AI should not leave a broken state behind).

**The whole patch changes.** With `load_patch`, `load_preset`, `roll_dice` and the `undo` of them, the rule for held notes applies (`SPEC-preset-management`, 9.1): held keys restart with the new sound.

**Undo (decided, O16).** `undo` takes back exactly the top step in the history, and only if it is “From MCP”. Otherwise `SQN-M015`. **Why:** The AI never takes back your work. There is no redo tool. Saved presets stay; undo never concerns files.

The server does not offer node positions (`SetNodePos`); they do not change the sound. `list_blocks`, `get_block`, `insert_block`, `roll_dice`, `list_presets` with your own presets and `save_preset` need parts from Phase 3 (block library, dice, preset library). *(As of 29.12.2026: all built.)*

`set_formula` also names `slot` and `role` in the answer. **Why:** A small model wrote an envelope into the pitch slot and reported success.

**Warnings instead of silent ineffectiveness:** A bound knob ignores its value; an automated knob is overwritten by the host. The result says so.

### 5.1 Errors

Two kinds ([Tools, Error Handling](https://modelcontextprotocol.io/specification/2026-07-28/server/tools#error-handling)):

- **Protocol errors** (JSON-RPC): broken request, unknown tool.
- **Tool errors** (`isError: true`): everything the model can fix. With `{id, message, hint, position?}`, text in English.

`P`, `C`, `F`, `B`, `D`, `R` are the IDs of the other catalogs (`SQN-…`). New is `M` (reserved in the formula language), its own file `core/errors/errors_mcp.json`, numbers from 7000 (used or planned today: 3000 themes, 4000 blocks, 5000 dice, 6000 presets; check when building). Every ID needs a text (DE/EN) and a help page:

| ID | Meaning | HTTP |
| --- | --- | --- |
| M001 | Token missing or wrong | 401 |
| M002 | `Origin` or `Host` refused | 403 |
| M003 | Request too large | 413 |
| M004 | Too many requests | 429 |
| M005 | Instance unknown or closed | 200 |
| M006 | Revision out of date | 200 |
| M007 | Plug-in does not answer (message thread busy) | 200 |
| M008 | Rejected by you or proposal expired | 200 |
| M009 | Not possible right now (gesture, offline bounce, render or throw running) | 200 |
| M010 | Preset unknown | 200 |
| M011 | MCP may not change this setting | 200 |
| M012 | Render limit exceeded | 200 |
| M013 | Reference entry unknown | 200 |
| M014 | Warning: limiter settings of the patch not taken over, yours apply | 200 |
| M015 | Nothing to undo: the top step is not from MCP | 200 |
| M016 | Block unknown | 200 |
| M017 | The patch holds another version of this block | 200 |
| M018 | Warning: sound not sent along, “Send sound to the AI” is off | 200 |
| M019 | No free knob for a number | 200 |
| M020 | This number cannot become a knob (the reason is in the hint) | 200 |
| M021 | Draft not saved: the check refused it (5.3) | 200 |
| M022 | This draft (`draft_id`) no longer exists (5.2) | 200 |
| M023 | Tool switched off: “Basic tools only” is on (13.18) | 200 |

M001–M004 appear in the activity log; the answer itself stays short.

*(As of 29.12.2026: the column “HTTP” names the case in which the request already fails at the server. M001, M003 and M004 also come as tool errors with status 200: after renewing the token (13.16), for an answer that is too large (13.17) and at the limits of `save_preset`.)*

**Limits for a client that works alone (26.12.2026):** The errors of the limits say whether and when it can try again: `retry` (yes/no) and `retry_after_seconds` in the error, for HTTP 429 the header `Retry-After`. **Why:** Without a person at the computer the client itself must know whether waiting helps.

### 5.2 `render_preview`: measured values and sound (decided, O13)

**Decided:** Besides the measured values, the AI may also get the sound of the sample playback. Reason (Maxx): newer models can hear.

**Draft (26.12.2026).** With `draft` (a whole patch as for `load_patch`, as an object or text) `render_preview` plays it instead of the patch of the instance. It is checked and compiled as for `load_patch`, including the cost rule; master and limiter get the default values. Answer and measured values are the same, plus `draft: true`. Nothing changes on the instance: no revision, no undo step, no proposal, nothing is written. If the instance is closed while rendering, it aborts (`SQN-M005`).

**Preset (26.12.2026).** With `preset_id` (an `id` from `list_presets`, as for `get_preset`: your own or a factory preset, template, whole sound) `render_preview` plays this preset without loading it. It is checked as for a draft (compiled, cost rule), master and limiter get the default values, the answer carries `preset: true`. The `id` is only compared with the list that was read, never used as a path; unknown: `SQN-M010`. Nothing is written. **Why:** To re-check a saved sound, the AI first had to send the whole draft again.

**Exactly one source per call:** the patch of the instance, `draft`, `draft_id` or `preset_id`. Two together are an error (`-32602`). Only the patch of the instance needs `instance_id`; otherwise it may be missing. If one is named anyway, it must exist (`SQN-M005`), and closing it aborts the render. “Send sound to the AI” applies to all instances alike and thus also without `instance_id`.

**Send a draft only once (26.12.2026).** A draft that passes the check gets a `draft_id`. `render_preview` and `save_preset` take it instead of `draft`, optionally with `changes`: up to 32 changes, each one of `{slot, formula}`, `{knob or macro, value, min, max}` (`value` is also the new default value) or `{setting, value}`. The changes run through the same commands as the changing tools, with the same errors; master and limiter stay locked (`SQN-M011`). After that everything is checked again like a new draft and remembered under a new `draft_id`. **Why:** The AI sent the whole patch again for every changed number; that costs text and brings copying errors.

- Only what the client itself sent as a draft is remembered, never your patch or a preset. Nothing new to read is added.
- Only in memory, per program, at most 16 drafts of at most 128 KiB each (larger ones get no `draft_id`). The one unused the longest drops out.
- The ids are random (8 bytes). After renewing the token none is valid any more. Unknown: `SQN-M022`.

**Clicks (26.12.2026).** Every answer has `clicks`: jumps in the level that one hears as a click. For this a copy is played in which every oscillator outputs a fixed number instead of its wave, shapers pass it through, filters and effects are off (note 44, held 2.6 s, 3 s long). What is left is the course of the level from amp and gate. SQN calculates back the DC filter at the output. A jump is a place where the slope suddenly changes by more than 0.7 % of the peak per sample. **Why this way:** A jump cannot hide in the zero crossing of a wave, and a wave cannot fake one. The first 0.1 s do not count (a hard strike is allowed).

| Field | Meaning |
| --- | --- |
| `count` | Number of jumps (places closer than 20 ms count as one) |
| `seconds` | the first 8 points in time since the key press (beat 0 also starts at 0) |
| `strength` | how far the level moves at the strongest place within 2 ms, 1 = completely |

`clicks` is `null` for the mark `arp` (an arpeggio strikes again on purpose) or if the time was not enough. No factory preset is reported (test). **Limit:** The template “arpeggio” and the whole sounds “golden-melody” and “euclid-perc” are reported, because they really do restart in every step.

**Clicking step clock (27.12.2026).** Some patches use a pitch slot as a clock (e.g. `frac(beat*4)/4`) and compute an envelope from it in an Osc or Shaper formula. A pitch slot is only computed every 32 samples and connected by a straight line in between: at the jump the clock runs backwards through the whole envelope in 0.67 ms, you hear a crack. `clicks` does not see this (and is `null` for arpeggios). If SQN finds something like this, `render_preview` and `save_preset` also have `clock_clicks`: `{"slots":[n],"hint":"…"}`; the sentence names the remedy (role `osc` for the clock slot: computed every sample, only read by others). It is saved anyway; otherwise the field is missing.

This is how it is checked: candidates are pitch slots that jump, are read by Osc or Shaper, have no memory (`integ`, `smooth`, `phasor` …) and are no `pitch_source`. Then a copy is played twice, as it is and with the candidates per sample (note 48, 174 BPM, at most 3 s; if something is found it ends there). All oscillators stand fixed at three places of their wave. It is reported if the normal copy near a jump lies more than 0.2 % of the peak outside what the one computed per sample does within ±1 ms. **Why this way:** A hard step per sample is wanted; wrong is only what is added in values between two ticks. Standing oscillators make both runs comparable. **Measured** on AI presets: 40 of 43 known clicks found, 2 reports among 64 corrected copies, among the factory presets only `clay-circle` (real). **Limits:** steps that only come after 3 s at 174 BPM, and clicks in which the wrong values stay within the range of the right ones, are not found. The check changes nothing in the engine or in the sound.

**Saying in advance what saving would refuse (26.12.2026).** With `draft` and `draft_id` the check of `save_preset` (5.3) already runs in the preview and stands under `save_check`: `{would_save: true, lufs, patch_gain_db}` or `{would_save: false, refusal: {…}}` with the same words as the refusal. With `category` the phrase of this category is used. The check has at most 6 s of the 10 s; if that is not enough, it says `save_check: null`. **Why:** “Never ends” otherwise only showed when saving.

**Pitch per note (26.12.2026).** Every entry of `notes` in the answer has `pitch_hz` and `pitch_cents_from_note`, measured where it is held and no other note is held (at least 0.15 s), otherwise `null`.

**What is rendered.** The patch of the instance, the draft or the preset, offline, on a copy, never the live output. One note or the list `notes`, then the tail, together always 4 s; 48 kHz; 120 BPM (or `bpm`) from beat 0; knobs and macros as in the patch, effects and limiter as set, master fixed at the default (−6 dB), so that your listening volume does not change the result. **Why:** The same patch and the same details give the same sound (also with noise, `SPEC-formula-language-v2.0`, 2.2), so two samples are comparable. Without `draft` and `preset_id` the state in the plug-in is rendered, never a proposal that is still waiting.

**Parameters,** all optional (default values are starting values):

| Name | Range | Default |
| --- | --- | --- |
| `note` | MIDI 0 to 127 | 48 (C3) |
| `velocity` | 1 to 127 | 100 |
| `hold_seconds` | 0.05 to 4 | 3 |
| `include_audio` | yes or no | no |
| `preset_id` | `id` from `list_presets`, instead of `draft` | – |
| `notes` | 1 to 16 entries `{note, start_seconds?, hold_seconds?, velocity?}`, instead of `note` | – |
| `bpm` | 20 to 300 | 120 |
| `macro_test` | yes or no | no |
| `include_picture` | yes or no | no |

**Why the note can be chosen:** A kick should be checked an octave lower than a lead, and a short hit sounds different from a held pad. Nothing sounds in your DAW. The result names the values used. The measured values come **always** and are complete in themselves.

**Several notes (26.12.2026).** `notes` is a chord (same start) or a short sequence. `velocity` and `hold_seconds` of the request are the default for every entry; without its own duration an entry ends at the latest at 4 s. Start plus duration over 4 s: `SQN-M012`. `note` and `notes` together are an error. The answer then names `notes` instead of `note`, `velocity` and `hold_seconds`. A call without the new details gives the same values as before.

**What the sound is like (26.12.2026).** In addition to the levels under `measurements`, `sound` holds what an AI that cannot hear has to know. It is computed only with the basic arithmetic operations, the square root and our own math library. **Why:** The same sound gives the same values on every computer. What makes no sense (silence, several pitches) is `null`.

| Field | Meaning |
| --- | --- |
| `silent` | peak below −100 dBFS; then everything else is `null` |
| `brightness_hz` | centre of the spectrum (weighted by amplitude) |
| `energy_share` | shares of the energy in five bands: below 80, 80–300, 300–2000, 2000–8000, above 8000 Hz; together 1 |
| `noise_share` | 0 = only tones, 1 = only noise. What is counted is how evenly the energy per octave is distributed; a fast gliding pitch (kick) partly counts too |
| `attack_ms` | from the start of the first note (or the first chord) to 70 % (−3 dB) of the loudest place, before it is released or the next one starts |
| `decay_ms` | until the level has fallen 20 dB below the loudest place, while still held; `null`: it does not fall that far |
| `level_at_release_db` | level at release against the loudest place (0 = holds, below −40 = already died away) |
| `release_ms` | from the last release to 40 dB below the peak |
| `still_sounding_at_end` | still sounding after 4 s; then `release_ms` is `null` |
| `pitch_hz`, `pitch_cents_from_note` | fundamental found and distance to the note played (−1200 = an octave below); `null` without a clear pitch or with different notes |
| `stereo_width` | share of the side: 0 = mono, 0.5 = independent channels or only one, 1 = out of phase |
| `mono_loss_db` | loss of level when left and right are added (0 = none, −3 = independent) |
| `left_minus_right_db` | imbalance between the channels |

`decay_ms` and `level_at_release_db` only exist if all notes start at the same time. The orientation (“from here on dark”) is in the guide for the AI (`preset_guide`) and was measured on the factory presets.

**Why only the first note (26.12.2026):** An AI client measured 844 ms for a sequence of notes, because a louder later note pulled the value back. The values of all 34 factory presets are unchanged.

**Macro test (26.12.2026).** With `macro_test: true` every macro that drives something (a formula reads it, or it is bound to a knob, effect or resonance) is rendered with the same notes at 0 and at 1; everything else stays. Per macro: `level_change_db` (LUFS), `brightness_change_octaves`, `spectrum_change_db` (mean difference of the half-octave bands over time, without the level difference), `width_change`, `attack_change_ms` and `release_change_ms` (change of attack and tail; `null` if one of them cannot be measured) and a `verdict` (`no_audible_effect`, `changes_the_sound`, `much_louder_at_1` and `much_quieter_at_1` from 6 dB, `silent_at_0`, `silent_at_1`, `silent`). The 10 s of computing time apply to everything together; what no longer fits is under `not_tested`. **Why:** Rather an honest part than an error. Which macros this hits depends on the computer, the values themselves do not.

**Picture (26.12.2026).** With `include_picture: true` a PNG (760 × 490) comes as a further entry in `content` (`type` `image`, `mimeType` `image/png`, [Schema](https://modelcontextprotocol.io/specification/2026-07-28/schema), `ImageContent`): at the top the level over time (peak light, average dark, dBFS), in the middle the notes played, at the bottom a spectrogram with a logarithmic frequency axis (30 Hz to 20 kHz, colour scale 0 to −80 dB). The last release is marked as “release”. SQN has its own PNG writer and small font, there is no new dependency. Depending on the sound a picture is about 10 to 130 KiB (measured on the factory presets); with sound together the answer stays under 1.5 MiB.
**The picture is always allowed, like the measured values, even if “Send sound to the AI” is off** (decided, 26.12.2026). **Why:** It only shows a sample playback of the patch, never your playing, and says the same as the measured values, only as a picture. The switch still applies to the WAV.

**How the sound comes back** ([tools page, Tool Result and Audio Content](https://modelcontextprotocol.io/specification/2026-07-28/server/tools#audio-content), type `AudioContent` in the [Schema](https://modelcontextprotocol.io/specification/2026-07-28/schema)):

```json
{
  "resultType": "complete",
  "content": [
    {"type": "text", "text": "{\"measurements\": {…}, \"audio\": {…}}"},
    {"type": "audio", "data": "<base64>", "mimeType": "audio/wav", "annotations": {"audience": ["assistant"]}}
  ],
  "structuredContent": {"measurements": {…}, "note": 48, "velocity": 100, "hold_seconds": 3.0, "audio": {"requested": true, "included": true, "channels": 2, "seconds": 4.0}}
}
```

- The sound is an entry in `content`: `type` `audio`, `data` base64, `mimeType` `audio/wav`. `annotations` are optional.
- The measured values are in `structuredContent`. The page says a tool **should** also deliver the same JSON as text; we do. With `outputSchema` the result **must** match it.
- The sound is **not** also in `structuredContent`. Otherwise it would be twice as large.

**Format: WAV, PCM 16 bit, 48 kHz.**

| Choice | Reason |
| --- | --- |
| WAV | lossless, needs no foreign encoding library. `audio/wav` is the example of the specification |
| 16 bit | enough for judging; a third smaller than 24 bit. Values above full scale are clipped (only possible if your limiter is off), the measured values show the real peak |
| 48 kHz | the rate of the sample playback, no resampling |
| Stereo if needed | width from unison and effects is part of the sound. If both channels are the same sample for sample, mono is sent: half the size, nothing is lost |

**Size at 4 s:**

| Case | WAV file | as base64 (times 4/3) |
| --- | --- | --- |
| Stereo | 48,000 × 4 s × 2 channels × 2 bytes + 44 = 768,044 bytes | 1,024,060 characters, just under 1 MiB |
| Mono | 384,044 bytes | 512,060 characters, about 500 KiB |

That fits the 4 s limit from 3.3 and the response limit of 1.5 MiB. The 2 MiB for the body apply to requests and are not affected.

**Clients and models without hearing.** Revision 2026-07-28 has no detail with which a client says that it understands sound (`ClientCapabilities` in the [Schema](https://modelcontextprotocol.io/specification/2026-07-28/schema) knows none), and the schema says: providers may support different audio types. So the server cannot know. Therefore the sound is off until the request asks for it, and everything important is in the result even without it. The tool description says: large, only request it if you can hear.

**No file.** The WAV is created only in memory and discarded after the answer. The server writes nothing to disk, names no path and keeps nothing. What the client does with the answer is up to it.

**Privacy and switch.** With sound, the sound of your patch goes to the provider of your AI program.

**(decided, Maxx, 23.12.2026)** A separate switch **“Send sound to the AI”**, next to “AI access”, default **off**, same scope (per installation), with the note: “The AI gets a 4 second sample of your sound. Your AI program sends it to its provider.” If a request asks for sound while the switch is off, there is **no error**, but the measured values plus `audio.included: false`, `reason` and the warning `SQN-M018`. **Why:** O13 allows sound in principle; whether it goes to the provider is a separate privacy choice.

### 5.3 `save_preset` (decided, O15)

The AI may save the current patch or a draft of its own as a **new** preset in your library. It never overwrites, renames or deletes anything and never names a path. The rules from `SPEC-preset-management-v0.1.md`, sections 3, 4, 7 and 9, apply.

| Point | Rule |
| --- | --- |
| Target | always your folder `Presets/`, the file name is the name plus `.sqnpatch` |
| Name | 1 to 64 characters; no `/ \ :`, no control characters or invisible characters, not starting with `_` or `.`. Otherwise `SQN-R003`; the name is never silently changed |
| Name taken | Across factory and own, without regard to upper/lower case and Unicode spelling (V12). **Nothing is saved**: `SQN-R004` with the next free suggestion (“Bass 2”). The AI calls again with a new name |
| Category | one of the eight IDs. It replaces existing category tags. Without it the tags stay as they are |
| Tags | only IDs from the fixed list, at most 16; the schema names them, so does the refusal. SQN sets the mark `ai` itself (13.11) |
| Description | English, at most 1024 characters; control characters (except line breaks) and invisible characters are removed. Without it the existing one stays |
| Author and licence | cannot be set; they come from the loaded patch (V14) |
| Writing | atomic via a hidden temporary file; the last step never replaces an existing file, even if it has just been created |
| Limits | file at most 1 MiB; if there are already 2000 files in the folder, MCP refuses (`SQN-R008`), because the new file would otherwise stay invisible. Write errors: `SQN-R001`, `SQN-R002`. *(As of 29.12.2026: MCP stops 100 files earlier, from 1900, and then reports `SQN-M004`; 13.6.)* |
| Instance | stays unchanged: no new name in the patch, no undo step, no new revision |

**With confirmation mode** saving also becomes a proposal: you see name, category, tags and description, and only “Accept” writes the file. The name is then checked again. If the patch has changed in the meantime, the proposal expires. **Why:** Undo does not take back a file; deleting stays your matter. Without confirmation mode it is saved at once and noted in the activity log. During an offline bounce `save_preset` counts as writing (`SQN-M009`).

### Saving a draft (26.12.2026)

**Goal:** You say “build me five dark basses”, confirm each with one click (or none at all if confirmation is off) and then hear them in the preset browser. Your sound stays as it is.

With `draft` (or `draft_id`, 5.2) `save_preset` saves the **draft** without loading it into the instance. Without either, everything stays as above. A draft needs no `revision` and `instance_id`, and a running gesture does not disturb. **Why:** The draft does not depend on your patch.

| Point | Rule |
| --- | --- |
| Check | like `load_patch`: format, limits, compile all formulas and nodes, cost rule |
| What the client cannot set | master, limiter and ceiling get the default values; author and licence are empty; dice origin, locks and node positions are dropped; `name` comes from the argument |
| Texts | names, description and tags are cleaned as in 3.5; invisible characters are dropped from formulas. Tags only from the fixed list |
| Safety net | that of the dice (`SPEC-dice`, section 8): no extreme peaks, not silent (below −50 LUFS), quiet at the latest 4 s after release. The taste rules of the dice (noise, bass share, immediate onset, share of loud parts) do **not** apply: they judge random throws, not a sound written on purpose |
| Level | `patch_gain_db` is set to −18 LUFS, measured on the phrase of the category (drums: kick phrase; lead, arp and no category: held chord), with the effects of the draft, peak at most −1.5 dB. More than 3 dB below that: refused |
| Refusal | `SQN-M021` with `reason` (`silent`, `never_ends`, `level`, `invalid_audio`) and the measured values; formula or format errors with their IDs. Nothing is written |
| Computing time | at most 30 s like a throw, only one check or preview at a time; if the instance closes, it aborts |
| What is saved | exactly the checked, levelled document; the data of the client is not read again |

**With confirmation mode** this becomes a proposal. It says that it is a **new** sound and not the one you are playing, and shows name, category, tags, description, the slots with their formulas and all values that differ from the default. Because it does not depend on your patch, it **does not expire** when you accept another proposal or change something yourself. Per instance at most 20 new sounds wait, each for 60 minutes (13.14).

**Without `instance_id`** (26.12.2026). A draft depends on no instance. But confirmation and export apply to the whole program, so the strictest instance counts: if one exports, nothing is saved (`SQN-M009`). If one requires confirmation, it becomes a proposal in the window of the first instance that can show it; the answer names its `instance_id` for `get_proposal`. If none can show it: `SQN-M009`. If there is no instance at all: `SQN-M005`. The limit of 20 waiting sounds applies to this one window; if it is full, SQN does not move to another one. **Why:** Without a name nothing may be looser than with a name.

**Clicks** (5.2): The answer of `save_preset` contains `clicks`, with and without a draft. It is saved anyway.

**Without confirmation mode** it runs completely on its own: no proposal, the window never has to have been open, no “Keep sound”. For the limits 5.1 applies.

**Guide for the AI.** `get_reference` with the name `preset_guide` (and the resource `sqn://preset-guide`) explains the structure of a patch, what makes a good preset and how the AI works without asking back, with a small example patch. A test loads the example.

## 6. Resources

| URI | Content | Source |
| --- | --- | --- |
| `sqn://reference` | index of all functions, inputs, constants | `core/reference/functions.json` |
| `sqn://reference/{name}` | one entry with signature, roles, unit, range, example | ibid. |
| `sqn://roles` | what the number means per role | `role_outputs` |
| `sqn://errors/{id}` | meaning and remedy | `core/errors/*.json` |
| `sqn://preset-guide` | guide for new presets with an example patch (also `get_reference`, name `preset_guide`) | text in the code, roles, tags and settings from the metadata |

Resources are chosen by the application, tools by the model. That is why there is `get_reference` in addition. Unknown URI: `-32602`. The URIs are fixed names, no file access. Patches and presets are not resources (they contain foreign texts and change). The sound from `render_preview` is not one either: it stands only in that one answer, without a URI.

## 7. What you as a user see

- **Switch “AI access”** in the settings, default off, with a privacy note (the AI client sends patch contents to its provider). It applies globally, per installation (decided, O17), and is never in the patch or project. **Why:** A foreign project must not switch on the server.
- **Switch “Send sound to the AI”** next to it, default off (decided, Maxx, 23.12.2026), see 5.2.
- **Switch “Basic tools only”** below it, default off (E13), see 13.18. Like the other two it applies globally per installation and is never in the patch or project.
- **“Set up connection”:** step by step, address and token to copy.
- **Display** in the header: off = nothing, on = small, lights up on activity. Changed nodes and knobs blink briefly. *(As of 29.12.2026: the button is in the status line, nodes and knobs do not blink; 13.6.)*
- **Activity log:** time, client name, tool, result. Also refused requests, saved presets and whether sound was sent along. Only in memory, without token.
- **Display name of the instance** (decided, O19): track name from the host, otherwise the patch name.
- **Confirmation mode** (decided, O18): **on by default.** Only you can switch it off, and only in the plug-in. A change becomes a **proposal**. The tool answers at once with `proposal_id` and “waiting”; the client asks with `get_proposal`. **Why:** The request must not stay open for minutes. Accepting works only in the plug-in. If the revision has changed in the meantime, the proposal expires. The master does not count (decision by Maxx, 27.12.2026): if you only turn the master, the proposal stays, and accepting leaves the master as it then stands. **Why:** It is your listening volume, the AI cannot change it. Only a proposal for `undo` expires then too, because it applies only as long as the step of the AI is the last one. This applies to everything that changes or saves, also `undo`, `roll_dice` (the finished throw waits) and `save_preset` without a draft. A proposal to save a draft only expires with time (5.3).
- **Undo:** Every request is one step “From MCP”. The history remembers this per step (`Session::Entry::mcp`). A change of the AI, like any change, clears the redo stack.

All texts of the user interface come from the text table, German and English.

## 8. Texts from one source

| Text | Source | Generation |
| --- | --- | --- |
| Reference, `get_reference` | `functions.json` | `core/tools/gen_reference.py`; the generated catalog also contains `what` and `range` |
| Error texts, `hint` | `core/errors/*.json` plus new file `errors_mcp.json` | `gen_errors.py` |
| Settings: range, default | `settingInfo()` | at run time into the `inputSchema` |
| Tool descriptions (English, short: units and ranges, without example and error IDs, see 13.15) | new: one file `core/reference/mcp_tools.json` | the same generator path |

CI checks: every tool has a description, schema, example; every named ID exists; every example passes its own check. Example and error IDs are only in the source file, `tools/list` does not send them along. Schemas are JSON Schema 2020-12 without external `$ref`.

## 9. Tests

**Gate of Phase 4 (plan):** protocol test with the official Inspector (era `modern`); wrong token; wrong `Origin`; request too large; access to a closed instance; two instances without mixing.

**Additionally:**

- Wrong `Host`, missing token, differing headers, foreign version, broken and deeply nested JSON, slow request, fifth connection, rate limit.
- Delete an instance during a job; close the project during a render; unload the last instance.
- Blocked message thread: error after the timeout, **no** late execution.
- Two clients, same revision: the second gets M006. Running automation or only the master moved: **no** M006.
- Master: `load_patch` and `load_preset` do not change it.
- Limiter: `set_setting` refused; `load_patch` and `load_preset` load, your limiter settings stay, M014 is in the result.
- `render_preview`: without `include_audio` no sound; with sound and the switch off only measured values and M018; with the switch on a valid WAV (16 bit, 48 kHz, 4 s), mono for equal channels, answer under 1.5 MiB, no new file on disk; the same patch with the same details twice gives the same bytes; note, velocity and duration outside the range are refused; turning knobs and playing during the render changes nothing in the sound.
- `render_preview` (26.12.2026): measured values on sounds with a known answer (sine 440 Hz, noise, attack, decay, tail, detuning, only one channel, silence, formulas without a number); macro test with an ineffective and a strong macro; notes, tempo and limits; PNG with a valid structure, the same request gives the same bytes, picture also without the sound switch.
- `save_preset`: a taken name (also only differently capitalised) saves nothing; no action changes an existing file; path characters refused; a file appears at the same time from outside; full folder; a rejected proposal writes nothing.
- `undo`: only with an MCP step on top; after your change M015.
- Dice and blocks: the same results as through the user interface; a differing block version without `update_versions` refused.
- A faulty formula through `set_formula` and `load_patch`: refused, nothing changes.
- No tool accepts paths. The token is in no log.
- Injection texts in names and formulas arrive only under `untrusted`.
- Switch off and plug-in scan: no open port.
- Occupied port; two processes at the same time.
- RealtimeSanitizer: the audio thread stays free of locks and allocations under request load.
- Fuzzing of the HTTP and JSON-RPC layer; OWASP checklist before the release ([`mcp-sicherheits-checkliste.md`](../mcp-sicherheits-checkliste.md)).

Tests run without a DAW against the server with a `Session`; in addition a manual check in Live, at the end of the phase in Logic.

## 10. Interface to the other specs

All specs named are approved. MCP uses them and defines nothing new there.

| Spec | What MCP uses |
| --- | --- |
| `SPEC-blocks-v0.1.md` | the four calls `list`, `get`, `makeInsertCommand`, `diagnostics` (section 11 there); blocks only via the `id`; texts from own files untrusted |
| `SPEC-dice-v0.1.md` | the dice function (section 15 there), locks, safety net, history, errors `SQN-D` |
| `SPEC-preset-management-v0.1.md` | preset library, names, categories and tags, limits, atomic writing, errors `SQN-R`, rule for held notes (9.1), master stays (V16) |
| `SPEC-formula-language-v2.0.md` | new functions come via `functions.json` on their own into reference and tool texts; noise is reproducible per note |

## 11. Decisions (Maxx, 23.12.2026)

Maxx decided all 20 questions on 23.12.2026. Where nothing else is stated, the recommendation of the draft applies. The column “Options” shows what was up for choice.

| No. | Question | Options | Decided | Reason |
| --- | --- | --- | --- | --- |
| O1 | What do we call it? | version number in the name / “MCP (2026-07-28)” | **different:** simply “MCP” | Short; the revision is given where it matters technically |
| O2 | `subscriptions/listen` | 404 / empty acknowledgement and close | check at the start with Inspector and clients | The base page requires the message patterns, we want no stream |
| O3 | Older revisions | only 2026-07-28 / additionally 2025-11-25 | only new; old only when a target client needs it (since 27.12.2026: LM Studio) | A second protocol path means double tests |
| O4 | stdio clients | none / own bridge / name a foreign bridge | check the need at the start, only name foreign ones | An own bridge is a second program to maintain |
| O5 | `::1` | only IPv4 / both | only `127.0.0.1` | Less surface; we write the address down ourselves |
| O6 | Port | dynamic / fixed with fallback | fixed with fallback (47800) | The client configuration stays valid |
| O7 | Several processes | own server each / one main server forwards / bridge reads the instance list | own server each | Simple; forwarding is new attack surface |
| O8 | Writing during offline bounce | refuse / allow | refuse | The bounce stays reproducible |
| O9 | Limits | table 3.3 / others | table, then measure | Unmeasured starting values |
| O10 | May the AI change the limiter? | refuse the whole request / silently raise / keep your values | keep your values and warn | Loading presets stays possible, protection stays |
| O11 | Conflict number | `revision()` / own number without host values | own number in the core | Otherwise unusable with automation |
| O12 | Formula with an error | save as in the editor / refuse | refuse (dry run first) | The AI should leave no broken state and no free text behind |
| O13 | Does the AI get the sound itself? | only measured values / also WAV | **different:** also sound, on request of the call (5.2) | Newer models can hear |
| O14 | Measurement in version 1 | existing values / also brightness and attack / only later | existing values | The code exists |
| O15 | Saving presets | leave out / into the user library | **different:** yes, only under a new name (5.3) | Preset management is decided; nothing existing can be lost |
| O16 | Undo tool | none / own steps only | only if the top step is from MCP | Never take back your work |
| O17 | Scope of the switch “AI access” | global / per instance / global with exclusion per instance | global, per installation | The server is per process; easy to understand |
| O18 | Confirm every change? | on / off | on; only you can switch it off in the plug-in | You see every change beforehand |
| O19 | Display name of the instance | patch name / track name from the host / number | track name, otherwise patch name | So you find “Kick” |
| O20 | C++ library | foreign / own HTTP layer | own, licence check stays | A short search found no C++ library that names 2026-07-28 |

## 12. Contradictions in the plan and unchecked points

**Contradictions and gaps:**

- “Only 127.0.0.1” (MCP section) against “127.0.0.1 and ::1” (security review). **Settled** (O5): IPv4 only, noted in `PLAN.md`.
- “Port is assigned dynamically” (host review) against “ports from 47800” (test). **Settled** (O6), noted in `PLAN.md`.
- Measurement analysis was a “later expansion stage”. **Settled** (O14): the existing values in version 1, brightness and attack later. Noted in `PLAN.md`.
- “Save preset” and “roll dice” had no basis. **Settled** (O15, specs of preset management and the dice), noted in `PLAN.md`.
- Confirmation mode was listed as “to be decided”. **Settled** (O18), noted in `PLAN.md`.
- “The AI cannot override the limiter” is not true for the command layer alone. **Ruled** (O10, 3.4): the server needs a lock of its own.
- “Changed since revision n”: the session keeps no change log. It stays with `if_revision` (“has anything changed?”).
- “From MCP” in the history: labels were missing in `Session`. *(As of 29.12.2026: added, `Session::Entry::mcp`.)*

**Decided at approval (Maxx, 23.12.2026):** a separate switch “Send sound to the AI”, default off (5.2); the master knob also stays with `load_patch` (5).

**Unchecked:**

- Whether individual AI programs pass audio from a tool result on to their model, ignore it or count it as very long text (then a sample could blow their limit for answers).
- Behaviour of individual clients on 401 without OAuth details and with a static token (except Claude Code, which according to its docs allows its own headers).
- Whether Claude Desktop connects local HTTP servers directly; third-party sources say no. *(As of 29.12.2026: according to the docs no, 13.1.)*
- Whether the Inspector sends an `Origin` header to our server. *(As of 29.12.2026: the command line does not, 13.2; the web interface has not been tried.)*
- Whether Logic loads the AU in its own process and what that means for “one server per process”.
- Dry run and render outside the message thread: whether the core is free of shared state for that.
- Windows: file permissions for the token, firewall (Windows is deferred).

## 13. Results at the start of Phase 4 (24.12.2026)

Read in the public docs, revision 2026-07-28. The approved text above is unchanged. Where a result contradicts it, **Contradiction** stands before it. You decide these points.

### 13.1 The open questions

**O2, `subscriptions/listen`.** What is built: 404 with `-32601` (unknown method). The server promises no change notifications in `server/discover`, so a client has no reason to ask. The transport page requires 404 for every method a server does not know ([Streamable HTTP](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http)).
**Contradiction within the MCP specification itself:** The [overview](https://modelcontextprotocol.io/specification/2026-07-28/basic) says all implementations **must** support the message patterns, and one of them is “subscribe and notify” ([Patterns](https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns)). Read strictly that would mean: open a data stream, send an empty acknowledgement and close ([Subscriptions](https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns/subscriptions)). That would be the only data stream of the server and would contradict “always a single JSON object” (2.1). The Inspector (command line) did not ask for it. Recommendation: stay with 404 until a target client minds.

**O4, stdio clients.** The need depends on the program:

| Program | Directly to our server? | Source |
| --- | --- | --- |
| Claude Code | Yes, HTTP with its own header `Authorization: Bearer …` | [docs](https://code.claude.com/docs/en/mcp) |
| Gemini CLI | According to the docs yes, HTTP with its own headers (not tried) | [docs](https://github.com/google-gemini/gemini-cli/blob/main/docs/tools/mcp-server.md) |
| Claude Desktop, Claude in the browser | No. A connector with an address is called from Anthropic's data centre and never reaches `127.0.0.1`. Locally only a desktop extension that runs as a program over stdio works | [connector docs](https://claude.com/docs/connectors/custom/add-unlisted), [local servers](https://modelcontextprotocol.io/docs/develop/connect-local-servers) |

So Claude Desktop would need a bridge. We build none (decided). We have not checked a foreign bridge and name none yet.

**O20, ready-made C++ library.** The [list of official SDKs](https://modelcontextprotocol.io/docs/sdk) contains no C++. A web search found several private C++ libraries; none names 2026-07-28 (only search hits were read, not the code). Our own layer stays; there is no foreign code in it.

**Does the sound reach the model?** The specification allows audio in the tool result ([Tools](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)). What the program does with it, it decides itself.

**Contradiction to O13 and 5.2:** The Claude interface accepts only text, image, document and search results in a tool result, **no sound** ([docs](https://platform.claude.com/docs/en/agents-and-tools/tool-use/handle-tool-calls)). So according to these docs a program with Claude models cannot give them the sample as sound. Claude Code describes what happens with images, nothing about sound; it puts long text results (over 50,000 characters) into a file ([docs](https://code.claude.com/docs/en/mcp)). Our sample would be about 1 million characters long as text. Gemini CLI names audio as supported but does not say how it reaches the model. Recommendation: build `render_preview` first with measured values only and the sound only once a target client demonstrably passes it on audibly. Nothing of this has been tried with a model.

### 13.2 Inspector (version 2.20.0, command line)

- Era `modern`: `tools/list` and both tools work. `legacy` (the default of the Inspector) gets `-32022` with the list of our versions.
- It sends no `Origin` header. The web interface of the Inspector has not been tried.
- Without a token it starts an OAuth login and aborts. With the header `Authorization` that does not happen.

### 13.3 While building the skeleton

Built (branch `mcp/base`, not yet in `main`): server, checks, token, instance list, `list_instances`, `get_status`. Still without a user interface: switching on only works through the setting `mcp_enabled` in `settings.xml`.

Where the build differs from the text or adds to it:

- **Contradiction in 3.5:** Foreign texts are to stand only under `structuredContent`. MCP wants the same JSON also as text in the result, and 5.2 says “we do”. They therefore stand in both, always in the field `untrusted`.
- **Resources** (table 2.1) only came with the second part (13.5).
- **Instance list** (2.3): one file per server under `mcp/instances/`, so that two processes do not overwrite each other.
- **401** has no content but carries the header `WWW-Authenticate: Bearer` (HTTP requires it).
- Additionally stricter: only `Content-Type: application/json` (otherwise 415), no chunked requests (`Transfer-Encoding`), one request per connection.
- The rate limit only counts after the token check. **Why:** Otherwise a stranger could take away the budget of your AI program.
- Without a valid header including token there is no connection thread. Such connections have 1 s, at most 16 at the same time, the oldest gives way. **Why:** Strangers should not lock out your AI program.
- The port search does not run on the user interface thread and has 3 s. If the start fails, SQN tries again after 10 s.
- The own number from O11 is `Session::contentRevision()`. Since 27.12.2026 it no longer counts steps that only move the master either.

### 13.4 Security check of the skeleton

An independent check found no way for a web page, the parsing of requests or the limits. The weaknesses found are fixed, except for this remainder:

**Whoever occupies the preferred port first gets the token.** Another program on your computer listens on 47800, SQN moves to 47801, your AI program is still set to 47800 and sends its token to the foreign program. With it that program can control SQN. SQN then warns you in the settings and offers a new token; but the warning only comes when SQN is running. It cannot be prevented entirely as long as the token is sent with the request (decided in 3.1). SQN shows and names only `127.0.0.1` as the address.

**Decided (Maxx, 24.12.2026):** `localhost:<port>` is removed from the allowed `Host` values (3.2).

### 13.5 While building the tools

Built (branch `mcp/tools`): all tools from section 5, 5.1 to 5.3, the resources and the texts from one source (`core/reference/mcp_tools.json`). The user interface (section 7) is built on the branch `mcp/ui` (13.6).

Where the build differs from the text:

- The warning “an automated knob is overwritten by the host” (5) is missing. The core does not know what is automated. The warning for knobs on a macro exists.
- A throw of the AI is not in the history of the dice window. Undo works.
- `get_patch` removes control characters from texts, also tabs in formulas.
- A refused request to `save_preset` does not count towards “at most once per second”.

For you to decide:

- **Decided (Maxx, 24.12.2026):** The master knob is locked for the AI, the patch level limited upwards (3.4).
- **Sound (O13):** It is built as decided. According to the docs in 13.1 it does not reach Claude models as sound.

### 13.6 User interface and second security check (branch `mcp/ui`)

**Look and operation approved (Maxx, 25.12.2026, picture page):** connection, proposals, guard against loud sounds, log and the buttons in the status line. When space is short, the CPU display gives way first there, then the MIDI lamp.

**What you see.** A panel on the right over the instrument with three pages: proposals, set up connection, log. It never opens by itself and does not take focus from you; Esc closes it. At the bottom in the status line a button shows that a client is connected or a proposal is waiting. You also reach the panel through the settings menu.

Gaps in section 7, solved like this (please check):

- The button sits in the status line because the header is full at 800 pixels width.
- Changed nodes and knobs do not blink. There is also no hint text “change of the AI” on the undo button.
- Proposals only work once the window of the instance has been open. Before that the change is refused (`SQN-M009`).
- Switching confirmation off needs a second click. The switches “send sound” and “confirmation” apply to all instances.

Changed as a result of the check:

- **Summary of a proposal:** SQN computes it from the difference between the patch now and the dry run, not from the details of the client. Loudness is at the top. A proposal without a complete summary cannot be accepted.
- **Waiting:** A proposal expires after 10 minutes, a new sound after 60. Per instance at most 4 changes and 20 new sounds wait (decision by Maxx, 26.12.2026: new sounds do not make each other expire and may therefore collect); the name a client gives itself does not count for that. *Both are starting values.*
- **Undo by the AI** keeps your master and limiter. If you have changed something on them yourself since the step (also through the host), it is refused.
- **History:** Steps of the AI never push out your own. Consecutive steps of the AI are combined from 50 on; if they alternate with yours, they stay separate. Your own undo also leaves master and limiter as they currently are for steps of the AI.
- **Accepting:** Only once everything has been shown and the loudness measured. For half a second after every decision or change of the list “Accept” has no effect (double click). Finished proposals keep their place.
- **Log:** Changes and saving are in a list of their own, harmless calls cannot push them out. If old changes drop out, it says how many. The requests have readable names.
- **`save_preset`:** at most 500 per program run (until 26.12.2026: 100), and never into the last 100 free places of the folder.
- **Guard for unkept changes** (decision by Maxx, 24.12.2026): see 3.4. Built in engine (`Synth::setGuard`) and session (`guarded`, `release`, `saveState`). Checked in `sqn_guard_tests`, the tool tests, the user interface tests and in the host test with the built VST3 and AU.
- **Connections:** If the server needs room, those that have not sent anything yet go first.
- **Preset names:** Windows device names (`CON`, `NUL`, `COM1` etc.) are refused when saving, renaming and importing, also on the Mac. Existing files still load.
- An accepted save writes the file in the background. A failed start appears as a problem in the panel.

### 13.7 Third security check (25.12.2026)

- **Summary of a proposal:** A patch can bring along its own block copies, that is formulas that a slot only calls by name. Until now the proposal only said “blocks changed”. Now it shows the formula of every new or changed copy that is not exactly the shipped block of its name. **Why:** You should see the code you accept. Shipped blocks look as before. *Please check.*
- **Texts from `load_patch`:** names, author, licence, description and tags are now cleaned like all texts of the AI (3.5).
- **Dice locks:** `load_patch` keeps your locks, even if the file names others (5: “The server does not set or release locks”).

- **“Keep sound”:** The button (status line and panel) belongs to exactly the measurement whose number is on it. If since then the sound, the master level (in whole dB) or the sample rate has changed, a click releases nothing; it is measured again and the button shows that. **Why:** The display lags a little behind, and without confirmation the AI changes the sound directly. Wording and look stay. *Please check.*
- **Closing an instance during a save:** If an instance is removed while its accepted save is still writing, the message thread no longer waits for it (until now up to the time limit of 2 s if a second `save_preset` was running at the same time). The file is still written completely.
- **Description in the save proposal:** Every wrapped continuation line in the box also begins with “|”, as does that of a long name or long tags. **Why:** Text of the AI can then never look like a sentence of SQN. **Since 27.12.2026** this applies to every proposal, not only to saving (for example `load_patch` with a long description); own sentences of SQN stay without “|”.

### 13.8 Two more abilities (Maxx, 26.12.2026)

- **Macro to the filter resonance:** `set_macro` takes the resonance as a target besides knobs: `bind: [{"setting": "filter_resonance", "lo": 0.2, "hi": 0.8}]`, unbind with `unbind: ["filter_resonance"]`. `lo` and `hi` are between 0 and 1. Without a filter slot it is bound, the answer warns that it has no effect yet.
- **Number to knob:** new tool `number_to_knob` with `slot` and `ordinal` (number from 0, from the left, as for `set_constant_binding`). It uses the same function as the user interface: next free knob, sound bit for bit the same, one undo step.
- **Proposal:** A knob that a formula reads anew is always in the summary with value, range and name. **Why:** A knob with the default values otherwise differs in the patch in nothing.
- **Loudness:** The measurement also turns the new knob fully up and down. It can therefore report `louder_db` although the sound is the same at the moment.

### 13.9 New presets by the AI (26.12.2026)

Approved by Maxx: previewing a draft, saving a draft, guide for the AI (5.2, 5.3, 6). Without confirmation mode an AI should be able to build a whole series of presets on its own. Starting values, not yet checked by ear: the 4 s for the tail, the phrases per category, the 3 dB leeway for the level. The check only plays this phrase: a sound that only goes off the rails at another note or velocity does not stand out.

### 13.10 The AI sees and measures the sound (26.12.2026)

Approved by Maxx: more measured values, a picture on request, several notes with tempo and a macro test (all 5.2). The guide now uses `blsaw` in the example instead of `2 * ph - 1`, because the plain wave aliases at high notes. The thresholds (70 % for the attack, 20 dB for the decay, 40 dB for the tail, the verdicts of the macro test) are starting values, not checked by ear. Whether individual AI programs pass the picture on to their model has not been tried.

### 13.11 Reading presets, naming tags, mark “by AI” (26.12.2026)

Approved by Maxx; the look in the browser still has to be approved.

- **`get_preset`:** delivers the whole patch of an entry from `list_presets` without loading it. The `id` is only compared with the list, never turned into a path. Answer: `{id, category, name, tags, patch}`. For your own presets everything except `category` is under `untrusted` and cleaned (3.5). Unknown `id`: `SQN-M010`. Needs no instance. **Why:** The AI can learn from the approved factory presets, your sound stays untouched.
- **Descriptions in `list_presets`:** only for factory presets, templates and whole sounds. **Why not yours:** up to 2000 files with 1024 characters each; those are in `get_preset`. **Since 28.12.2026 only in a narrowed list** (`category` or `text`): with 99 factory presets the whole list would otherwise be over 40 KB long.
- **Pages in `list_presets` (27.12.2026):** Your presets come at most 50 at a time (`limit` up to 500), with `user_total` and `next_offset`; `text` searches name and tags. **Why:** 585 presets were 100 KB in one answer. A local model takes minutes for that, and its memory is full afterwards.
- **Tags:** The schema of `save_preset` names the allowed IDs (generated from `core/include/sqn/tags.h`), every refusal of a value from a choice list names the list.
- **Mark “by AI”:** the tag ID `ai` (rules in `SPEC-preset-management`, 3b). Every `save_preset` sets it, with and without `draft`. A client cannot pass it as `tags` (`-32602`); if it is in the `meta` of a draft, it is read over and set anew. `load_patch` does not take it over from the client's file but leaves it as it is in the running patch. **Why:** Otherwise a client could set or remove it via the detour “load, you save”.
- **Limit:** The mark says who **saved**. If the AI saves an unchanged factory sound, that one carries it too. A sound that the AI only changed or loaded with `load_patch` and that you save yourself does not carry it.

### 13.12 Check of the test gate (26.12.2026, branch `mcp/protocol-tests`)

Checked on a Mac with Apple Silicon (macOS), without a DAW and without an AI program, on the state of `mcp/ui` `3c409e3` (with 13.7 to 13.11), where nothing else is stated. **A test with a real AI client has not been done.**

**Inspector 2.20.0** (command line, Node 26.14.0, era `modern`) against a locally started server (`sqn_mcp_tests <folder> --serve <seconds>`, two instances):

- `tools/list`: 26 tools, 11 of them with `readOnlyHint`. All 26 were called successfully at least once with valid input.
- `resources/list`, `resources/templates/list` and `resources/read` match section 6. Unknown URIs: `-32602`.
- `server/discover` cannot be called on its own in the command line; in the eras `modern` and `auto` it connects anyway, `legacy` gets `-32022`.
- Typical errors (unknown instance M005, old revision M006, formula with an error, limiter and master M011, preset M010, name taken R004, name with a path R003, block M016, reference M013, render limit M012, `undo` without an AI step M015, missing or wrong argument, unknown tool) arrive as described.
- Drafts (13.9): `render_preview` and `save_preset` with `draft` as well as `get_reference` `preset_guide` work.
- Measuring and seeing (13.10): `render_preview` with `notes`, `bpm`, `macro_test` and `include_picture`. The picture arrives as `image/png` (760 × 490, about 25 KB, valid checksums). Wrong arguments are refused (`-32602` or M012). The command line converts texts like `"90"` into numbers before sending; sent directly, SQN refuses them.
- Sample with sound: WAV, 4 s, mono, answer about 0.5 MiB. With the switch off only measured values and M018.
- Without or with a wrong token the Inspector starts an OAuth login (as in 13.2), with an `Origin` header it reports 403.
- With `--strict` two **notes** on portability: `load_patch.patch` and `set_setting.value` name no type in the schema. Valid according to JSON Schema 2020-12; whether a target client minds is open.

**Automatic tests** (run in `ctest`, without network except `127.0.0.1`): new are two instances in one process and two processes with concurrent clients (changes, undo, proposals, saving under the same name), closing during requests, preview, throw, measurement, macro test and saving a draft, load with broken and slow connections, on/off and instances that come and go, as well as the points from section 9 that were missing so far.

**Found and fixed:**

- If the last instance closed while a request was waiting or computing, the client got no answer at all. Now M005 comes (or the finished result). Preview and dice also reported “takes too long” instead of M005.
- This check also found the standstill on closing during a save (13.7) independently; the correction from 13.7 applies.

**Load and memory** (state `8d90028` with the corrections above): 90 s with 8 client threads (1230 rounds, 410 times off and on again, well over 210,000 answered requests, no wrong answer): memory stays at about 7 MB, open files and threads are afterwards as before. The server tests ran with AddressSanitizer and UndefinedBehaviorSanitizer without findings, with ThreadSanitizer too. Apple's AddressSanitizer finds no memory leaks.

**Not checked:** a real AI client, the web interface of the Inspector, RealtimeSanitizer (missing in the Apple compiler, runs in CI), Windows, Live and Logic.

### 13.13 Fourth security check (26.12.2026)

What was checked was what had been added after 13.7 (13.9 to 13.11). Fixed:

- **Proposal “new sound”:** pitch source, oversampling and ADAA of a slot were missing in the summary. Now they stand, as in other proposals, among the values that differ from the default. **Why:** 5.3 requires all of them.
- **Proposal “new sound” with long formulas:** Opening held the window for about 2 seconds (8 slots with 4096 characters each), because wrapping always measured the whole rest of the line. Now it measures only about one line ahead (about 0.2 s). The wrapping itself is the same.
- **Mark “by AI”:** If the tag list of a draft consisted of 16 categories, 17 tags resulted, and saving failed with “name not possible”. Now the last tag gives way.

### 13.14 Decisions by Maxx (26.12.2026)

- The mark and filter “by AI” are approved as they are, also the rule when saving under a new name (13.11).
- **Dice locks:** They stay when the AI loads a preset with `load_preset`, as already with `load_patch`. If the person loads themselves, nothing changes.
- **Renew token:** Waiting proposals expire (3.1).
- **Waiting proposals:** 4 changes and in addition 20 new sounds per instance (13.7). New sounds wait 60 minutes instead of 10. **Why:** This leaves time to look through them in peace.
- **Many presets without supervision:** `save_preset` may save 500 times per program run instead of 100. **Why:** With asking switched off the AI should be able to build 100 to 200 presets in one go. The last 100 places of the folder stay free.

### 13.15 Local models: shorter texts (27.12.2026, branch `feat/mcp-local-models`)

You connected LM Studio, and it was very slow. Measured on your Mac (36 GB) with `tools/local-models/agent_loop.py`, against an SQN instance of its own.

**Why slow:** Before its first answer a model reads the whole tool list. Qwen 3.8 27B and Muse Glimmer read about 100 tokens per second here, that was **111 seconds** before the first word came. Follow-up questions in the same chat are faster because LM Studio remembers what was read.

| First message | before | after |
| --- | --- | --- |
| `tools/list` (characters) | 33,500 | 23,700 |
| Qwen 3.8 27B, all 26 tools | 111 s | 75 s |
| Qwen 3.8 27B, 10 tools | 39 s | 27 s |
| Muse Glimmer, all / 10 | 111 s / – | 81 s / 30 s |
| Gemma 4 E4B, all / 10 | 10.2 s / 3.5 s | 6.5 s / 2.2 s |

**What is changed:**

- Short descriptions. Example and error IDs are no longer sent along (they stay in `mcp_tools.json` and are still checked). **Why the examples too:** Gemma copied the made-up `instance_id` from an example literally into a call.
- The sentence about confirmation mode is now only in the `instructions` and at `get_proposal`, not at every tool. The answer `{proposal_id, state: "waiting"}` says it itself.
- `instructions` and error texts say that `instance_id` and `revision` come from `list_instances` and are not asked of the person. **Why:** Gemma asked you for them.
- `set_formula` names slot and role in the answer; the description says how to write an envelope. An unknown field is answered with the list of the allowed ones.
- The guide (`preset_guide`) now says that a jumping pitch slot read by an Osc or Shaper needs the role `osc` (otherwise clicks, `clock_clicks`).
- No tool removed or renamed; rights, confirmation and limits unchanged.

**Result twice (text and `structuredContent`):** stays. MCP says a tool should also deliver the JSON as text, and clients that only read the text would otherwise get nothing. It is double only on the wire.

**Open:** Whether LM Studio passes the `instructions` on to the model could not be checked (the measurement passes them along as system text). That is why the most important things are also in descriptions and error texts.


### 13.16 Final check of the server (27.12.2026, branch `review/mcp-final`)

The server as a whole was checked, above all what had been added since 13.13: older protocol versions, pages in `list_presets`, `clock_clicks`, saving without supervision, `retry` details, the late checks of the switches and waiting for a free place. No way to your files, to foreign code or to a crash of the DAW was found. Fixed:

- **Waiting for a free place:** A waiting request was checked again every 50 ms. It thereby used up the budget “20 per second” and could refuse itself with “too many requests”. And what the client sent while waiting, SQN collected without limit in the DAW's memory (in a test 64 MiB in 0.3 s; only with a valid token). Now it is checked once and not read further until a place is free.
- **Renew token:** A change or a save that had already arrived (a throw or the check of a draft computes for up to 30 s) was still carried out after renewing. Now `SQN-M001` comes, and nothing is changed. **Why:** 3.1 says the old token stops working at once. Reading requests that are already running are still answered.

**Checked** on a Mac with Apple Silicon: MCP, tool and guard tests with AddressSanitizer and UndefinedBehaviorSanitizer without findings, with ThreadSanitizer without findings (there only a timing check in the test “200 presets without supervision” fails, because the run is so slow that it never has to wait for the second between two saves), fuzzer with three new seeds of 127,830 inputs each, plus all 121 tests of the product build. **Not checked:** a real AI client, Windows, Linux, Live and Logic, a scanner for known vulnerabilities in the dependencies.

### 13.17 Wrap-up before the beta (27.12.2026, branch `fix/mcp-closing`)

**Inspector 2.20.0** repeated (command line, Node 26.14.0, eras `modern`, `legacy` and `auto`) against the test server with its own folder and a free port: 26 tools (11 read-only), all called successfully with valid input, except `set_constant_binding`: there only the correct refusal `SQN-C015` arrived (the automatic tests cover the valid case). `resources/list`, `resources/templates/list`, `resources/read` and the error cases as in 13.12. New compared with 13.12: `legacy` now connects. With `--strict` there are four **notes** on fields without a type (`load_patch.patch`, `render_preview.draft`, `save_preset.draft`, `set_setting.value`), no errors.

**Known vulnerabilities in foreign parts** (JUCE 9.0.7 and what comes with it; NVD, OSV, GitHub advisories; only names and versions were sent). Nothing was updated. No vulnerability is in code that receives foreign data in SQN:

| Part | Report | In SQN |
| --- | --- | --- |
| libpng 1.6.58 | CVE-2026-46675 (GHSA-qvg3-h654-xq3j), crash on a manipulated PNG | built in; only the shipped images are read. Settle with the next JUCE |
| libvorbis 1.3.7 | CVE-2026-137078, -137079 (reading Ogg files) | built in, but SQN opens no audio files |
| libFLAC 1.5.0 | CVE-2026-137081 (memory leak when writing), OSV-2024-678 (loudness matching) | SQN writes and reads no FLAC |
| zlib 1.3.2 | CVE-2026-85091 (`gzwrite`) | not built in |
| stb_image_write 1.16 | CVE-2026-102805 (overflow with huge images) | built in, is not called with foreign data |

For HarfBuzz and SheenBidi (they also set texts from foreign presets) nothing is known for these versions. **Why no update:** The parts come with JUCE; swapped individually they would be an own, untested state. The check belongs before every release. Repeated in NVD on 28.12.2026 before the beta: no new entries on these parts since 20.12.

**Four small points:**

- **Closing during `save_preset`:** If SQN was just reading the preset folder, closing the last instance waited for the end. Now it stops after the current file, answers `SQN-M005` and writes nothing. A save that you have already confirmed is written completely as before (13.7).
- **Answer over 2 MiB:** The largest patch that can be loaded fits (just under 2.0 MB). A long page of `list_presets` with very long names and tags did not fit and arrived as “Internal error”. Now `SQN-M003` comes with the advice to ask for less at once. Changing tools are excepted.
- **Track name:** JUCE's AU wrapper passes it on on the thread on which the host sets it (VST3: always on the message thread). The name is now protected. **Why:** Otherwise it can change while the instance list is reading it.
- **Test “200 presets without supervision”:** no longer depends on how fast the computer is.
- **Further tests with fixed waiting times:** The plug-in test waited 200 ms for a foreign thread to hand in its state, a tool test 2 s for a written file. Both now wait for the event itself. **Why:** With an artificially slowed thread or write they failed.

### 13.18 Switch “Basic tools only” (28.12.2026, E13)

For small local models (13.15). **Default off**, then nothing changes. Saved like the other switches of AI access in the settings (`mcp_basic`), visible on the page “Connection”.

**When it is on:**

- `tools/list` names only ten tools, in the usual order: `get_patch`, `get_reference`, `list_instances`, `list_presets`, `load_preset`, `save_preset`, `set_formula`, `set_knob`, `set_macro`, `undo`. Which these are is in `mcp_tools.json` (`basic`).
- `tools/call` for another tool is refused with `SQN-M023`, even before the arguments are checked. **Why refuse and not just hide:** A client can still know the old list. An unknown name stays `-32602` as before.
- **Texts that would point to missing tools** exist in a second version: the `instructions`, the description of `list_presets` and the guide (`preset_guide`, also as a resource). The guide leaves out the preview and writes drafts directly with `save_preset`, which as always checks and levels them. The other nine descriptions are unchanged.
- **Confirmation mode:** Without `get_proposal` the client cannot ask back. The answer “waiting” therefore additionally carries `note`: you decide in the SQN window, the AI should tell you, wait for your answer and then look in `get_patch` or `list_presets`. **Consequence:** The AI does not learn whether you rejected or the proposal expired, and several changes only work one after the other with your answer in between. There is no eleventh tool for that.

**Switching with a connected client:** SQN reports no list changes (2.1: no `subscriptions/listen`, no open data stream, also with the older revisions). The lists carry `ttlMs: 0`, so a client may ask again at any time but does not have to. The server follows at once: refusing applies from the next request on. The client often only sees the short or long list and the `instructions` after reconnecting. The note at the switch says so. A second SQN process takes over the switch within about a second.

**Not measured:** how fast a local model answers with this state. The numbers in 13.15 come from a measurement with the same ten tools before the switch.
