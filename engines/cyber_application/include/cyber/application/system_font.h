#pragma once

#include <cyber/application/types.h>
#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>

namespace cyber::application
{

class SystemFontImpl;

struct FontDesc
{
    const char* family = "Segoe UI";
    // Em height in physical pixels.
    f32 pixelHeight = 13.0f;
    u16 weight = 400;
    // When set, creation fails with NotFound instead of letting the OS
    // substitute another family, so callers can walk a fallback list.
    bool exactFamily = false;
};

struct FontMetrics
{
    f32 ascent = 0.0f;
    f32 descent = 0.0f;
    f32 lineHeight = 0.0f;
};

// One rasterized glyph. `left` is the offset from the pen position to the
// bitmap's left edge; `top` is the distance from the baseline up to the
// bitmap's first row. Whitespace has a zero-sized bitmap and an advance.
struct GlyphBitmap
{
    i32 width = 0;
    i32 height = 0;
    i32 left = 0;
    i32 top = 0;
    f32 advance = 0.0f;
};

// Makes the fonts in a font file (TrueType or OpenType) available to this
// process only, by their family names, for FontDesc::family. Nothing is
// installed system-wide. Returns false when the file cannot be loaded.
[[nodiscard]] bool LoadPrivateFont(const char* utf8Path) noexcept;

// A font rasterized by the operating system's font engine, with hinting and
// grayscale anti-aliasing. Coverage is 0..255 per pixel. Move-only.
class SystemFont
{
public:
    SystemFont() noexcept = default;
    ~SystemFont();

    SystemFont(const SystemFont&) = delete;
    SystemFont& operator=(const SystemFont&) = delete;
    SystemFont(SystemFont&& other) noexcept;
    SystemFont& operator=(SystemFont&& other) noexcept;

    [[nodiscard]] static core::Result<SystemFont, core::Error>
    Create(const FontDesc& desc, memory::Allocator& allocator) noexcept;

    [[nodiscard]] const FontMetrics& Metrics() const noexcept;

    // Rasterizes a code point into `coverage` (width * height bytes, tightly
    // packed). Returns false when the font cannot produce the glyph.
    [[nodiscard]] bool Rasterize(u32 codepoint, GlyphBitmap& glyph,
                                 memory::DynamicArray<u8>& coverage) noexcept;

    // Horizontal kerning adjustment in pixels between two code points.
    [[nodiscard]] f32 Kerning(u32 left, u32 right) const noexcept;

    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_impl != nullptr;
    }

private:
    explicit SystemFont(SystemFontImpl* impl) noexcept : m_impl(impl) {}

    SystemFontImpl* m_impl = nullptr;
};

}  // namespace cyber::application
