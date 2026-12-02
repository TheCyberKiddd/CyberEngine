#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/image.h>

#include <algorithm>
#include <cmath>

namespace cyber::widgets
{

DrawList::DrawList(memory::Allocator& allocator) noexcept
    : m_commands(allocator), m_points(allocator), m_glyphs(allocator)
{
}

void DrawList::Clear() noexcept
{
    m_commands.Clear();
    m_points.Clear();
    m_glyphs.Clear();
    m_clipDepth = 0;
    m_opacityDepth = 0;
    m_opacity = 1.0f;
}

Color DrawList::Fade(Color color) const noexcept
{
    if (m_opacity >= 1.0f)
    {
        return color;
    }
    return color.WithAlpha(static_cast<u8>(static_cast<f32>(color.a) * m_opacity + 0.5f));
}

void DrawList::Push(DrawCommand command) noexcept
{
    if (command.op != DrawOp::PushClip && command.op != DrawOp::PopClip)
    {
        command.color = Fade(command.color);
        command.color2 = Fade(command.color2);
        if (command.color.a == 0 && command.color2.a == 0)
        {
            return;
        }
    }
    (void)m_commands.TryPushBack(command);
}

void DrawList::PushOpacity(f32 opacity) noexcept
{
    if (m_opacityDepth < kMaxOpacityDepth)
    {
        m_opacityStack[m_opacityDepth++] = m_opacity;
    }
    m_opacity *= opacity < 0.0f ? 0.0f : (opacity > 1.0f ? 1.0f : opacity);
}

void DrawList::PopOpacity() noexcept
{
    if (m_opacityDepth > 0)
    {
        m_opacity = m_opacityStack[--m_opacityDepth];
    }
}

void DrawList::FillShadow(const Rect& rect, f32 radius, f32 blur, Color color) noexcept
{
    if (rect.IsEmpty() || color.a == 0 || blur <= 0.0f)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::FillShadow;
    command.rect = rect;
    command.radii = CornerRadii::All(radius);
    command.width = blur;
    command.color = color;
    Push(command);
}

void DrawList::DrawImage(const widgets::Image& image, const Rect& rect, Color tint) noexcept
{
    if (!image.IsValid() || rect.IsEmpty() || tint.a == 0)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::Image;
    command.rect = rect;
    command.color = tint;
    command.image = &image;
    Push(command);
}

void DrawList::FillRect(const Rect& rect, Color color) noexcept
{
    if (rect.IsEmpty() || color.a == 0)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::FillRect;
    command.rect = rect.Snapped();
    command.color = color;
    Push(command);
}

void DrawList::FillRoundRect(const Rect& rect, const CornerRadii& radii, Color color) noexcept
{
    if (rect.IsEmpty() || color.a == 0)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::FillRoundRect;
    command.rect = rect.Snapped();
    command.radii = radii;
    command.color = color;
    Push(command);
}

void DrawList::StrokeRoundRect(const Rect& rect, const CornerRadii& radii, f32 width, Color color) noexcept
{
    if (rect.IsEmpty() || color.a == 0 || width <= 0.0f)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::StrokeRoundRect;
    command.rect = rect.Snapped();
    command.radii = radii;
    command.width = width;
    command.color = color;
    Push(command);
}

void DrawList::FillRoundRectInverse(const Rect& rect, const CornerRadii& radii, Color color) noexcept
{
    if (rect.IsEmpty() || color.a == 0)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::FillRoundRectInverse;
    command.rect = rect.Snapped();
    command.radii = radii;
    command.color = color;
    Push(command);
}

void DrawList::FillVerticalGradient(const Rect& rect, Color top, Color bottom) noexcept
{
    if (rect.IsEmpty())
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::FillVerticalGradient;
    command.rect = rect.Snapped();
    command.color = top;
    command.color2 = bottom;
    Push(command);
}

void DrawList::FillConvex(const Vec2* points, usize count, Color color) noexcept
{
    if (count < 3 || color.a == 0)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::FillConvex;
    command.first = static_cast<u32>(m_points.Size());
    command.count = static_cast<u32>(count);
    command.color = color;
    for (usize i = 0; i < count; ++i)
    {
        if (!m_points.TryPushBack(points[i]))
        {
            return;
        }
    }
    Push(command);
}

void DrawList::Line(Vec2 from, Vec2 to, f32 width, Color color) noexcept
{
    const f32 dx = to.x - from.x;
    const f32 dy = to.y - from.y;
    const f32 length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.0001f)
    {
        return;
    }
    const f32 half = width * 0.5f;
    const f32 nx = -dy / length * half;
    const f32 ny = dx / length * half;
    const Vec2 quad[4] = {
        Vec2{from.x + nx, from.y + ny},
        Vec2{to.x + nx, to.y + ny},
        Vec2{to.x - nx, to.y - ny},
        Vec2{from.x - nx, from.y - ny},
    };
    FillConvex(quad, 4, color);
}

void DrawList::Polyline(const Vec2* points, usize count, f32 width, Color color) noexcept
{
    for (usize i = 1; i < count; ++i)
    {
        Line(points[i - 1], points[i], width, color);
    }
    // Round joins and caps keep strokes continuous and soft-ended.
    if (width >= 1.2f)
    {
        for (usize i = 0; i < count; ++i)
        {
            FillCircle(points[i], width * 0.5f, color);
        }
    }
}

namespace
{

// Segments for a circle of `radius` pixels: chords of about 4 px, so large
// circles stay round, never fewer than `minimum` (small circles keep their
// established look) and never more than kMaxCircleSegments.
constexpr usize kMaxCircleSegments = 160;

usize CircleSegments(f32 radius, usize minimum) noexcept
{
    const auto wanted = static_cast<usize>(std::ceil(6.28318530718f * radius / 4.0f));
    return std::clamp(wanted, minimum, kMaxCircleSegments);
}

}  // namespace

void DrawList::FillCircle(Vec2 center, f32 radius, Color color) noexcept
{
    if (radius <= 0.0f || color.a == 0)
    {
        return;
    }
    const usize segments = CircleSegments(radius, 24);
    Vec2 points[kMaxCircleSegments];
    for (usize i = 0; i < segments; ++i)
    {
        const f32 angle = static_cast<f32>(i) * (6.28318530718f / static_cast<f32>(segments));
        points[i] = Vec2{center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius};
    }
    FillConvex(points, segments, color);
}

void DrawList::StrokeCircle(Vec2 center, f32 radius, f32 width, Color color) noexcept
{
    const usize segments = CircleSegments(radius, 28);
    Vec2 points[kMaxCircleSegments + 1];
    for (usize i = 0; i <= segments; ++i)
    {
        const f32 angle = static_cast<f32>(i) * (6.28318530718f / static_cast<f32>(segments));
        points[i] = Vec2{center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius};
    }
    for (usize i = 1; i <= segments; ++i)
    {
        Line(points[i - 1], points[i], width, color);
    }
}

void DrawList::Glyphs(const GlyphAtlas& atlas, const GlyphInstance* glyphs, usize count, Color color) noexcept
{
    if (count == 0 || color.a == 0)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::Glyphs;
    command.first = static_cast<u32>(m_glyphs.Size());
    command.count = static_cast<u32>(count);
    command.color = color;
    command.atlas = &atlas;
    for (usize i = 0; i < count; ++i)
    {
        if (!m_glyphs.TryPushBack(glyphs[i]))
        {
            return;
        }
    }
    Push(command);
}

void DrawList::PushClip(const Rect& rect) noexcept
{
    DrawCommand command;
    command.op = DrawOp::PushClip;
    command.rect = rect.Snapped();
    Push(command);
    ++m_clipDepth;
}

void DrawList::PopClip() noexcept
{
    if (m_clipDepth == 0)
    {
        return;
    }
    DrawCommand command;
    command.op = DrawOp::PopClip;
    Push(command);
    --m_clipDepth;
}

}  // namespace cyber::widgets
