# 0022 — Embedded Python and the Flow language

- **Status:** accepted
- **Date:** 2026-11-30
- **Deciders:** @TheCyberKiddd
- **Related:** [Flow design](../design/flow.md) (Phase 2), ADR 0004 (third
  party policy), ADR 0005 (process-wide services), ADR 0021 (`.cyber`)

## Context

Flow is how a Cyber Engine game gets its logic. The owner wants nodes and
Python to be one program shown two ways: editing either updates the other,
and every feature exists in both at once. Python was allowed as the one
exception to ADR 0004 (owner, 2026-11-30). The Python people write must stay
simple ("you need to remember a lot; simplify").

## Decision

### CPython, embedded, and the one exception to ADR 0004

- `cyber_scripting` embeds **CPython 3.14** through its C API. CMake finds it
  with `find_package(Python3 3.14 EXACT COMPONENTS Interpreter
  Development.Embed)` (`CYBER_ENGINE_PYTHON_ROOT` points at another install).
  Without it the engine still builds; scripting reports why it is missing.
- Programs that run scripts get, next to the executable, `python314.dll`, its
  standard library as `python314.zip` (compiled to `.pyc` at build time,
  without tests, IDLE, Tk, ensurepip and site-packages) and the engine's own
  package in `python/`. Nothing is read from the user's Python install at run
  time: the interpreter starts **isolated** (`PyConfig_InitIsolatedConfig`,
  no `site`, no environment variables, no user site-packages).
- Python headers are included through one private header
  (`src/python_include.h`). It hides `_DEBUG` (which would select a debug
  interpreter) and defines `Py_NO_LINK_LIB`, so debug and release engines use
  the same release `python314.dll`. No Python type appears in a public
  header.
- The interpreter is a process-wide service owned by `PythonRuntime`
  (ADR 0005): created once, used from the main thread, finalized at exit.
- `THIRD_PARTY_NOTICES.md` names CPython and the PSF License, and the license
  text ships next to `python314.dll`. ADR 0004 now lists this exception.

### The `cyber` package: simple Python

```python
from cyber import *

speed = 5.0

@on_key_held("W")
def walk():
    move(forward() * speed)
```

- Generated code uses `from cyber import *`; `import cyber` and
  `cyber.move(...)` are read too.
- The object running a Flow is implicit; `move` applies the frame time.
- Events are decorators: `on_start`, `on_update`, `on_key_pressed`,
  `on_key_held`, `on_key_released`, `on_mouse_move`, `on_collision`. An
  event's values (mouse `dx, dy`, the other object) are the function's
  parameters.

### One definition, two views

- Every node is one Python function in `cyber.library`, marked
  `@node(category=...)` (or `@event`), with type hints for its sockets and
  defaults for unconnected inputs. The node editor reads the node list from
  Python (`cyber.flow.node_library()`), so a new function is a new node and a
  node is always callable from Python. Operators (`+ - * /`, comparisons,
  `and or not`) are nodes too (Math, Compare, Boolean Math).
- **Python → graph** (`cyber.flow.code_to_graph`) parses with Python's own
  `ast` and `tokenize`. Events become event nodes, calls become action or
  pure nodes, `if` becomes Branch, module-level assignments become variables,
  and names become Get Variable nodes. Anything without a node becomes a
  **Python Code** node holding the code (statement or expression) or a
  module-level code block, so no code is ever lost. Comments stay attached to
  the statement after them.
- **Graph → Python** (`cyber.flow.graph_to_code`) writes canonical code: one
  style, stable order, so a round trip is stable.
- The graph crosses into C++ as Cyber Text (kind `flow-graph`: `[[variable]]`,
  `[[node]]`, `[[link]]`), read into `scripting::FlowGraph`. The editor's
  node canvas (Phase 3) works on that model.

### Flow files

- `Objects/<Object>/flow.cyber` (the object's Flow) and `Scripts/<Name>.cyber`
  (free scripts) are kind `flow`: the `#cyber` header, the Python, then the
  node positions in a trailing comment block (`#@layout`, one
  `#@ <node id> <x> <y>` line per node). The file stays valid Python.
- Node ids are paths through the code (`walk/0`, `walk/0/a0`), so positions
  survive edits that keep the structure. New nodes are laid out
  automatically: execution left to right, inputs stacked to the left.

### Running Flows

- `FlowInstance` runs one Flow for one object: its module is executed in a
  fresh namespace, its event handlers are collected, and the engine calls
  `Start`, `Update(dt)` and the key, mouse and collision events.
- Flows reach the engine only through `FlowHost`, a C++ interface the game
  implements (Phase 4: the player and the world). The `_cyber` built-in
  module is the only bridge.
- An exception in a handler is reported through `FlowHost::Log` with the
  file and line and never stops the game; the handler runs again next time.
  `print` goes to the same log.

## Consequences

- Games ship about 10 MB of Python runtime (DLL and zipped standard library).
- Python's speed is not native speed. Per-frame logic is small; heavy work
  (physics, rendering) stays in C++ behind nodes.
- Translation runs in Python, where `ast` makes it exact. The editor calls it
  through `PythonRuntime`, which costs a few milliseconds per edit.
- A newer CPython is adopted by changing one version in CMake and this ADR.
