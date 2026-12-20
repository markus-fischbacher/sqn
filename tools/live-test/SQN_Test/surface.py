# SPDX-License-Identifier: AGPL-3.0-only
# Derived from MidiBakery (same author).
"""Control surface object Live talks to, and the main-thread executor.

Live calls update_display() on its main thread about every 100 ms. That is the only place the Live
Object Model is touched: queued jobs run there within a small time budget, so Live never blocks.
"""

import inspect
import threading
import time
import traceback

from . import ops
from .server import BridgeServer, error

TICK_BUDGET_SECONDS = 0.03


class SqnTestSurface(object):
    def __init__(self, c_instance):
        self._c_instance = c_instance
        self._main_thread = threading.get_ident()
        self._continuations = []  # (job, generator) of multi_tick ops, advanced once per tick
        try:
            import Live
            app = Live.Application.get_application()
            version = (app.get_major_version(), app.get_minor_version(), app.get_bugfix_version())
        except Exception:
            version = (0, 0, 0)
        self._server = BridgeServer(version, self.log)
        try:
            self._server.start()
            self.show_message("SQN_Test ready on port %d" % self._server.port)
        except Exception as exc:
            self.log("could not start: %s" % exc)
            self.show_message("SQN_Test: could not start (%s)" % exc)

    def update_display(self):
        for job, steps in list(self._continuations):
            self._advance(job, steps)
        started = time.monotonic()
        while time.monotonic() - started < TICK_BUDGET_SECONDS:
            try:
                job = self._server.jobs.get_nowait()
            except Exception:
                return
            self._run(job)

    def _run(self, job):
        if not job.client.alive:
            return
        if time.monotonic() > job.deadline:
            job.client.fail(job.id, error("TIMEOUT", "Request expired before Live could run it"))
            return
        handler = ops.OPS.get(job.op)
        if handler is None:
            job.client.fail(job.id, error("UNKNOWN_OP", "Unknown op '%s'" % job.op))
            return
        assert threading.get_ident() == self._main_thread, "LOM access off Live's main thread"
        try:
            result = handler(self._c_instance.song(), job.params)  # fresh each time: a Set load swaps the song
        except Exception as exc:
            self._fail(job, exc)
            return
        if inspect.isgenerator(result):
            self._continuations.append((job, result))
            self._advance(job, result)
        else:
            job.client.reply(job.id, result)

    def _advance(self, job, steps):
        if not job.client.alive or time.monotonic() > job.deadline:
            self._continuations.remove((job, steps))
            steps.close()
            job.client.fail(job.id, error("TIMEOUT", "'%s' did not finish in time" % job.op))
            return
        try:
            next(steps)
        except StopIteration as done:
            self._continuations.remove((job, steps))
            job.client.reply(job.id, done.value)
        except Exception as exc:
            self._continuations.remove((job, steps))
            self._fail(job, exc)

    def _fail(self, job, exc):
        if isinstance(exc, ops.OpError):
            job.client.fail(job.id, error(exc.code, exc.message, **exc.details))
        else:
            self.log("op %s failed:\n%s" % (job.op, traceback.format_exc()))
            job.client.fail(job.id, error("LIVE_ERROR", str(exc) or exc.__class__.__name__, op=job.op))

    # ---- interface Live expects from a control surface

    def disconnect(self):
        self._server.stop()

    def log(self, message):
        self._c_instance.log_message("SQN_Test: " + str(message))

    def show_message(self, message):
        self._c_instance.show_message(str(message))

    def connect_script_instances(self, instanciated_scripts):
        pass

    def refresh_state(self):
        pass

    def build_midi_map(self, midi_map_handle):
        pass

    def receive_midi(self, midi_bytes):
        pass

    def port_settings_changed(self):
        pass

    def suggest_input_port(self):
        return ""

    def suggest_output_port(self):
        return ""

    def suggest_map_mode(self, cc_no, channel):
        return -1

    def suggest_needs_takeover(self, cc_no, channel):
        return True

    def supports_pad_translation(self):
        return False

    def can_lock_to_devices(self):
        return False

    def lock_to_device(self, device):
        pass

    def unlock_from_device(self, device):
        pass

    def toggle_lock(self):
        pass

    def restore_bank(self, bank_index):
        pass

    def instance_identifier(self):
        return self._c_instance.instance_identifier()
