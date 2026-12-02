# cyber_editor — module contract

**Domain:** editor
**Kind:** editor
**Layer:** 13
**Order:** 300
**Status:** active
**Milestone:** M1 — UI kit and editor shell
**Owner:** @TheCyberKiddd

## Purpose

Editor framework: the Blender-style editor shell (top bar, area layout, status bar), editor types (3D Viewport, Outliner, Properties, Log), selection, projects (save and load as .cyber files, ADR 0021), and later transactions with undo/redo, reflection-driven property panels, and the content browser.

## Public API

`include/cyber/editor/`, namespace `cyber::editor`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_application`, `cyber_config`, `cyber_reflection`, `cyber_serialization`, `cyber_input`, `cyber_resource`, `cyber_world`, `cyber_widgets`, `cyber_render_bridge`, `cyber_runtime`, `cyber_content_pipeline`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`

Forbidden: None

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Every edit is a transaction that can be undone.
- The editor never edits a running game world in place; play-in-editor uses a duplicated world.
- Editor code compiles out entirely when CYBER_ENGINE_BUILD_EDITOR is OFF.
- The editor holds one renderer device: `RenderService` owns the shared render view for the shell's lifetime and exactly one viewport drives it at a time; viewports never create a device (ADR 0012).
- The editor UI appears only after the boot screen has seen the renderer start (or fail); the boot screen reports real start-up stages only.

## Non-goals

- Shipping any code into a game.

## Tests

Transaction undo/redo fixtures, property panel generation, play-in-editor isolation, and automated editor smoke tests. `editor_shell` checks the boot screen hand-over and, when the renderer plugin is built, that switching workspaces never creates a second device; it also covers the unsaved-changes title, the Save Changes dialog on quit, the Log editor, and opening and saving a project through the shell. `editor_project` round-trips every saved property, renames, swaps and deletions of object folders, links, and broken files.

## Budgets

Editor idle frame under 4 ms on the reference machine.
