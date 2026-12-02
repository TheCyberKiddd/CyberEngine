#pragma once

#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

// An owned RGBA image for the UI: 32-bit pixels packed 0xAARRGGBB with straight
// (non-premultiplied) alpha, top-down rows. Backends sample it with bilinear
// filtering; supply it near its displayed size for the sharpest result.
class Image
{
public:
    explicit Image(memory::Allocator& allocator) noexcept : m_pixels(allocator) {}

    [[nodiscard]] bool Resize(i32 width, i32 height) noexcept
    {
        if (width <= 0 || height <= 0)
        {
            m_width = 0;
            m_height = 0;
            m_pixels.Clear();
            return true;
        }
        if (!m_pixels.TryResize(static_cast<usize>(width) * static_cast<usize>(height)))
        {
            return false;
        }
        m_width = width;
        m_height = height;
        return true;
    }

    [[nodiscard]] memory::DynamicArray<u32>& Storage() noexcept
    {
        return m_pixels;
    }

    [[nodiscard]] const u32* Pixels() const noexcept
    {
        return m_pixels.Data();
    }

    [[nodiscard]] i32 Width() const noexcept
    {
        return m_width;
    }

    [[nodiscard]] i32 Height() const noexcept
    {
        return m_height;
    }

    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_width > 0 && m_height > 0;
    }

    // Exchanges the texels with `pixels`, which must hold width x height
    // 0xAARRGGBB words, without copying. `pixels` receives the old storage.
    void SwapStorage(memory::DynamicArray<u32>& pixels, i32 width, i32 height) noexcept
    {
        memory::DynamicArray<u32> previous(static_cast<memory::DynamicArray<u32>&&>(m_pixels));
        m_pixels = static_cast<memory::DynamicArray<u32>&&>(pixels);
        pixels = static_cast<memory::DynamicArray<u32>&&>(previous);
        const bool valid = width > 0 && height > 0 &&
                           m_pixels.Size() >= static_cast<usize>(width) * static_cast<usize>(height);
        m_width = valid ? width : 0;
        m_height = valid ? height : 0;
    }

private:
    memory::DynamicArray<u32> m_pixels;
    i32 m_width = 0;
    i32 m_height = 0;
};

}  // namespace cyber::widgets
