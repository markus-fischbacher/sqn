# SPDX-License-Identifier: AGPL-3.0-only
"""Minimal WAV reader (PCM 16/24/32, float 32/64) and the checks the host test applies. Stdlib only."""

import math
import struct

SILENT_DBFS = -70.0
PEAK_LIMIT_DBFS = -1.0  # SQN's limiter ceiling
PEAK_MARGIN_DB = 0.1
CLICK_RATIO_LIMIT = 40.0  # clean tone: ~1.4; a click in a clean tone: >100


def read_wav(path):
    """-> (sample_rate, channels, [floats per channel]); samples scaled to -1..1 (floats unchanged)."""
    with open(path, "rb") as fh:
        data = fh.read()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("not a WAV file: %s" % path)
    pos, fmt, payload = 12, None, None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
            if fmt[0] == 0xFFFE and len(body) >= 26:  # extensible: the real tag is the sub-format's first word
                fmt = (struct.unpack("<H", body[24:26])[0],) + fmt[1:]
        elif cid == b"data":
            payload = body
        pos += 8 + size + (size & 1)
    if fmt is None or payload is None:
        raise ValueError("WAV without fmt or data chunk")
    tag, channels, rate, _, _, bits = fmt
    width = bits // 8
    count = len(payload) // width // channels * channels
    payload = payload[:count * width]
    if tag == 3 and bits in (32, 64):
        flat = struct.unpack("<%d%s" % (count, "f" if bits == 32 else "d"), payload)
    elif tag == 1 and bits == 16:
        flat = [v / 32768.0 for v in struct.unpack("<%dh" % count, payload)]
    elif tag == 1 and bits == 24:
        flat = [int.from_bytes(payload[i:i + 3], "little", signed=True) / 8388608.0 for i in range(0, len(payload), 3)]
    elif tag == 1 and bits == 32:
        flat = [v / 2147483648.0 for v in struct.unpack("<%di" % count, payload)]
    else:
        raise ValueError("unsupported WAV format tag %d, %d bit" % (tag, bits))
    return rate, channels, [list(flat[c::channels]) for c in range(channels)]


def _db(x):
    return 20 * math.log10(x) if x > 0 else -math.inf


def analyze(channels):
    """Numbers for one take. `channels`: list of sample lists."""
    flat = [s for ch in channels for s in ch]
    has_nan = any(math.isnan(s) or math.isinf(s) for s in flat)
    clean = [0.0 if (math.isnan(s) or math.isinf(s)) else s for s in flat]
    peak = max((abs(s) for s in clean), default=0.0)
    rms = math.sqrt(sum(s * s for s in clean) / len(clean)) if clean else 0.0
    mono = [sum(f) / len(channels) for f in zip(*channels)] if channels else []
    return {"samples": len(mono), "has_nan": has_nan, "peak_dbfs": _db(peak), "rms_dbfs": _db(rms),
            "click_ratio": click_ratio(mono), "rms_halves_db": _halves(mono)}


def click_ratio(mono, floor_db=-60.0):
    """max |second difference| / rms of it, over the audible part. A smooth tone gives about 1.4;
    a click (jump, dropped sample) gives a much higher value."""
    floor = 10 ** (floor_db / 20)
    d2 = [mono[i + 1] - 2 * mono[i] + mono[i - 1] for i in range(1, len(mono) - 1)]
    loud = [abs(d) for d, s in zip(d2, mono[1:]) if abs(s) > floor]
    if len(loud) < 100:
        return 0.0
    rms = math.sqrt(sum(d * d for d in loud) / len(loud))
    return max(loud) / rms if rms > 0 else 0.0


def _halves(mono):
    """RMS (dB) of the first and the second half: shows a fade or an automation sweep."""
    half = len(mono) // 2
    out = []
    for part in (mono[:half], mono[half:]):
        out.append(_db(math.sqrt(sum(s * s for s in part) / len(part))) if part else -math.inf)
    return out


def problems(stats, peak_limit=PEAK_LIMIT_DBFS):
    """Why a take is not acceptable (empty list = fine): silent, NaN/inf, too loud, clicks."""
    found = []
    if stats["has_nan"]:
        found.append("NaN/Inf im Signal")
    if stats["peak_dbfs"] < SILENT_DBFS:
        found.append("still (Spitze %.1f dBFS)" % stats["peak_dbfs"])
    if stats["peak_dbfs"] > peak_limit + PEAK_MARGIN_DB:
        found.append("Spitze %.2f dBFS über Grenze %.1f dBFS" % (stats["peak_dbfs"], peak_limit))
    if stats["click_ratio"] > CLICK_RATIO_LIMIT:
        found.append("Knacken verdächtig (Verhältnis %.0f)" % stats["click_ratio"])
    return found


def audible_windows(mono, rate, floor_db=-50.0, window_ms=5.0):
    """(window length in s, [is the window's peak above the floor])."""
    w = max(1, int(rate * window_ms / 1000.0))
    floor = 10 ** (floor_db / 20)
    return w / float(rate), [max(abs(x) for x in mono[i:i + w]) > floor for i in range(0, len(mono) - w + 1, w)]


def sounding(mono, rate, floor_db=-50.0):
    """-> (first audible time, end of the last audible window, longest silent stretch between them), all in s; None if silent.
    The last number is the gap a patch change leaves in a held note."""
    step, on = audible_windows(mono, rate, floor_db)
    if True not in on:
        return None
    first, last = on.index(True), len(on) - 1 - on[::-1].index(True)
    longest = run = 0
    for a in on[first:last + 1]:
        run = 0 if a else run + 1
        longest = max(longest, run)
    return first * step, (last + 1) * step, longest * step


def frequency(mono, rate):
    """Rising zero crossings per second: the pitch of a simple tone (a sine or its octave)."""
    n = sum(1 for a, b in zip(mono, mono[1:]) if a <= 0.0 < b)
    return n * rate / float(len(mono)) if mono else 0.0
