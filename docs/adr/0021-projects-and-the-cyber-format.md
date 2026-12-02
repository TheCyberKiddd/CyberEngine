# 0021 — Projects and the `.cyber` format

- **Status:** accepted
- **Date:** 2026-11-30
- **Deciders:** @TheCyberKiddd
- **Related:** [Flow design](../design/flow.md) (Phase 1), ADR 0004

## Context

The editor could not save. Flow (the game logic system) stores one Flow per
object, and Play and Export need a project on disk. The owner set the shape:
a folder per project under `%USERPROFILE%\cyber\cyberengine\cyberengine
projects`, a folder per object holding its files, every file a `.cyber`
whose header says what it is, text rather than binary, and a `.cyber` link
that opens a project from anywhere.

## Decision

- **One extension, many kinds.** Every engine file is `.cyber`. Line 1 is
  `#cyber <format version> <kind>`, and `#key value` lines after it are
  header fields. Because the header is made of comments, a flow file stays
  valid Python (Phase 2).
- **Body syntax is a strict TOML subset** (`key = value`, `[section]`,
  `[[section]]`, strings, integers, floats, booleans, arrays). It is
  readable, familiar, and diff-friendly. We implement it ourselves in
  `cyber_serialization` (`cyber/serialization/cyber_text.h`). Floats are
  written as the shortest text that reads back bit-exact (`std::to_chars`),
  and 32-bit reads parse that text directly as `float`, so no value drifts
  through repeated saves.
- **Strict reading.** Duplicate keys, bad syntax, an unknown kind or a newer
  format version are errors with file, line and column. Unknown keys inside
  a known kind are ignored (newer engines may add keys), and the loader
  reports them in the Log.
- **Layout:** `<Project>.cyber`, `Levels/Main.cyber`,
  `Objects/<Name>/object.cyber` and `material.cyber`, `Scripts/`, `Saved/`,
  `Build/`. The level file lists object ids in outliner order. Objects carry
  a 64-bit random `id` in their header, assigned on first save, so renames
  never break references.
- **Atomic saves.** Every file is written to `<file>.tmp` and moved over the
  old one (`MoveFileExW` with `MOVEFILE_REPLACE_EXISTING |
  MOVEFILE_WRITE_THROUGH`). A deleted object's known files are removed, and
  its folder goes only when nothing else is left in it, so user files are
  never deleted.
- **Ownership.** `cyber_serialization` owns the text format and does no file
  access (its contract). The editor's `project` unit maps the editor scene
  to files. When the runtime gains a world (Phase 4), level loading moves to
  a runtime module, and the files stay the same.
- **Shell integration.** `CyberEditor <file.cyber>` opens the project.
  `scripts/install.ps1` registers `.cyber` under `HKCU\Software\Classes` for
  the current user only.
- **Everything the user left is saved** (owner: "saves everything, from what
  object was last selected"): the selection and the active object, the
  active collection, and the editor view (the 3D viewport's camera and the
  active workspace, in the level's `[editor_view]` section, as Blender keeps
  the view in the .blend). Moving the camera is recorded but does not count
  as an unsaved change; selecting does, as in Blender.
- **Never lose work.** New Project, Open Project and Quit (also the window's
  close button) ask *Save changes?* with Save, Don't Save and Cancel while
  there are unsaved changes; the title shows `*`. Saving an untitled scene
  asks for a project name first.
- **Auto save** is a preference (Preferences > Save), off until the user
  turns it on, every 1 to 30 minutes. It saves the project itself, only
  while it has unsaved changes, and never an untitled scene. The choice is
  kept in preferences.ini like every preference.
- **Log.** Saves, loads and every problem go to the editor log, shown by a
  new Log editor type (Blender's Info editor).
- **Objects have ids.** `SceneObject::id` is set by `Scene::AddObject` for
  every object, including ones added later, so new objects save with no
  extra step. `Scene::Reset` and `RemoveObject` retire objects instead of
  freeing them at once, because editors hold pointers into them until their
  deferred rebuild.
- **Dialogs are modal cards** drawn by the UI. While one is up, viewports
  draw inside the UI instead of presenting through their own window
  (ADR 0016), which would cover the card.

## Consequences

- The editor saves and loads every level property that exists today:
  objects, transforms, shapes, materials, sun lights, visibility,
  selectability, hitboxes, collections, unit scale.
- `cyber_serialization` moves from planned to scaffolded and depends on
  core and memory only. Reflection-driven serialization comes later and
  builds on the same document model.
- The format version starts at 1. Any change that old readers would misread
  raises it.
