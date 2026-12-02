"""The bridge from Python to the engine.

Inside the engine, the built-in module `_cyber` reaches the game through
FlowHost (C++). Outside it (tests, tools) a stand-in can be installed with
use(). Library functions always go through current().
"""

try:
    import _cyber as _native
except ImportError:  # running outside the engine
    _native = None


class NotInGame(RuntimeError):
    pass


class NativeEngine:
    """Forwards to the engine through the built-in _cyber module."""

    def __getattr__(self, name):
        # Inside the engine _cyber exists, but a game (a FlowHost) is only
        # there while a Flow runs.
        if _native is None or not _native.has_host():
            raise NotInGame(f"{name}() needs a running game")
        return getattr(_native, name)


_current = NativeEngine()


def current():
    return _current


def use(engine):
    """Installs `engine` (an object with the _cyber functions); returns the old one."""
    global _current
    previous = _current
    _current = engine if engine is not None else NativeEngine()
    return previous


class Context:
    """The object whose Flow is running (set by the runtime around each call)."""

    object_id = 0


context = Context()
