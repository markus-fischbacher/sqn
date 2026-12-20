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
