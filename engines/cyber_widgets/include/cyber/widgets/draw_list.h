#pragma once

#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

class GlyphAtlas;
class Image;

enum class DrawOp : u8
{
    FillRect,
    FillRoundRect,
    StrokeRoundRect,
    // Fills the parts of the rectangle outside its rounded shape: used to mask
    // the corners of rounded areas over arbitrary content.
    FillRoundRectInverse,
    FillVerticalGradient,
    FillConvex,
    // A soft shadow: a rounded rectangle whose edge fades out over `width`.
    FillShadow,
    Image,
    Glyphs,
    PushClip,
    PopClip,
};

struct DrawCommand
{
    DrawOp op = DrawOp::FillRect;
    Color color{};
    Color color2{};
    Rect rect{};
    CornerRadii radii{};
    f32 width = 0.0f;
    u32 first = 0;
    u32 count = 0;
    const GlyphAtlas* atlas = nullptr;
    const widgets::Image* image = nullptr;
};

// A glyph placed on the screen, referencing a region of a GlyphAtlas page.
struct GlyphInstance
{
    i32 x = 0;
    i32 y = 0;
    u16 atlasX = 0;
    u16 atlasY = 0;
    u16 width = 0;
    u16 height = 0;
    u16 page = 0;
};

// A backend-neutral list of drawing commands for one frame. Widgets record into
// it; a backend (the CPU rasterizer today, Photon later) consumes it. Axis-
// aligned rectangles are snapped to whole pixels for crisp edges; polygons and
// curves are anti-aliased by the backend.
class DrawList
{
public:
    explicit DrawList(memory::Allocator& allocator) noexcept;

    void Clear() noexcept;

    void FillRect(const Rect& rect, Color color) noexcept;
    void FillRoundRect(const Rect& rect, const CornerRadii& radii, Color color) noexcept;
    void StrokeRoundRect(const Rect& rect, const CornerRadii& radii, f32 width, Color color) noexcept;
    void FillRoundRectInverse(const Rect& rect, const CornerRadii& radii, Color color) noexcept;
    void FillVerticalGradient(const Rect& rect, Color top, Color bottom) noexcept;
    // Points in either winding order; the polygon must be convex.
    void FillConvex(const Vec2* points, usize count, Color color) noexcept;
    void Line(Vec2 from, Vec2 to, f32 width, Color color) noexcept;
    // A stroked path with round joins and round caps.
    void Polyline(const Vec2* points, usize count, f32 width, Color color) noexcept;
    // A soft shadow around `rect` (uniform corner radius), fading over `blur`.
    void FillShadow(const Rect& rect, f32 radius, f32 blur, Color color) noexcept;
    // Draws an image stretched into `rect`, multiplied by `tint`.
    void DrawImage(const widgets::Image& image, const Rect& rect, Color tint = Color{255, 255, 255, 255}) noexcept;
    void FillCircle(Vec2 center, f32 radius, Color color) noexcept;
    void StrokeCircle(Vec2 center, f32 radius, f32 width, Color color) noexcept;
    void Glyphs(const GlyphAtlas& atlas, const GlyphInstance* glyphs, usize count, Color color) noexcept;

    // Clips subsequent commands to `rect` intersected with the current clip.
    void PushClip(const Rect& rect) noexcept;
    void PopClip() noexcept;

    // Multiplies the alpha of everything recorded until the matching PopOpacity
    // by `opacity` (nested values multiply). Used for fades of whole subtrees.
    void PushOpacity(f32 opacity) noexcept;
    void PopOpacity() noexcept;
    [[nodiscard]] f32 Opacity() const noexcept
    {
        return m_opacity;
    }

    [[nodiscard]] const memory::DynamicArray<DrawCommand>& Commands() const noexcept
    {
        return m_commands;
    }

    [[nodiscard]] const memory::DynamicArray<Vec2>& Points() const noexcept
    {
        return m_points;
    }

    [[nodiscard]] const memory::DynamicArray<GlyphInstance>& GlyphInstances() const noexcept
    {
        return m_glyphs;
    }

private:
    void Push(DrawCommand command) noexcept;
    [[nodiscard]] Color Fade(Color color) const noexcept;

    memory::DynamicArray<DrawCommand> m_commands;
    memory::DynamicArray<Vec2> m_points;
    memory::DynamicArray<GlyphInstance> m_glyphs;
    i32 m_clipDepth = 0;
    static constexpr i32 kMaxOpacityDepth = 32;
    f32 m_opacityStack[kMaxOpacityDepth]{};
    i32 m_opacityDepth = 0;
    f32 m_opacity = 1.0f;
};

}  // namespace cyber::widgets
