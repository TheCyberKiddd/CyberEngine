#pragma once

#include <cyber/core/types.h>
#include <cyber/render_bridge/types.h>

namespace cyber::editor
{

using cyber::core::f32;
using cyber::core::u32;
using cyber::core::u8;
using cyber::core::usize;

// The interface size presets; Custom is any other scale.
enum class InterfaceSize : u8
{
    Compact = 0,
    Small,
    Medium,
    Large,
    Custom,
};

// The typeface the interface is set in.
enum class InterfaceFont : u8
{
    PtSans = 0,   // PT Sans, shipped with the engine
    SegoeUi,      // the Windows system face
    Handwritten,  // Segoe Print
};

[[nodiscard]] const char* InterfaceFontName(InterfaceFont font) noexcept;

// The editor's user preferences. Plain values; the shell applies them and
// saves them when they change.
struct Preferences
{
    // Interface. The scale multiplies the display's DPI scale.
    f32 interfaceScale = 0.85f;
    bool classicTheme = false;
    InterfaceFont font = InterfaceFont::PtSans;
    // Viewport: the quality new 3D viewports start with.
    render_bridge::Quality viewportQuality = render_bridge::Quality::Auto;
    // The frame rate viewports hold with dynamic resolution (Unreal's
    // r.DynamicRes): render and lighting resolution follow the GPU time every
    // frame, the quality preset's features never change, and moving and still
    // frames render alike. 0 = off (always the preset's full resolution).
    u32 viewportFrameRate = 60;
    // The GPU share a viewport uses while a still view settles (its final
    // half second of frames), leaving the rest for the desktop and the UI
    // (1 = all of it).
    f32 refineGpuShare = 0.7f;

    // Saving: save the open project on its own every autoSaveMinutes while
    // it has unsaved changes. Off until the user turns it on.
    bool autoSave = false;
    u32 autoSaveMinutes = 5;
};

// The scale of a preset (Custom returns the Medium scale).
[[nodiscard]] f32 InterfaceSizeScale(InterfaceSize size) noexcept;
// The preset `scale` matches, or Custom.
[[nodiscard]] InterfaceSize InterfaceSizeFor(f32 scale) noexcept;
[[nodiscard]] const char* InterfaceSizeName(InterfaceSize size) noexcept;

// Reads preferences.ini from the user settings directory into `out`. Missing
// or unreadable files and unknown keys leave the defaults in place. Returns
// true when a file was read.
bool LoadPreferences(Preferences& out) noexcept;
// Writes `preferences` to preferences.ini in the user settings directory.
[[nodiscard]] bool SavePreferences(const Preferences& preferences) noexcept;

}  // namespace cyber::editor
