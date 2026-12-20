# SPDX-License-Identifier: AGPL-3.0-only
"""Client for the SQN_Test Remote Script: token file -> 127.0.0.1 socket -> line-delimited JSON."""

import json
import os
import socket
import time


def token_file():
    override = os.environ.get("SQN_TEST_HOME")
    if override:
        return os.path.join(override, "token.json")
    return os.path.expanduser("~/Library/Application Support/SQN_Test/token.json")


class LiveError(Exception):
    def __init__(self, error):
        Exception.__init__(self, "%s: %s" % (error.get("code"), error.get("message")))
        self.error = error


class Client(object):
    def __init__(self, path=None):
        self.path = path or token_file()
        self.sock = None
        self.buffer = b""
        self.pending = {}
        self.next_id = 1
        self.info = None

    def connect(self, wait=0.0):
        """Read the token and say hello; retry for `wait` seconds (Live may still be starting or reloading a Set)."""
        end, last = time.monotonic() + wait, None
        while True:
            try:
                return self._connect_once()
            except (OSError, ValueError, KeyError) as exc:
                last = exc
            if time.monotonic() >= end:
                raise ConnectionError("cannot reach SQN_Test (%s). Is the Remote Script enabled in Live?" % last)
            time.sleep(1.0)

    def _connect_once(self):
        with open(self.path) as fh:
            conf = json.load(fh)
        self.close()
        self.sock = socket.create_connection(("127.0.0.1", int(conf["port"])), timeout=5)
        self.sock.settimeout(None)
        self.buffer, self.pending = b"", {}
        self._write({"hello": conf["token"]})
        reply = self._read_line()
        if reply.get("hello") != "ok":
            raise ValueError("hello denied: %s" % reply)
        self.info = reply
        return reply

    def close(self):
        if self.sock is not None:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def _write(self, message):
        self.sock.sendall((json.dumps(message) + "\n").encode("utf-8"))

    def _read_line(self, timeout=None):
        self.sock.settimeout(timeout)
        while b"\n" not in self.buffer:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise ConnectionError("connection closed by Live")
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\n", 1)
        return json.loads(line.decode("utf-8"))

    def send(self, op, params=None, timeout=10.0):
        """Fire a request and return its id; collect the answer with wait(). Lets a long op run while others are asked."""
        req_id = self.next_id
        self.next_id += 1
        self._write({"id": req_id, "op": op, "params": params or {}, "timeout": timeout})
        return req_id

    def wait(self, req_id, timeout=30.0):
        end = time.monotonic() + timeout
        while req_id not in self.pending:
            left = end - time.monotonic()
            if left <= 0:
                raise TimeoutError("no answer for request %d" % req_id)
            try:
                msg = self._read_line(left)
            except socket.timeout:
                raise TimeoutError("no answer for request %d" % req_id)
            self.pending[msg.get("id")] = msg
        msg = self.pending.pop(req_id)
        if not msg.get("ok"):
            raise LiveError(msg.get("error") or {})
        return msg["result"]

    def call(self, op, params=None, timeout=10.0):
        return self.wait(self.send(op, params, timeout), timeout + 5.0)
