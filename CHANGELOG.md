# Cyber Engine Changelog

All notable changes to Cyber Engine are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
semantic versioning once a public API exists.

## [Unreleased]

### Added — Python and the Flow language (Flow Phase 2, ADR 0022)

- **Python inside the engine.** `cyber_scripting` (now active) embeds
  CPython 3.14, the one exception to the no-third-party rule. It starts
  isolated: nothing from the user's own Python is used. Programs get
  `python314.dll`, the standard library as `python314.zip` (compiled at build
  time), and the engine's `cyber` package next to them.
- **Simple Python for games:**

  ```python
  from cyber import *

  speed = 5.0


  @on_key_held('W')
  def walk():
      move(forward() * speed)
  ```

- **50 nodes that are also Python functions:** events (start, update, keys,
  mouse, collision), object (position, rotation, move, jump, on ground,
  forward, right, up), camera look, input, time, math, `print`, plus Branch,
  Math, Compare, Boolean, variables, Separate XYZ, and Python Code nodes. A
  function marked `@node` is a node; there is one definition for both.
- **Python ↔ nodes.** Code becomes a node graph and the graph becomes code
  again, exactly. Nothing is lost: code without a node yet stays as a Python
  Code node, and comments stay with their statements. Node positions are
  kept, and new nodes are laid out automatically. The node editor (Phase 3)
  will use this.
- **Flows run.** Each object's Flow runs with its events, reaching the game
  only through `FlowHost`. An error is logged with its file and line and
  never stops the game; `print` goes to the log.
- **Saved in projects:** `Objects/<Object>/flow.cyber` for an object's Flow
  and `Scripts/<Name>.cyber` for free scripts. Renames, deletions and the
  user's own files are handled like object folders.
- New test suites: `scripting_python` runs the package's 22 Python tests
  inside the engine and drives Flows from C++; `scripting_flow_graph` checks
  the graph and node-library formats.

### Added — projects and the `.cyber` format (Flow Phase 1, ADR 0021)

- **Projects.** File > New Project, Open Project, Save (Ctrl+S), Save As,
  Export Project Link and Show Project in Explorer. Projects live in
  `%USERPROFILE%\cyber\cyberengine\cyberengine projects\<Project>\`, with a
  folder per object under `Objects\` (`object.cyber`, `material.cyber`),
  the level in `Levels\Main.cyber`, and `Scripts\` ready for Flow.
- **One text format for every file**, `.cyber`: a `#cyber <version> <kind>`
  header, then a strict subset of TOML. It is implemented in-house in
  `cyber_serialization` (now active). Floats read back bit-exact, and
  errors give the file, line and column.
- **Everything is saved:** objects, transforms, shapes, materials, sun
  lights, visibility, hitboxes, collections, unit scale, the selection and
  active object, the active collection, and the editor view (viewport
  camera and workspace). A reopened project looks exactly as it was left.
- **Safe saves.** Every file is replaced in one step (no half-written files
  after a crash), unchanged files are not rewritten, renamed objects move
  their folders (swaps and case changes too), and only files the editor
  wrote are ever deleted. A broken object file is reported in the Log and
  skipped; a broken level leaves the open scene untouched.
- **Save changes?** New Project, Open Project, Quit and the window's close
  button ask Save, Don't Save or Cancel while there are unsaved changes.
  The title bar shows the project, with `*` for unsaved changes.
- **Auto save** in Preferences > Save: off until turned on, every 1 to 30
  minutes while the open project has unsaved changes.
- **Log editor**, a new area type like Blender's Info editor: saves, loads,
  and every problem, with Info, Warning and Error icons.
- **Opening `.cyber` files.** `CyberEditor <file.cyber>` opens its project.
  A project link, a project file, or any `.cyber` inside a project works.
  `scripts/install.ps1` registers `.cyber` for the current user, so a
  double-click opens it.
- Every object has a stable id, also objects added later.
- `cyber_application` gains folder listing, atomic replace, renames, the
  user's home folder, Explorer, the system file dialogs, and the UTF-8
  command line. `TextField::StartEditing` focuses a field from code.
- While a dialog or Preferences is open, the viewport draws inside the UI,
  so its window can no longer cover the card.
- Design: [docs/design/flow.md](docs/design/flow.md) plans Flow in six
  phases: projects, Python and the Flow language, the Flow workspace, Play,
  live debugging, and export.

### Added — selection outline and debug lines (ADR 0018)

- Selected objects are outlined in the 3D viewport, as in Blender: Cyber's
  electric cyan, and a brighter cyan for the active object. The outline is
  2 px, scales with the interface, and appears at once without restarting
  the image.
- The render bridge carries:
  - `SceneItem::selection`;
  - debug lines (`SceneDesc::lines`, `Viewport::SetDebugLines`), drawn
    depth-tested by the renderer, faint where hidden;
  - `SetOverlayStyle`;
  - `BoxLines`, for hitbox and bounds wireframes.
- Click to select in the 3D viewport:
  - click an object to select it, Shift-click to add or remove;
  - click empty space to deselect;
  - dragging still navigates.
- The outline is sharp and steady at every quality level. It is computed at
  the window's resolution, without the renderer's frame-to-frame jitter, and
  it is the selected objects' whole silhouette, also behind other objects,
  as in Blender. The first version was blocky and flickered at Auto quality
  and next to objects in front.
- Hitboxes:
  - every mesh, including newly added ones, has a hitbox shaped like it;
  - the new **Hitboxes** tab in Properties shows the selected object's
    hitbox in green in the viewport;
  - one button removes it (the player will go through the object) or adds
    it back;
  - the infinite ground shows a 60 m grid window around where the camera
    looks.
- `CyberEditor --gpu-benchmark --hitboxes` draws every object's hitbox.

### Changed — a sunlit court as the default level (ADR 0017)

- New scenes start in a 40 m court: a round two-step dais with four columns
  and the sphere in the centre, raised platforms north and south with a ramp
  up to each, cover blocks. Clear sunny sky.
- `CyberEditor --gpu-benchmark --view x,y,z,distance,yaw,pitch` renders and
  dumps any view.

### Fixed — shadows and outlines (Photon ADR 0041)

- Shadow outlines are straight and smooth (they were saw-toothed), and
  outlines against the sky no longer flicker.

### Fixed — smooth while moving and editing (Photon ADR 0039)

- Dragging an object no longer makes the whole viewport flicker and the
  lighting shimmer; edges and shadows stay smooth while the camera or an
  object moves. Intel HD 530, Auto: 55 fps (headless renderer).
- `CyberEditor --gpu-benchmark --dump` also writes the last moving view once
  settled and two frames of an object being dragged.

### Changed — smooth image (Photon ADR 0039)

- The viewport is anti-aliased and upscaled by Photon's temporal super
  resolution: smooth edges, shadows and grid lines while moving. Intel HD 530,
  Auto: 57–64 fps in the editor.

### Changed — direct viewport presentation and collections (ADR 0016)

- The 3D viewport presents straight from the GPU into its own child window
  (no read-back, no GDI blit); its readout and axis gizmo are layered
  overlays. While a menu or popup is open it falls back to read-back so the
  popup stays visible. Intel HD 530, Auto: 61–67 fps in the editor (was
  30–36).
- Collections: objects belong to collections under the Scene Collection, as
  in Blender; the outliner shows the tree, clicking a collection makes it the
  one new objects join, and hidden collections are not rendered.
- The default level is a small walled arena (floor, four walls, a raised
  centre with a ramp, a sphere, two coloured cubes, a low wall and a pillar),
  all in an "Arena" collection.

### Changed — Unreal-style viewport and default level (ADR 0014, Photon ADR 0037)

- Viewport navigation follows Unreal Editor: RMB look, RMB + WASD/QE fly
  (Shift faster, wheel sets speed), LMB drag move and turn, MMB or LMB+RMB pan,
  wheel forward/back, Alt + LMB/RMB/MMB orbit/dolly/pan around the surface
  under the view centre. The view opens at a 60° vertical field of view.
- The default scene is an original blockout arena: a walled 40 m grid floor
  with team-coloured corner towers, a U of high ground with ramps and a
  stair, a pergola, a central dais with a monument, and cover in the lanes.- New Grid surface pattern.
- Preferences format 2 (ADR 0015): an old file's saved Cinematic (the former
  default) loads as Auto; the viewport leaves 15% of the frame's GPU time to
  the window system; `--quality` and `--frame-rate` also apply to an
  interactive session.
- Intel HD 530, 1170x800, Auto, 60 fps target: 46 fps headless, 30–36 fps in
  the editor (the read-back and GDI path; direct presentation is next).

### Added — Auto viewport quality (ADR 0013, Photon ADR 0036)

- Viewport quality "Auto" (the new default): Photon picks the tier your GPU
  can hold at the frame-rate target and remembers it per GPU. The status line
  shows the choice, for example "Auto (Low)". Existing preferences keep their
  saved quality.
- `CyberEditor --gpu-benchmark --quality <low..cinematic|auto>`, with each
  phase's worst GPU and wall frame time.
- Intel HD 530, 1170x800, 60 fps target: Auto holds about 62 fps with an
  18 ms worst frame.

### Added — boot screen (ADR 0012)

- The editor opens on an animated boot screen while Photon starts: the engine
  mark breathes over its shadow with three orbiting photons, a ring pulses out
  as each stage finishes, and a progress bar and checklist follow the real
  stages — loading the renderer plugin, creating the GPU device (noting when a
  first launch is compiling shaders), rendering the first frame. The editor
  appears only once the viewport has its first image, so it never opens on a
  "Starting Photon Renderer…" placeholder. Shown for at least 1.8 s; Ctrl+Q
  quits during it.
- `CyberEditor --capture <file.bmp> --capture-boot S` captures the boot screen
  S seconds into a real start.

### Changed — one renderer for the whole editor (ADR 0012)

- The editor creates one renderer device per session, shared by every 3D
  viewport. Switching workspaces (Layout, Modeling, Overview) hands the live
  view to that workspace's viewport instead of starting Photon again.
- One viewport renders in real time at a time; another keeps its last image
  ("Paused · click to render in real time") until it is clicked or its
  workspace is shown.
- `render_bridge::AsyncViewport` skips a resize or quality change that matches
  the device's current one.
- UI kit: `DrawList::FillCircle` and `StrokeCircle` tessellate by radius
  (about 4 px chords, up to 160 segments), so large circles stay round; small
  circles are unchanged.

### Changed — the viewport renders in real time (ADR 0011, Photon ADR 0033)

- Every frame is final: no progressive refinement, the same image moving or
  still, anti-aliased edges while navigating. A still view settles within
  half a second and the render thread then sleeps.
- Dynamic resolution holds the new **Frame Rate Target** preference (Edit ▸
  Preferences ▸ Viewport: 30 / 60 / 120 fps or Off; default 60), replacing
  "While Navigating". `viewport.frame_rate` replaces the
  `viewport.navigation_lighting` key; "GPU While Refining" is now "GPU While
  Settling".
- The render thread keeps two frames in flight when the renderer supports
  numbered frame capture.
- The overlay shows frame rate, render resolution, and GPU time instead of a
  sample count.
- Cinematic at 1170×800 on an Intel HD Graphics 530: 45.6 fps while moving at
  the 60 fps target (was 5.5 fps).

### Added — real-time rendering API

- `render_bridge::Viewport::SetFrameBudget` and
  `AsyncViewport::SetFrameBudget` (replace `SetNavigationScale`).
- `Viewport::SupportsFrameCapture`, `SubmittedFrames`, `IsFrameDone`,
  `ReadFrame`: pipelined read-back of a numbered frame.
- `CyberEditor --gpu-benchmark --frame-rate N --dump <prefix>`: dynamic
  resolution, average render resolution, host CPU time per frame, and the last
  moving and still frames as BMP files.

### Added — preferences (ADR 0010)

- Edit ▸ Preferences… (Ctrl+,): a modal window with Interface (UI Size
  presets, Resolution Scale, Theme, Font) and Viewport (Default Quality)
  categories. Changes apply at once and are saved to
  `%APPDATA%\Cyber Labs\Cyber Engine\preferences.ini`.
- `widgets::Context::SetInterfaceScale` and `SetFontStyle`; the effective UI
  scale is the display scale times the interface scale.
- `application::UserSettingsDirectory`.
- The interface defaults to Small (85%).
- `CyberEditor --capture … --preferences` captures with the window open.

### Fixed — installation

- The Start menu entry uses `cyber_engine.ico`, installed with the editor.

### Changed — the viewport renders on its own thread (ADR 0009)

- `render_bridge::AsyncViewport`: a viewport whose device, scene updates,
  submission, and read-back all run on a dedicated render thread. The 3D
  Viewport uses it, so the editor never waits for the GPU, including during a
  cold pipeline compile. It renders at the Cinematic preset by default.
- `Viewport::IsFrameReady` (Photon's `query_frame_status`) and per-stage GPU
  times in `FrameStats`.
- Photon renders a Cinematic frame 39% faster with an unchanged image (Photon
  ADR 0032).
- `scripts/install.ps1` installs Cyber Editor for the current user with a
  "Cyber Engine" Start menu entry; `-Uninstall` removes it.
- `CyberEditor --benchmark` (UI pipeline) and `--gpu-benchmark` (path tracer by
  stage, headless).
- `editor::DescribeScene` turns an editor scene into a render description.

### Fixed — build

- The renderer plugin is redeployed next to the editor whenever it is rebuilt,
  not only when the editor relinks.

### Changed — editor feel

- The UI is set in Segoe Print, a soft semi-handwritten face that ships with
  Windows, falling back to Ink Free and then Segoe UI.
  `application::FontDesc::exactFamily` makes font creation fail instead of
  substituting, so callers can walk a fallback list.
- Text centres on its capital height (`Font::CapHeight`) rather than the
  font's ascent and descent, so faces with tall line boxes stay centred.

### Fixed

- Animations that only wait no longer force a full repaint every tick.
- Unscaled, pixel-aligned images (the viewport frame) are copied straight to
  the surface instead of being bilinearly filtered.
- Left-clicking inside the viewport no longer drags the neighbouring splitter
  to the pointer: an `AreaSplit` starts a resize only from a press on its gap.
- The workspace tab's accent mark sits under the pill instead of across the
  title's descenders.

### Added — Photon in the editor viewport

- `cyber_render_bridge` (active, M1): the engine's only path to Photon. Loads
  and verifies the renderer plugin through `cyber_plugin_host`, and exposes
  engine-space types (Blender convention: +Z up, XYZ Euler in degrees) with
  `Renderer` and `Viewport` (shapes, PBR materials, sun, camera, quality,
  pipelined submit and read-back, progressive refinement statistics).
- The 3D Viewport path traces the scene with Photon: global illumination,
  refraction, reflections, physical sky and soft sun shadows. It refines while
  still and stops submitting once converged. Blender navigation (middle mouse
  orbit, Shift pan, Ctrl zoom, wheel dolly, Alt+left orbit), a gizmo that
  follows the view, a quality menu (Low to Cinematic), and an overlay with the
  sample count and frame time. Without the plugin it shows the reason.
- Scene objects gained a shape (cube, sphere, cylinder, ground plane), a
  principled surface material, and sun settings for lights. The default scene
  is a sunlit studio of ceramic, glass, chrome, gold and marble on polished
  tile. Properties gained Surface and Sun panels.
- The status bar shows the renderer state.
- `application::ExecutableDirectory`.
- `cyber_engine_deploy_renderer_plugin()` copies the plugin next to a program;
  CyberEditor uses it. `CyberEditor --capture` waits for the viewport to
  converge.
- ADR 0008 (render bridge and editor viewport); new tests
  `render_bridge_conversion`, `render_bridge_viewport`, and a default-scene
  test in `editor_shell`.

### Added — M1, UI kit and editor shell

- `cyber_application` (new runtime module, order 106): Win32 application and
  windows with per-monitor DPI awareness, dark title bar, live redraw during
  modal resize, keyboard/mouse/wheel/text events with modifiers, cursor shapes,
  cursor hiding, mouse capture and warping, clipboard, GDI system-font glyph
  rasterization with kerning, UTF-8 utilities, and presenting CPU surfaces.
- `cyber_widgets` (active): retained widget tree; context with hover, focus,
  implicit capture, popups, tooltips, deferred actions, animation,
  relative-mouse mode, and event-driven redraw; theme with Blender's default
  dark palette; backend-neutral draw lists; anti-aliased CPU rasterizer; glyph
  atlas fonts with ellipsis and caret mapping; procedural vector icons;
  controls (Label, Button, Checkbox, NumberField, TextField, Panel,
  PropertyRow, Stack, Row, ScrollView, TreeView, PopupMenu, MenuBar, TabBar,
  VerticalTabs, AreaSplit, Area); text editor; expression evaluator; window and
  offscreen hosts.
- Number fields follow Blender: drag left/right with an unbounded hidden
  cursor, Shift for precision, Ctrl to snap, click to type expressions with
  units, hover arrows, Ctrl+Wheel, Esc to restore.
- `cyber_editor` (active): editor shell with top bar menus and workspace tab,
  resizable area layout, status bar, switchable editor types, and the 3D
  Viewport placeholder, Outliner (with live filter), and Properties (Object
  and Scene tabs) editors over a working scene model.
- `CyberEditor` executable (`programs/cyber_editor_app`) with an event-driven
  loop and a `--capture` mode that renders a frame headless.
- Engine test runner `tools/test` (`CE_TEST`, `CE_EXPECT_*`, `CE_REQUIRE`) and
  37 tests across five suites.
- ADR 0006 (UI kit architecture) and the UI kit design note.

### Added — Ember look and motion

- Ember theme (default): the Cyber Engine look built from the logo, with
  charcoal tones, the logo orange as accent, generous radii and spacing, soft
  shadows and semibold headings. The Blender palette remains as Classic.
  Themes cross-fade colours and metrics (Window menu or the palette button).
- Motion system (`animation.h`): eased hover on every control; sliding
  workspace-tab and properties-tab pills; a selection highlight that glides
  between outliner rows; menus that fade and slide open with a gliding item
  highlight; a hover pill that slides along the menu bar; panel chevrons that
  rotate while content fades; checkmarks that draw in; arrows that fade in on
  number fields; focus rings; an accent seam on draggable area gaps; a fading
  overlay scrollbar; tooltips that fade up; editors that fade in when an area
  switches type; Properties content that slides between tabs; and a launch
  intro where the logo blooms and settles into the viewport.
- Workspaces: Layout, Modeling and Overview, each keeping its own layout;
  switching slides between them (Ctrl+PageUp / Ctrl+PageDown).
- New icon set: rounded line icons with round caps, a rotatable chevron, and
  a progressively drawn checkmark.
- Draw lists gained opacity layers, soft shadows, and images; the rasterizer
  gained shadow and bilinear image paths.
- Branding: `content/engine/branding/cyber_engine.ico` embedded in
  CyberEditor.exe with version information, used for the window and taskbar
  icon, the top-bar mark, the viewport watermark, and the splash.
  `application::LoadApplicationIcon` renders it at any size through the OS.
- `CyberEditor --capture ... --theme ember|classic`.
- ADR 0007 (visual language and motion); 8 new tests (45 total).

### Changed

- ADR 0004 now forbids third-party libraries entirely; `third_party/` must stay
  empty and the structure checker enforces it.
- Milestones renumbered: M1 is now the UI kit and editor shell; the former
  M1–M6 became M2–M7. `cyber_input` moved to order 107.

### Fixed

- Engine targets now define Photon's `CG_*` configuration macros exactly as
  Photon does, so Photon headers compile identically in both projects.

### Added — M0, structure

- Milestone M0 (structure). Repository layout with runtime (`engines/`),
  developer (`developer/`), and editor (`editor/`) domains, and `programs/`.
- `engines/modules.json`: the module graph for 22 sub-engines and 4 programs,
  with domains, layers, orders, contracts, invariants, budgets, and milestones.
  Photon Renderer's modules and include roots are registered as reserved.
- A generated contract (`docs/MODULE.md`) and README for every sub-engine and
  program, and the generated index `engines/MODULES.md`.
- `scripts/layer_check.py`: enforces the dependency law, domain rules, Photon
  visibility, reserved names, CMake declarations, and include hygiene.
- `scripts/scaffold_modules.py` and `scripts/check_structure.py`.
- CMake build: shared options with Photon, engine compiler and warning policy,
  platform and sanitizer settings, `cyber_engine_add_module` /
  `cyber_engine_add_test` / `cyber_engine_add_program`, manifest-driven module
  registration, and generated version metadata.
- Photon Renderer integration in SOURCE and PACKAGE modes with version checks
  and required-target verification.
- CMake presets for editor, game, shipping, and sanitizer builds.
- Architecture documentation and ADRs 0001–0005.
