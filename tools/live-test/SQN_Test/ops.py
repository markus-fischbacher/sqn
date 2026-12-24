# SPDX-License-Identifier: AGPL-3.0-only
# Derived from MidiBakery (same author): browser walk, note specs and clip envelope writing follow its ops.
"""The Live Object Model operations the SQN host test needs. Called on Live's main thread only.

A handler is `fn(song, params)`. A generator handler (multi_tick) yields while Live applies a change;
the executor advances it once per Live tick (about every 100 ms) and replies with its return value.
Only tracks named SQN_TEST_* can be addressed: the test never touches the user's own tracks.
"""

import os
import time

PREFIX = "SQN_TEST_"
BROWSER_ROOTS = ("plugins", "user_library")
NODES_PER_TICK = 400
MAX_NODES = 40000
LOAD_TICKS = 100  # ~10 s for Live to put the device on the track
SETTLE_TICKS = 5
MONITOR_OFF = 2  # Track.monitoring_states: 0 in, 1 auto, 2 off
EPS = 1e-6

OPS = {}


class OpError(Exception):
    def __init__(self, code, message, **details):
        Exception.__init__(self, message)
        self.code, self.message, self.details = code, message, details


def op(name, multi_tick=False):
    def deco(fn):
        fn.multi_tick = multi_tick
        OPS[name] = fn
        return fn
    return deco


# ---------------------------------------------------------------- lookups

def find_track(song, name):
    if not isinstance(name, str) or not name.startswith(PREFIX):
        raise OpError("INVALID_PARAMS", "track must be the name of a track starting with %s" % PREFIX)
    for track in song.tracks:
        if track.name == name:
            return track
    raise OpError("NOT_FOUND", "No track named '%s'" % name)


def find_slot(song, params):
    track = find_track(song, params.get("track"))
    index = int(params.get("slot", 0))
    slots = track.clip_slots
    if not 0 <= index < len(slots):
        raise OpError("NOT_FOUND", "No slot %d on '%s' (it has %d)" % (index, track.name, len(slots)))
    return track, slots[index]


def find_device(song, params):
    """`device` is an index on the track. With `chain` (and `inner`, default 0) the device is looked up inside
    the rack at `device`: track.devices[device].chains[chain].devices[inner]. Racks inside racks: not needed."""
    track = find_track(song, params.get("track"))
    devices = list(track.devices)
    index = int(params.get("device", 0))
    if not 0 <= index < len(devices):
        raise OpError("NOT_FOUND", "No device %d on '%s' (it has %d)" % (index, track.name, len(devices)))
    device = devices[index]
    if params.get("chain") is None:
        return track, device
    chain_index, inner_index = int(params["chain"]), int(params.get("inner", 0))
    chains = list(getattr(device, "chains", None) or [])
    if not chains:
        raise OpError("NOT_FOUND", "Device '%s' is not a rack (no chains)" % device.name)
    if not 0 <= chain_index < len(chains):
        raise OpError("NOT_FOUND", "No chain %d in '%s' (it has %d)" % (chain_index, device.name, len(chains)))
    inner = list(chains[chain_index].devices)
    if not 0 <= inner_index < len(inner):
        raise OpError("NOT_FOUND", "No device %d in chain %d of '%s' (it has %d)" % (
            inner_index, chain_index, device.name, len(inner)))
    return track, inner[inner_index]


def find_param(device, key):
    parameters = list(device.parameters)
    if isinstance(key, int) and not isinstance(key, bool):
        if 0 <= key < len(parameters):
            return parameters[key]
    else:
        for p in parameters:
            if p.name == key:
                return p
    raise OpError("NOT_FOUND", "No parameter '%s' on '%s'" % (key, device.name),
                  count=len(parameters), available=[p.name for p in parameters][:100])


def describe_param(index, p):
    data = {"index": index, "name": p.name, "value": p.value, "min": p.min, "max": p.max,
            "is_quantized": p.is_quantized}
    try:
        data["display"] = p.str_for_value(p.value)
    except Exception:
        pass
    return data


def _version(song):
    try:
        import Live
        app = Live.Application.get_application()
        return [app.get_major_version(), app.get_minor_version(), app.get_bugfix_version()]
    except Exception:
        return [0, 0, 0]  # outside Live (unit tests)


# ---------------------------------------------------------------- song

@op("health")
def health(song, params):
    from .server import PROTOCOL_VERSION, SCRIPT_VERSION
    return {"script": SCRIPT_VERSION, "protocol": PROTOCOL_VERSION, "live": _version(song),
            "ops": sorted(OPS), "tracks": len(song.tracks)}


def _song_state(song):
    state = {"tempo": song.tempo, "is_playing": song.is_playing, "record_mode": song.record_mode,
             "song_time": song.current_song_time, "quantization": int(song.clip_trigger_quantization),
             "signature": [song.signature_numerator, song.signature_denominator]}
    for key, attr in (("automation_arm", "session_automation_record"), ("session_record", "session_record")):
        try:
            state[key] = bool(getattr(song, attr))
        except Exception:
            pass  # a Live build without it
    return state


@op("song.get")
def song_get(song, params):
    return _song_state(song)


@op("song.set")
def song_set(song, params):
    if "tempo" in params:
        song.tempo = max(20.0, min(999.0, float(params["tempo"])))
    if "quantization" in params:
        song.clip_trigger_quantization = int(params["quantization"])  # 0 = none
    if "record_mode" in params:
        song.record_mode = bool(params["record_mode"])
    if "session_record" in params:  # the Session Record button (overdub into the playing clips)
        song.session_record = bool(params["session_record"])
    if "automation_arm" in params:  # Automation Arm: moves of a plug-in parameter while a Session clip plays are written into its envelope
        song.session_automation_record = bool(params["automation_arm"])
    if params.get("stop_all_clips"):
        song.stop_all_clips()
    if "play" in params:
        if params["play"]:
            song.start_playing()
        else:
            song.stop_playing()
            song.current_song_time = 0.0
    return _song_state(song)


# ---------------------------------------------------------------- tracks

def _meters(track):
    try:
        return [track.output_meter_left, track.output_meter_right]
    except Exception:
        return None


@op("tracks.list")
def tracks_list(song, params):
    out = []
    for track in song.tracks:
        out.append({"name": track.name, "managed": track.name.startswith(PREFIX),
                    "kind": "midi" if track.has_midi_input else "audio",
                    "devices": [{"name": d.name, "class_name": d.class_name} for d in track.devices],
                    "meter": _meters(track)})
    return {"tracks": out}


@op("track.meter")
def track_meter(song, params):
    return {"meter": _meters(find_track(song, params.get("track")))}


@op("track.create")
def track_create(song, params):
    name = params.get("name")
    if not isinstance(name, str) or not name.startswith(PREFIX):
        raise OpError("INVALID_PARAMS", "name must start with %s" % PREFIX)
    if any(t.name == name for t in song.tracks):
        raise OpError("CONFLICT", "A track named '%s' exists" % name)
    if params.get("kind", "midi") == "midi":
        song.create_midi_track(-1)
    else:
        song.create_audio_track(-1)
    song.tracks[len(song.tracks) - 1].name = name
    return {"track": name}


@op("track.duplicate")
def track_duplicate(song, params):
    """Duplicates a managed track (Live copies every device with its saved state, the way it does for a Set on disk) under a managed name."""
    track = find_track(song, params.get("track"))
    name = params.get("name")
    if not isinstance(name, str) or not name.startswith(PREFIX):
        raise OpError("INVALID_PARAMS", "name must start with %s" % PREFIX)
    if any(t.name == name for t in song.tracks):
        raise OpError("CONFLICT", "A track named '%s' exists" % name)
    index = next(i for i, t in enumerate(song.tracks) if t.name == track.name)
    song.duplicate_track(index)
    copy = song.tracks[index + 1]
    copy.name = name
    return {"track": name}


@op("track.delete")
def track_delete(song, params):
    track = find_track(song, params.get("track"))
    name = track.name
    # Track == Track fails in Live 12 (no C++ overload); prefixed names are unique, see track_create.
    for index, candidate in enumerate(song.tracks):
        if candidate.name == name:
            song.delete_track(index)
            return {"deleted": name}
    raise OpError("NOT_FOUND", "Track vanished")


# ---------------------------------------------------------------- browser

def _browser():
    import Live
    return Live.Application.get_application().browser


def _children(item):
    try:
        return list(item.children)
    except Exception:
        return []


@op("browser.search", multi_tick=True)
def browser_search(song, params):
    """Items whose name contains every word of `query`, breadth first. Plugins live under
    plugins/<VST3 | Audio Units>/..., so path[1] tells the format. `under` (list of folder names below the
    category) narrows the walk, e.g. user_library/Presets/Instruments/Instrument Rack for saved racks."""
    category = params.get("category", "plugins")
    if category not in BROWSER_ROOTS:
        raise OpError("INVALID_PARAMS", "category must be one of %s" % ", ".join(BROWSER_ROOTS))
    terms = str(params.get("query", "")).lower().split()
    limit = int(params.get("limit", 20))
    start = [category]
    root = getattr(_browser(), category)
    for name in params.get("under") or []:  # e.g. ["Presets", "Instruments", "Instrument Rack"]: search only there
        root = next((c for c in _children(root) if c.name == name), None)
        if root is None:
            raise OpError("NOT_FOUND", "No browser folder '%s' under %s" % (name, "/".join(start)))
        start = start + [name]
    queue = [(start, root)]
    found, visited = [], 0
    while queue and len(found) < limit and visited < MAX_NODES:
        path, item = queue.pop(0)
        visited += 1
        if item is not root and item.is_loadable and all(t in item.name.lower() for t in terms):
            found.append({"name": item.name, "path": path, "uri": getattr(item, "uri", "")})
        queue.extend((path + [c.name], c) for c in _children(item))
        if visited % NODES_PER_TICK == 0:
            yield
    return {"items": found, "visited": visited, "complete": not queue}


def _chain(track):
    return [(d.name, d.class_name) for d in track.devices]


@op("browser.load", multi_tick=True)
def browser_load(song, params):
    """Like a double-click in the browser with the track selected; the user's selection is restored."""
    track = find_track(song, params.get("track"))
    path = params.get("path")
    if not isinstance(path, list) or len(path) < 2 or path[0] not in BROWSER_ROOTS:
        raise OpError("INVALID_PARAMS", "path must be a list from a browser.search result")
    item = getattr(_browser(), path[0])
    for depth, name in enumerate(path[1:], 1):
        item = next((c for c in _children(item) if c.name == name), None)
        if item is None:
            raise OpError("NOT_FOUND", "No browser item '%s' under %s" % (name, "/".join(path[:depth])))
    if not item.is_loadable:
        raise OpError("INVALID_PARAMS", "'%s' cannot be loaded" % "/".join(path))
    before = _chain(track)
    view = song.view
    selected = view.selected_track
    view.selected_track = track
    try:
        _browser().load_item(item)
        for _ in range(LOAD_TICKS):
            if _chain(track) != before:
                break
            yield
        else:
            raise OpError("LIVE_ERROR", "Live did not load '%s'" % item.name)
        settled, last = 0, _chain(track)
        while settled < SETTLE_TICKS:
            yield
            now = _chain(track)
            settled, last = (settled + 1, last) if now == last else (0, now)
    finally:
        view.selected_track = selected
    return {"loaded": item.name, "devices": [{"name": n, "class_name": c} for n, c in _chain(track)]}


# ---------------------------------------------------------------- devices

@op("device.params")
def device_params(song, params):
    """What Live's LOM exposes for the device. For VST3/AU this is only what was configured
    ("Konfigurieren"), see docs/live-test.md; `count` tells the test whether SQN's 75 are there."""
    track, device = find_device(song, params)
    plist = list(device.parameters)
    data = {"name": device.name, "class_name": device.class_name, "count": len(plist),
            "parameters": [describe_param(i, p) for i, p in enumerate(plist)]}
    chains = getattr(device, "chains", None)
    if chains:
        data["chains"] = [{"name": ch.name, "devices": [{"name": d.name, "class_name": d.class_name} for d in ch.devices]}
                          for ch in chains]
    for attr in ("presets", "selected_preset_index"):  # newer Live builds list a plugin's own programs
        try:
            data[attr] = list(getattr(device, attr)) if attr == "presets" else getattr(device, attr)
        except Exception:
            pass
    return data


@op("device.param")
def device_param(song, params):
    """Read a parameter by name or index; with `value` (raw, min..max) set it first."""
    track, device = find_device(song, params)
    p = find_param(device, params.get("parameter"))
    if "value" in params:
        value = float(params["value"])
        if not p.min - EPS <= value <= p.max + EPS:
            raise OpError("INVALID_PARAMS", "%s outside %s..%s" % (value, p.min, p.max))
        if not p.is_enabled:
            raise OpError("CONFLICT", "Parameter '%s' is disabled" % p.name)
        p.value = max(p.min, min(p.max, value))
    index = next(i for i, q in enumerate(device.parameters) if q == p)
    return describe_param(index, p)


@op("device.preset")
def device_preset(song, params):
    """Choose a plug-in program the way Live's own preset list does (`index` into device.presets). PluginDevice only."""
    track, device = find_device(song, params)
    names = list(getattr(device, "presets", None) or [])
    index = int(params.get("index", -1))
    if not 0 <= index < len(names):
        raise OpError("NOT_FOUND", "No preset %d on '%s' (Live lists %d)" % (index, device.name, len(names)))
    device.selected_preset_index = index
    return {"selected": index, "name": names[index]}


@op("device.delete_and_undo", multi_tick=True)
def device_delete_and_undo(song, params):
    """Deletes the last device of a managed track and takes exactly that back with Live's undo: Live builds the device again from
    its saved state. One op, so that nothing else can get in between the delete and the undo."""
    track = find_track(song, params.get("track"))
    before = _chain(track)
    if not before:
        raise OpError("NOT_FOUND", "No device on '%s'" % track.name)
    name = track.name
    track.delete_device(len(before) - 1)
    for _ in range(SETTLE_TICKS):
        yield
    if len(list(find_track(song, name).devices)) != len(before) - 1:
        raise OpError("LIVE_ERROR", "Live did not delete the device")
    song.undo()
    for _ in range(LOAD_TICKS):
        if _chain(find_track(song, name)) == before:
            break
        yield
    else:
        raise OpError("LIVE_ERROR", "Undo did not bring the device back")
    for _ in range(SETTLE_TICKS):
        yield
    return {"devices": [{"name": n, "class_name": c} for n, c in before]}


# ---------------------------------------------------------------- clips

@op("clip.create")
def clip_create(song, params):
    track, slot = find_slot(song, params)
    if not track.has_midi_input:
        raise OpError("INVALID_PARAMS", "'%s' is not a MIDI track" % track.name)
    if slot.has_clip:
        slot.delete_clip()
    slot.create_clip(float(params.get("length", 8.0)))
    clip = slot.clip
    clip.looping = bool(params.get("loop", True))
    if params.get("name"):
        clip.name = params["name"]
    notes = params.get("notes") or []
    if notes:
        from Live.Clip import MidiNoteSpecification
        specs = []
        for n in notes:
            pitch = int(n["pitch"])
            if not 0 <= pitch <= 127 or not n["duration"] > 0 or n["start_time"] < 0:
                raise OpError("INVALID_PARAMS", "bad note %r" % (n,))
            specs.append(MidiNoteSpecification(pitch=pitch, start_time=float(n["start_time"]),
                                               duration=float(n["duration"]),
                                               velocity=float(n.get("velocity", 100)),
                                               mute=False, probability=1.0, velocity_deviation=0.0,
                                               release_velocity=64.0))
        clip.add_new_notes(tuple(specs))
    return {"length": clip.length, "notes": len(notes)}


@op("clip.delete")
def clip_delete(song, params):
    track, slot = find_slot(song, params)
    if slot.has_clip:
        slot.delete_clip()
    return {"deleted": True}


@op("clip.get")
def clip_get(song, params):
    track, slot = find_slot(song, params)
    if not slot.has_clip:
        return {"has_clip": False}
    clip = slot.clip
    data = {"has_clip": True, "length": clip.length, "is_playing": clip.is_playing,
            "is_recording": clip.is_recording, "is_audio": clip.is_audio_clip}
    if clip.is_audio_clip:
        data["file_path"] = clip.file_path
    return data


@op("clip.launch")
def clip_launch(song, params):
    track, slot = find_slot(song, params)
    if params.get("action", "fire") == "stop":
        slot.stop()
    elif not slot.has_clip:
        raise OpError("NOT_FOUND", "Slot is empty")
    else:
        slot.fire()
    return {"ok": True}


@op("clip.envelope")
def clip_envelope(song, params):
    """Automation for one device parameter on a session MIDI clip. points: [[beat, fraction 0..1], ...]."""
    track, slot = find_slot(song, params)
    if not slot.has_clip:
        raise OpError("NOT_FOUND", "Slot is empty")
    clip = slot.clip
    _, device = find_device(song, params)
    p = find_param(device, params.get("parameter"))
    points = sorted((float(t), min(1.0, max(0.0, float(v)))) for t, v in params["points"])
    if len(points) < 2:
        raise OpError("INVALID_PARAMS", "need at least two points")
    length = clip.length
    if clip.automation_envelope(p) is not None:
        clip.clear_envelope(p)
    env = clip.create_automation_envelope(p)
    if env is None:
        raise OpError("LIVE_ERROR", "Live did not create an envelope for '%s'" % p.name)
    raw = lambda f: p.min + f * (p.max - p.min)
    mode = "events"
    try:
        for t, v in points:
            env.create_event(max(0.0, t), raw(v))
    except Exception:  # this Live build has only insert_step: 16th steps along the lines
        mode = "steps"
        t = 0.0
        while t < length - EPS:
            env.insert_step(t, min(0.25, length - t), raw(_interp(points, t)))
            t += 0.25
    return {"mode": mode, "points": len(points)}


@op("clip.envelope_info")
def clip_envelope_info(song, params):
    """Does the clip have automation for the device parameter, and what is its value at the given beats (`times`)?"""
    track, slot = find_slot(song, params)
    if not slot.has_clip:
        raise OpError("NOT_FOUND", "Slot is empty")
    clip = slot.clip
    _, device = find_device(song, params)
    p = find_param(device, params.get("parameter"))
    env = clip.automation_envelope(p)
    if env is None:
        return {"exists": False}
    return {"exists": True, "values": [env.value_at_time(float(t)) for t in params.get("times") or []]}


def _interp(points, t):
    if t <= points[0][0]:
        return points[0][1]
    for (t0, v0), (t1, v1) in zip(points, points[1:]):
        if t <= t1:
            return v0 if t1 - t0 < EPS else v0 + (v1 - v0) * (t - t0) / (t1 - t0)
    return points[-1][1]


# ---------------------------------------------------------------- resampling recording

def _pick(entries, wanted):
    for e in entries:
        if e.display_name == wanted:
            return e
    raise OpError("NOT_FOUND", "No routing '%s'" % wanted, available=[e.display_name for e in entries])


@op("record.resample", multi_tick=True)
def record_resample(song, params):
    """Record `beats` of the master output into a session clip of an audio track (input "Resampling").
    `launch` slots are fired in the same tick, so the first note is not missed. Returns the WAV path."""
    track, slot = find_slot(song, params)
    if track.has_midi_input:
        raise OpError("INVALID_PARAMS", "'%s' is not an audio track" % track.name)
    beats = float(params.get("beats", 8))
    if slot.has_clip:
        slot.delete_clip()
    track.input_routing_type = _pick(track.available_input_routing_types, "Resampling")
    track.current_monitoring_state = MONITOR_OFF
    track.arm = True
    launches = [find_slot(song, l)[1] for l in params.get("launch") or []]
    for s in launches:
        s.fire()
    slot.fire()
    for _ in range(50):
        if slot.has_clip:
            break
        yield
    else:
        raise OpError("LIVE_ERROR", "Recording did not start (is the transport allowed to run?)")
    start = song.current_song_time
    while song.current_song_time - start < beats:
        yield
    slot.stop()
    path = ""
    for _ in range(100):
        clip = slot.clip if slot.has_clip else None
        if clip is not None and not clip.is_recording:
            path = clip.file_path
            if path and os.path.exists(path):
                break
        yield
    else:
        raise OpError("LIVE_ERROR", "Recorded clip has no file yet (path '%s')" % path)
    for s in launches:
        s.stop()
    track.arm = False
    return {"file_path": path, "length": slot.clip.length}
