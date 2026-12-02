# Physics and Play mode — design

- **Status:** proposed (awaiting owner approval)
- **Date:** 2026-11-29
- **Milestone:** pulls the first slice of M5 (Simulation) forward, at the
  owner's request, ahead of M2–M4. Record this in the next free ADR
  (0017 and 0018 have since been used; take 0019 and 0020).
- **Related:** Kinetic Engine `docs/design/kinetic-1.0-design.md` (the physics
  product itself), ADR 0004 (no third-party code), ADR 0008 (conventions),
  ADR 0016 (direct presentation and overlays).

This is the build brief for everything on the Cyber Engine side. Decisions
taken on the owner's behalf are marked **(call)**.

---

## 1. What the owner wants

> Select an object, open the physics properties, click **Add Physics**: it has
> gravity and all other physics, and it interacts with other hitboxes,
> including the player.

So the first deliverable is:

1. A **Physics** tab in the Properties editor with an **Add Physics** button.
2. Every mesh object has a **hitbox** derived from its shape automatically.
3. A **Play** mode: physics runs, the owner walks around as a player who
   collides with everything and pushes physics objects; stopping restores the
   level exactly as it was.
4. A **Simulate** mode: physics runs while the editor camera stays free (no
   player), like Unreal's Simulate.

The physics itself is **Kinetic Engine**, a separate product loaded as
`kinetic.dll` (owner's choice "A", 2026-11-29). Cyber Engine never contains
physics algorithms.

## 2. Ground rules for the builder

- **No git or gh, ever.** Do not init, add, commit, branch or push. Edit files in
  the folders only; the owner handles version control.
- No third-party code. No trace of tools or assistants in any file.
- Build in a scratch directory outside the tree, never inside it.
- Keep docs current: ADRs, `docs/design/`, module `MODULE.md`, `CHANGELOG.md`.
- The editor must stay at its current frame rate in Play mode (60+ fps on the
  owner's HD 530 machine with the default arena).
- Never pop up editor windows during automated checks; use headless paths.

## 3. Architecture

```text
CyberEditor.exe
  └─ cyber_editor (editor domain)
       ├─ Physics tab, Play/Simulate/Stop, player, hitbox overlay
       └─ PlaySession  ── uses ──►  cyber_physics (runtime domain, order 130)
                                        │  C++ façade, engine types only
                                        ▼
                               include/kinetic/kinetic.h   (the only Kinetic header)
                                        │  knGetApi, loaded with cyber/platform/library.h
                                        ▼
                                   kinetic.dll  (next to the exe)
```

### 3.1 `cyber_physics` (runtime module)

- Change `engines/modules.json` entry `cyber_physics`: status `scaffolded`
  then `active`; `depends` becomes
  `cyber_core, cyber_math, cyber_memory, cyber_platform, cyber_perf` (drop
  `cyber_resource` and `cyber_world`, which do not exist yet; the world
  integration is added when M3 lands). Remove "Destruction and cloth in the
  first release" from `non_goals`: the owner wants both (Kinetic phases K3/K4).
  Add Kinetic under `external` alongside Photon with a `minimum_abi`.
- Run `scripts/layer_check.py` after the manifest change.
- Public headers in `include/cyber/physics/`. **No `kn_` type appears in a
  public header** (existing invariant). The façade:

  | Type | Role |
  |---|---|
  | `PhysicsRuntime` | Loads `kinetic.dll` (path next to the executable, or `KINETIC_PLUGIN_PATH` env for development), checks `KN_ABI_VERSION`, owns the `kn_api` table. One per process. Clear error text when the DLL is missing or too old; the editor still runs, with Play disabled and the reason in a tooltip. |
  | `PhysicsWorld` | One Kinetic world. `CreateBody(const BodyDesc&) -> BodyId`, `DestroyBody`, `Step(f32 fixedDt)`, `ReadPoses(span<BodyId>, span<Pose>)`, `ReadPreviousPoses`, `SetKinematicTargets`, `ApplyImpulse`, `Raycast`, `SaveState/LoadState`, `DebugDraw(LineSink&)`. |
  | `Character` | Wraps Kinetic's character controller: `Move(desiredVelocity, dt)`, `IsGrounded`, `Position`. |
  | `ShapeDesc`, `BodyDesc`, `PhysicsMaterial`, `Pose`, `RayHit` | Plain engine structs mirroring section 4. |

- Conversion: engine and Kinetic share conventions (+Z up, metres), so only
  Euler degrees ↔ quaternion conversion happens here. **Use the same XYZ Euler
  convention as `render_bridge` (`conversion.h`); factor the shared math into
  one place rather than writing a second Euler routine** (call).
- Tests (`engines/cyber_physics/tests/`): plugin loads; a mismatched ABI is
  rejected cleanly; a 2 m box dropped from z = 5 onto a plane rests at
  z = 1.000 ± 0.001 after 3 s; raycast hits the right body; save/load state
  round-trips exactly.

### 3.2 Build integration (`cmake/CyberEngineKinetic.cmake`)

Mirror `CyberEnginePhoton.cmake`:

- **SOURCE mode:** `add_subdirectory(<kinetic> EXCLUDE_FROM_ALL)` with Kinetic's
  tests/samples/benchmarks off. Search order:
  `CYBER_ENGINE_KINETIC_SOURCE_DIR` → env `KINETIC_ENGINE_DIR` →
  `external/KineticEngine` → `../Kinetic Engine` → `../KineticEngine`.
- **PACKAGE mode:** `find_package(Kinetic CONFIG)`.
- Engine links only the header-only interface target (`kinetic::api`); the
  DLL is a runtime dependency copied next to `CyberEditor.exe` post-build,
  and installed by `scripts/install.ps1`.
- MSVC runtime setting forced to match the engine's before the subdirectory
  is added.

## 4. Editor data model

Add to `SceneObject` (`editor/cyber_editor/include/cyber/editor/scene.h`):

```cpp
enum class BodyType : u8 { Static = 0, Dynamic, Kinematic };
enum class HitboxShape : u8 { Auto = 0, Box, Sphere, Capsule, Cylinder, ConvexHull, Mesh, None };

struct PhysicsSettings
{
    // Collision: every mesh object has it by default (Unreal's model).
    bool collision = true;
    HitboxShape hitbox = HitboxShape::Auto;
    f32 friction = 0.6f;
    f32 restitution = 0.0f;
    bool isTrigger = false;

    // Rigid body: present only after "Add Physics".
    bool simulate = false;              // set by Add Physics
    BodyType bodyType = BodyType::Dynamic;
    f32 mass = 0.0f;                    // 0 = from density and volume
    f32 density = 1000.0f;              // kg/m^3 (call: water-like default)
    f32 linearDamping = 0.05f;
    f32 angularDamping = 0.05f;
    f32 gravityScale = 1.0f;
    bool continuous = false;            // CCD for fast objects
    bool startAwake = true;
    bool lockPosition[3] = {};
    bool lockRotation[3] = {};
};
```

`SceneObject` gains `PhysicsSettings physics;`. There is no scene file format
yet, so these settings live in memory only until `cyber_serialization` exists;
note this in the CHANGELOG.

### Automatic hitboxes (`HitboxShape::Auto`)

Editor primitives are scaled unit shapes (see `render_bridge/types.h`), so:

| `MeshShape` | Hitbox | Size |
|---|---|---|
| Box | box | half extents = `scale` |
| Sphere, uniform scale | sphere | radius = `scale.x` |
| Sphere, non-uniform | scaled sphere (ellipsoid, exact) | scale |
| Cylinder | cylinder (scaled if `scale.x != scale.y`) | radius = `scale.x`, half height = `scale.z` |
| Plane | infinite plane, **always static** (Add Physics is disabled for planes, with a tooltip saying why) | — |

Camera and light objects never get hitboxes.

## 5. Physics tab (Properties editor)

- New tab after "Object": icon `widgets::Icon::PropertiesPhysics` (new icon,
  drawn in the existing icon style), label **"Physics"**, shown when the active
  object is a mesh. (The owner said "in modifiers"; Cyber Engine has no
  modifier stack, so physics gets its own tab as in Blender. Call — easy to
  rename.)
- **Collision** panel, always present: Collision on/off, Hitbox shape,
  Friction, Bounciness (restitution), Is trigger.
- **Add Physics** button (full-width, primary style) when `simulate == false`.
  Clicking it sets `simulate = true` and rebuilds the tab.
- **Rigid Body** panel when `simulate == true`: Body type, Mass (with
  "auto" shown when 0), Gravity scale, Damping (linear, angular), Continuous
  collision, Start awake, Lock position X/Y/Z, Lock rotation X/Y/Z, and a
  **Remove Physics** button.
- With several objects selected, Add Physics applies to all selected meshes.
- Every change calls `m_scene.NotifyChanged(SceneChange::Values)`.
- The Object context menu in the viewport and outliner also gets
  "Add Physics" / "Remove Physics" (call).

## 6. Play and Simulate

### Controls

- Top bar, to the right of the workspace switcher: **Play** (▶), **Simulate**,
  and while running **Stop** (■) (call: global, like Unreal's main toolbar).
- Shortcuts: **Alt+P** Play, **Alt+S** Simulate, **Esc** stops (Unreal's keys).
- While running, a thin coloured border around the viewport and a small
  "Playing — Esc to stop" label in the viewport overlay.

### `PlaySession` (editor, `src/play_session.{h,cpp}`)

**Start**

1. Snapshot every `SceneObject`'s `location`, `rotation`, `scale` and
   `physics` (a plain array copy; cheap).
2. Create a `PhysicsWorld` (gravity (0, 0, −9.81), 60 Hz, 4 substeps).
3. For each visible mesh with `collision == true`: create a body
   (static, or the object's `bodyType` if `simulate`) with the auto or chosen
   hitbox, material from friction/restitution, and `userData` = object index.
4. **Play only:** spawn the player at the editor camera's position, dropped to
   the ground below it with a downward shape cast (call: Unreal's "play from
   here"; a Player Start object comes later with the world engine).
5. Lock editing: Properties fields become read-only; the outliner still
   selects (useful for watching values).

**Every editor frame** (`EditorShell::Tick`, game thread)

1. Accumulate real time; run `Step(1/60)` while the accumulator ≥ 1/60, at
   most 4 steps per frame (drop the rest to avoid a spiral after a stall).
2. Read current and previous poses for dynamic and kinematic bodies in one
   batch; interpolate by `alpha = accumulator / dt` so motion is smooth at any
   display rate.
3. Write the interpolated pose into the moved objects' `location`/`rotation`
   (quaternion → XYZ Euler degrees), then one
   `NotifyChanged(SceneChange::Values)`; the viewport's existing `PushScene`
   path sends it to Photon.

**Stop**

Destroy the world and character, restore the snapshot exactly, unlock
editing, `NotifyChanged(Values | Structure)`. Any object the owner moved during
Play returns to where it was.

### Renderer interaction (verify, don't assume)

- `AsyncViewport::SetScene` diffs items by key, and the plugin updates
  instances. Moving objects every frame must take the cheap path: confirm that
  only transforms change (no `structureChanged`), that TSR uses per-object
  motion for them, and that probes are not all invalidated each frame. Measure
  the editor with 20 moving bodies: it must stay within 5 % of the idle frame
  rate.
- If `SetScene` is too costly per frame, add a transforms-only update to
  `render_bridge` instead of working around it in the editor.

## 7. The player (Play mode only)

| Item | Value (call: tunable constants in one header) |
|---|---|
| Body | Kinetic character controller, capsule radius 0.35 m, height 1.8 m |
| View | first person, eye height 1.65 m, fov = viewport fov |
| Move | WASD, walk 5 m/s, Shift sprint 9 m/s, ground acceleration 40 m/s² |
| Jump | Space, apex ≈ 1.2 m |
| Crouch | Ctrl, height 1.2 m, stands only if the space is free |
| Step / slope | step height 0.4 m, max slope 45° |
| Mouse | captured relative look while playing (cursor hidden); Esc releases and stops |
| Pushing | walking into dynamic bodies pushes them with a force proportional to their mass ratio |
| Poke | left click applies an impulse (8 N·s, call) to the physics object under the crosshair, so interaction is testable without gameplay code |

Input comes from the existing viewport event path (`ViewportEditor` key and
mouse handling); in Play mode the viewport routes keys to the player instead
of the fly camera. The camera follows the character's interpolated position.

## 8. Hitbox overlay

Viewport overlay menu gets **Show Hitboxes** (off by default; on automatically
while the Physics tab is open, call). Lines come from
`PhysicsWorld::DebugDraw` while running, or from the same shape math in edit
mode, projected and drawn by the editor overlay (Photon's plugin does not
implement `draw_debug_lines`). Colours: static grey, dynamic green, sleeping
dark green, kinematic blue, trigger yellow, the player cyan.

## 9. Tests

- `cyber_physics` tests (section 3.1).
- `editor_shell` test: select the default arena's first prop, Add Physics,
  start Play headless, tick 180 frames at a fixed 1/60, check the prop fell
  and came to rest on what is under it, Stop, check every object's transform
  equals the snapshot bit for bit.
- Headless benchmark: `CyberEditor --gpu-benchmark` gains `--play` to measure
  frame time with physics running.

## 10. Docs to write while building

- ADR 0019 — physics is the Kinetic product, loaded through a stable C ABI
  (owner's choice A; alternatives B and C rejected), and M5's first slice is
  pulled forward.
- ADR 0020 — Play/Simulate sessions: snapshot-restore, fixed step with
  interpolation, play-from-camera, input routing.
- `docs/architecture/kinetic-boundary.md`, modelled on `photon-boundary.md`.
- `engines/cyber_physics/docs/MODULE.md` and `README.md`; CHANGELOG entry.

## 11. Order of work

Kinetic K0 and K1 come first (in the Kinetic folder). Then, in this repo:

1. `CyberEngineKinetic.cmake` + `cyber_physics` façade + tests.
2. `PhysicsSettings` + Physics tab.
3. `PlaySession` with Simulate (no player).
4. Player + Play mode + input routing.
5. Hitbox overlay.
6. Renderer per-frame check and benchmark; docs.

Kinetic phases K2–K6 (joints, destruction, cloth and soft bodies, vehicles,
ragdolls, fluids) each get their own editor design when they start.
