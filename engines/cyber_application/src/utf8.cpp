#include <cyber/application/utf8.h>

namespace cyber::application
{
namespace
{

constexpr bool IsContinuation(u8 byte) noexcept
{
    return (byte & 0xC0u) == 0x80u;
}

}  // namespace

u32 DecodeUtf8(const char* text, usize size, usize& index) noexcept
{
    if (index >= size)
    {
        return 0;
    }
    const auto* bytes = reinterpret_cast<const u8*>(text);
    const u8 lead = bytes[index];

    usize length = 0;
    u32 codepoint = 0;
    u32 minimum = 0;
    if (lead < 0x80u)
    {
        ++index;
        return lead;
    }
    if ((lead & 0xE0u) == 0xC0u)
    {
        length = 2;
        codepoint = lead & 0x1Fu;
        minimum = 0x80u;
    }
    else if ((lead & 0xF0u) == 0xE0u)
    {
        length = 3;
        codepoint = lead & 0x0Fu;
        minimum = 0x800u;
    }
    else if ((lead & 0xF8u) == 0xF0u)
    {
        length = 4;
        codepoint = lead & 0x07u;
        minimum = 0x10000u;
    }
    else
    {
        ++index;
        return kReplacementCharacter;
    }

    if (size - index < length)
    {
        ++index;
        return kReplacementCharacter;
    }
    for (usize i = 1; i < length; ++i)
    {
        const u8 next = bytes[index + i];
        if (!IsContinuation(next))
        {
            ++index;
            return kReplacementCharacter;
        }
        codepoint = (codepoint << 6) | (next & 0x3Fu);
    }
    if (codepoint < minimum || codepoint > 0x10FFFFu || (codepoint >= 0xD800u && codepoint <= 0xDFFFu))
    {
        ++index;
        return kReplacementCharacter;
    }
    index += length;
    return codepoint;
}

usize EncodeUtf8(u32 codepoint, char (&out)[4]) noexcept
{
    if (codepoint > 0x10FFFFu || (codepoint >= 0xD800u && codepoint <= 0xDFFFu))
    {
        codepoint = kReplacementCharacter;
    }
    if (codepoint < 0x80u)
    {
        out[0] = static_cast<char>(codepoint);
        return 1;
    }
    if (codepoint < 0x800u)
    {
        out[0] = static_cast<char>(0xC0u | (codepoint >> 6));
        out[1] = static_cast<char>(0x80u | (codepoint & 0x3Fu));
        return 2;
    }
    if (codepoint < 0x10000u)
    {
        out[0] = static_cast<char>(0xE0u | (codepoint >> 12));
        out[1] = static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu));
        out[2] = static_cast<char>(0x80u | (codepoint & 0x3Fu));
        return 3;
    }
    out[0] = static_cast<char>(0xF0u | (codepoint >> 18));
    out[1] = static_cast<char>(0x80u | ((codepoint >> 12) & 0x3Fu));
    out[2] = static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu));
    out[3] = static_cast<char>(0x80u | (codepoint & 0x3Fu));
    return 4;
}

usize PreviousUtf8Index(const char* text, usize index) noexcept
{
    if (index == 0)
    {
        return 0;
    }
    const auto* bytes = reinterpret_cast<const u8*>(text);
    usize i = index - 1;
    usize steps = 0;
    while (i > 0 && IsContinuation(bytes[i]) && steps < 3)
    {
        --i;
        ++steps;
    }
    return i;
}

usize NextUtf8Index(const char* text, usize size, usize index) noexcept
{
    if (index >= size)
    {
        return size;
    }
    usize next = index;
    (void)DecodeUtf8(text, size, next);
    return next;
}

}  // namespace cyber::application
