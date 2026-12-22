# SPDX-License-Identifier: AGPL-3.0-only
"""Client of the plug-in's dev mailbox (src/plugin/DevMailbox.h): one command file per job in <user dir>/dev/commands, the answer in
dev/results. A developer build of the plug-in only (SQN_DEV_TOOLS=ON); the release plug-in has no mailbox. Plain files, no network. Stdlib only."""
import json
import os
import sys
import time
import uuid


class MailboxError(Exception):
    pass


def default_user_dir():
    """The folder the plug-in in Live uses. restart_live.sh starts Live with SQN_USER_DIR=$SQN_LIVETEST_DIR (default ~/Library/Klirrwerk/SQN-livetest, on
    macOS), so that other SQN instances (standalone app, other developer builds) do not answer the mailbox. Otherwise the plug-in's normal folder
    (ui::UserSettings::folder): SQN_USER_DIR, else JUCE userApplicationDataDirectory/Klirrwerk/SQN."""
    env = os.environ.get("SQN_USER_DIR") or os.environ.get("SQN_LIVETEST_DIR")
    if env:
        return env
    if sys.platform == "darwin":
        return os.path.expanduser("~/Library/Klirrwerk/SQN-livetest")
    if sys.platform == "darwin":
        return os.path.expanduser("~/Library/Klirrwerk/SQN")
    if sys.platform.startswith("win"):
        return os.path.join(os.environ.get("APPDATA", ""), "Klirrwerk", "SQN")
    return os.path.expanduser("~/.config/Klirrwerk/SQN")


class Mailbox(object):
    def __init__(self, user_dir=None):
        self.dev = os.path.join(user_dir or default_user_dir(), "dev")
        self.commands = os.path.join(self.dev, "commands")
        self.results = os.path.join(self.dev, "results")

    def open(self):
        """Makes the folder that switches the plug-in's mailbox on; drops answers nobody fetched."""
        os.makedirs(self.commands, exist_ok=True)
        os.makedirs(self.results, exist_ok=True)
        for name in os.listdir(self.results):
            os.remove(os.path.join(self.results, name))

    def call(self, cmd, timeout=10.0, **args):
        """Sends one command, returns the answer's fields; raises MailboxError on {"ok": false} or no answer."""
        job = "%d_%s" % (int(time.time() * 1000), uuid.uuid4().hex[:6])
        body = dict(args, cmd=cmd)
        tmp = os.path.join(self.commands, job + ".tmp")
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(body, f)
        os.rename(tmp, os.path.join(self.commands, job + ".json"))  # the plug-in only reads *.json: no half-written file
        answer = os.path.join(self.results, job + ".json")
        end = time.time() + timeout
        while time.time() < end:
            if os.path.isfile(answer):
                with open(answer, encoding="utf-8") as f:
                    data = json.load(f)
                os.remove(answer)
                if not data.get("ok"):
                    raise MailboxError("%s: %s" % (cmd, data.get("error")))
                return data
            time.sleep(0.05)
        try:
            os.remove(os.path.join(self.commands, job + ".json"))
        except OSError:
            pass
        raise MailboxError("%s: no answer in %.0f s (no developer build of SQN loaded, or no instance)" % (cmd, timeout))
