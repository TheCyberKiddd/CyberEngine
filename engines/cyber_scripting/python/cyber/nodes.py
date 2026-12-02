"""The node registry: one definition gives a Python function and a node.

Mark a function with @node (or @event) and it is a node in the Flow editor
and a function in Python at the same time (ADR 0022). Its sockets come from
its parameters and type hints; defaults are the values of unconnected
inputs. The return hint gives the output socket(s).
"""

import inspect

from .vector import Vector


class Key(str):
    """A keyboard key by name: "W", "Space", "Left Shift", "Mouse Left"..."""


class Object(int):
    """An object in the level, by id."""


# Socket types, as the editor colours them.
SOCKET_TYPES = ("exec", "float", "int", "bool", "vector", "string", "key", "object", "any")

_TYPE_OF_HINT = {
    float: "float",
    int: "int",
    bool: "bool",
    str: "string",
    Vector: "vector",
    Key: "key",
    Object: "object",
}


def socket_type(hint):
    """The socket type for a Python type hint ("any" when unknown)."""
    if hint is inspect.Parameter.empty or hint is None:
        return "any"
    return _TYPE_OF_HINT.get(hint, "any")


class Socket:
    __slots__ = ("name", "type", "default", "has_default")

    def __init__(self, name, type, default=None, has_default=False):
        self.name = name
        self.type = type
        self.default = default
        self.has_default = has_default


class NodeSpec:
    """Everything the editor and the translator know about one node type.

    kind is "event" (starts a chain), "action" (a step in a chain), "pure"
    (computes a value), or one of the built-in kinds: "branch", "math",
    "compare", "boolean", "get", "set", "separate", "code", "code_value".
    """

    def __init__(self, type, label, category, kind, inputs, outputs, description="", python_name=None,
                 function=None):
        self.type = type
        self.label = label
        self.category = category
        self.kind = kind
        self.inputs = inputs
        self.outputs = outputs
        self.description = description
        # The name the function has in Python (a builtin like abs may differ
        # from the node type).
        self.python_name = python_name or type
        self.function = function

    def input(self, name):
        for socket in self.inputs:
            if socket.name == name:
                return socket
        return None


# Every node by type, in registration order (the editor's menu order).
REGISTRY = {}
# Python name -> node type, for the translator.
BY_PYTHON_NAME = {}


def _register(spec):
    if spec.type in REGISTRY:
        raise ValueError(f"node {spec.type!r} is defined twice")
    REGISTRY[spec.type] = spec
    BY_PYTHON_NAME[spec.python_name] = spec.type
    return spec


def _label_of(name):
    return " ".join(word.capitalize() for word in name.strip("_").split("_"))


def _outputs_of(function, outputs):
    if outputs is not None:
        return [Socket(name, type) for name, type in outputs]
    hint = inspect.signature(function).return_annotation
    if hint is inspect.Signature.empty or hint is None:
        return []
    return [Socket("value", socket_type(hint))]


def _inputs_of(function):
    sockets = []
    for parameter in inspect.signature(function).parameters.values():
        has_default = parameter.default is not inspect.Parameter.empty
        sockets.append(Socket(parameter.name, socket_type(parameter.annotation),
                              parameter.default if has_default else None, has_default))
    return sockets


def node(category, label=None, action=None, outputs=None, python_name=None):
    """Marks a function as a node.

    A function that returns nothing is an action (a step in a chain); one
    that returns a value is pure, unless action=True says it changes the
    game (a pure node must not).
    """

    def mark(function):
        node_outputs = _outputs_of(function, outputs)
        kind = "action" if (action if action is not None else not node_outputs) else "pure"
        _register(NodeSpec(function.__name__, label or _label_of(function.__name__), category, kind,
                           _inputs_of(function), node_outputs, inspect.getdoc(function) or "", python_name,
                           function))
        return function

    return mark


def register_builtin(function, type, category, label, inputs, outputs, kind="pure", description=""):
    """Makes a Python builtin (abs, min, print...) a node under its own name."""
    _register(NodeSpec(type, label, category, kind, inputs, outputs, description, function.__name__, function))


class EventSpec(NodeSpec):
    """An event: a decorator that runs the function when something happens.

    Inputs are the decorator's arguments (the key for on_key_held); outputs
    are what the function receives (mouse dx and dy).
    """


def event(label=None, outputs=(), description=""):
    """Defines an event decorator (on_start, on_key_held...)."""

    def mark(decorator_factory):
        spec = EventSpec(decorator_factory.__name__, label or _label_of(decorator_factory.__name__), "Events",
                         "event", _inputs_of(decorator_factory),
                         [Socket(name, type) for name, type in outputs],
                         description or inspect.getdoc(decorator_factory) or "")
        _register(spec)
        return decorator_factory

    return mark


# Built-in node kinds that are Python syntax rather than functions. Their
# sockets are fixed; `operation` picks what they do, as in Blender's Math node.
MATH_OPERATIONS = {
    "add": "+", "subtract": "-", "multiply": "*", "divide": "/", "floor_divide": "//",
    "modulo": "%", "power": "**",
}
COMPARE_OPERATIONS = {
    "equal": "==", "not_equal": "!=", "less": "<", "less_equal": "<=", "greater": ">", "greater_equal": ">=",
}
BOOLEAN_OPERATIONS = ("and", "or", "not")
SET_OPERATIONS = {"=": None, "+=": "add", "-=": "subtract", "*=": "multiply", "/=": "divide"}


def _builtin_kinds():
    any_socket = lambda name: Socket(name, "any")
    _register(NodeSpec("branch", "Branch", "Flow", "branch", [Socket("condition", "bool", True, True)], [],
                       "Runs True when the condition holds, otherwise False (if / else)."))
    _register(NodeSpec("math", "Math", "Math", "math", [any_socket("a"), any_socket("b")], [any_socket("value")],
                       "Adds, subtracts, multiplies... numbers or vectors (+ - * / // % **)."))
    _register(NodeSpec("negate", "Negate", "Math", "math", [any_socket("value")], [any_socket("value")],
                       "The value with its sign flipped (-x)."))
    _register(NodeSpec("compare", "Compare", "Logic", "compare", [any_socket("a"), any_socket("b")],
                       [Socket("result", "bool")], "Compares two values (== != < <= > >=)."))
    _register(NodeSpec("boolean", "Boolean Math", "Logic", "boolean",
                       [Socket("a", "bool", False, True), Socket("b", "bool", False, True)],
                       [Socket("result", "bool")], "And, or, not."))
    _register(NodeSpec("get", "Get Variable", "Variables", "get", [], [any_socket("value")],
                       "Reads a variable."))
    _register(NodeSpec("set", "Set Variable", "Variables", "set", [any_socket("value")], [],
                       "Changes a variable (= += -= *= /=)."))
    _register(NodeSpec("separate", "Separate XYZ", "Math", "separate", [Socket("vector", "vector")],
                       [Socket("x", "float"), Socket("y", "float"), Socket("z", "float")],
                       "The parts of a vector (v.x, v.y, v.z)."))
    _register(NodeSpec("code", "Python Code", "Code", "code", [], [],
                       "Python that has no node yet. It runs exactly as written."))
    _register(NodeSpec("code_value", "Python Value", "Code", "code_value", [], [any_socket("value")],
                       "A Python expression that has no node yet."))
    _register(NodeSpec("module_code", "Python Block", "Code", "module_code", [], [],
                       "Python at the top of the file: helpers, classes, imports."))


_builtin_kinds()
