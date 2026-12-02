#pragma once

#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

// The Cyber icon set: rounded line icons with round caps and joins, drawn
// procedurally on a 16-unit grid so they stay crisp at every UI scale.
enum class Icon : u8
{
    None = 0,
    DisclosureRight,
    DisclosureDown,
    ChevronDown,
    ChevronLeft,
    ChevronRight,
    Check,
    Search,
    Close,
    EditorViewport,
    EditorOutliner,
    EditorProperties,
    Scene,
    Collection,
    ObjectMesh,
    ObjectCamera,
    ObjectLight,
    PropertiesObject,
    PropertiesScene,
    Eye,
    Palette,
    Layout,
    PropertiesHitbox,  // a wireframe box: the object's collision shape
    EditorLog,         // lines of text in a panel: the Log editor
    Info,              // an "i" in a circle
    Warning,           // an exclamation mark in a triangle
    Error,             // a cross in a circle
};

// Draws `icon` centred in `rect` (the icon uses the largest centred square).
void DrawIcon(DrawList& list, Icon icon, const Rect& rect, Color color) noexcept;

// A chevron pointing right, rotated by `angle` radians (pi/2 points down).
// Used for disclosure arrows that turn as panels open.
void DrawChevron(DrawList& list, Vec2 center, f32 size, f32 angle, f32 stroke, Color color) noexcept;

// A checkmark drawn progressively: `progress` 0 draws nothing, 1 the full mark.
void DrawCheckmark(DrawList& list, const Rect& rect, f32 progress, f32 stroke, Color color) noexcept;

}  // namespace cyber::widgets
