# 0013 — Auto viewport quality

- **Status:** accepted
- **Date:** 2026-11-29
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0011 (real-time viewport), ADR 0010 (preferences), Photon
  ADR 0036 (automatic scalability)

## Context

The viewport's quality menu offered fixed presets (Low to Cinematic) with
Cinematic as the default, and the frame-rate target only lowered the resolution.
Photon now has tiers that really change what a frame costs (ADR 0036), plus an
automatic mode that picks the tier for the GPU and remembers it. A fixed
Cinematic tier can no longer hold 60 fps on a low-end GPU (37 fps on an
Intel HD 530), while Auto holds about 62 fps there and climbs to Cinematic with
supersampling on a fast GPU.

## Decision

1. `render_bridge::Quality::Auto` (mirrors `CG_QUALITY_AUTO`). The bridge falls
   back to High on a renderer that rejects it.
2. **Auto is the default** for new installs (`viewport.quality = auto`) and is
   the first entry of the viewport's quality menu and the Default Quality
   preference. Existing preference files keep the quality the user saved.
3. The viewport status line shows the tier Auto chose, for example
   "Auto (Low)", from `FrameStats::tier` (`cg_frame_info::quality_tier`).
4. `CyberEditor --gpu-benchmark --quality <low..cinematic|auto>` measures any
   tier and reports each phase's worst GPU and wall frame time, the measure of
   smoothness.

## Consequences

- Every PC gets the best tier it can hold at the frame-rate target, chosen once
  and then remembered, with no settings to tune.
- A user who saved Cinematic keeps Cinematic; on a slow GPU that means fewer
  than 60 fps until they choose Auto.
- On the first run on a new GPU, Auto has one visible hitch while it settles.
