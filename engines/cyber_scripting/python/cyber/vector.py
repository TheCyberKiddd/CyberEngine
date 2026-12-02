"""Vector: a 3D vector for positions, directions and velocities.

Engine space follows Blender: +X right, +Y forward, +Z up, metres.
"""

import math


class Vector:
    """A 3D vector. Supports + - with vectors, * / with numbers, and -v."""

    __slots__ = ("x", "y", "z")

    def __init__(self, x=0.0, y=0.0, z=0.0):
        self.x = float(x)
        self.y = float(y)
        self.z = float(z)

    # Arithmetic -----------------------------------------------------------

    def __add__(self, other):
        other = _as_vector(other)
        return Vector(self.x + other.x, self.y + other.y, self.z + other.z)

    __radd__ = __add__

    def __sub__(self, other):
        other = _as_vector(other)
        return Vector(self.x - other.x, self.y - other.y, self.z - other.z)

    def __rsub__(self, other):
        return _as_vector(other) - self

    def __mul__(self, other):
        if isinstance(other, Vector):
            # Component-wise, as Blender's Vector Math "Multiply".
            return Vector(self.x * other.x, self.y * other.y, self.z * other.z)
        return Vector(self.x * other, self.y * other, self.z * other)

    __rmul__ = __mul__

    def __truediv__(self, other):
        if isinstance(other, Vector):
            return Vector(_divide(self.x, other.x), _divide(self.y, other.y), _divide(self.z, other.z))
        return Vector(_divide(self.x, other), _divide(self.y, other), _divide(self.z, other))

    def __neg__(self):
        return Vector(-self.x, -self.y, -self.z)

    def __eq__(self, other):
        return isinstance(other, Vector) and (self.x, self.y, self.z) == (other.x, other.y, other.z)

    def __hash__(self):
        return hash((self.x, self.y, self.z))

    def __iter__(self):
        yield self.x
        yield self.y
        yield self.z

    def __repr__(self):
        return f"vector({_short(self.x)}, {_short(self.y)}, {_short(self.z)})"

    # Geometry -------------------------------------------------------------

    @property
    def length(self):
        return math.sqrt(self.x * self.x + self.y * self.y + self.z * self.z)

    def normalized(self):
        size = self.length
        return Vector() if size == 0.0 else self / size

    def dot(self, other):
        other = _as_vector(other)
        return self.x * other.x + self.y * other.y + self.z * other.z

    def cross(self, other):
        other = _as_vector(other)
        return Vector(self.y * other.z - self.z * other.y,
                      self.z * other.x - self.x * other.z,
                      self.x * other.y - self.y * other.x)


def _divide(a, b):
    # Like Blender's math nodes: dividing by zero gives zero, not an error.
    return 0.0 if b == 0 else a / b


def _as_vector(value):
    if isinstance(value, Vector):
        return value
    if isinstance(value, (int, float)):
        return Vector(value, value, value)
    x, y, z = value
    return Vector(x, y, z)


def _short(value):
    text = repr(float(value))
    return text[:-2] if text.endswith(".0") else text
