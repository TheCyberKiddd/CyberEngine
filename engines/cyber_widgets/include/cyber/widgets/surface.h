#pragma once

#include <cyber/application/window.h>
#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

// An owned CPU image: 32-bit pixels packed 0xAARRGGBB, top-down rows.
class Surface
{
public:
    explicit Surface(memory::Allocator& allocator) noexcept;

    // Reallocates only when growing. Returns false on allocation failure.
    [[nodiscard]] bool Resize(i32 width, i32 height) noexcept;
    void Clear(Color color) noexcept;

    [[nodiscard]] i32 Width() const noexcept
    {
        return m_width;
    }

    [[nodiscard]] i32 Height() const noexcept
    {
        return m_height;
    }

    [[nodiscard]] u32* Pixels() noexcept
    {
        return m_pixels.Data();
    }

    [[nodiscard]] const u32* Pixels() const noexcept
    {
        return m_pixels.Data();
    }

    [[nodiscard]] u32 PixelAt(i32 x, i32 y) const noexcept;
    [[nodiscard]] application::SurfaceView View() const noexcept;

    // Writes a 24-bit BMP. Used by captures and golden-image tests.
    [[nodiscard]] core::Status<core::Error> SaveBmp(const char* utf8Path) const noexcept;

private:
    memory::Allocator* m_allocator = nullptr;
    memory::DynamicArray<u32> m_pixels;
    i32 m_width = 0;
    i32 m_height = 0;
};

[[nodiscard]] constexpr u32 PackColor(Color color) noexcept
{
    return (static_cast<u32>(color.a) << 24) | (static_cast<u32>(color.r) << 16) |
           (static_cast<u32>(color.g) << 8) | static_cast<u32>(color.b);
}

[[nodiscard]] constexpr Color UnpackColor(u32 pixel) noexcept
{
    return Color{static_cast<u8>((pixel >> 16) & 0xFFu), static_cast<u8>((pixel >> 8) & 0xFFu),
                 static_cast<u8>(pixel & 0xFFu), static_cast<u8>(pixel >> 24)};
}

}  // namespace cyber::widgets
