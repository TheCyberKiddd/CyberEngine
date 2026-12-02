#include <cyber/widgets/surface.h>

#include <cyber/platform/filesystem.h>

#include <algorithm>

namespace cyber::widgets
{

Surface::Surface(memory::Allocator& allocator) noexcept : m_allocator(&allocator), m_pixels(allocator) {}

bool Surface::Resize(i32 width, i32 height) noexcept
{
    if (width <= 0 || height <= 0)
    {
        m_width = 0;
        m_height = 0;
        return true;
    }
    const usize count = static_cast<usize>(width) * static_cast<usize>(height);
    if (!m_pixels.TryResize(count))
    {
        return false;
    }
    m_width = width;
    m_height = height;
    return true;
}

void Surface::Clear(Color color) noexcept
{
    const usize count = static_cast<usize>(m_width) * static_cast<usize>(m_height);
    std::fill_n(m_pixels.Data(), count, PackColor(color));
}

u32 Surface::PixelAt(i32 x, i32 y) const noexcept
{
    if (x < 0 || y < 0 || x >= m_width || y >= m_height)
    {
        return 0;
    }
    return m_pixels[static_cast<usize>(y) * static_cast<usize>(m_width) + static_cast<usize>(x)];
}

application::SurfaceView Surface::View() const noexcept
{
    return application::SurfaceView{m_pixels.Data(), m_width, m_height, m_width};
}

core::Status<core::Error> Surface::SaveBmp(const char* utf8Path) const noexcept
{
    using StatusType = core::Status<core::Error>;
    if (m_width <= 0 || m_height <= 0)
    {
        return StatusType::Err(core::Error{core::ErrorCode::InvalidArgument, "surface is empty"});
    }
    const usize rowBytes = (static_cast<usize>(m_width) * 3 + 3) & ~static_cast<usize>(3);
    const usize imageBytes = rowBytes * static_cast<usize>(m_height);
    const usize fileBytes = 54 + imageBytes;

    memory::DynamicArray<memory::Byte> file(*m_allocator);
    if (!file.TryResize(fileBytes))
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "out of memory writing BMP"});
    }
    auto* bytes = reinterpret_cast<u8*>(file.Data());
    std::fill_n(bytes, fileBytes, u8{0});

    auto write32 = [bytes](usize offset, u32 value) noexcept {
        bytes[offset + 0] = static_cast<u8>(value & 0xFFu);
        bytes[offset + 1] = static_cast<u8>((value >> 8) & 0xFFu);
        bytes[offset + 2] = static_cast<u8>((value >> 16) & 0xFFu);
        bytes[offset + 3] = static_cast<u8>((value >> 24) & 0xFFu);
    };
    bytes[0] = 'B';
    bytes[1] = 'M';
    write32(2, static_cast<u32>(fileBytes));
    write32(10, 54);
    write32(14, 40);
    write32(18, static_cast<u32>(m_width));
    write32(22, static_cast<u32>(m_height));
    bytes[26] = 1;
    bytes[28] = 24;
    write32(34, static_cast<u32>(imageBytes));
    write32(38, 2835);
    write32(42, 2835);

    for (i32 y = 0; y < m_height; ++y)
    {
        // BMP rows are stored bottom-up.
        u8* row = bytes + 54 + static_cast<usize>(m_height - 1 - y) * rowBytes;
        const u32* source = m_pixels.Data() + static_cast<usize>(y) * static_cast<usize>(m_width);
        for (i32 x = 0; x < m_width; ++x)
        {
            const u32 pixel = source[x];
            row[x * 3 + 0] = static_cast<u8>(pixel & 0xFFu);
            row[x * 3 + 1] = static_cast<u8>((pixel >> 8) & 0xFFu);
            row[x * 3 + 2] = static_cast<u8>((pixel >> 16) & 0xFFu);
        }
    }

    return platform::WriteFile(utf8Path, memory::Span<const memory::Byte>(file.Data(), file.Size()));
}

}  // namespace cyber::widgets
