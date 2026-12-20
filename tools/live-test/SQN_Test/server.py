# SPDX-License-Identifier: AGPL-3.0-only
# Derived from MidiBakery (same author).
"""Socket side of SQN_Test. Never touches the Live Object Model.

127.0.0.1 only, one token (written 0600 to the config dir at start), line-delimited JSON.
Reader threads put requests on a queue that Live's main thread drains (see surface.py);
replies go through a per-client outbox so the main thread never blocks on a socket.
"""

import hmac
import json
import os
import queue
import secrets
import socket
import sys
import threading
import time

PROTOCOL_VERSION = 1
SCRIPT_VERSION = "0.1.0"
DEFAULT_PORT = 47691
MAX_CLIENTS = 4
MAX_PENDING_JOBS = 256
MAX_LINE_BYTES = 4 * 1024 * 1024
DEFAULT_TIMEOUT = 5.0
MAX_TIMEOUT = 120.0


def config_dir():
    override = os.environ.get("SQN_TEST_HOME")
    if override:
        return override
    if sys.platform == "darwin":
        return os.path.expanduser("~/Library/Application Support/SQN_Test")
    if sys.platform.startswith("win"):
        return os.path.join(os.environ.get("APPDATA", os.path.expanduser("~")), "SQN_Test")
    return os.path.expanduser("~/.config/sqn_test")


def token_path():
    return os.path.join(config_dir(), "token.json")


def encode(obj):
    return (json.dumps(obj, separators=(",", ":"), default=_default) + "\n").encode("utf-8")


def _default(value):
    # Live returns tuple-like vectors and its own number types.
    try:
        return list(value)
    except TypeError:
        pass
    try:
        return float(value)
    except (TypeError, ValueError):
        return str(value)


def error(code, message, **details):
    err = {"code": code, "message": message}
    if details:
        err["details"] = details
    return err


class Job(object):
    __slots__ = ("client", "id", "op", "params", "deadline")

    def __init__(self, client, req_id, op, params, deadline):
        self.client = client
        self.id = req_id
        self.op = op
        self.params = params
        self.deadline = deadline


class Client(object):
    def __init__(self, server, sock):
        self.server = server
        self.sock = sock
        self.outbox = queue.Queue()
        self.authenticated = False
        self.alive = True

    def start(self):
        for target in (self._read_loop, self._write_loop):
            thread = threading.Thread(target=target, name="SQN_Test-client")
            thread.daemon = True
            thread.start()

    def send(self, message):
        if self.alive:
            self.outbox.put(message)

    def reply(self, req_id, result):
        self.send({"id": req_id, "ok": True, "result": result})

    def fail(self, req_id, err):
        self.send({"id": req_id, "ok": False, "error": err})

    def close(self):
        if not self.alive:
            return
        self.alive = False
        self.outbox.put(None)  # the writer flushes queued replies, then closes the socket
        self.server.forget(self)

    def _shutdown_socket(self):
        for call in (lambda: self.sock.shutdown(socket.SHUT_RDWR), self.sock.close):
            try:
                call()
            except OSError:
                pass

    def _write_loop(self):
        while True:
            message = self.outbox.get()
            if message is None:
                self._shutdown_socket()
                return
            try:
                self.sock.sendall(encode(message))
            except OSError:
                self.alive = False
                self.server.forget(self)
                self._shutdown_socket()
                return

    def _read_loop(self):
        buffer = b""
        try:
            while self.alive:
                chunk = self.sock.recv(65536)
                if not chunk:
                    break
                buffer += chunk
                while b"\n" in buffer:
                    line, buffer = buffer.split(b"\n", 1)
                    if line.strip():
                        self._handle_line(line)
                if len(buffer) > MAX_LINE_BYTES:
                    self.send({"ok": False, "error": error("BAD_REQUEST", "Line too long")})
                    break
        except OSError:
            pass
        finally:
            self.close()

    def _handle_line(self, line):
        try:
            message = json.loads(line.decode("utf-8"))
        except ValueError:
            self.send({"ok": False, "error": error("BAD_REQUEST", "Invalid JSON")})
            return
        if not isinstance(message, dict):
            self.send({"ok": False, "error": error("BAD_REQUEST", "Expected an object")})
            return
        if not self.authenticated:
            token = message.get("hello")
            if isinstance(token, str) and hmac.compare_digest(token, self.server.token):
                self.authenticated = True
                self.send({"hello": "ok", "protocol": PROTOCOL_VERSION, "script": SCRIPT_VERSION,
                           "live": list(self.server.live_version)})
            else:
                self.send({"hello": "denied", "error": error("UNAUTHORIZED", "Bad or missing token")})
                self.close()
            return
        req_id, op = message.get("id"), message.get("op")
        if not isinstance(op, str) or req_id is None:
            self.fail(req_id, error("BAD_REQUEST", "Request needs 'id' and 'op'"))
            return
        timeout = message.get("timeout", DEFAULT_TIMEOUT)
        if not isinstance(timeout, (int, float)) or isinstance(timeout, bool):
            timeout = DEFAULT_TIMEOUT
        timeout = max(0.1, min(float(timeout), MAX_TIMEOUT))
        params = message.get("params") or {}
        if not isinstance(params, dict):
            self.fail(req_id, error("INVALID_PARAMS", "params must be an object"))
            return
        try:
            self.server.jobs.put_nowait(Job(self, req_id, op, params, time.monotonic() + timeout))
        except queue.Full:
            self.fail(req_id, error("CONFLICT", "Script is busy, retry shortly"))


class BridgeServer(object):
    def __init__(self, live_version, log):
        self.live_version = live_version
        self.log = log
        self.jobs = queue.Queue(maxsize=MAX_PENDING_JOBS)
        self.token = secrets.token_urlsafe(32)
        self._clients = []
        self._lock = threading.Lock()
        self._sock = None
        self._running = False
        self.port = None

    def start(self, port=None):
        if port is None:
            port = int(os.environ.get("SQN_TEST_PORT", DEFAULT_PORT))
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind(("127.0.0.1", port))  # never anything but loopback
        sock.listen(MAX_CLIENTS)
        sock.settimeout(0.5)
        self._sock = sock
        self.port = sock.getsockname()[1]
        self._running = True
        self._write_token_file()
        thread = threading.Thread(target=self._accept_loop, name="SQN_Test-accept")
        thread.daemon = True
        thread.start()
        self.log("listening on 127.0.0.1:%d" % self.port)

    def stop(self):
        self._running = False
        with self._lock:
            clients = list(self._clients)
        for client in clients:
            client.close()
        if self._sock is not None:
            try:
                self._sock.close()
            except OSError:
                pass
        self._remove_token_file()

    def forget(self, client):
        with self._lock:
            if client in self._clients:
                self._clients.remove(client)

    def _accept_loop(self):
        while self._running:
            try:
                conn, _ = self._sock.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            with self._lock:
                if len(self._clients) >= MAX_CLIENTS:
                    conn.close()
                    continue
                client = Client(self, conn)
                self._clients.append(client)
            conn.settimeout(None)
            client.start()

    def _write_token_file(self):
        directory = config_dir()
        if not os.path.isdir(directory):
            os.makedirs(directory)
        path = token_path()
        tmp = path + ".tmp"
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w") as fh:
            json.dump({"port": self.port, "token": self.token, "pid": os.getpid(),
                       "protocol": PROTOCOL_VERSION, "script": SCRIPT_VERSION}, fh)
        os.replace(tmp, path)

    def _remove_token_file(self):
        try:
            with open(token_path(), "r") as fh:
                if json.load(fh).get("token") != self.token:
                    return  # a newer instance owns it now
            os.remove(token_path())
        except (OSError, ValueError):
            pass
