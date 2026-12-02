# 0017 — A sunlit court as the default level, and benchmark views

- **Status:** accepted
- **Date:** 2026-11-30
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0014 (blockout default level), ADR 0016 (collections),
  Photon ADR 0041

## Context

The 14-object arena of ADR 0016 read as an empty walled square. The default
level should feel like a game space from the first frame: a clear, sunny day,
a round centre to gather around, and high ground reached by ramps. The level
is original; it is not a copy of any engine's template level.

Shadow and outline artefacts were reported on close views that the GPU
benchmark could not reproduce: it only rendered the startup view.

## Decision

1. `Scene::PopulateDefault` builds a 40 m walled court, all in the "Arena"
   collection (22 objects):
   - the centre: a two-step round dais (6 m and 3.5 m cylinders) with the
     selected sphere on top and four columns on its rim;
   - high ground: platforms 2 m high on the north and south sides, each
     with a 20-degree ramp up to it, on opposite sides;
   - cover and colour: an orange cube on the north platform, a blue cube
     and two low walls on the floor.
   The sun stays a clear mid-afternoon sun, 44 degrees up. The startup view
   (viewport and benchmark) looks at the centre from the south-west: target
   (0, 0, 1), 22 m away, yaw -118 degrees, pitch 28 degrees.
2. `CyberEditor --gpu-benchmark --view x,y,z,distance,yaw,pitch` renders
   around any orbit view (`editor::BenchmarkView`). Its defaults are the
   startup view, so a reported artefact can be reproduced, dumped and
   compared headless.

## Consequences

- Tests check the collection, the two ramps and their tilt, that every mesh
  rests on or above the floor, and the object count of 22.
- The level has eight more objects than before: on the Intel HD 530 (Auto,
  60 fps budget) the renderer alone takes 19.7 ms per moving frame (Photon
  ADR 0041 has the breakdown).
