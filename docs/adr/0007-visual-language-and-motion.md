# 0007 — Visual language and motion

- **Status:** accepted
- **Date:** 2026-11-23
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M1, ADR 0006, [UI kit design note](../design/ui-kit-M1.md)

## Context

The first editor shell matched Blender's palette closely. The owner asked for
something cozier and more modern, with plenty of animation, built around the
Cyber Engine mark: an orange ribbon wrapped around a dark, cool-tinted cube.

Animation must not compromise the kit's guarantees: idle UIs draw nothing,
hit testing is exact, tests run headless and deterministically, and every
control keeps working when animation is skipped.

## Decision

1. **Two themes, one structure.** *Ember* (default) is the Cyber Engine look:
   charcoal with the cube's cool tint, the logo's orange (`#F26A1F`) as the
   only accent, larger radii, more spacing, soft shadows, and semibold
   headings. *Classic* keeps Blender's dense flat palette. Themes differ only
   in data (`ThemeColors`, `ThemeMetrics`); controls never branch on theme.
2. **Themes morph.** Every theme field is a `Color` or an `f32`, so a theme
   change cross-fades colours *and* metrics over 0.45 s (`Theme::Lerp`).
3. **Motion vocabulary** (`<cyber/widgets/animation.h>`):
   - *Smoothed* values (exponential approach) for things that follow a moving
     target: hover fades, sliding pills, highlights, scroll.
   - *Timelines* with easing for one-shot transitions: menu opening, panel
     expansion, editor and workspace switches, the launch intro.
   - Durations stay short (0.15–0.45 s) and use ease-out, so the UI never
     feels slower than the user.
4. **Animation is presentation only.** Layout and hit testing always use final
   positions; animated offsets and opacity are applied while painting. A
   click during an animation lands where the control will be.
5. **Frame-rate independent and event-driven.** Animations advance by elapsed
   time. A widget animates only while its Tick reports motion; afterwards the
   UI returns to zero idle frames.
6. **Opacity is a draw-list feature** (`PushOpacity`), so any subtree can fade
   without the controls inside knowing.
7. **Brand assets come from the executable.** The editor embeds
   `content/engine/branding/cyber_engine.ico` as resource 1;
   `application::LoadApplicationIcon` renders it at the needed size through the
   OS, so the window icon, top-bar mark, watermark, and splash need no image
   decoder (ADR 0004: no third-party code).

## Consequences

### Positive

- A distinct, warm identity tied to the logo, with Classic one click away.
- Motion is consistent because every control uses the same primitives.
- Tests stay deterministic: they drive time explicitly through the offscreen
  host and can settle any animation.

### Negative

- Shadows, gradients, and images raise the CPU frame cost (4.6 ms in Release
  at 1600×900, within the 8 ms budget). Frames are only drawn while something
  moves; the GPU backend removes the cost.
- Colours cached by long-lived widgets (icon tints in the outliner and tabs)
  refresh on the next rebuild rather than mid-cross-fade.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Keep only the Blender palette | Not the requested direction; Classic remains available. |
| Per-control ad hoc animation code | Inconsistent timing and easing; harder to test. |
| Animate layout (move real bounds) | Hit targets would move under the pointer; tests become timing-sensitive. |
| Decode the PNG inside the icon ourselves | Needs an inflate implementation; the OS already renders icons at any size. |
