"""Cyber Engine's Python: everything a Flow uses.

    from cyber import *

    speed = 5.0

    @on_key_held("W")
    def walk():
        move(forward() * speed)

Every function here is also a node in the Flow editor (ADR 0022).
"""

from .library import *  # noqa: F401,F403
from .library import __all__  # noqa: F401
