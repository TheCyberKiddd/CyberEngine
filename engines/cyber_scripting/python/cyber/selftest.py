"""Runs the cyber package's tests; the engine's scripting_python test calls
run() in the embedded interpreter, so they are checked exactly as games run
them."""

import io
import os
import unittest


def run():
    """(failures + errors, report text)."""
    here = os.path.dirname(os.path.abspath(__file__))
    top = os.path.dirname(here)
    suite = unittest.defaultTestLoader.discover(os.path.join(here, "tests"), top_level_dir=top)
    stream = io.StringIO()
    result = unittest.TextTestRunner(stream=stream, verbosity=2).run(suite)
    return len(result.failures) + len(result.errors), stream.getvalue()
