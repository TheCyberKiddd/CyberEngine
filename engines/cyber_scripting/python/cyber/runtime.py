"""Runs Flows: one FlowModule per object (ADR 0022).

The engine (FlowInstance in C++) creates a FlowModule from a flow file's
Python, then calls start(), update(), key_pressed()... Handlers that raise
are reported to the engine log with their file and line; the game goes on.
"""

import sys
import traceback

from . import _engine

# The FlowModule whose code is running its decorators right now.
_loading = None


def register_handler(type, arguments, function):
    if _loading is None:
        # Decorated outside a Flow (a helper module, the REPL): the function
        # still works when called directly.
        return
    _loading.handlers.append((type, arguments, function))


def _same_key(a, b):
    return str(a).strip().lower() == str(b).strip().lower()


class FlowModule:
    def __init__(self, name, object_id, source):
        self.name = name
        self.object_id = int(object_id)
        self.handlers = []
        self.failed = False
        self.namespace = {"__name__": f"flow:{name}", "__builtins__": __builtins__}
        global _loading
        previous = _loading
        _loading = self
        try:
            with _ObjectScope(self.object_id):
                code = compile(source, name, "exec")
                exec(code, self.namespace)
        except BaseException as error:  # a broken Flow must not stop the game
            self.failed = True
            _report(error, name)
        finally:
            _loading = previous

    # Dispatch --------------------------------------------------------------

    def _run(self, function, values):
        with _ObjectScope(self.object_id):
            try:
                function(*values)
            except BaseException as error:
                _report(error, self.name)

    def _each(self, type):
        return [(arguments, function) for handler_type, arguments, function in self.handlers if handler_type == type]

    def start(self):
        for _, function in self._each("on_start"):
            self._run(function, ())

    def update(self):
        for _, function in self._each("on_update"):
            self._run(function, ())
        # Held keys are polled each frame.
        held = self._each("on_key_held")
        if held:
            engine = _engine.current()
            for arguments, function in held:
                if arguments and engine.key_down(str(arguments[0])):
                    self._run(function, ())

    def key_pressed(self, key):
        for arguments, function in self._each("on_key_pressed"):
            if arguments and _same_key(arguments[0], key):
                self._run(function, ())

    def key_released(self, key):
        for arguments, function in self._each("on_key_released"):
            if arguments and _same_key(arguments[0], key):
                self._run(function, ())

    def mouse_move(self, dx, dy):
        for _, function in self._each("on_mouse_move"):
            self._run(function, _fit(function, (float(dx), float(dy))))

    def collision(self, other):
        for _, function in self._each("on_collision"):
            self._run(function, _fit(function, (int(other),)))


def _fit(function, values):
    # A handler may take fewer values than the event offers (def look(dx)).
    try:
        count = function.__code__.co_argcount
    except AttributeError:
        return values
    return values[:count]


class _ObjectScope:
    def __init__(self, object_id):
        self.object_id = object_id

    def __enter__(self):
        self.previous = _engine.context.object_id
        _engine.context.object_id = self.object_id

    def __exit__(self, *_):
        _engine.context.object_id = self.previous
        return False


def _report(error, flow_name):
    # Only the Flow's own frames: the engine's machinery is noise to the user.
    frames = [frame for frame in traceback.extract_tb(error.__traceback__) if frame.filename == flow_name]
    if isinstance(error, SyntaxError):
        where = f"{flow_name}:{error.lineno}"
        message = f"{where}: {error.msg}"
    elif frames:
        last = frames[-1]
        message = f"{last.filename}:{last.lineno}: {type(error).__name__}: {error}"
    else:
        message = f"{flow_name}: {type(error).__name__}: {error}"
    _log(2, message)


def _log(level, text):
    try:
        _engine.current().log(level, text)
    except Exception:
        sys.__stderr__.write(text + "\n")


class _LogWriter:
    """sys.stdout/stderr inside the engine: print() goes to the Log."""

    def __init__(self, level):
        self.level = level
        self.pending = ""

    def write(self, text):
        self.pending += text
        while "\n" in self.pending:
            line, self.pending = self.pending.split("\n", 1)
            _log(self.level, line)
        return len(text)

    def flush(self):
        if self.pending:
            _log(self.level, self.pending)
            self.pending = ""


def install_log_output():
    """Sends print() and stray errors to the engine log (called at start-up)."""
    sys.stdout = _LogWriter(0)
    sys.stderr = _LogWriter(2)
