# SPDX-License-Identifier: AGPL-3.0-only
import math
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import wav_analysis as wa  # noqa: E402

RATE = 44100


def sine(n=RATE, amp=0.5, freq=220.0):
    return [amp * math.sin(2 * math.pi * freq * i / RATE) for i in range(n)]


def write_wav(path, channels, kind):
    n = len(channels[0])
    inter = [channels[c][i] for i in range(n) for c in range(len(channels))]
    if kind == "f32":
        tag, bits, body = 3, 32, struct.pack("<%df" % len(inter), *inter)
    elif kind == "i16":
        tag, bits, body = 1, 16, struct.pack("<%dh" % len(inter), *[int(v * 32767) for v in inter])
    else:  # i24
        tag, bits = 1, 24
        body = b"".join(int(v * 8388607).to_bytes(3, "little", signed=True) for v in inter)
    ch = len(channels)
    fmt = struct.pack("<HHIIHH", tag, ch, RATE, RATE * ch * bits // 8, ch * bits // 8, bits)
    with open(path, "wb") as fh:
        fh.write(b"RIFF" + struct.pack("<I", 36 + len(body)) + b"WAVE" + b"fmt " + struct.pack("<I", 16) + fmt
                 + b"data" + struct.pack("<I", len(body)) + body)


class WavTests(unittest.TestCase):
    def roundtrip(self, kind, channels):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "a.wav")
            write_wav(p, channels, kind)
            return wa.read_wav(p)

    def test_formats_read_back(self):
        for kind in ("f32", "i16", "i24"):
            rate, ch, data = self.roundtrip(kind, [sine(2000), sine(2000, 0.25)])
            self.assertEqual((rate, ch, len(data[0])), (RATE, 2, 2000))
            self.assertAlmostEqual(max(data[0]), 0.5, delta=0.01)
            self.assertAlmostEqual(max(data[1]), 0.25, delta=0.01)

    def test_clean_tone_is_fine(self):
        s = wa.analyze([sine(), sine()])
        self.assertAlmostEqual(s["peak_dbfs"], -6.02, delta=0.05)
        self.assertLess(s["click_ratio"], 3)
        self.assertEqual(wa.problems(s), [])

    def test_silence(self):
        self.assertTrue(any("still" in p for p in wa.problems(wa.analyze([[0.0] * 5000]))))

    def test_nan(self):
        x = sine()
        x[100] = float("nan")
        s = wa.analyze([x])
        self.assertTrue(s["has_nan"])
        self.assertTrue(wa.problems(s))

    def test_too_loud(self):
        self.assertTrue(any("Spitze" in p for p in wa.problems(wa.analyze([sine(amp=0.99)]))))
        self.assertEqual(wa.problems(wa.analyze([sine(amp=0.88)])), [])  # -1.1 dBFS, inside the margin

    def test_click_is_found(self):
        x = sine()
        for i in range(20000, 44100):  # a dropped chunk: the waveform jumps
            x[i] = x[i] * 0.2 + 0.2
        self.assertTrue(any("Knacken" in p for p in wa.problems(wa.analyze([x]))))

    def test_halves_show_a_fade(self):
        x = [v * (1 - i / RATE) for i, v in enumerate(sine())]
        a, b = wa.analyze([x])["rms_halves_db"]
        self.assertGreater(a - b, 6)

    def test_rejects_non_wav(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "x.wav")
            open(p, "wb").write(b"nope" * 10)
            with self.assertRaises(ValueError):
                wa.read_wav(p)


if __name__ == "__main__":
    unittest.main()
