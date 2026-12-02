"""The Flow node library, version 1.

Every function here is both a node and a Python function (ADR 0022). The
object a Flow belongs to is implicit: move() moves that object.
"""

import builtins
import math as _math
import random as _random

from . import _engine
from . import runtime as _runtime
from .nodes import REGISTRY as _REGISTRY
from .nodes import Key, Object, Socket, event, node, register_builtin
from .vector import Vector

# ---------------------------------------------------------------------------
# Events


def _event_decorator(type, *arguments):
    def mark(function):
        _runtime.register_handler(type, arguments, function)
        return function

    return mark


def _bare_or_called(type, value):
    # @on_start and @on_start() both work.
    if callable(value):
        return _event_decorator(type)(value)
    return _event_decorator(type)


@event(description="Runs once when the game starts.")
def on_start(function=None):
    return _bare_or_called("on_start", function)


@event(description="Runs every frame. delta_time() is the frame's length in seconds.")
def on_update(function=None):
    return _bare_or_called("on_update", function)


@event(description="Runs once when the key goes down.")
def on_key_pressed(key: Key = Key("W")):
    return _event_decorator("on_key_pressed", key)


@event(description="Runs every frame while the key is held.")
def on_key_held(key: Key = Key("W")):
    return _event_decorator("on_key_held", key)


@event(description="Runs once when the key is let go.")
def on_key_released(key: Key = Key("W")):
    return _event_decorator("on_key_released", key)


@event(outputs=(("dx", "float"), ("dy", "float")),
       description="Runs when the mouse moves; dx and dy are how far, in pixels.")
def on_mouse_move(function=None):
    return _bare_or_called("on_mouse_move", function)


@event(outputs=(("other", "object"),), description="Runs when this object touches another one.")
def on_collision(function=None):
    return _bare_or_called("on_collision", function)


# on_start and friends take the decorated function itself, which is not a
# socket.
for _name in ("on_start", "on_update", "on_mouse_move", "on_collision"):
    _REGISTRY[_name].inputs = []

# ---------------------------------------------------------------------------
# This object


def _me():
    return _engine.context.object_id


@node("Object")
def position() -> Vector:
    """Where this object is."""
    return Vector(*_engine.current().position(_me()))


@node("Object")
def set_position(position: Vector = Vector()):
    """Puts this object at a position (no collision check)."""
    _engine.current().set_position(_me(), position.x, position.y, position.z)


@node("Object")
def rotation() -> Vector:
    """This object's rotation in degrees (X, Y, Z)."""
    return Vector(*_engine.current().rotation(_me()))


@node("Object")
def set_rotation(rotation: Vector = Vector()):
    """Sets this object's rotation in degrees."""
    _engine.current().set_rotation(_me(), rotation.x, rotation.y, rotation.z)


@node("Object")
def move(velocity: Vector = Vector(0, 1, 0)):
    """Moves this object at a velocity in metres per second, sliding along
    walls and stepping up stairs. The frame time is applied for you."""
    _engine.current().move(_me(), velocity.x, velocity.y, velocity.z)


@node("Object")
def jump(height: float = 1.0):
    """Jumps this object to a height in metres, when it stands on something."""
    _engine.current().jump(_me(), float(height))


@node("Object")
def on_ground() -> bool:
    """True while this object stands on something."""
    return bool(_engine.current().on_ground(_me()))


@node("Object")
def forward() -> Vector:
    """The way this object faces, flat on the ground (length 1)."""
    return Vector(*_engine.current().forward(_me()))


@node("Object")
def right() -> Vector:
    """This object's right, flat on the ground (length 1)."""
    return Vector(*_engine.current().right(_me()))


@node("Object")
def up() -> Vector:
    """Straight up (0, 0, 1)."""
    return Vector(0.0, 0.0, 1.0)


# ---------------------------------------------------------------------------
# Camera


@node("Camera")
def look(yaw: float = 0.0, pitch: float = 0.0):
    """Turns this object's view: yaw left/right and pitch up/down, in degrees."""
    _engine.current().look(_me(), float(yaw), float(pitch))


@node("Camera")
def look_direction() -> Vector:
    """The way this object's view points (length 1), up and down included."""
    return Vector(*_engine.current().look_direction(_me()))


# ---------------------------------------------------------------------------
# Input


@node("Input")
def key_down(key: Key = Key("W")) -> bool:
    """True while the key is held."""
    return bool(_engine.current().key_down(str(key)))


@node("Input")
def mouse_delta() -> Vector:
    """How far the mouse moved this frame, in pixels (x right, y down)."""
    dx, dy = _engine.current().mouse_delta()
    return Vector(dx, dy, 0.0)


# ---------------------------------------------------------------------------
# Time


@node("Time")
def delta_time() -> float:
    """The length of this frame in seconds."""
    return float(_engine.current().delta_time())


@node("Time")
def time() -> float:
    """Seconds since the game started."""
    return float(_engine.current().time())


# ---------------------------------------------------------------------------
# Math


@node("Math")
def vector(x: float = 0.0, y: float = 0.0, z: float = 0.0) -> Vector:
    """A vector from three numbers."""
    return Vector(x, y, z)


@node("Math")
def length(vector: Vector = Vector()) -> float:
    """How long a vector is."""
    return vector.length


@node("Math")
def normalize(vector: Vector = Vector()) -> Vector:
    """The vector made length 1 (zero stays zero)."""
    return vector.normalized()


@node("Math")
def dot(a: Vector = Vector(), b: Vector = Vector()) -> float:
    """The dot product of two vectors."""
    return a.dot(b)


@node("Math")
def cross(a: Vector = Vector(), b: Vector = Vector()) -> Vector:
    """The cross product of two vectors."""
    return a.cross(b)


@node("Math")
def clamp(value: float = 0.0, minimum: float = 0.0, maximum: float = 1.0) -> float:
    """The value kept between minimum and maximum."""
    return builtins.max(minimum, builtins.min(maximum, value))


@node("Math")
def lerp(a=0.0, b=1.0, t: float = 0.5):
    """Blends from a (t = 0) to b (t = 1): numbers or vectors."""
    return a + (b - a) * t


@node("Math")
def sin(angle: float = 0.0) -> float:
    """Sine of an angle in degrees."""
    return _math.sin(_math.radians(angle))


@node("Math")
def cos(angle: float = 0.0) -> float:
    """Cosine of an angle in degrees."""
    return _math.cos(_math.radians(angle))


@node("Math")
def sqrt(value: float = 0.0) -> float:
    """Square root (0 for negative values)."""
    return _math.sqrt(value) if value > 0.0 else 0.0


@node("Math")
def random(minimum: float = 0.0, maximum: float = 1.0) -> float:
    """A random number between minimum and maximum."""
    return _random.uniform(minimum, maximum)


register_builtin(builtins.abs, "abs", "Math", "Absolute", [Socket("value", "any", 0.0, True)],
                 [Socket("value", "any")], description="The value without its sign.")
register_builtin(builtins.min, "min", "Math", "Minimum",
                 [Socket("a", "any", 0.0, True), Socket("b", "any", 0.0, True)], [Socket("value", "any")],
                 description="The smaller value.")
register_builtin(builtins.max, "max", "Math", "Maximum",
                 [Socket("a", "any", 0.0, True), Socket("b", "any", 0.0, True)], [Socket("value", "any")],
                 description="The larger value.")
register_builtin(builtins.round, "round", "Math", "Round", [Socket("value", "float", 0.0, True)],
                 [Socket("value", "int")], description="The nearest whole number.")

# ---------------------------------------------------------------------------
# Debug

register_builtin(builtins.print, "print", "Debug", "Print", [Socket("value", "any", "", True)], [],
                 kind="action", description="Writes the value to the Log.")


__all__ = [
    "Vector", "Key", "Object",
    "on_start", "on_update", "on_key_pressed", "on_key_held", "on_key_released", "on_mouse_move", "on_collision",
    "position", "set_position", "rotation", "set_rotation", "move", "jump", "on_ground", "forward", "right", "up",
    "look", "look_direction", "key_down", "mouse_delta", "delta_time", "time",
    "vector", "length", "normalize", "dot", "cross", "clamp", "lerp", "sin", "cos", "sqrt", "random",
]
