# Flow — design

- **Status:** accepted (owner, 2026-11-30); Phases 1 and 2 done, Phase 3 next
- **Related:** ADR 0004 (third-party policy), ADR 0022 (Python and the Flow
  language), ADR 0019/0020 (physics and Play,
  planned), ADR 0021 (projects and the `.cyber` format),
  [physics-and-play-mode.md](physics-and-play-mode.md)

## 1. What the owner wants

Flow is how a Cyber Engine game gets its logic. Everything a game does is
written in Flow: input, camera look, movement, hitboxes, rules, UI later on.

- **Two views of one program.** A Flow can be written as Python or built
  from nodes. Editing one updates the other at once. They are the same
  thing: saving the nodes produces Python.
- **One feature, both places.** Writing a function in the `cyber` Python
  package makes a node, and the reverse. A feature never ships in one view
  only.
- **Blender look and handling.** Nodes look like Blender's Geometry Nodes:
  coloured sockets per type (boolean, number, vector...), the same wire look,
  and the same controls: Shift+A opens a sorted Add menu, Ctrl+right-drag
  cuts wires, G/X/Ctrl+G, frames, reroutes. The logic runs like Unreal
  Blueprints (events start a chain of actions), but the look stays Blender.
- **Every object has its own Flow.** Scripts that belong to no object
  ("free scripts") exist too: shared helpers and whole-game logic.
- **A Flow workspace** next to Layout and Modeling, laid out like Blender's
  Shading workspace: Python, Nodes, 3D Viewport and Log areas, all visible
  at once.
- **Play** opens the game in its own window. Edits need a restart for now;
  live editing is a bonus. **File > Export** makes one shareable exe.
- **Debugging:** wires light up while running, pins show live values.
- **Python simple to write.** The user rejected a version full of things to
  remember. `import cyber` and a few plain calls must be enough.
- It grows into a full programming language over time (variables,
  functions, lists, classes). Nodes are added continuously.

Python is allowed as the **one exception** to the no-third-party rule
(owner, 2026-11-30). It is CPython, embedded, and shipped with games.

## 2. Phases

Each phase is a large, shippable step with its own ADR, tests, and docs.

| Phase | Name | Result |
|---|---|---|
| 1 | **Projects** | Projects folder, the `.cyber` text format, save and load of everything in a level, File menu, `.cyber` double-click opens a project, Log area |
| 2 | **Python and the Flow language** | CPython 3.14 embedded (`cyber_scripting`), the `cyber` package, node definitions as Python functions, the graph model, Python ↔ graph translation, flow `.cyber` files |
| 3 | **Flow workspace** | Node editor (Blender look and controls), code editor (syntax colours, errors), Flow workspace with Python, Nodes, Viewport and Log, per-object Flows and free scripts, live two-way sync |
| 4 | **Play** | `cyber_physics` façade over Kinetic, `CyberPlayer` game runtime in its own process and window, Play/Stop, the default player (hitbox only, first-person camera) driven by a default Flow, log streamed to the editor |
| 5 | **Live debugging** | Wire glow, pin values, breakpoints and stepping, hot reload of Flows while playing where possible |
| 6 | **Export** | File > Export: one exe holding runtime, Python and the cooked project |

## 3. Phase 1 — Projects

### Where projects live

`%USERPROFILE%\cyber\cyberengine\cyberengine projects\<Project Name>\`
(owner's path). One folder per project:

```
<Project Name>/
  <Project Name>.cyber        kind project   name, engine version, start level
  Levels/
    Main.cyber                kind level     collections, object order, settings
  Objects/
    <Object Name>/
      object.cyber            kind object    transform, shape, flags, light
      material.cyber          kind material  surface material
      flow.cyber              kind flow      the object's Flow
  Scripts/
    <Script Name>.cyber       kind flow      free scripts
  Saved/Logs/                                editor and game logs
  Build/                                     development runtime (Phase 4)
```

**Project links.** File > Export Project Link writes a small `.cyber`
(kind `project-link`) anywhere the user wants. Opening it opens the project
folder it points at. `<Project Name>.cyber` inside the folder opens the
project too.

### The `.cyber` format

Text, never binary (owner's preference), readable and diff-friendly.

```
#cyber 1 object
#id 8f3c2d1a5e7b4a90
#engine 0.1.0

name = "Crate"
kind = "mesh"
shape = "box"
location = [2.5, -1, 0.5]
rotation = [0, 0, 45]
scale = [1, 1, 1]
hitbox = true
```

- **Header:** line 1 is `#cyber <format version> <kind>`. The `#key value`
  lines that follow are header fields (`id`, `engine`, ...). The header is
  made of `#` comments, so a flow `.cyber` stays valid Python.
- **Body (data kinds):** a strict subset of TOML: `key = value`, `[section]`,
  `[[array of sections]]`, strings with escapes, integers, floats, booleans,
  and arrays of values. Floats are written so they read back bit-exact.
- **Body (flow kind, Phase 2):** Python, then a trailing comment block that
  holds node positions, frames and colours.
- **Kinds:** `project`, `project-link`, `level`, `object`, `material`,
  `flow`. An unknown kind or a newer format version is refused with a clear
  message, never misread.

### Saving and loading

- Saving writes each file to a temporary file, then replaces the old one,
  so a crash never leaves a half-written file.
- Objects get a stable `id` the first time they are saved. Folder names
  follow object names (made safe for Windows, de-duplicated with ` (2)`).
  A renamed object's folder is renamed. A deleted object's known files are
  removed, and the folder goes only when nothing else is left in it.
- Loading reports every problem (file, line, column, message) in the Log
  and loads everything it can.
- The window title shows the project and `*` when there are unsaved
  changes. New, Open and Quit (also the close button) ask *Save changes?*
  (Save, Don't Save, Cancel) before throwing away unsaved work.
- Everything is saved, down to what was selected last: the selection, the
  active object and collection, and the editor view (viewport camera and
  workspace).
- **Auto save** (Preferences > Save): off until the user turns it on; every
  1 to 30 minutes while the open project has unsaved changes.

### Editor

- **File menu:** New Project (Ctrl+N), Open Project (Ctrl+O, with every
  project in the projects folder listed, newest first), Open Recent, Save
  (Ctrl+S), Save As, Export Project Link, Show Project in Explorer, Quit.
- `CyberEditor <path to .cyber>` opens that project. The installer
  registers `.cyber` for the current user, so a double-click opens it.
- **Log editor:** a new area type, like Blender's Info editor: time,
  severity, message. Saves, loads and errors appear there.
- Without a project, the editor opens the default level as today, untitled;
  the first Save asks for a name.

## 4. Later phases, in more detail

### Phase 2 — Python and the Flow language

**Done** (ADR 0022). What was built:

- CPython 3.14 is embedded through its C API in `cyber_scripting`
  (`PythonRuntime`), started isolated, and shipped as `python314.dll`, the
  standard library in `python314.zip` (519 modules compiled to `.pyc`,
  4.4 MB) and the `cyber` package in `python/`.
- The Python stays short. The W example as the engine writes it:

  ```python
  from cyber import *

  speed = 5.0


  @on_key_held('W')
  def walk():
      move(forward() * speed)
  ```

  The object running the Flow is implicit, and `move` applies the frame
  time. `import cyber` with `cyber.move(...)` is read too.
- **Node library v1** (50 node types): events (`on_start`, `on_update`,
  `on_key_pressed`, `on_key_held`, `on_key_released`, `on_mouse_move`,
  `on_collision`); object (`position`, `set_position`, `rotation`,
  `set_rotation`, `move`, `jump`, `on_ground`, `forward`, `right`, `up`);
  camera (`look`, `look_direction`); input (`key_down`, `mouse_delta`);
  time (`delta_time`, `time`); math (`vector`, `length`, `normalize`, `dot`,
  `cross`, `clamp`, `lerp`, `sin`, `cos`, `sqrt`, `random`, `abs`, `min`,
  `max`, `round`); `print`; and the syntax nodes Branch, Math, Negate,
  Compare, Boolean Math, Get and Set Variable, Separate XYZ, Python Code,
  Python Value and Python Block.
- Each node is one Python function marked `@node(category=...)` (or
  `@event`): its parameters and type hints are the sockets. A new function
  is a new node.
- Python → graph uses `ast` and `tokenize`. Events, calls, `if`/`elif`/
  `else`, variables (`global` handled), `+=`, operators and `v.x` all become
  nodes. Anything else is kept verbatim as a Python Code node, and comments
  stay with the statement after them.
- Graph → Python writes canonical code (PEP 8 spacing, stable order); a
  second round trip changes nothing. Node positions survive both ways, and
  nodes without one are laid out automatically.
- Flows run per object (`FlowInstance`) and reach the game only through
  `FlowHost`. Errors are logged with file and line and never stop the game;
  `print` goes to the log.
- Projects save each object's Flow as `Objects/<Object>/flow.cyber` and free
  scripts as `Scripts/<Name>.cyber`.
- Not yet: the editor UI that shows any of this (Phase 3), and a game that
  implements `FlowHost` (Phase 4).

### Phase 3 — Flow workspace

- **Node editor**: Blender's look (rounded headers coloured per category,
  socket colours per type, bezier wires), events are a white diamond socket
  (the Blueprint idea in Blender's style). Controls are Blender's.
- **Code editor**: multi-line, Python syntax colours, error underlines from
  the translator, Blender's text editor shortcuts.
- **Workspace:** Python and Nodes side by side, the 3D Viewport and Log
  below. Every area can be maximised (Ctrl+Space) as in Blender.
- Selecting an object shows its Flow. Free scripts are picked from the
  header.

### Phase 4 — Play

Builds on [physics-and-play-mode.md](physics-and-play-mode.md), with one
change: the game runs in its own process (`CyberPlayer.exe`) and window, so
a crashing game never takes the editor down. That runtime is the same one
the exported game uses. The editor sends the project to `Build/`, starts the
player, and receives its log over a named pipe. The default level has a
player: a capsule hitbox with no body, its camera at eye height, and a
default Flow with WASD, mouse look, jump and gravity through the Kinetic
character controller, all as nodes the user can change.

### Phase 5 — Live debugging

The player streams which wires fired and the values on watched pins. The
node editor draws them. Breakpoints pause the game on a node. Flows reload
while playing where Python allows it.

### Phase 6 — Export

One exe: the runtime, the Python DLL and standard library as resources
extracted to a per-game cache on first run, and the cooked project.

## 5. Non-goals for now

- Undo for project operations (undo arrives with the editor's undo system).
- Sharing an object between levels (objects belong to one level for now).
- Networking, multiple levels at once, packages.
