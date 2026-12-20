# SPDX-License-Identifier: AGPL-3.0-only
"""SQN_Test: Live Remote Script that lets tools/live-test/run.py drive Ableton Live for the SQN host tests.

Derived from MidiBakery (same author), slimmed down to what the Phase 1 test protocol needs.
Live loads this package as a Control Surface and calls create_instance().
"""


def create_instance(c_instance):
    from .surface import SqnTestSurface

    return SqnTestSurface(c_instance)
