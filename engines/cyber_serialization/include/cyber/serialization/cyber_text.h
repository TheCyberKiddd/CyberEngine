#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>

// Cyber Text: the text format of every .cyber file (ADR 0021).
//
//   #cyber 1 object            <- line 1: format version and kind
//   #id 8f3c2d1a5e7b4a90       <- header fields: '#', key, space, value
//
//   name = "Crate"             <- body: a strict subset of TOML
//   location = [2.5, -1, 0.5]
//   [material]
//   base_color = [0.8, 0.8, 0.8]
//   [[collection]]
//   name = "Arena"
//
// The header is made of comments, so a file whose body is Python (kind
// "flow") stays valid Python. Such files are read with ParseCyberHeader and
// their body handed to the Python tooling.
//
// Body grammar: `key = value` lines, `[name]` sections and `[[name]]` array
// sections; bare keys and names ([A-Za-z0-9_-]); values are basic strings
// with escapes, decimal integers, floats (including inf and nan), booleans,
// and arrays of those (no nested arrays). Comments run from '#' to the end
// of the line. Duplicate keys and sections are errors.

namespace cyber::serialization
{

using cyber::core::f32;
using cyber::core::f64;
using cyber::core::i64;
using cyber::core::u32;
using cyber::core::u8;
using cyber::core::usize;

// The format version this code reads and writes. A file with a higher
// version is refused rather than misread.
inline constexpr u32 kCyberTextVersion = 1;

// Largest source accepted, to bound memory on corrupt input.
inline constexpr usize kCyberTextMaxSource = 64u * 1024u * 1024u;

struct TextError
{
    // 1-based; 0 when the error is not tied to a position.
    u32 line = 0;
    u32 column = 0;
    char message[160]{};
};

// Line 1 and the header fields, without the body.
struct CyberHeader
{
    u32 version = 0;
    // Views into the parsed source.
    memory::StringView kind;
    // Byte offset of the first body line in the source.
    usize bodyOffset = 0;
    // 1-based line number of the first body line.
    u32 bodyLine = 1;
};

// Reads line 1 and checks it, without reading header fields or the body.
// Fails on a missing or malformed first line, an invalid kind, or a version
// newer than kCyberTextVersion.
[[nodiscard]] bool ParseCyberHeader(memory::StringView source, CyberHeader& out, TextError& error) noexcept;

enum class TextValueType : u8
{
    String = 0,
    Integer,
    Float,
    Boolean,
    Array,
};

// A parsed value. Strings and array elements live in the owning document;
// read them through TextDocument.
struct TextValue
{
    TextValueType type = TextValueType::Integer;
    bool boolean = false;
    i64 integer = 0;
    f64 number = 0.0;
    // String: byte range in the document's string pool.
    // Array: element range in the document's element list.
    // Float: the number's text in the pool (empty for inf and nan).
    u32 first = 0;
    u32 count = 0;
};

inline constexpr u32 kNoSection = 0xFFFFFFFFu;

// A parsed Cyber Text file. Section 0 is the root (the keys before any
// [section]); the others follow in file order. Each [[name]] occurrence is
// its own section, so array sections are read by walking sections with the
// same name.
class TextDocument
{
public:
    explicit TextDocument(memory::Allocator& allocator) noexcept;

    TextDocument(const TextDocument&) = delete;
    TextDocument& operator=(const TextDocument&) = delete;

    // Parses a whole file. On failure the document is empty and `error`
    // says where and why.
    [[nodiscard]] bool Parse(memory::StringView source, TextError& error) noexcept;

    [[nodiscard]] memory::StringView Kind() const noexcept;
    [[nodiscard]] u32 FormatVersion() const noexcept
    {
        return m_version;
    }

    // The value of header field `key` (text after "#key "), or an empty view
    // when the field is absent.
    [[nodiscard]] bool HeaderField(memory::StringView key, memory::StringView& out) const noexcept;
    [[nodiscard]] usize HeaderFieldCount() const noexcept
    {
        return m_headerFields.Size();
    }
    void HeaderFieldAt(usize index, memory::StringView& key, memory::StringView& value) const noexcept;

    // Sections, the root included.
    [[nodiscard]] usize SectionCount() const noexcept
    {
        return m_sections.Size();
    }
    [[nodiscard]] memory::StringView SectionName(u32 section) const noexcept;
    [[nodiscard]] bool IsArraySection(u32 section) const noexcept;
    // The first section named `name` at or after `from`, or kNoSection.
    [[nodiscard]] u32 FindSection(memory::StringView name, u32 from = 0) const noexcept;

    // Entries in file order, across all sections.
    [[nodiscard]] usize EntryCount() const noexcept
    {
        return m_entries.Size();
    }
    [[nodiscard]] u32 EntrySection(usize entry) const noexcept;
    [[nodiscard]] memory::StringView EntryKey(usize entry) const noexcept;
    [[nodiscard]] const TextValue& EntryValue(usize entry) const noexcept;
    // 1-based line of the entry's key, for messages.
    [[nodiscard]] u32 EntryLine(usize entry) const noexcept;

    [[nodiscard]] const TextValue* Find(u32 section, memory::StringView key) const noexcept;

    [[nodiscard]] memory::StringView StringOf(const TextValue& value) const noexcept;
    [[nodiscard]] const TextValue& Element(const TextValue& array, u32 index) const noexcept;

    // Typed reads. Each returns false, leaving `out` untouched, when the key
    // is missing or has another type. Floats accept integers.
    [[nodiscard]] bool GetString(u32 section, memory::StringView key, memory::StringView& out) const noexcept;
    [[nodiscard]] bool GetInteger(u32 section, memory::StringView key, i64& out) const noexcept;
    [[nodiscard]] bool GetFloat(u32 section, memory::StringView key, f32& out) const noexcept;
    [[nodiscard]] bool GetFloat(u32 section, memory::StringView key, f64& out) const noexcept;
    [[nodiscard]] bool GetBool(u32 section, memory::StringView key, bool& out) const noexcept;
    // Exactly `count` numbers; anything else returns false.
    [[nodiscard]] bool GetFloats(u32 section, memory::StringView key, f32* out, usize count) const noexcept;

    void Clear() noexcept;

private:
    struct Range
    {
        u32 first = 0;
        u32 count = 0;
    };
    struct HeaderEntry
    {
        Range key;
        Range value;
    };
    struct Section
    {
        Range name;
        bool isArray = false;
        u32 firstEntry = 0;
        u32 entryCount = 0;
    };
    struct Entry
    {
        u32 section = 0;
        u32 line = 0;
        Range key;
        TextValue value;
    };

    friend class TextParser;

    [[nodiscard]] memory::StringView View(Range range) const noexcept;
    [[nodiscard]] f32 ToF32(const TextValue& value) const noexcept;

    memory::String m_pool;
    Range m_kind;
    u32 m_version = 0;
    memory::DynamicArray<HeaderEntry> m_headerFields;
    memory::DynamicArray<Section> m_sections;
    memory::DynamicArray<Entry> m_entries;
    memory::DynamicArray<TextValue> m_elements;
};

// Writes Cyber Text with a stable layout: header, a blank line, root keys,
// then sections, each preceded by a blank line. Floats use the shortest text
// that reads back bit-exact. Invalid keys or a failed allocation make Ok()
// false; the output is then incomplete and must not be saved.
class TextWriter
{
public:
    explicit TextWriter(memory::String& out) noexcept;

    // Line 1. Must be called first, once.
    void Begin(memory::StringView kind, u32 version = kCyberTextVersion) noexcept;
    // A header field. Values are single-line; line breaks are rejected.
    void HeaderField(memory::StringView key, memory::StringView value) noexcept;
    // Starts a section; later keys belong to it.
    void Section(memory::StringView name) noexcept;
    void ArraySection(memory::StringView name) noexcept;
    // A full-line comment in the body.
    void Comment(memory::StringView text) noexcept;

    void String(memory::StringView key, memory::StringView value) noexcept;
    void Integer(memory::StringView key, i64 value) noexcept;
    void Float(memory::StringView key, f32 value) noexcept;
    void Float(memory::StringView key, f64 value) noexcept;
    void Bool(memory::StringView key, bool value) noexcept;
    void Floats(memory::StringView key, const f32* values, usize count) noexcept;
    void Strings(memory::StringView key, const memory::StringView* values, usize count) noexcept;

    [[nodiscard]] bool Ok() const noexcept
    {
        return m_ok;
    }

private:
    void EndHeader() noexcept;
    void Key(memory::StringView key) noexcept;
    void Append(memory::StringView text) noexcept;
    void AppendChar(char c) noexcept;
    void AppendQuoted(memory::StringView text) noexcept;
    void AppendFloat(f64 value, bool single) noexcept;

    memory::String* m_out;
    bool m_ok = true;
    bool m_begun = false;
    bool m_inHeader = false;
    bool m_bodyContent = false;
};

// True when `key` is a valid bare key or section name.
[[nodiscard]] bool IsBareKey(memory::StringView key) noexcept;

}  // namespace cyber::serialization
