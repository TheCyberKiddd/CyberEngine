#pragma once

#include <cyber/application/input.h>
#include <cyber/core/types.h>
#include <cyber/math/vec2.h>

#include <cmath>

namespace cyber::widgets
{

using cyber::core::f32;
using cyber::core::f64;
using cyber::core::i16;
using cyber::core::i32;
using cyber::core::i64;
using cyber::core::u16;
using cyber::core::u32;
using cyber::core::u64;
using cyber::core::u8;
using cyber::core::usize;
using cyber::math::Vec2;

using application::CursorShape;
using application::Key;
using application::Modifiers;
using application::MouseButton;

// An axis-aligned rectangle in physical pixels.
struct Rect
{
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 w = 0.0f;
    f32 h = 0.0f;

    [[nodiscard]] constexpr f32 Right() const noexcept
    {
        return x + w;
    }

    [[nodiscard]] constexpr f32 Bottom() const noexcept
    {
        return y + h;
    }

    [[nodiscard]] constexpr bool IsEmpty() const noexcept
    {
        return w <= 0.0f || h <= 0.0f;
    }

    [[nodiscard]] constexpr bool Contains(Vec2 point) const noexcept
    {
        return point.x >= x && point.y >= y && point.x < x + w && point.y < y + h;
    }

    [[nodiscard]] constexpr Rect Inset(f32 amount) const noexcept
    {
        return Inset(amount, amount, amount, amount);
    }

    [[nodiscard]] constexpr Rect Inset(f32 left, f32 top, f32 right, f32 bottom) const noexcept
    {
        Rect result{x + left, y + top, w - left - right, h - top - bottom};
        result.w = result.w < 0.0f ? 0.0f : result.w;
        result.h = result.h < 0.0f ? 0.0f : result.h;
        return result;
    }

    [[nodiscard]] constexpr Rect Intersect(const Rect& other) const noexcept
    {
        const f32 left = x > other.x ? x : other.x;
        const f32 top = y > other.y ? y : other.y;
        const f32 right = Right() < other.Right() ? Right() : other.Right();
        const f32 bottom = Bottom() < other.Bottom() ? Bottom() : other.Bottom();
        return Rect{left, top, right > left ? right - left : 0.0f, bottom > top ? bottom - top : 0.0f};
    }

    [[nodiscard]] constexpr Vec2 Center() const noexcept
    {
        return Vec2{x + w * 0.5f, y + h * 0.5f};
    }

    // Snaps all four edges to whole pixels.
    [[nodiscard]] Rect Snapped() const noexcept
    {
        const f32 left = std::round(x);
        const f32 top = std::round(y);
        return Rect{left, top, std::round(x + w) - left, std::round(y + h) - top};
    }
};

// An 8-bit-per-channel sRGB color with straight alpha.
struct Color
{
    u8 r = 0;
    u8 g = 0;
    u8 b = 0;
    u8 a = 255;

    [[nodiscard]] static constexpr Color Hex(u32 rgb, u8 alpha = 255) noexcept
    {
        return Color{static_cast<u8>((rgb >> 16) & 0xFFu), static_cast<u8>((rgb >> 8) & 0xFFu),
                     static_cast<u8>(rgb & 0xFFu), alpha};
    }

    [[nodiscard]] constexpr Color WithAlpha(u8 alpha) const noexcept
    {
        return Color{r, g, b, alpha};
    }

    // Adds `amount` to each channel, clamped; negative darkens.
    [[nodiscard]] constexpr Color Shade(i32 amount) const noexcept
    {
        return Color{Clamp(r + amount), Clamp(g + amount), Clamp(b + amount), a};
    }

    [[nodiscard]] static constexpr Color Lerp(Color from, Color to, f32 t) noexcept
    {
        const f32 k = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        return Color{Mix(from.r, to.r, k), Mix(from.g, to.g, k), Mix(from.b, to.b, k), Mix(from.a, to.a, k)};
    }

    [[nodiscard]] constexpr bool operator==(const Color& other) const noexcept = default;

private:
    static constexpr u8 Clamp(i32 value) noexcept
    {
        return static_cast<u8>(value < 0 ? 0 : (value > 255 ? 255 : value));
    }

    static constexpr u8 Mix(u8 from, u8 to, f32 t) noexcept
    {
        return static_cast<u8>(static_cast<f32>(from) + (static_cast<f32>(to) - static_cast<f32>(from)) * t + 0.5f);
    }
};

struct CornerRadii
{
    f32 topLeft = 0.0f;
    f32 topRight = 0.0f;
    f32 bottomRight = 0.0f;
    f32 bottomLeft = 0.0f;

    [[nodiscard]] static constexpr CornerRadii All(f32 radius) noexcept
    {
        return CornerRadii{radius, radius, radius, radius};
    }

    [[nodiscard]] static constexpr CornerRadii Top(f32 radius) noexcept
    {
        return CornerRadii{radius, radius, 0.0f, 0.0f};
    }

    [[nodiscard]] static constexpr CornerRadii Bottom(f32 radius) noexcept
    {
        return CornerRadii{0.0f, 0.0f, radius, radius};
    }

    [[nodiscard]] static constexpr CornerRadii Left(f32 radius) noexcept
    {
        return CornerRadii{radius, 0.0f, 0.0f, radius};
    }
};

// Which corners of a control are rounded; used to join controls into groups
// (Blender's aligned button columns).
enum class Corners : u8
{
    None = 0,
    TopLeft = 1 << 0,
    TopRight = 1 << 1,
    BottomRight = 1 << 2,
    BottomLeft = 1 << 3,
    Top = TopLeft | TopRight,
    Bottom = BottomLeft | BottomRight,
    All = Top | Bottom,
};

[[nodiscard]] constexpr Corners operator|(Corners lhs, Corners rhs) noexcept
{
    return static_cast<Corners>(static_cast<u8>(lhs) | static_cast<u8>(rhs));
}

[[nodiscard]] constexpr bool HasCorner(Corners set, Corners corner) noexcept
{
    return (static_cast<u8>(set) & static_cast<u8>(corner)) != 0;
}

[[nodiscard]] constexpr CornerRadii RadiiFor(Corners corners, f32 radius) noexcept
{
    return CornerRadii{HasCorner(corners, Corners::TopLeft) ? radius : 0.0f,
                       HasCorner(corners, Corners::TopRight) ? radius : 0.0f,
                       HasCorner(corners, Corners::BottomRight) ? radius : 0.0f,
                       HasCorner(corners, Corners::BottomLeft) ? radius : 0.0f};
}

enum class Orientation : u8
{
    Horizontal = 0,
    Vertical,
};

enum class TextAlign : u8
{
    Left = 0,
    Center,
    Right,
};

}  // namespace cyber::widgets
