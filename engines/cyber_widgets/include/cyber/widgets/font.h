#pragma once

#include <cyber/application/system_font.h>
#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string_view.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

// 8-bit coverage pages that hold rasterized glyphs, packed with a shelf
// allocator. Backends sample it: the CPU rasterizer reads pages directly, a GPU
// backend uploads them as textures.
class GlyphAtlas
{
public:
    static constexpr i32 kPageSize = 1024;

    explicit GlyphAtlas(memory::Allocator& allocator) noexcept;
    ~GlyphAtlas();

    GlyphAtlas(const GlyphAtlas&) = delete;
    GlyphAtlas& operator=(const GlyphAtlas&) = delete;

    // Reserves a width x height region. Returns false when allocation fails.
    [[nodiscard]] bool Allocate(i32 width, i32 height, u16& x, u16& y, u16& page) noexcept;

    [[nodiscard]] u8* PagePixels(u16 page) noexcept;
    [[nodiscard]] const u8* PagePixels(u16 page) const noexcept;
    [[nodiscard]] usize PageCount() const noexcept
    {
        return m_pages.Size();
    }

    // Increments whenever pixels change, so GPU backends know to re-upload.
    [[nodiscard]] u64 Revision() const noexcept
    {
        return m_revision;
    }

    void MarkDirty() noexcept
    {
        ++m_revision;
    }

private:
    struct Page
    {
        u8* pixels = nullptr;
        i32 shelfX = 0;
        i32 shelfY = 0;
        i32 shelfHeight = 0;
    };

    [[nodiscard]] bool AddPage() noexcept;

    memory::Allocator* m_allocator = nullptr;
    memory::DynamicArray<Page> m_pages;
    u64 m_revision = 0;
};

struct Glyph
{
    u32 codepoint = 0;
    f32 advance = 0.0f;
    i16 left = 0;
    i16 top = 0;
    u16 width = 0;
    u16 height = 0;
    u16 atlasX = 0;
    u16 atlasY = 0;
    u16 page = 0;
    bool loaded = false;
};

// A UI font at one pixel size: glyph cache, measurement, ellipsis, and caret
// mapping. Text is UTF-8. Move-only.
class Font
{
public:
    explicit Font(memory::Allocator& allocator) noexcept;
    ~Font();

    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    [[nodiscard]] core::Status<core::Error> Initialize(const application::FontDesc& desc) noexcept;
    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_systemFont.IsValid();
    }

    [[nodiscard]] f32 Ascent() const noexcept;
    [[nodiscard]] f32 Descent() const noexcept;
    [[nodiscard]] f32 LineHeight() const noexcept;
    [[nodiscard]] f32 PixelHeight() const noexcept
    {
        return m_pixelHeight;
    }

    // Height of the capitals above the baseline, in pixels.
    [[nodiscard]] f32 CapHeight() const noexcept
    {
        return m_capHeight;
    }

    // The baseline y that vertically centres a line of text (its capitals) in
    // `rect`.
    [[nodiscard]] f32 CenteredBaseline(const Rect& rect) const noexcept;

    [[nodiscard]] const Glyph& GetGlyph(u32 codepoint) noexcept;
    [[nodiscard]] f32 MeasureText(memory::StringView text) noexcept;

    // X offset of the caret before byte `index` (clamped to the text).
    [[nodiscard]] f32 CaretOffset(memory::StringView text, usize index) noexcept;
    // Byte index of the caret position nearest to `x` (relative to the text start).
    [[nodiscard]] usize CaretIndexAt(memory::StringView text, f32 x) noexcept;

    // Records the text with its baseline at (x, baselineY). When maxWidth is
    // positive and the text is wider, it is truncated with an ellipsis. Returns
    // the drawn width.
    f32 DrawText(DrawList& list, f32 x, f32 baselineY, memory::StringView text, Color color,
                 f32 maxWidth = 0.0f) noexcept;

    // Convenience: draws `text` aligned inside `rect`, vertically centred,
    // truncated with an ellipsis to the rect width.
    void DrawTextInRect(DrawList& list, const Rect& rect, memory::StringView text, Color color,
                        TextAlign align = TextAlign::Left) noexcept;

    [[nodiscard]] const GlyphAtlas& Atlas() const noexcept
    {
        return m_atlas;
    }

private:
    [[nodiscard]] bool LoadGlyph(Glyph& glyph) noexcept;
    [[nodiscard]] f32 AdvanceWithKerning(u32 previous, u32 codepoint) noexcept;

    static constexpr u32 kDirectGlyphs = 512;

    memory::Allocator* m_allocator = nullptr;
    application::SystemFont m_systemFont;
    GlyphAtlas m_atlas;
    Glyph m_direct[kDirectGlyphs]{};
    memory::DynamicArray<Glyph> m_overflow;
    memory::DynamicArray<u8> m_scratch;
    memory::DynamicArray<GlyphInstance> m_instances;
    f32 m_pixelHeight = 0.0f;
    f32 m_capHeight = 0.0f;
};

}  // namespace cyber::widgets
