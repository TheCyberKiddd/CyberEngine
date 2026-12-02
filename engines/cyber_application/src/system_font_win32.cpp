#include <cyber/application/system_font.h>

#include "win32_internal.h"

#include <algorithm>
#include <cmath>
#include <new>

#if CE_PLATFORM_WINDOWS

namespace cyber::application
{

namespace
{

struct KernEntry
{
    u32 key = 0;
    f32 amount = 0.0f;
};

constexpr u32 KernKey(u32 left, u32 right) noexcept
{
    return (left << 16) | (right & 0xFFFFu);
}

}  // namespace

class SystemFontImpl
{
public:
    explicit SystemFontImpl(memory::Allocator& allocatorRef) noexcept
        : allocator(&allocatorRef), kerning(allocatorRef), scratch(allocatorRef)
    {
    }

    ~SystemFontImpl()
    {
        if (dc != nullptr)
        {
            if (previousFont != nullptr)
            {
                SelectObject(dc, previousFont);
            }
            DeleteDC(dc);
        }
        if (font != nullptr)
        {
            DeleteObject(font);
        }
    }

    memory::Allocator* allocator = nullptr;
    HDC dc = nullptr;
    HFONT font = nullptr;
    HGDIOBJ previousFont = nullptr;
    FontMetrics metrics{};
    memory::DynamicArray<KernEntry> kerning;
    memory::DynamicArray<u8> scratch;
};

bool LoadPrivateFont(const char* utf8Path) noexcept
{
    if (utf8Path == nullptr)
    {
        return false;
    }
    wchar_t path[1024];
    if (win32::Utf8ToWide(utf8Path, -1, path, 1024) <= 0)
    {
        return false;
    }
    return AddFontResourceExW(path, FR_PRIVATE, nullptr) > 0;
}

SystemFont::~SystemFont()
{
    if (m_impl != nullptr)
    {
        memory::Allocator* allocator = m_impl->allocator;
        m_impl->~SystemFontImpl();
        allocator->Deallocate(m_impl);
        m_impl = nullptr;
    }
}

SystemFont::SystemFont(SystemFont&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

SystemFont& SystemFont::operator=(SystemFont&& other) noexcept
{
    if (this != &other)
    {
        this->~SystemFont();
        m_impl = other.m_impl;
        other.m_impl = nullptr;
    }
    return *this;
}

core::Result<SystemFont, core::Error> SystemFont::Create(const FontDesc& desc,
                                                         memory::Allocator& allocator) noexcept
{
    using ResultType = core::Result<SystemFont, core::Error>;
    if (!(desc.pixelHeight > 0.0f))
    {
        return ResultType::Err(core::Error{core::ErrorCode::InvalidArgument, "font height must be positive"});
    }

    void* memory = allocator.Allocate(sizeof(SystemFontImpl), alignof(SystemFontImpl));
    if (memory == nullptr)
    {
        return ResultType::Err(core::Error{core::ErrorCode::Internal, "out of memory creating a font"});
    }
    auto* impl = new (memory) SystemFontImpl(allocator);
    SystemFont result(impl);

    wchar_t family[128];
    win32::Utf8ToWide(desc.family != nullptr ? desc.family : "Segoe UI", -1, family, 128);

    impl->dc = CreateCompatibleDC(nullptr);
    impl->font = CreateFontW(-static_cast<int>(std::lround(desc.pixelHeight)), 0, 0, 0, desc.weight,
                             FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                             family);
    if (impl->dc == nullptr || impl->font == nullptr)
    {
        return ResultType::Err(core::Error{core::ErrorCode::NotFound, "system font creation failed"});
    }
    impl->previousFont = SelectObject(impl->dc, impl->font);

    if (desc.exactFamily)
    {
        wchar_t face[LF_FACESIZE] = {};
        if (GetTextFaceW(impl->dc, LF_FACESIZE, face) == 0 || CompareStringOrdinal(face, -1, family, -1, TRUE) != CSTR_EQUAL)
        {
            return ResultType::Err(core::Error{core::ErrorCode::NotFound, "font family is not installed"});
        }
    }

    TEXTMETRICW textMetrics{};
    if (GetTextMetricsW(impl->dc, &textMetrics) == FALSE)
    {
        return ResultType::Err(core::Error{core::ErrorCode::Internal, "GetTextMetricsW failed"});
    }
    impl->metrics.ascent = static_cast<f32>(textMetrics.tmAscent);
    impl->metrics.descent = static_cast<f32>(textMetrics.tmDescent);
    impl->metrics.lineHeight = static_cast<f32>(textMetrics.tmHeight + textMetrics.tmExternalLeading);

    const DWORD pairCount = GetKerningPairsW(impl->dc, 0, nullptr);
    if (pairCount > 0)
    {
        void* pairMemory = allocator.Allocate(sizeof(KERNINGPAIR) * pairCount, alignof(KERNINGPAIR));
        if (pairMemory != nullptr)
        {
            auto* pairs = static_cast<KERNINGPAIR*>(pairMemory);
            const DWORD fetched = GetKerningPairsW(impl->dc, pairCount, pairs);
            if (impl->kerning.TryReserve(fetched))
            {
                for (DWORD i = 0; i < fetched; ++i)
                {
                    (void)impl->kerning.TryPushBack(
                        KernEntry{KernKey(pairs[i].wFirst, pairs[i].wSecond),
                                  static_cast<f32>(pairs[i].iKernAmount)});
                }
                std::sort(impl->kerning.Begin(), impl->kerning.End(),
                          [](const KernEntry& a, const KernEntry& b) { return a.key < b.key; });
            }
            allocator.Deallocate(pairMemory);
        }
    }

    return ResultType::Ok(static_cast<SystemFont&&>(result));
}

const FontMetrics& SystemFont::Metrics() const noexcept
{
    static const FontMetrics kEmpty{};
    return m_impl != nullptr ? m_impl->metrics : kEmpty;
}

bool SystemFont::Rasterize(u32 codepoint, GlyphBitmap& glyph, memory::DynamicArray<u8>& coverage) noexcept
{
    glyph = GlyphBitmap{};
    coverage.Clear();
    if (m_impl == nullptr || codepoint > 0xFFFFu)
    {
        return false;
    }

    static const MAT2 kIdentity = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    GLYPHMETRICS metrics{};
    const auto character = static_cast<UINT>(codepoint);
    DWORD size = GetGlyphOutlineW(m_impl->dc, character, GGO_GRAY8_BITMAP, &metrics, 0, nullptr, &kIdentity);
    if (size == GDI_ERROR)
    {
        if (GetGlyphOutlineW(m_impl->dc, character, GGO_METRICS, &metrics, 0, nullptr, &kIdentity) == GDI_ERROR)
        {
            return false;
        }
        size = 0;
    }

    glyph.advance = static_cast<f32>(metrics.gmCellIncX);
    glyph.left = metrics.gmptGlyphOrigin.x;
    glyph.top = metrics.gmptGlyphOrigin.y;
    if (size == 0)
    {
        return true;
    }

    if (!m_impl->scratch.TryResize(size))
    {
        return false;
    }
    if (GetGlyphOutlineW(m_impl->dc, character, GGO_GRAY8_BITMAP, &metrics, size,
                         m_impl->scratch.Data(), &kIdentity) == GDI_ERROR)
    {
        return false;
    }

    const i32 width = static_cast<i32>(metrics.gmBlackBoxX);
    const i32 height = static_cast<i32>(metrics.gmBlackBoxY);
    const i32 pitch = (width + 3) & ~3;
    if (static_cast<usize>(pitch) * static_cast<usize>(height) > size ||
        !coverage.TryResize(static_cast<usize>(width) * static_cast<usize>(height)))
    {
        return false;
    }
    // GGO_GRAY8_BITMAP produces 65 levels (0..64).
    for (i32 y = 0; y < height; ++y)
    {
        const u8* source = m_impl->scratch.Data() + static_cast<usize>(y) * static_cast<usize>(pitch);
        u8* destination = coverage.Data() + static_cast<usize>(y) * static_cast<usize>(width);
        for (i32 x = 0; x < width; ++x)
        {
            const u32 level = source[x] > 64 ? 64u : source[x];
            destination[x] = static_cast<u8>((level * 255u + 32u) / 64u);
        }
    }
    glyph.width = width;
    glyph.height = height;
    return true;
}

f32 SystemFont::Kerning(u32 left, u32 right) const noexcept
{
    if (m_impl == nullptr || m_impl->kerning.Empty() || left > 0xFFFFu || right > 0xFFFFu)
    {
        return 0.0f;
    }
    const u32 key = KernKey(left, right);
    const KernEntry* begin = m_impl->kerning.Begin();
    const KernEntry* end = m_impl->kerning.End();
    const KernEntry* found = std::lower_bound(
        begin, end, key, [](const KernEntry& entry, u32 value) { return entry.key < value; });
    return (found != end && found->key == key) ? found->amount : 0.0f;
}

}  // namespace cyber::application

#else

namespace cyber::application
{

class SystemFontImpl
{
};

bool LoadPrivateFont(const char*) noexcept
{
    return false;
}

SystemFont::~SystemFont() = default;
SystemFont::SystemFont(SystemFont&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}
SystemFont& SystemFont::operator=(SystemFont&& other) noexcept
{
    m_impl = other.m_impl;
    other.m_impl = nullptr;
    return *this;
}
core::Result<SystemFont, core::Error> SystemFont::Create(const FontDesc&, memory::Allocator&) noexcept
{
    return core::Result<SystemFont, core::Error>::Err(
        core::Error{core::ErrorCode::Unsupported, "no system font backend on this platform"});
}
const FontMetrics& SystemFont::Metrics() const noexcept
{
    static const FontMetrics kEmpty{};
    return kEmpty;
}
bool SystemFont::Rasterize(u32, GlyphBitmap&, memory::DynamicArray<u8>&) noexcept
{
    return false;
}
f32 SystemFont::Kerning(u32, u32) const noexcept
{
    return 0.0f;
}

}  // namespace cyber::application

#endif
