#pragma once

#include <cyber/application/types.h>

namespace cyber::application
{

inline constexpr u32 kReplacementCharacter = 0xFFFD;

// Decodes the code point starting at text[index] and advances index past it.
// Malformed or truncated sequences yield U+FFFD and advance by one byte, so
// decoding always makes progress.
[[nodiscard]] u32 DecodeUtf8(const char* text, usize size, usize& index) noexcept;

// Encodes a code point. Returns the number of bytes written (1-4); invalid code
// points are encoded as U+FFFD.
usize EncodeUtf8(u32 codepoint, char (&out)[4]) noexcept;

// Byte index of the code point before `index` (0 at the start).
[[nodiscard]] usize PreviousUtf8Index(const char* text, usize index) noexcept;

// Byte index of the code point after `index` (size at the end).
[[nodiscard]] usize NextUtf8Index(const char* text, usize size, usize index) noexcept;

}  // namespace cyber::application
