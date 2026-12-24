#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Scans the built plugin bundles for the marker strings of the developer test window (SQN_DEV_TOOLS).

  check_dev_tools_absent.py --expect-absent  BUNDLE...   fail if a marker is found (normal build, CI, releases)
  check_dev_tools_absent.py --expect-present BUNDLE...   fail if no marker is found (build with SQN_DEV_TOOLS=ON; proves the scan works)
"""
import os
import sys

# The test window and the dev mailbox (src/plugin/DevMailbox.cpp, the file mailbox of tools/live-test). Every marker must be in a build with
# SQN_DEV_TOOLS=ON and none in a build without it.
# The last one: the port override of the MCP server (McpLink.cpp).
MARKERS = [b"SQN-DEV-TOOLS-MARKER", b"SQN-DEV-MAILBOX-MARKER", b"SQN_MCP_PORT"]


def scan(bundle):
    found = set()
    for dirpath, _, files in os.walk(bundle):
        if os.sep + "Resources" in dirpath:
            continue
        for name in files:
            path = os.path.join(dirpath, name)
            if os.path.islink(path):
                continue
            with open(path, "rb") as f:
                data = f.read()
            for m in MARKERS:
                if m in data:
                    found.add((m.decode(), path))
    return found


def main():
    args = sys.argv[1:]
    if len(args) < 2 or args[0] not in ("--expect-absent", "--expect-present"):
        sys.exit(__doc__)
    found = set()
    for b in args[1:]:
        if not os.path.isdir(b):
            sys.exit("check_dev_tools_absent: no such bundle " + b)
        found |= scan(b)
    if args[0] == "--expect-absent":
        if found:
            sys.exit("developer test window found in a build without SQN_DEV_TOOLS:\n" + "\n".join("  %s in %s" % f for f in sorted(found)))
        print("no test window markers in the bundles")
    else:
        missing = [m.decode() for m in MARKERS if m.decode() not in {f[0] for f in found}]
        if missing:
            sys.exit("SQN_DEV_TOOLS is ON but these markers are not in the bundles: " + ", ".join(missing))
        print("markers found (expected): %d" % len(found))


main()
