# SPDX-License-Identifier: AGPL-3.0-only
"""Socket, token and op plumbing against a fake Live (no Live needed)."""
import json
import os
import socket
import stat
import sys
import tempfile
import threading
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from SQN_Test.surface import SqnTestSurface  # noqa: E402
from lt_client import Client, LiveError  # noqa: E402


class FakeTrack(object):
    def __init__(self, midi):
        self.name, self.has_midi_input, self.devices, self.clip_slots = "x", midi, [], []


class FakeParam(object):
    is_quantized, is_enabled = False, True

    def __init__(self, name, value=0.5):
        self.name, self.value, self.min, self.max = name, value, 0.0, 1.0

    def str_for_value(self, v): return "%.2f" % v


class FakeDevice(object):
    def __init__(self, name, class_name, names=(), chains=()):
        self.name, self.class_name, self.chains = name, class_name, list(chains)
        self.parameters = [FakeParam(n) for n in names]


class FakeChain(object):
    def __init__(self, name, devices): self.name, self.devices = name, devices


class FakeItem(object):
    def __init__(self, name, children=(), loadable=False):
        self.name, self.children, self.is_loadable, self.uri = name, list(children), loadable, name


class FakeSong(object):
    def __init__(self):
        self.tempo, self.is_playing, self.record_mode = 100.0, False, False
        self.current_song_time, self.clip_trigger_quantization = 0.0, 4
        self.signature_numerator, self.signature_denominator = 4, 4
        self.tracks = [FakeTrack(True)]
        self.tracks[0].name = "Users own track"

    def start_playing(self): self.is_playing = True
    def stop_playing(self): self.is_playing = False
    def stop_all_clips(self): pass
    def create_midi_track(self, i): self.tracks.append(FakeTrack(True))
    def create_audio_track(self, i): self.tracks.append(FakeTrack(False))
    def delete_track(self, i): del self.tracks[i]


class FakeInstance(object):
    def __init__(self, song): self._song = song
    def song(self): return self._song
    def log_message(self, m): pass
    def show_message(self, m): pass
    def instance_identifier(self): return 1


class BridgeTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        os.environ["SQN_TEST_HOME"], os.environ["SQN_TEST_PORT"] = self.tmp.name, "0"
        self.song = FakeSong()
        self.surface = SqnTestSurface(FakeInstance(self.song))
        self.running = True
        self.pump = threading.Thread(target=self._pump, daemon=True)
        self.pump.start()
        self.client = Client()
        self.client.connect()

    def _pump(self):
        self.surface._main_thread = threading.get_ident()  # this thread plays Live's main thread
        while self.running:
            self.surface.update_display()
            time.sleep(0.01)

    def tearDown(self):
        self.running = False
        self.pump.join()
        self.client.close()
        self.surface.disconnect()
        self.tmp.cleanup()
        del os.environ["SQN_TEST_HOME"], os.environ["SQN_TEST_PORT"]

    @unittest.skipIf(sys.platform.startswith("win"), "no POSIX modes")
    def test_token_file_is_private_and_removed_on_exit(self):
        path = os.path.join(self.tmp.name, "token.json")
        self.assertEqual(stat.S_IMODE(os.stat(path).st_mode), 0o600)
        self.surface.disconnect()
        self.assertFalse(os.path.exists(path))

    def test_listens_on_loopback_only(self):
        self.assertEqual(self.surface._server._sock.getsockname()[0], "127.0.0.1")

    def test_wrong_token_is_denied(self):
        conf = json.load(open(os.path.join(self.tmp.name, "token.json")))
        s = socket.create_connection(("127.0.0.1", conf["port"]), timeout=3)
        s.sendall(b'{"hello":"wrong"}\n')
        self.assertIn(b"denied", s.recv(4096))
        s.close()

    def test_no_request_before_hello(self):
        conf = json.load(open(os.path.join(self.tmp.name, "token.json")))
        s = socket.create_connection(("127.0.0.1", conf["port"]), timeout=3)
        s.sendall(b'{"id":1,"op":"song.get"}\n')
        self.assertIn(b"denied", s.recv(4096))
        s.close()

    def test_song_get_set(self):
        self.client.call("song.set", {"tempo": 120, "quantization": 0, "play": True})
        got = self.client.call("song.get")
        self.assertEqual((got["tempo"], got["quantization"], got["is_playing"]), (120.0, 0, True))

    def test_tracks_only_with_prefix(self):
        self.client.call("track.create", {"name": "SQN_TEST_a", "kind": "audio"})
        self.assertEqual(self.song.tracks[-1].name, "SQN_TEST_a")
        self.assertFalse(self.song.tracks[-1].has_midi_input)
        with self.assertRaises(LiveError):
            self.client.call("track.create", {"name": "Bass"})
        with self.assertRaises(LiveError):  # the user's own track is off limits
            self.client.call("track.delete", {"track": "Users own track"})
        self.client.call("track.delete", {"track": "SQN_TEST_a"})
        self.assertEqual(len(self.song.tracks), 1)
        listed = self.client.call("tracks.list")["tracks"]
        self.assertEqual([t["managed"] for t in listed], [False])

    def _rack_track(self):
        self.client.call("track.create", {"name": "SQN_TEST_r", "kind": "midi"})
        inner = FakeDevice("Sine Qua Non", "PluginDevice", ("Device On", "Master", "m1", "k1"))
        rack = FakeDevice("SQN Test VST3", "InstrumentGroupDevice", ("Macro 1",), [FakeChain("Chain", [inner])])
        self.song.tracks[-1].devices = [rack]
        return inner

    def test_device_inside_rack(self):
        inner = self._rack_track()
        base = {"track": "SQN_TEST_r", "device": 0, "chain": 0, "inner": 0}
        got = self.client.call("device.params", base)
        self.assertEqual((got["name"], got["count"]), ("Sine Qua Non", 4))
        got = self.client.call("device.param", dict(base, parameter="k1", value=0.25))
        self.assertEqual(got["value"], 0.25)
        self.assertEqual(inner.parameters[3].value, 0.25)
        outer = self.client.call("device.params", {"track": "SQN_TEST_r", "device": 0})  # without chain: the rack
        self.assertEqual(outer["name"], "SQN Test VST3")
        self.assertEqual(outer["chains"][0]["devices"][0]["name"], "Sine Qua Non")
        for bad in ({"chain": 1}, {"chain": 0, "inner": 3}):
            with self.assertRaises(LiveError) as ctx:
                self.client.call("device.params", dict(base, **bad))
            self.assertIn("NOT_FOUND", str(ctx.exception))
        self.song.tracks[-1].devices = [inner]  # a bare plugin has no chains
        with self.assertRaises(LiveError):
            self.client.call("device.params", base)

    def test_browser_search_under_folder(self):
        from SQN_Test import ops
        rack_dir = FakeItem("Instrument Rack", [FakeItem("SQN Test VST3.adg", loadable=True),
                                                FakeItem("SQN Test AU.adg", loadable=True)])
        tree = FakeItem("user_library", [FakeItem("Presets", [FakeItem("Instruments", [rack_dir])]),
                                         FakeItem("Samples", [FakeItem("sqn test au.wav", loadable=True)])])
        browser = type("B", (), {"user_library": tree, "plugins": FakeItem("plugins")})()
        real, ops._browser = ops._browser, lambda: browser
        try:
            under = ["Presets", "Instruments", "Instrument Rack"]
            hits = self.client.call("browser.search", {"category": "user_library", "query": "sqn test au",
                                                      "under": under})["items"]
            self.assertEqual([h["path"] for h in hits],
                             [["user_library"] + under + ["SQN Test AU.adg"]])
            everywhere = self.client.call("browser.search", {"category": "user_library", "query": "sqn test au"})["items"]
            self.assertEqual(len(everywhere), 2)
            with self.assertRaises(LiveError):
                self.client.call("browser.search", {"category": "user_library", "query": "x", "under": ["Nope"]})
        finally:
            ops._browser = real

    def test_unknown_op_and_bad_params(self):
        with self.assertRaises(LiveError) as ctx:
            self.client.call("nope")
        self.assertIn("UNKNOWN_OP", str(ctx.exception))
        with self.assertRaises(LiveError):
            self.client.call("song.set", {"tempo": "fast"})

    def test_overlapping_requests_are_matched_by_id(self):
        a = self.client.send("song.get")
        b = self.client.send("health")
        self.assertIn("ops", self.client.wait(b))
        self.assertIn("tempo", self.client.wait(a))


if __name__ == "__main__":
    unittest.main()
