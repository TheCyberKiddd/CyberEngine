#include <cyber/application/utf8.h>
#include <cyber/widgets/font.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cyber::widgets
{

// ---------------------------------------------------------------------------
// GlyphAtlas
// ---------------------------------------------------------------------------

GlyphAtlas::GlyphAtlas(memory::Allocator& allocator) noexcept : m_allocator(&allocator), m_pages(allocator) {}

GlyphAtlas::~GlyphAtlas()
{
    for (usize i = 0; i < m_pages.Size(); ++i)
    {
        m_allocator->Deallocate(m_pages[i].pixels);
    }
}

bool GlyphAtlas::AddPage() noexcept
{
    constexpr usize kBytes = static_cast<usize>(kPageSize) * static_cast<usize>(kPageSize);
    void* pixels = m_allocator->Allocate(kBytes, 16);
    if (pixels == nullptr)
    {
        return false;
    }
    std::memset(pixels, 0, kBytes);
    Page page;
    page.pixels = static_cast<u8*>(pixels);
    if (!m_pages.TryPushBack(page))
    {
        m_allocator->Deallocate(pixels);
        return false;
    }
    return true;
}

bool GlyphAtlas::Allocate(i32 width, i32 height, u16& x, u16& y, u16& page) noexcept
{
    // One pixel of padding keeps neighbouring glyphs from bleeding when a GPU
    // backend samples with filtering.
    const i32 paddedWidth = width + 1;
    const i32 paddedHeight = height + 1;
    if (paddedWidth > kPageSize || paddedHeight > kPageSize)
    {
        return false;
    }
    if (m_pages.Empty() && !AddPage())
    {
        return false;
    }

    Page* current = &m_pages.Back();
    if (current->shelfX + paddedWidth > kPageSize)
    {
        current->shelfY += current->shelfHeight;
        current->shelfX = 0;
        current->shelfHeight = 0;
    }
    if (current->shelfY + paddedHeight > kPageSize)
    {
        if (!AddPage())
        {
            return false;
        }
        current = &m_pages.Back();
    }

    x = static_cast<u16>(current->shelfX);
    y = static_cast<u16>(current->shelfY);
    page = static_cast<u16>(m_pages.Size() - 1);
    current->shelfX += paddedWidth;
    current->shelfHeight = std::max(current->shelfHeight, paddedHeight);
    return true;
}

u8* GlyphAtlas::PagePixels(u16 page) noexcept
{
    return page < m_pages.Size() ? m_pages[page].pixels : nullptr;
}

const u8* GlyphAtlas::PagePixels(u16 page) const noexcept
{
    return page < m_pages.Size() ? m_pages[page].pixels : nullptr;
}

// ---------------------------------------------------------------------------
// Font
// ---------------------------------------------------------------------------

Font::Font(memory::Allocator& allocator) noexcept
    : m_allocator(&allocator), m_atlas(allocator), m_overflow(allocator), m_scratch(allocator),
      m_instances(allocator)
{
}

Font::~Font() = default;

core::Status<core::Error> Font::Initialize(const application::FontDesc& desc) noexcept
{
    auto font = application::SystemFont::Create(desc, *m_allocator);
    if (font.IsError())
    {
        return core::Status<core::Error>::Err(font.Error());
    }
    m_systemFont = static_cast<application::SystemFont&&>(font.Value());
    m_pixelHeight = desc.pixelHeight;
    for (Glyph& glyph : m_direct)
    {
        glyph = Glyph{};
    }
    m_overflow.Clear();
    // Centre text on its capitals, not on the font's ascent and descent:
    // handwritten faces reserve far more room above and below the letters than
    // they use, which would push labels off centre.
    const Glyph& capital = GetGlyph('H');
    m_capHeight = capital.top > 0 ? static_cast<f32>(capital.top) : m_systemFont.Metrics().ascent * 0.7f;
    return core::Status<core::Error>::Ok();
}

f32 Font::Ascent() const noexcept
{
    return m_systemFont.Metrics().ascent;
}

f32 Font::Descent() const noexcept
{
    return m_systemFont.Metrics().descent;
}

f32 Font::LineHeight() const noexcept
{
    return m_systemFont.Metrics().lineHeight;
}

f32 Font::CenteredBaseline(const Rect& rect) const noexcept
{
    return std::round(rect.y + (rect.h + m_capHeight) * 0.5f);
}

bool Font::LoadGlyph(Glyph& glyph) noexcept
{
    application::GlyphBitmap bitmap;
    if (!m_systemFont.Rasterize(glyph.codepoint, bitmap, m_scratch))
    {
        return false;
    }
    glyph.advance = bitmap.advance;
    glyph.left = static_cast<i16>(bitmap.left);
    glyph.top = static_cast<i16>(bitmap.top);
    glyph.width = static_cast<u16>(bitmap.width);
    glyph.height = static_cast<u16>(bitmap.height);
    if (bitmap.width > 0 && bitmap.height > 0)
    {
        if (!m_atlas.Allocate(bitmap.width, bitmap.height, glyph.atlasX, glyph.atlasY, glyph.page))
        {
            glyph.width = 0;
            glyph.height = 0;
        }
        else
        {
            u8* page = m_atlas.PagePixels(glyph.page);
            for (i32 row = 0; row < bitmap.height; ++row)
            {
                std::memcpy(page + static_cast<usize>(glyph.atlasY + row) * GlyphAtlas::kPageSize + glyph.atlasX,
                            m_scratch.Data() + static_cast<usize>(row) * static_cast<usize>(bitmap.width),
                            static_cast<usize>(bitmap.width));
            }
            m_atlas.MarkDirty();
        }
    }
    glyph.loaded = true;
    return true;
}

const Glyph& Font::GetGlyph(u32 codepoint) noexcept
{
    static const Glyph kEmpty{};
    if (!IsValid())
    {
        return kEmpty;
    }
    if (codepoint < kDirectGlyphs)
    {
        Glyph& glyph = m_direct[codepoint];
        if (!glyph.loaded)
        {
            glyph.codepoint = codepoint;
            if (!LoadGlyph(glyph))
            {
                glyph.loaded = true;
            }
        }
        return glyph;
    }
    for (usize i = 0; i < m_overflow.Size(); ++i)
    {
        if (m_overflow[i].codepoint == codepoint)
        {
            return m_overflow[i];
        }
    }
    Glyph glyph;
    glyph.codepoint = codepoint;
    if (!LoadGlyph(glyph))
    {
        // Fall back to the replacement mark so missing glyphs stay visible and
        // measure consistently.
        return codepoint == '?' ? kEmpty : GetGlyph('?');
    }
    if (!m_overflow.TryPushBack(glyph))
    {
        return kEmpty;
    }
    return m_overflow.Back();
}

f32 Font::AdvanceWithKerning(u32 previous, u32 codepoint) noexcept
{
    const f32 kern = previous != 0 ? m_systemFont.Kerning(previous, codepoint) : 0.0f;
    return GetGlyph(codepoint).advance + kern;
}

f32 Font::MeasureText(memory::StringView text) noexcept
{
    f32 width = 0.0f;
    u32 previous = 0;
    usize index = 0;
    while (index < text.Size())
    {
        const u32 codepoint = application::DecodeUtf8(text.Data(), text.Size(), index);
        width += AdvanceWithKerning(previous, codepoint);
        previous = codepoint;
    }
    return width;
}

f32 Font::CaretOffset(memory::StringView text, usize index) noexcept
{
    const usize end = std::min(index, text.Size());
    return MeasureText(memory::StringView(text.Data(), end));
}

usize Font::CaretIndexAt(memory::StringView text, f32 x) noexcept
{
    f32 pen = 0.0f;
    u32 previous = 0;
    usize index = 0;
    while (index < text.Size())
    {
        const usize start = index;
        const u32 codepoint = application::DecodeUtf8(text.Data(), text.Size(), index);
        const f32 advance = AdvanceWithKerning(previous, codepoint);
        if (x < pen + advance * 0.5f)
        {
            return start;
        }
        pen += advance;
        previous = codepoint;
    }
    return text.Size();
}

f32 Font::DrawText(DrawList& list, f32 x, f32 baselineY, memory::StringView text, Color color,
                   f32 maxWidth) noexcept
{
    if (!IsValid() || text.Empty())
    {
        return 0.0f;
    }

    usize visibleBytes = text.Size();
    bool ellipsis = false;
    if (maxWidth > 0.0f && MeasureText(text) > maxWidth)
    {
        const f32 ellipsisWidth = MeasureText("\xE2\x80\xA6");
        const f32 available = maxWidth - ellipsisWidth;
        f32 pen = 0.0f;
        u32 previous = 0;
        usize index = 0;
        visibleBytes = 0;
        while (index < text.Size())
        {
            const u32 codepoint = application::DecodeUtf8(text.Data(), text.Size(), index);
            pen += AdvanceWithKerning(previous, codepoint);
            if (pen > available)
            {
                break;
            }
            visibleBytes = index;
            previous = codepoint;
        }
        ellipsis = true;
    }

    m_instances.Clear();
    const f32 originX = std::round(x);
    const f32 baseline = std::round(baselineY);
    f32 pen = 0.0f;
    u32 previous = 0;
    auto emit = [&](u32 codepoint) noexcept {
        pen += previous != 0 ? m_systemFont.Kerning(previous, codepoint) : 0.0f;
        const Glyph& glyph = GetGlyph(codepoint);
        if (glyph.width > 0 && glyph.height > 0)
        {
            GlyphInstance instance;
            instance.x = static_cast<i32>(originX + std::round(pen)) + glyph.left;
            instance.y = static_cast<i32>(baseline) - glyph.top;
            instance.atlasX = glyph.atlasX;
            instance.atlasY = glyph.atlasY;
            instance.width = glyph.width;
            instance.height = glyph.height;
            instance.page = glyph.page;
            (void)m_instances.TryPushBack(instance);
        }
        pen += glyph.advance;
        previous = codepoint;
    };

    usize index = 0;
    while (index < visibleBytes)
    {
        emit(application::DecodeUtf8(text.Data(), visibleBytes, index));
    }
    if (ellipsis)
    {
        emit(0x2026u);
    }
    list.Glyphs(m_atlas, m_instances.Data(), m_instances.Size(), color);
    return pen;
}

void Font::DrawTextInRect(DrawList& list, const Rect& rect, memory::StringView text, Color color,
                          TextAlign align) noexcept
{
    if (rect.w <= 0.0f)
    {
        return;
    }
    const f32 width = std::min(MeasureText(text), rect.w);
    f32 x = rect.x;
    if (align == TextAlign::Center)
    {
        x = rect.x + (rect.w - width) * 0.5f;
    }
    else if (align == TextAlign::Right)
    {
        x = rect.Right() - width;
    }
    DrawText(list, x, CenteredBaseline(rect), text, color, rect.w);
}

}  // namespace cyber::widgets
