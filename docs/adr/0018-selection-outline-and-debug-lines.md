# 0018 — Selection outline and debug lines in the viewport

- **Status:** proposed
- **Date:** 2026-11-30
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0008 (render bridge), ADR 0016 (direct presentation),
  Photon ADR 0042

## Context

Clicking an object in the outliner selected it, but the 3D viewport showed
nothing. The owner asked for Blender's outline on selected objects, in a
colour of Cyber's own, and for debug lines: physics hitboxes (Kinetic),
bounds, and guides for future tools.

The viewport presents path-traced frames straight to the window (ADR 0016).
A CPU overlay would have to rebuild silhouettes of path-traced primitives on
every camera move and would lag the image, so the renderer draws both
(Photon ADR 0042).

## Decision

- **Bridge.**
  - `SceneItem::selection` (`None`, `Selected`, `Active`) reaches the
    renderer as instance flags.
  - `SceneDesc::lines` carries debug lines in engine space (+Z up). The
    bridge converts them and sends them only when they change.
  - `Viewport` and `AsyncViewport` gain `SetOverlayStyle`, and `Viewport`
    gains `SetDebugLines` and `SupportsOverlays`. A renderer without
    `CG_CAPABILITY_SELECTION_OUTLINE` and `CG_CAPABILITY_DEBUG_LINES`
    simply shows neither.
  - `BoxLines` (in `conversion.h`) turns a transform into the 12 edges of
    its box, for hitboxes and bounds.
- **Editor.**
  - `DescribeScene` marks selected meshes; the active one gets the brighter
    outline.
  - A selection change now re-sends the scene. Only the outline changes;
    lighting and convergence do not restart.
  - The outline is two pixels at 100 % interface scale and scales with the
    interface.
  - **Click to select**, as in Blender and Unreal:
    - a left click selects the visible mesh under the cursor;
    - Shift-click adds or removes it;
    - a click on empty space clears the selection;
    - a left press that moves more than 4 px is a navigation drag, as
      before, and small jitter during a click no longer nudges the camera.

    The pick ray uses the renderer's own camera (vertical field of view over
    the viewport's aspect), and `PickSceneObject` is the tested scene
    query.
- **Hitboxes** (the owner asked for the simplest version: show and remove).
  - Every mesh has a hitbox the player collides with, shaped like the mesh
    (`SceneObject::hasHitbox`, true by default).
  - This holds globally: objects added later through `Scene::AddObject` get
    one too, with nothing to set up.
  - A third Properties tab, **Hitboxes**, shows the active object's hitbox
    with one button: Remove Hitbox (the player goes through the object) or
    Add Hitbox.
  - While the tab is open the viewport draws the selected objects' hitboxes
    as green debug lines (`AppendHitboxLines`):
    - a box: its 12 edges;
    - a sphere: three great circles;
    - a cylinder: two rings and four sides.
  - The ground plane is infinite. As Unreal draws infinite planes (a window
    around an anchor, `DrawDebugSolidPlane`), it shows a 60 m window of 10 m
    grid lines around the camera's target. The window snaps to the world's
    10 m grid, so it stays put while the camera moves within a cell.
- **Outline and occlusion.** The outline is the selected objects' whole
  silhouette, also where something stands in front, as Blender draws it.
  Cutting it where something was in front used the renderer's
  low-resolution depth and flickered.
- **Colours.**
  - Selected: electric cyan, sRGB `#0099FF`.
  - Active: bright cyan, sRGB `#5CF0FF`.

  Blender's orange belongs to Blender. Cyan reads against the warm sunlit
  court and the blue sky alike, and is clearly not a material colour.
- **Tooling.** `CyberEditor --gpu-benchmark --hitboxes` draws every mesh's
  hitbox, to check the line path headless.

## Consequences

### Positive

- The selection is visible at once, at the window's full resolution, and
  costs almost nothing.
- Kinetic's debug draw (hitboxes, contacts) has a path to the screen
  through `SceneDesc::lines`. Physics can use it when Play mode is built.

### Negative

- A selected object hidden entirely behind another shows no outline (as in
  Blender without X-ray).
- No user preference for the colours yet; `OverlayStyle` is ready for one.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Outline on the CPU in the editor overlay | Needs silhouettes of path-traced shapes each frame, lags the presented image, and redraws the whole overlay on every camera move. |
| Blender's orange | Not Cyber's identity. The orange theme accent would also make the outline look like a UI element. |
| Restart refinement when the selection changes | A selection is not a scene change; restarting would make the image flicker on every click. |
