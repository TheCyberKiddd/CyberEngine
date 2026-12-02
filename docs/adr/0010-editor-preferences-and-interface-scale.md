# 0010 — Editor preferences and a user interface scale

- **Status:** accepted
- **Date:** 2026-11-24
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0006 (UI kit), ADR 0007 (visual language), ADR 0009

## Context

The UI drew at the display's DPI scale only. At 100% scaling on a 1080p
monitor, with the handwritten face, it looked too big, and there was no way to
change it, the theme, or the font, short of a command-line flag. Settings
also did not persist between runs.

## Decision

1. **Two scales.** `widgets::Context` keeps the display's DPI scale and a user
   *interface scale*; the effective scale is their product.
   `SetInterfaceScale` (0.5–2.0) and `SetFontStyle` (handwritten or system)
   rebuild fonts and relayout; everything sized through `Px` follows.
2. **`editor::Preferences`** holds the user's choices: interface scale, theme,
   font style, and the quality new viewports start with. It persists as
   `preferences.ini` (plain `key = value`) in
   `application::UserSettingsDirectory()` (`%APPDATA%\Cyber Labs\Cyber Engine`),
   written to a temporary file and renamed so a crash never truncates it.
   Unknown keys and bad values are ignored.
3. **Edit ▸ Preferences… (Ctrl+,)** opens a modal Preferences window over the
   editor with category tabs: *Interface* (UI Size presets Compact 75%,
   Small 85%, Medium 100%, Large 125%; Resolution Scale; Theme; Font) and
   *Viewport* (Default Quality). Changes apply at once and save automatically;
   Reset to Defaults restores them.
4. **The default interface size is Small (85%).**
5. Captures and tests use the default preferences, never the user's file, so
   they stay reproducible.

## Consequences

### Positive

- The interface size is the user's choice, independent of Windows scaling.
- New preferences are one field, one ini key, and one row in the window.

### Negative

- Changing the scale rebuilds the glyph atlases (a few milliseconds per
  change, also while dragging the Resolution Scale field).

### Neutral

- The settings file is per user and roams with the Windows profile.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Change the theme's sizes | Mixes the theme (look) with the user's size and forces a theme per size. |
| A JSON settings file | Needs a JSON reader; `cyber_config` (M2) will replace the ini with the engine's configuration layers. |
| A separate OS window for Preferences | The editor has one window; a modal card keeps popups, focus, and theming in one place. |

## Follow-up

- Move persistence to `cyber_config` when it lands (M2).
- Key bindings, autosave, and per-viewport overlay options as further
  categories.
