# 0014 — Unreal viewport navigation and a blockout default level

- **Status:** accepted
- **Date:** 2026-11-29
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0008 (render bridge and editor viewport), ADR 0011
  (real-time viewport), Photon ADR 0037 (default look)

## Context

The viewport navigated like Blender (middle mouse orbits, Shift pans, Ctrl
zooms) around a fixed target, and the editor opened on a small "studio" of
glass, chrome, gold and marble props in front of two walls. Users coming from
Unreal Editor expect its perspective-viewport controls — flying with the right
mouse button and WASD — and a first view that looks like a level: a large grid
floor, ramps, stairs and blocks under a sun and sky, the way a new level-design
template opens. The studio's glass and mirror materials were also the most
expensive things Photon draws, so the first impression on a low-end GPU was a
soft, upscaled frame.

## Decision

1. **Navigation follows Unreal Editor's perspective viewport** (the same scheme
   as Photon's live sample, `samples/21_photon_live/photon_camera.*`):
   RMB + mouse looks around; RMB + W A S D flies, Q / E go down / up, Shift
   triples the speed, the wheel while flying sets the speed; LMB drag moves
   along the ground and turns; MMB drag or LMB + RMB pans; the wheel moves
   forward and back; Alt + LMB orbits, Alt + RMB dollies and Alt + MMB pans
   around the surface under the view centre. Fly movement eases in and out
   (14 s⁻¹) so key presses do not jolt the image.
2. The camera stays an eye with heading, pitch and a pivot distance. Looking
   turns about the eye; orbiting turns about the pivot. Alt drags re-aim the
   pivot at the surface under the view centre with a CPU ray cast against the
   scene's analytic shapes, so orbiting always circles what is being looked
   at.
3. While a navigation drag is active the widgets context sends it the mouse
   wheel as well as keys (the drag owns the input, as relative mouse mode
   already did for keys).
4. *(Superseded by ADR 0016's smaller arena, after users found this one too busy.)*
   **The default level is an original blockout arena**, not a copy of any
   engine's template map: a 40 m grid-floored square with 5 m walls on three
   sides and a low south wall with a gate; a tower with a team-coloured dome
   (orange west, blue east) at each corner; a U of 3 m high ground (west and
   east platforms joined by a north walkway) reached by a 22° ramp onto each
   side platform and a 12-step stair to the walkway; a pergola of columns,
   beams and slats over the walkway, which casts a ladder of shadows; a
   stepped round dais in the centre with four posts and a white monument
   sphere (the startup selection); angled cover walls and crates in the
   lanes. Surfaces use the new Grid pattern (a line every metre, a stronger
   one every fourth). Ramps are tilted slabs whose low end and underside sink
   into the floor and the platform, so no wedge primitive is needed.
5. The view opens wide (60° vertical, about Unreal's 90° horizontal on a
   typical viewport) from just inside the gate, looking down the arena's axis.

## Consequences

- Blender users lose middle-mouse orbit; Alt + LMB still orbits. A preference
  for the navigation scheme can come later without changing the camera model.
- Fly keys only move while the right button is held, so they never clash with
  editor shortcuts.
- The arena uses rough dielectrics only (no traced mirrors or glass), but its
  ~70 objects cost more than the old studio on a low-end GPU: Intel HD 530,
  1170x800, Auto (Low) holds 46 fps headless with 21 ms GPU frames (edge
  anti-aliasing 5.7 ms, shading 4.5, sun shadows 3.9).
- `editor_shell_test` checks the level's structure (one sun, one floor plane,
  two ramps, a stair, grid surfaces, nothing below the floor).
