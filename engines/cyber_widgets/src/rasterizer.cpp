#include <cyber/widgets/font.h>
#include <cyber/widgets/image.h>
#include <cyber/widgets/rasterizer.h>

#include <cyber/memory/heap_allocator.h>
#include <cyber/platform/thread.h>

#include <algorithm>
#include <cmath>
#include <thread>

namespace cyber::widgets
{
namespace
{

struct ClipRect
{
    i32 x0 = 0;
    i32 y0 = 0;
    i32 x1 = 0;
    i32 y1 = 0;

    [[nodiscard]] bool IsEmpty() const noexcept
    {
        return x1 <= x0 || y1 <= y0;
    }
};

[[nodiscard]] inline u32 Div255(u32 value) noexcept
{
    return (value + 1u + (value >> 8)) >> 8;
}

[[nodiscard]] inline f32 Saturate(f32 value) noexcept
{
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

// Text coverage curve. Light text on dark backgrounds looks thin when coverage
// is blended linearly in sRGB; a mild boost matches the weight of OS text.
struct CoverageCurve
{
    u8 table[256];

    CoverageCurve() noexcept
    {
        for (u32 i = 0; i < 256; ++i)
        {
            const f32 value = std::pow(static_cast<f32>(i) / 255.0f, 0.80f);
            table[i] = static_cast<u8>(value * 255.0f + 0.5f);
        }
    }
};

const CoverageCurve kTextCurve;

class Painter
{
public:
    Painter(Surface& surface, const ClipRect& base) noexcept
        : m_pixels(surface.Pixels()), m_stride(surface.Width()),
          m_bounds{0, 0, surface.Width(), surface.Height()}
    {
        m_clips[0] = ClipRect{std::max(base.x0, 0), std::max(base.y0, 0), std::min(base.x1, m_bounds.x1),
                              std::min(base.y1, m_bounds.y1)};
    }

    [[nodiscard]] const ClipRect& Clip() const noexcept
    {
        return m_clips[m_clipDepth];
    }

    void PushClip(const Rect& rect) noexcept
    {
        const ClipRect& current = Clip();
        ClipRect next{static_cast<i32>(rect.x), static_cast<i32>(rect.y), static_cast<i32>(rect.Right()),
                      static_cast<i32>(rect.Bottom())};
        next.x0 = std::max(next.x0, current.x0);
        next.y0 = std::max(next.y0, current.y0);
        next.x1 = std::min(next.x1, current.x1);
        next.y1 = std::min(next.y1, current.y1);
        if (m_clipDepth + 1 < kMaxClipDepth)
        {
            m_clips[++m_clipDepth] = next;
        }
    }

    void PopClip() noexcept
    {
        if (m_clipDepth > 0)
        {
            --m_clipDepth;
        }
    }

    // The integer pixel range covered by [x0, x1) x [y0, y1), clipped.
    [[nodiscard]] ClipRect Bounds(f32 x0, f32 y0, f32 x1, f32 y1) const noexcept
    {
        const ClipRect& clip = Clip();
        ClipRect result{static_cast<i32>(std::floor(x0)), static_cast<i32>(std::floor(y0)),
                        static_cast<i32>(std::ceil(x1)), static_cast<i32>(std::ceil(y1))};
        result.x0 = std::max(result.x0, clip.x0);
        result.y0 = std::max(result.y0, clip.y0);
        result.x1 = std::min(result.x1, clip.x1);
        result.y1 = std::min(result.y1, clip.y1);
        return result;
    }

    void Span(i32 y, i32 x0, i32 x1, Color color) noexcept
    {
        if (x1 <= x0)
        {
            return;
        }
        u32* row = m_pixels + static_cast<isize>(y) * m_stride;
        if (color.a == 255)
        {
            std::fill(row + x0, row + x1, PackColor(color));
            return;
        }
        for (i32 x = x0; x < x1; ++x)
        {
            Blend(row[x], color, color.a);
        }
    }

    void Pixel(i32 x, i32 y, Color color, f32 coverage) noexcept
    {
        if (coverage <= 0.0f)
        {
            return;
        }
        const u32 alpha = static_cast<u32>(static_cast<f32>(color.a) * Saturate(coverage) + 0.5f);
        Blend(m_pixels[static_cast<isize>(y) * m_stride + x], color, alpha);
    }

    void PixelAlpha(i32 x, i32 y, Color color, u32 alpha) noexcept
    {
        Blend(m_pixels[static_cast<isize>(y) * m_stride + x], color, alpha);
    }

private:
    using isize = cyber::core::isize;

    static void Blend(u32& destination, Color color, u32 alpha) noexcept
    {
        if (alpha == 0)
        {
            return;
        }
        if (alpha >= 255)
        {
            destination = 0xFF000000u | (static_cast<u32>(color.r) << 16) |
                          (static_cast<u32>(color.g) << 8) | color.b;
            return;
        }
        const u32 inverse = 255u - alpha;
        const u32 d = destination;
        const u32 r = Div255(color.r * alpha + ((d >> 16) & 0xFFu) * inverse);
        const u32 g = Div255(color.g * alpha + ((d >> 8) & 0xFFu) * inverse);
        const u32 b = Div255(color.b * alpha + (d & 0xFFu) * inverse);
        destination = 0xFF000000u | (r << 16) | (g << 8) | b;
    }

    static constexpr i32 kMaxClipDepth = 64;

    u32* m_pixels = nullptr;
    i32 m_stride = 0;
    ClipRect m_bounds{};
    ClipRect m_clips[kMaxClipDepth]{};
    i32 m_clipDepth = 0;
};

// Signed-distance coverage of a rectangle with independently rounded corners.
class RoundShape
{
public:
    RoundShape(const Rect& rect, const CornerRadii& radii) noexcept
        : x0(rect.x), y0(rect.y), x1(rect.Right()), y1(rect.Bottom())
    {
        const f32 limit = std::min(rect.w, rect.h) * 0.5f;
        tl = std::clamp(radii.topLeft, 0.0f, limit);
        tr = std::clamp(radii.topRight, 0.0f, limit);
        br = std::clamp(radii.bottomRight, 0.0f, limit);
        bl = std::clamp(radii.bottomLeft, 0.0f, limit);
    }

    [[nodiscard]] f32 Coverage(f32 px, f32 py) const noexcept
    {
        f32 radius = 0.0f;
        f32 cx = 0.0f;
        f32 cy = 0.0f;
        if (px < x0 + tl && py < y0 + tl)
        {
            radius = tl;
            cx = x0 + tl;
            cy = y0 + tl;
        }
        else if (px > x1 - tr && py < y0 + tr)
        {
            radius = tr;
            cx = x1 - tr;
            cy = y0 + tr;
        }
        else if (px > x1 - br && py > y1 - br)
        {
            radius = br;
            cx = x1 - br;
            cy = y1 - br;
        }
        else if (px < x0 + bl && py > y1 - bl)
        {
            radius = bl;
            cx = x0 + bl;
            cy = y1 - bl;
        }
        else
        {
            const f32 d = std::min(std::min(px - x0, x1 - px), std::min(py - y0, y1 - py));
            return Saturate(d + 0.5f);
        }
        const f32 dx = px - cx;
        const f32 dy = py - cy;
        return Saturate(radius - std::sqrt(dx * dx + dy * dy) + 0.5f);
    }

    [[nodiscard]] f32 LeftRadiusAt(f32 py) const noexcept
    {
        return py < y0 + tl ? tl : (py > y1 - bl ? bl : 0.0f);
    }

    [[nodiscard]] f32 RightRadiusAt(f32 py) const noexcept
    {
        return py < y0 + tr ? tr : (py > y1 - br ? br : 0.0f);
    }

    f32 x0;
    f32 y0;
    f32 x1;
    f32 y1;
    f32 tl = 0.0f;
    f32 tr = 0.0f;
    f32 br = 0.0f;
    f32 bl = 0.0f;
};

void FillRoundRect(Painter& painter, const Rect& rect, const CornerRadii& radii, Color color) noexcept
{
    const RoundShape shape(rect, radii);
    const ClipRect bounds = painter.Bounds(shape.x0, shape.y0, shape.x1, shape.y1);
    if (bounds.IsEmpty())
    {
        return;
    }
    for (i32 y = bounds.y0; y < bounds.y1; ++y)
    {
        const f32 py = static_cast<f32>(y) + 0.5f;
        const i32 solid0 = std::max(bounds.x0, static_cast<i32>(std::ceil(shape.x0 + shape.LeftRadiusAt(py))));
        const i32 solid1 = std::min(bounds.x1, static_cast<i32>(std::floor(shape.x1 - shape.RightRadiusAt(py))));
        if (solid0 >= solid1)
        {
            for (i32 x = bounds.x0; x < bounds.x1; ++x)
            {
                painter.Pixel(x, y, color, shape.Coverage(static_cast<f32>(x) + 0.5f, py));
            }
            continue;
        }
        for (i32 x = bounds.x0; x < solid0; ++x)
        {
            painter.Pixel(x, y, color, shape.Coverage(static_cast<f32>(x) + 0.5f, py));
        }
        painter.Span(y, solid0, solid1, color);
        for (i32 x = solid1; x < bounds.x1; ++x)
        {
            painter.Pixel(x, y, color, shape.Coverage(static_cast<f32>(x) + 0.5f, py));
        }
    }
}

void StrokeRoundRect(Painter& painter, const Rect& rect, const CornerRadii& radii, f32 width, Color color) noexcept
{
    const RoundShape outer(rect, radii);
    const Rect innerRect = rect.Inset(width);
    const CornerRadii innerRadii{std::max(outer.tl - width, 0.0f), std::max(outer.tr - width, 0.0f),
                                 std::max(outer.br - width, 0.0f), std::max(outer.bl - width, 0.0f)};
    const RoundShape inner(innerRect, innerRadii);
    const bool hasInner = !innerRect.IsEmpty();
    const ClipRect bounds = painter.Bounds(outer.x0, outer.y0, outer.x1, outer.y1);
    if (bounds.IsEmpty())
    {
        return;
    }

    auto coverage = [&](f32 px, f32 py) noexcept {
        const f32 a = outer.Coverage(px, py);
        const f32 b = hasInner ? inner.Coverage(px, py) : 0.0f;
        return a - b;
    };

    const f32 band = std::ceil(width) + 1.0f;
    for (i32 y = bounds.y0; y < bounds.y1; ++y)
    {
        const f32 py = static_cast<f32>(y) + 0.5f;
        const bool edgeRow = py < outer.y0 + band || py > outer.y1 - band;
        if (edgeRow)
        {
            for (i32 x = bounds.x0; x < bounds.x1; ++x)
            {
                painter.Pixel(x, y, color, coverage(static_cast<f32>(x) + 0.5f, py));
            }
            continue;
        }
        const i32 left = std::min(bounds.x1, static_cast<i32>(std::ceil(outer.x0 + std::max(band, outer.LeftRadiusAt(py) + 1.0f))));
        const i32 right = std::max(bounds.x0, static_cast<i32>(std::floor(outer.x1 - std::max(band, outer.RightRadiusAt(py) + 1.0f))));
        for (i32 x = bounds.x0; x < left; ++x)
        {
            painter.Pixel(x, y, color, coverage(static_cast<f32>(x) + 0.5f, py));
        }
        for (i32 x = std::max(right, left); x < bounds.x1; ++x)
        {
            painter.Pixel(x, y, color, coverage(static_cast<f32>(x) + 0.5f, py));
        }
    }
}

void FillRoundRectInverse(Painter& painter, const Rect& rect, const CornerRadii& radii, Color color) noexcept
{
    const RoundShape shape(rect, radii);
    struct Corner
    {
        f32 x0, y0, size;
    };
    const Corner corners[4] = {
        {shape.x0, shape.y0, shape.tl},
        {shape.x1 - shape.tr, shape.y0, shape.tr},
        {shape.x1 - shape.br, shape.y1 - shape.br, shape.br},
        {shape.x0, shape.y1 - shape.bl, shape.bl},
    };
    for (const Corner& corner : corners)
    {
        if (corner.size <= 0.0f)
        {
            continue;
        }
        const ClipRect bounds =
            painter.Bounds(corner.x0, corner.y0, corner.x0 + corner.size, corner.y0 + corner.size);
        for (i32 y = bounds.y0; y < bounds.y1; ++y)
        {
            const f32 py = static_cast<f32>(y) + 0.5f;
            for (i32 x = bounds.x0; x < bounds.x1; ++x)
            {
                painter.Pixel(x, y, color, 1.0f - shape.Coverage(static_cast<f32>(x) + 0.5f, py));
            }
        }
    }
}

void FillVerticalGradient(Painter& painter, const Rect& rect, Color top, Color bottom) noexcept
{
    const ClipRect bounds = painter.Bounds(rect.x, rect.y, rect.Right(), rect.Bottom());
    if (bounds.IsEmpty())
    {
        return;
    }
    const f32 height = rect.h > 1.0f ? rect.h - 1.0f : 1.0f;
    for (i32 y = bounds.y0; y < bounds.y1; ++y)
    {
        const f32 t = (static_cast<f32>(y) - rect.y) / height;
        painter.Span(y, bounds.x0, bounds.x1, Color::Lerp(top, bottom, t));
    }
}

void FillConvex(Painter& painter, const Vec2* points, u32 count, Color color) noexcept
{
    constexpr u32 kMaxEdges = 64;
    if (count < 3 || count > kMaxEdges)
    {
        return;
    }

    f32 area = 0.0f;
    f32 minX = points[0].x;
    f32 maxX = points[0].x;
    f32 minY = points[0].y;
    f32 maxY = points[0].y;
    for (u32 i = 0; i < count; ++i)
    {
        const Vec2& a = points[i];
        const Vec2& b = points[(i + 1) % count];
        area += a.x * b.y - b.x * a.y;
        minX = std::min(minX, a.x);
        maxX = std::max(maxX, a.x);
        minY = std::min(minY, a.y);
        maxY = std::max(maxY, a.y);
    }
    if (std::fabs(area) < 1e-4f)
    {
        return;
    }
    const f32 orientation = area > 0.0f ? 1.0f : -1.0f;

    f32 nx[kMaxEdges];
    f32 ny[kMaxEdges];
    f32 nc[kMaxEdges];
    for (u32 i = 0; i < count; ++i)
    {
        const Vec2& a = points[i];
        const Vec2& b = points[(i + 1) % count];
        f32 ex = b.x - a.x;
        f32 ey = b.y - a.y;
        const f32 length = std::sqrt(ex * ex + ey * ey);
        if (length < 1e-6f)
        {
            nx[i] = 0.0f;
            ny[i] = 0.0f;
            nc[i] = 1e9f;
            continue;
        }
        ex /= length;
        ey /= length;
        // Inward normal for the polygon's winding.
        nx[i] = -ey * orientation;
        ny[i] = ex * orientation;
        nc[i] = -(nx[i] * a.x + ny[i] * a.y);
    }

    const ClipRect bounds = painter.Bounds(minX - 1.0f, minY - 1.0f, maxX + 1.0f, maxY + 1.0f);
    for (i32 y = bounds.y0; y < bounds.y1; ++y)
    {
        const f32 py = static_cast<f32>(y) + 0.5f;
        for (i32 x = bounds.x0; x < bounds.x1; ++x)
        {
            const f32 px = static_cast<f32>(x) + 0.5f;
            f32 distance = 1e9f;
            for (u32 i = 0; i < count; ++i)
            {
                distance = std::min(distance, nx[i] * px + ny[i] * py + nc[i]);
            }
            if (distance > -0.5f)
            {
                painter.Pixel(x, y, color, distance + 0.5f);
            }
        }
    }
}

void FillShadow(Painter& painter, const Rect& rect, f32 radius, f32 blur, Color color) noexcept
{
    const f32 cx = rect.x + rect.w * 0.5f;
    const f32 cy = rect.y + rect.h * 0.5f;
    const f32 r = std::clamp(radius, 0.0f, std::min(rect.w, rect.h) * 0.5f);
    const f32 hx = rect.w * 0.5f - r;
    const f32 hy = rect.h * 0.5f - r;
    const ClipRect bounds = painter.Bounds(rect.x - blur, rect.y - blur, rect.Right() + blur, rect.Bottom() + blur);
    const f32 inverseBlur = 1.0f / blur;
    for (i32 y = bounds.y0; y < bounds.y1; ++y)
    {
        const f32 qy = std::fabs(static_cast<f32>(y) + 0.5f - cy) - hy;
        // Inside the straight section every pixel with |x - cx| <= hx is at
        // full strength: fill it as a span and evaluate the falloff only at
        // the edges.
        i32 solid0 = bounds.x1;
        i32 solid1 = bounds.x1;
        if (qy <= 0.0f && hx > 0.0f)
        {
            solid0 = std::max(bounds.x0, static_cast<i32>(std::ceil(cx - hx)));
            solid1 = std::min(bounds.x1, static_cast<i32>(std::floor(cx + hx)));
            if (solid1 > solid0)
            {
                painter.Span(y, solid0, solid1, color);
            }
            else
            {
                solid0 = bounds.x1;
                solid1 = bounds.x1;
            }
        }
        for (i32 x = bounds.x0; x < bounds.x1; ++x)
        {
            if (x == solid0)
            {
                x = solid1 - 1;
                continue;
            }
            const f32 qx = std::fabs(static_cast<f32>(x) + 0.5f - cx) - hx;
            const f32 ox = std::max(qx, 0.0f);
            const f32 oy = std::max(qy, 0.0f);
            const f32 distance = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
            if (distance >= blur)
            {
                continue;
            }
            // Smooth falloff: full strength inside, eased to zero at `blur`.
            const f32 t = 1.0f - Saturate(distance * inverseBlur);
            painter.Pixel(x, y, color, t * t * (3.0f - 2.0f * t));
        }
    }
}

void DrawImage(Painter& painter, const Image& image, const Rect& rect, Color tint) noexcept
{
    const ClipRect bounds = painter.Bounds(rect.x, rect.y, rect.Right(), rect.Bottom());
    if (bounds.IsEmpty())
    {
        return;
    }
    const i32 width = image.Width();
    const i32 height = image.Height();
    const u32* pixels = image.Pixels();
    if (width <= 0 || height <= 0 || pixels == nullptr)
    {
        return;
    }

    // Unscaled and pixel aligned (the viewport's frame, most logos): copy
    // texels straight through instead of filtering.
    const f32 originX = std::round(rect.x);
    const f32 originY = std::round(rect.y);
    if (std::fabs(rect.w - static_cast<f32>(width)) < 0.01f && std::fabs(rect.h - static_cast<f32>(height)) < 0.01f &&
        std::fabs(rect.x - originX) < 0.01f && std::fabs(rect.y - originY) < 0.01f)
    {
        const i32 offsetX = static_cast<i32>(originX);
        const i32 offsetY = static_cast<i32>(originY);
        const bool plainTint = tint.r == 255 && tint.g == 255 && tint.b == 255;
        const i32 x0 = std::max(bounds.x0, offsetX);
        const i32 x1 = std::min(bounds.x1, offsetX + width);
        const i32 y0 = std::max(bounds.y0, offsetY);
        const i32 y1 = std::min(bounds.y1, offsetY + height);
        for (i32 y = y0; y < y1; ++y)
        {
            const u32* source = pixels + static_cast<usize>(y - offsetY) * static_cast<usize>(width);
            for (i32 x = x0; x < x1; ++x)
            {
                const u32 p = source[x - offsetX];
                const u32 alpha = Div255((p >> 24) * tint.a);
                if (alpha == 0)
                {
                    continue;
                }
                Color color{static_cast<u8>((p >> 16) & 0xFFu), static_cast<u8>((p >> 8) & 0xFFu),
                            static_cast<u8>(p & 0xFFu), 255};
                if (!plainTint)
                {
                    color.r = static_cast<u8>(Div255(color.r * tint.r));
                    color.g = static_cast<u8>(Div255(color.g * tint.g));
                    color.b = static_cast<u8>(Div255(color.b * tint.b));
                }
                painter.PixelAlpha(x, y, color, alpha);
            }
        }
        return;
    }

    const f32 scaleX = static_cast<f32>(width) / rect.w;
    const f32 scaleY = static_cast<f32>(height) / rect.h;

    auto fetch = [&](i32 x, i32 y, f32 (&out)[4]) noexcept {
        x = std::clamp(x, 0, width - 1);
        y = std::clamp(y, 0, height - 1);
        const u32 p = pixels[static_cast<usize>(y) * static_cast<usize>(width) + static_cast<usize>(x)];
        const f32 a = static_cast<f32>(p >> 24) / 255.0f;
        // Premultiply before filtering so transparent texels never darken edges.
        out[0] = static_cast<f32>((p >> 16) & 0xFFu) * a;
        out[1] = static_cast<f32>((p >> 8) & 0xFFu) * a;
        out[2] = static_cast<f32>(p & 0xFFu) * a;
        out[3] = a;
    };

    for (i32 y = bounds.y0; y < bounds.y1; ++y)
    {
        const f32 v = (static_cast<f32>(y) + 0.5f - rect.y) * scaleY - 0.5f;
        const i32 y0 = static_cast<i32>(std::floor(v));
        const f32 fy = v - static_cast<f32>(y0);
        for (i32 x = bounds.x0; x < bounds.x1; ++x)
        {
            const f32 u = (static_cast<f32>(x) + 0.5f - rect.x) * scaleX - 0.5f;
            const i32 x0 = static_cast<i32>(std::floor(u));
            const f32 fx = u - static_cast<f32>(x0);
            f32 a[4];
            f32 b[4];
            f32 c[4];
            f32 d[4];
            fetch(x0, y0, a);
            fetch(x0 + 1, y0, b);
            fetch(x0, y0 + 1, c);
            fetch(x0 + 1, y0 + 1, d);
            f32 s[4];
            for (int k = 0; k < 4; ++k)
            {
                const f32 top = a[k] + (b[k] - a[k]) * fx;
                const f32 bottom = c[k] + (d[k] - c[k]) * fx;
                s[k] = top + (bottom - top) * fy;
            }
            if (s[3] <= 0.002f)
            {
                continue;
            }
            const f32 alpha = s[3] * static_cast<f32>(tint.a) / 255.0f;
            const Color color{static_cast<u8>(std::min(255.0f, s[0] / s[3] * static_cast<f32>(tint.r) / 255.0f)),
                              static_cast<u8>(std::min(255.0f, s[1] / s[3] * static_cast<f32>(tint.g) / 255.0f)),
                              static_cast<u8>(std::min(255.0f, s[2] / s[3] * static_cast<f32>(tint.b) / 255.0f)), 255};
            painter.Pixel(x, y, color, alpha);
        }
    }
}

void DrawGlyphs(Painter& painter, const GlyphAtlas& atlas, const GlyphInstance* glyphs, u32 count, Color color) noexcept
{
    const ClipRect& clip = painter.Clip();
    for (u32 i = 0; i < count; ++i)
    {
        const GlyphInstance& glyph = glyphs[i];
        const u8* page = atlas.PagePixels(glyph.page);
        if (page == nullptr)
        {
            continue;
        }
        const i32 x0 = std::max(glyph.x, clip.x0);
        const i32 y0 = std::max(glyph.y, clip.y0);
        const i32 x1 = std::min(glyph.x + glyph.width, clip.x1);
        const i32 y1 = std::min(glyph.y + glyph.height, clip.y1);
        for (i32 y = y0; y < y1; ++y)
        {
            const u8* source = page + static_cast<usize>(glyph.atlasY + (y - glyph.y)) * GlyphAtlas::kPageSize +
                               glyph.atlasX + static_cast<usize>(x0 - glyph.x);
            for (i32 x = x0; x < x1; ++x, ++source)
            {
                const u32 coverage = kTextCurve.table[*source];
                if (coverage != 0)
                {
                    painter.PixelAlpha(x, y, color, Div255(coverage * color.a));
                }
            }
        }
    }
}

}  // namespace

void Rasterize(const DrawList& list, Surface& surface) noexcept
{
    Rasterize(list, surface, Rect{0.0f, 0.0f, static_cast<f32>(surface.Width()), static_cast<f32>(surface.Height())});
}

static void RasterizeRegion(const DrawList& list, Surface& surface, const ClipRect& base) noexcept
{
    if (surface.Width() <= 0 || surface.Height() <= 0)
    {
        return;
    }
    if (base.IsEmpty())
    {
        return;
    }
    Painter painter(surface, base);
    const auto& points = list.Points();
    const auto& glyphs = list.GlyphInstances();

    const auto& commands = list.Commands();
    for (usize commandIndex = 0; commandIndex < commands.Size(); ++commandIndex)
    {
        const DrawCommand& command = commands[commandIndex];
        switch (command.op)
        {
        case DrawOp::FillRect:
        {
            const ClipRect bounds = painter.Bounds(command.rect.x, command.rect.y, command.rect.Right(),
                                                   command.rect.Bottom());
            for (i32 y = bounds.y0; y < bounds.y1; ++y)
            {
                painter.Span(y, bounds.x0, bounds.x1, command.color);
            }
            break;
        }
        case DrawOp::FillRoundRect:
            FillRoundRect(painter, command.rect, command.radii, command.color);
            break;
        case DrawOp::StrokeRoundRect:
            StrokeRoundRect(painter, command.rect, command.radii, command.width, command.color);
            break;
        case DrawOp::FillRoundRectInverse:
            FillRoundRectInverse(painter, command.rect, command.radii, command.color);
            break;
        case DrawOp::FillVerticalGradient:
            FillVerticalGradient(painter, command.rect, command.color, command.color2);
            break;
        case DrawOp::FillConvex:
            FillConvex(painter, points.Data() + command.first, command.count, command.color);
            break;
        case DrawOp::FillShadow:
            FillShadow(painter, command.rect, command.radii.topLeft, command.width, command.color);
            break;
        case DrawOp::Image:
            if (command.image != nullptr)
            {
                DrawImage(painter, *command.image, command.rect, command.color);
            }
            break;
        case DrawOp::Glyphs:
            if (command.atlas != nullptr)
            {
                DrawGlyphs(painter, *command.atlas, glyphs.Data() + command.first, command.count, command.color);
            }
            break;
        case DrawOp::PushClip:
            painter.PushClip(command.rect);
            break;
        case DrawOp::PopClip:
            painter.PopClip();
            break;
        }
    }
}


namespace
{

// Rasterizes horizontal bands of one draw list on worker threads. Each band
// has its own painter clipped to its rows, so no two threads write the same
// pixel; the draw list, glyph atlases, and images are only read.
class RasterPool
{
public:
    static constexpr u32 kMaxBands = 8;

    static RasterPool& Get() noexcept
    {
        static RasterPool pool;
        return pool;
    }

    [[nodiscard]] u32 Bands() const noexcept
    {
        return m_workers + 1;
    }

    // Runs bands[1..count) on the workers and bands[0] on the caller, and
    // returns once all are done.
    void Run(const DrawList& list, Surface& surface, const ClipRect* bands, u32 count) noexcept
    {
        {
            platform::MutexGuard guard(m_mutex);
            m_list = &list;
            m_surface = &surface;
            m_bands = bands;
            m_next = 1;
            m_count = count;
            m_remaining = count - 1;
            ++m_generation;
        }
        m_work.NotifyAll();
        RasterizeRegion(list, surface, bands[0]);
        platform::MutexGuard guard(m_mutex);
        while (m_remaining > 0)
        {
            m_done.Wait(m_mutex);
        }
    }

private:
    RasterPool() noexcept
    {
        const unsigned hardware = std::thread::hardware_concurrency();
        const u32 wanted = hardware > 1 ? static_cast<u32>(hardware) - 1 : 0;
        for (u32 i = 0; i < wanted && i < kMaxBands - 1; ++i)
        {
            if (m_threads[i].Start(m_allocator, "UI Raster", &RasterPool::Entry, this).IsError())
            {
                break;
            }
            ++m_workers;
        }
    }

    ~RasterPool()
    {
        {
            platform::MutexGuard guard(m_mutex);
            m_stop = true;
        }
        m_work.NotifyAll();
        for (u32 i = 0; i < m_workers; ++i)
        {
            m_threads[i].Join();
        }
    }

    static void Entry(void* user) noexcept
    {
        static_cast<RasterPool*>(user)->Work();
    }

    void Work() noexcept
    {
        u64 seen = 0;
        for (;;)
        {
            const DrawList* list = nullptr;
            Surface* surface = nullptr;
            ClipRect band{};
            {
                platform::MutexGuard guard(m_mutex);
                while (!m_stop && (m_generation == seen || m_next >= m_count))
                {
                    if (m_generation != seen && m_next >= m_count)
                    {
                        seen = m_generation;  // nothing left in this batch
                    }
                    m_work.Wait(m_mutex);
                }
                if (m_stop)
                {
                    return;
                }
                band = m_bands[m_next++];
                list = m_list;
                surface = m_surface;
            }
            RasterizeRegion(*list, *surface, band);
            platform::MutexGuard guard(m_mutex);
            if (--m_remaining == 0)
            {
                m_done.NotifyAll();
            }
        }
    }

    memory::HeapAllocator m_allocator;
    platform::Thread m_threads[kMaxBands - 1];
    u32 m_workers = 0;
    platform::Mutex m_mutex;
    platform::ConditionVariable m_work;
    platform::ConditionVariable m_done;
    const DrawList* m_list = nullptr;
    Surface* m_surface = nullptr;
    const ClipRect* m_bands = nullptr;
    u32 m_next = 0;
    u32 m_count = 0;
    u32 m_remaining = 0;
    u64 m_generation = 0;
    bool m_stop = false;
};

}  // namespace

void Rasterize(const DrawList& list, Surface& surface, const Rect& clip) noexcept
{
    if (surface.Width() <= 0 || surface.Height() <= 0)
    {
        return;
    }
    ClipRect base{static_cast<i32>(std::floor(clip.x)), static_cast<i32>(std::floor(clip.y)),
                  static_cast<i32>(std::ceil(clip.Right())), static_cast<i32>(std::ceil(clip.Bottom()))};
    base.x0 = std::max(base.x0, 0);
    base.y0 = std::max(base.y0, 0);
    base.x1 = std::min(base.x1, surface.Width());
    base.y1 = std::min(base.y1, surface.Height());
    if (base.IsEmpty())
    {
        return;
    }
    // Small regions (a gizmo, a hovered button) are not worth waking threads.
    constexpr i64 kParallelPixels = 96 * 1024;
    const i64 pixels = static_cast<i64>(base.x1 - base.x0) * static_cast<i64>(base.y1 - base.y0);
    RasterPool& pool = RasterPool::Get();
    const u32 bands = std::min<u32>(pool.Bands(), static_cast<u32>(base.y1 - base.y0));
    if (pixels < kParallelPixels || bands < 2)
    {
        RasterizeRegion(list, surface, base);
        return;
    }
    ClipRect split[RasterPool::kMaxBands];
    const i32 rows = base.y1 - base.y0;
    for (u32 i = 0; i < bands; ++i)
    {
        split[i] = ClipRect{base.x0, base.y0 + static_cast<i32>(static_cast<i64>(rows) * i / bands), base.x1,
                            base.y0 + static_cast<i32>(static_cast<i64>(rows) * (i + 1) / bands)};
    }
    pool.Run(list, surface, split, bands);
}
}  // namespace cyber::widgets
