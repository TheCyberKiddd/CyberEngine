#include <cyber/widgets/icons.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace cyber::widgets
{
namespace
{

constexpr f32 kPi = 3.14159265f;

// Icons are designed on a 16x16 grid and mapped into the target square.
struct Grid
{
    f32 x;
    f32 y;
    f32 unit;

    [[nodiscard]] Vec2 P(f32 gx, f32 gy) const noexcept
    {
        return Vec2{x + gx * unit, y + gy * unit};
    }

    [[nodiscard]] f32 S(f32 size) const noexcept
    {
        return size * unit;
    }

    [[nodiscard]] Rect R(f32 gx, f32 gy, f32 gw, f32 gh) const noexcept
    {
        return Rect{x + gx * unit, y + gy * unit, gw * unit, gh * unit};
    }
};

void Stroke(DrawList& list, std::initializer_list<Vec2> points, f32 width, Color color) noexcept
{
    list.Polyline(points.begin(), points.size(), width, color);
}

void ClosedStroke(DrawList& list, std::initializer_list<Vec2> points, f32 width, Color color) noexcept
{
    Vec2 buffer[16];
    usize count = 0;
    for (const Vec2& p : points)
    {
        if (count < 15)
        {
            buffer[count++] = p;
        }
    }
    buffer[count++] = *points.begin();
    list.Polyline(buffer, count, width, color);
}

void Fill(DrawList& list, std::initializer_list<Vec2> points, Color color) noexcept
{
    list.FillConvex(points.begin(), points.size(), color);
}

[[nodiscard]] Color Soft(Color color, f32 amount) noexcept
{
    return color.WithAlpha(static_cast<u8>(static_cast<f32>(color.a) * amount));
}

}  // namespace

void DrawChevron(DrawList& list, Vec2 center, f32 size, f32 angle, f32 stroke, Color color) noexcept
{
    const f32 c = std::cos(angle);
    const f32 s = std::sin(angle);
    auto rotate = [&](f32 x, f32 y) noexcept {
        return Vec2{center.x + (x * c - y * s) * size, center.y + (x * s + y * c) * size};
    };
    const Vec2 points[3] = {rotate(-0.18f, -0.36f), rotate(0.18f, 0.0f), rotate(-0.18f, 0.36f)};
    list.Polyline(points, 3, stroke, color);
}

void DrawCheckmark(DrawList& list, const Rect& rect, f32 progress, f32 stroke, Color color) noexcept
{
    if (progress <= 0.0f)
    {
        return;
    }
    const f32 size = std::min(rect.w, rect.h);
    const Grid g{rect.x + (rect.w - size) * 0.5f, rect.y + (rect.h - size) * 0.5f, size / 16.0f};
    const Vec2 a = g.P(3.6f, 8.4f);
    const Vec2 b = g.P(6.6f, 11.4f);
    const Vec2 c = g.P(12.4f, 4.8f);
    const f32 first = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    const f32 second = std::sqrt((c.x - b.x) * (c.x - b.x) + (c.y - b.y) * (c.y - b.y));
    const f32 length = (first + second) * std::min(progress, 1.0f);
    if (length <= first)
    {
        const f32 t = length / first;
        const Vec2 points[2] = {a, Vec2{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}};
        list.Polyline(points, 2, stroke, color);
        return;
    }
    const f32 t = (length - first) / second;
    const Vec2 points[3] = {a, b, Vec2{b.x + (c.x - b.x) * t, b.y + (c.y - b.y) * t}};
    list.Polyline(points, 3, stroke, color);
}

void DrawIcon(DrawList& list, Icon icon, const Rect& rect, Color color) noexcept
{
    const f32 size = std::min(rect.w, rect.h);
    if (size <= 0.0f || icon == Icon::None)
    {
        return;
    }
    const Grid g{std::round(rect.x + (rect.w - size) * 0.5f), std::round(rect.y + (rect.h - size) * 0.5f),
                 size / 16.0f};
    const f32 stroke = std::max(1.1f, g.S(1.5f));

    switch (icon)
    {
    case Icon::None:
        break;
    case Icon::DisclosureRight:
        DrawChevron(list, g.P(8.0f, 8.0f), g.S(12.0f), 0.0f, stroke, color);
        break;
    case Icon::DisclosureDown:
    case Icon::ChevronDown:
        DrawChevron(list, g.P(8.0f, 7.5f), g.S(12.0f), kPi * 0.5f, stroke, color);
        break;
    case Icon::ChevronLeft:
        DrawChevron(list, g.P(8.0f, 8.0f), g.S(12.0f), kPi, stroke, color);
        break;
    case Icon::ChevronRight:
        DrawChevron(list, g.P(8.0f, 8.0f), g.S(12.0f), 0.0f, stroke, color);
        break;
    case Icon::Check:
        DrawCheckmark(list, rect, 1.0f, std::max(1.4f, g.S(1.9f)), color);
        break;
    case Icon::Search:
        list.StrokeCircle(g.P(7.0f, 7.0f), g.S(4.2f), stroke, color);
        Stroke(list, {g.P(10.2f, 10.2f), g.P(13.2f, 13.2f)}, stroke, color);
        break;
    case Icon::Close:
        Stroke(list, {g.P(4.5f, 4.5f), g.P(11.5f, 11.5f)}, stroke, color);
        Stroke(list, {g.P(11.5f, 4.5f), g.P(4.5f, 11.5f)}, stroke, color);
        break;
    case Icon::EditorViewport:
    {
        // Isometric cube: soft-filled top face, line edges.
        Fill(list, {g.P(8.0f, 2.2f), g.P(13.4f, 5.0f), g.P(8.0f, 7.8f), g.P(2.6f, 5.0f)}, Soft(color, 0.35f));
        ClosedStroke(list, {g.P(8.0f, 2.2f), g.P(13.4f, 5.0f), g.P(13.4f, 11.0f), g.P(8.0f, 13.8f), g.P(2.6f, 11.0f),
                            g.P(2.6f, 5.0f)},
                     stroke, color);
        Stroke(list, {g.P(2.6f, 5.0f), g.P(8.0f, 7.8f), g.P(13.4f, 5.0f)}, stroke, color);
        Stroke(list, {g.P(8.0f, 7.8f), g.P(8.0f, 13.8f)}, stroke, color);
        break;
    }
    case Icon::EditorOutliner:
        // A small hierarchy: root, branch line, two children.
        list.FillCircle(g.P(3.6f, 3.8f), g.S(1.5f), color);
        Stroke(list, {g.P(3.6f, 5.8f), g.P(3.6f, 11.8f), g.P(6.2f, 11.8f)}, stroke, Soft(color, 0.6f));
        Stroke(list, {g.P(3.6f, 7.8f), g.P(6.2f, 7.8f)}, stroke, Soft(color, 0.6f));
        Stroke(list, {g.P(6.6f, 3.8f), g.P(13.2f, 3.8f)}, stroke, color);
        Stroke(list, {g.P(8.6f, 7.8f), g.P(13.2f, 7.8f)}, stroke, color);
        Stroke(list, {g.P(8.6f, 11.8f), g.P(13.2f, 11.8f)}, stroke, color);
        break;
    case Icon::EditorProperties:
        // Two sliders with ring knobs.
        Stroke(list, {g.P(2.5f, 5.0f), g.P(13.5f, 5.0f)}, stroke, Soft(color, 0.55f));
        Stroke(list, {g.P(2.5f, 11.0f), g.P(13.5f, 11.0f)}, stroke, Soft(color, 0.55f));
        list.FillCircle(g.P(10.0f, 5.0f), g.S(2.6f), color);
        list.FillCircle(g.P(6.0f, 11.0f), g.S(2.6f), color);
        break;
    case Icon::Scene:
    case Icon::PropertiesScene:
        // Stacked layers.
        Fill(list, {g.P(8.0f, 2.4f), g.P(14.0f, 5.6f), g.P(8.0f, 8.8f), g.P(2.0f, 5.6f)}, color);
        Stroke(list, {g.P(2.4f, 8.4f), g.P(8.0f, 11.4f), g.P(13.6f, 8.4f)}, stroke, Soft(color, 0.8f));
        Stroke(list, {g.P(2.4f, 11.2f), g.P(8.0f, 14.2f), g.P(13.6f, 11.2f)}, stroke, Soft(color, 0.55f));
        break;
    case Icon::Collection:
        // Rounded folder.
        list.FillRoundRect(g.R(2.0f, 4.6f, 12.0f, 8.8f), CornerRadii::All(g.S(1.8f)), Soft(color, 0.22f));
        list.StrokeRoundRect(g.R(2.0f, 4.6f, 12.0f, 8.8f), CornerRadii::All(g.S(1.8f)), stroke, color);
        Stroke(list, {g.P(2.6f, 4.6f), g.P(2.6f, 3.6f), g.P(6.4f, 3.6f), g.P(7.6f, 4.8f)}, stroke, color);
        break;
    case Icon::ObjectMesh:
    case Icon::PropertiesObject:
    {
        Fill(list, {g.P(2.4f, 5.0f), g.P(8.0f, 7.9f), g.P(8.0f, 14.0f), g.P(2.4f, 11.1f)}, color.Shade(-55));
        Fill(list, {g.P(8.0f, 7.9f), g.P(13.6f, 5.0f), g.P(13.6f, 11.1f), g.P(8.0f, 14.0f)}, color.Shade(-25));
        Fill(list, {g.P(8.0f, 2.0f), g.P(13.6f, 5.0f), g.P(8.0f, 7.9f), g.P(2.4f, 5.0f)}, color);
        break;
    }
    case Icon::PropertiesHitbox:
    {
        // The mesh icon's box as a wireframe: outline plus the three edges
        // meeting at the front corner.
        const f32 line = std::max(1.0f, g.S(1.2f));
        Stroke(list, {g.P(8.0f, 2.0f), g.P(13.6f, 5.0f), g.P(13.6f, 11.1f), g.P(8.0f, 14.0f), g.P(2.4f, 11.1f),
                      g.P(2.4f, 5.0f), g.P(8.0f, 2.0f)},
               line, color);
        Stroke(list, {g.P(2.4f, 5.0f), g.P(8.0f, 7.9f), g.P(13.6f, 5.0f)}, line, color);
        Stroke(list, {g.P(8.0f, 7.9f), g.P(8.0f, 14.0f)}, line, color);
        break;
    }
    case Icon::EditorLog:
    {
        // A page with lines of text of uneven length.
        list.StrokeRoundRect(g.R(2.0f, 2.0f, 12.0f, 12.0f), CornerRadii::All(g.S(2.0f)), stroke, color);
        const f32 line = std::max(1.0f, g.S(1.3f));
        Stroke(list, {g.P(4.6f, 5.4f), g.P(11.4f, 5.4f)}, line, color);
        Stroke(list, {g.P(4.6f, 8.0f), g.P(9.6f, 8.0f)}, line, color);
        Stroke(list, {g.P(4.6f, 10.6f), g.P(10.6f, 10.6f)}, line, color);
        break;
    }
    case Icon::Info:
        list.FillCircle(g.P(8.0f, 8.0f), g.S(6.6f), color);
        list.FillCircle(g.P(8.0f, 4.9f), g.S(1.05f), Color{0, 0, 0, 200});
        list.FillRoundRect(g.R(7.1f, 7.0f, 1.8f, 5.2f), CornerRadii::All(g.S(0.8f)), Color{0, 0, 0, 200});
        break;
    case Icon::Warning:
        Fill(list, {g.P(8.0f, 1.6f), g.P(14.8f, 13.8f), g.P(1.2f, 13.8f)}, color);
        list.FillRoundRect(g.R(7.15f, 5.4f, 1.7f, 4.9f), CornerRadii::All(g.S(0.8f)), Color{0, 0, 0, 200});
        list.FillCircle(g.P(8.0f, 11.9f), g.S(0.95f), Color{0, 0, 0, 200});
        break;
    case Icon::Error:
    {
        list.FillCircle(g.P(8.0f, 8.0f), g.S(6.6f), color);
        const f32 cross = std::max(1.2f, g.S(1.7f));
        Stroke(list, {g.P(5.6f, 5.6f), g.P(10.4f, 10.4f)}, cross, Color{0, 0, 0, 200});
        Stroke(list, {g.P(10.4f, 5.6f), g.P(5.6f, 10.4f)}, cross, Color{0, 0, 0, 200});
        break;
    }
    case Icon::ObjectCamera:
        list.FillRoundRect(g.R(1.6f, 4.2f, 9.4f, 7.6f), CornerRadii::All(g.S(2.0f)), Soft(color, 0.25f));
        list.StrokeRoundRect(g.R(1.6f, 4.2f, 9.4f, 7.6f), CornerRadii::All(g.S(2.0f)), stroke, color);
        list.FillCircle(g.P(6.3f, 8.0f), g.S(1.8f), color);
        Fill(list, {g.P(11.6f, 7.0f), g.P(14.6f, 5.0f), g.P(14.6f, 11.0f), g.P(11.6f, 9.0f)}, color);
        break;
    case Icon::ObjectLight:
        list.FillCircle(g.P(8.0f, 8.0f), g.S(2.8f), color);
        for (i32 i = 0; i < 8; ++i)
        {
            const f32 angle = static_cast<f32>(i) * (kPi / 4.0f);
            const f32 c = std::cos(angle);
            const f32 s = std::sin(angle);
            Stroke(list, {g.P(8.0f + c * 5.0f, 8.0f + s * 5.0f), g.P(8.0f + c * 6.6f, 8.0f + s * 6.6f)},
                   std::max(1.1f, g.S(1.3f)), color);
        }
        break;
    case Icon::Eye:
    {
        constexpr usize kSegments = 16;
        Vec2 points[kSegments + 1];
        for (usize i = 0; i <= kSegments; ++i)
        {
            const f32 angle = static_cast<f32>(i) * (2.0f * kPi / static_cast<f32>(kSegments));
            points[i] = g.P(8.0f + std::cos(angle) * 6.4f, 8.0f + std::sin(angle) * 3.8f);
        }
        list.Polyline(points, kSegments + 1, stroke, color);
        list.FillCircle(g.P(8.0f, 8.0f), g.S(2.0f), color);
        break;
    }
    case Icon::Palette:
        list.StrokeCircle(g.P(8.0f, 8.0f), g.S(5.8f), stroke, color);
        list.FillCircle(g.P(5.6f, 6.2f), g.S(1.2f), color);
        list.FillCircle(g.P(8.6f, 4.8f), g.S(1.2f), color);
        list.FillCircle(g.P(11.0f, 7.4f), g.S(1.2f), color);
        list.FillCircle(g.P(9.2f, 11.0f), g.S(1.6f), Soft(color, 0.6f));
        break;
    case Icon::Layout:
        list.StrokeRoundRect(g.R(2.0f, 2.5f, 12.0f, 11.0f), CornerRadii::All(g.S(2.0f)), stroke, color);
        Stroke(list, {g.P(9.5f, 3.0f), g.P(9.5f, 13.0f)}, stroke, color);
        Stroke(list, {g.P(9.8f, 7.6f), g.P(13.6f, 7.6f)}, stroke, color);
        break;
    }
}

}  // namespace cyber::widgets
