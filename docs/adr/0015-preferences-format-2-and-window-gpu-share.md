# 0015 — Preferences format 2 and a GPU share for the window

- **Status:** accepted
- **Date:** 2026-11-29
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0010 (preferences), ADR 0011 (real-time viewport), ADR 0013
  (Auto viewport quality)

## Context

ADR 0013 made Auto the default viewport quality but kept the quality saved in
existing preference files. Files written before it hold `cinematic`, the old
default, which nobody chose: such users stayed on a tier that holds about
37 fps on an Intel HD 530. Measuring the interactive editor (not the headless
benchmark) also showed that a viewport given the whole frame budget keeps an
integrated GPU saturated: the desktop compositor and the frame read-back then
queue behind it, the window's GDI blit grows from 1.3 ms (idle GPU) to
9–12 ms, and the editor delivered 36–40 fps against the 60 fps target.

## Decision

1. Preference files carry `preferences.version` (now 2). A file without it
   that saved `viewport.quality = cinematic` loads as Auto; any quality saved
   by format 2 is kept as chosen.
2. The viewport's dynamic-resolution budget is 85% of the frame-rate target's
   frame time, leaving the rest of the GPU to the window system.
3. `CyberEditor --quality Q` and `--frame-rate N` also apply to an interactive
   session (not saved), for measuring the editor as users run it.

## Consequences

- Users of old preference files see Auto once; picking Cinematic in the menu
  sticks from then on.
- The render resolution is slightly lower at the same target. The remaining
  gap between the editor and the headless renderer (on the HD 530, 30–36 fps
  in the editor against 46 fps headless) is the read-back and GDI path itself;
  presenting the viewport straight from the GPU (Photon's set_present_target)
  removes it and is the next step.