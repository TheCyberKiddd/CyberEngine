#include <cyber/serialization/cyber_text.h>

#include <charconv>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <limits>

namespace cyber::serialization
{
namespace
{

using memory::StringView;

constexpr StringView kSignature = "#cyber ";

bool IsKeyChar(char c) noexcept
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

bool IsKindChar(char c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

void SetError(TextError& error, u32 line, u32 column, const char* format, ...) noexcept
{
    error.line = line;
    error.column = column;
    va_list args;
    va_start(args, format);
    std::vsnprintf(error.message, sizeof(error.message), format, args);
    va_end(args);
}

// Length of the line starting at `offset`, excluding "\n" or "\r\n".
usize LineLength(StringView source, usize offset) noexcept
{
    usize end = offset;
    while (end < source.Size() && source[end] != '\n')
    {
        ++end;
    }
    if (end > offset && source[end - 1] == '\r')
    {
        --end;
    }
    return end - offset;
}

// Offset of the next line after the one starting at `offset`.
usize NextLine(StringView source, usize offset) noexcept
{
    while (offset < source.Size() && source[offset] != '\n')
    {
        ++offset;
    }
    return offset < source.Size() ? offset + 1 : offset;
}

// Validates UTF-8 (no overlongs, surrogates or values above U+10FFFF).
// Returns the byte offset of the first bad sequence, or source size.
usize FindInvalidUtf8(StringView source) noexcept
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(source.Data());
    const usize size = source.Size();
    usize i = 0;
    while (i < size)
    {
        const unsigned char c = bytes[i];
        if (c < 0x80)
        {
            ++i;
            continue;
        }
        usize length = 0;
        u32 code = 0;
        u32 minimum = 0;
        if ((c & 0xE0) == 0xC0)
        {
            length = 2;
            code = c & 0x1Fu;
            minimum = 0x80;
        }
        else if ((c & 0xF0) == 0xE0)
        {
            length = 3;
            code = c & 0x0Fu;
            minimum = 0x800;
        }
        else if ((c & 0xF8) == 0xF0)
        {
            length = 4;
            code = c & 0x07u;
            minimum = 0x10000;
        }
        else
        {
            return i;
        }
        if (i + length > size)
        {
            return i;
        }
        for (usize k = 1; k < length; ++k)
        {
            if ((bytes[i + k] & 0xC0) != 0x80)
            {
                return i;
            }
            code = (code << 6) | (bytes[i + k] & 0x3Fu);
        }
        if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
        {
            return i;
        }
        i += length;
    }
    return size;
}

// 1-based line and column of a byte offset.
void Locate(StringView source, usize offset, u32& line, u32& column) noexcept
{
    line = 1;
    usize lineStart = 0;
    for (usize i = 0; i < offset && i < source.Size(); ++i)
    {
        if (source[i] == '\n')
        {
            ++line;
            lineStart = i + 1;
        }
    }
    column = static_cast<u32>(offset - lineStart + 1);
}

}  // namespace

bool IsBareKey(StringView key) noexcept
{
    if (key.Empty())
    {
        return false;
    }
    for (usize i = 0; i < key.Size(); ++i)
    {
        if (!IsKeyChar(key[i]))
        {
            return false;
        }
    }
    return true;
}

bool ParseCyberHeader(StringView source, CyberHeader& out, TextError& error) noexcept
{
    error = TextError{};
    usize start = 0;
    if (source.Size() >= 3 && static_cast<unsigned char>(source[0]) == 0xEF &&
        static_cast<unsigned char>(source[1]) == 0xBB && static_cast<unsigned char>(source[2]) == 0xBF)
    {
        start = 3;
    }
    const StringView line = source.Substr(start, LineLength(source, start));
    if (!line.StartsWith(kSignature))
    {
        SetError(error, 1, 1, "not a Cyber Engine file: line 1 must start with \"#cyber <version> <kind>\"");
        return false;
    }
    usize i = kSignature.Size();
    u32 version = 0;
    const usize versionStart = i;
    while (i < line.Size() && line[i] >= '0' && line[i] <= '9')
    {
        if (version > 100000)
        {
            SetError(error, 1, static_cast<u32>(i + 1), "format version is too large");
            return false;
        }
        version = version * 10 + static_cast<u32>(line[i] - '0');
        ++i;
    }
    if (i == versionStart || version == 0)
    {
        SetError(error, 1, static_cast<u32>(versionStart + 1), "expected a format version (1 or higher)");
        return false;
    }
    if (i >= line.Size() || line[i] != ' ')
    {
        SetError(error, 1, static_cast<u32>(i + 1), "expected a space and the file kind after the version");
        return false;
    }
    ++i;
    const usize kindStart = i;
    while (i < line.Size() && IsKindChar(line[i]))
    {
        ++i;
    }
    if (i == kindStart || !(line[kindStart] >= 'a' && line[kindStart] <= 'z'))
    {
        SetError(error, 1, static_cast<u32>(kindStart + 1),
                 "expected a file kind (lowercase letters, digits and '-', starting with a letter)");
        return false;
    }
    const usize kindEnd = i;
    while (i < line.Size() && (line[i] == ' ' || line[i] == '\t'))
    {
        ++i;
    }
    if (i != line.Size())
    {
        SetError(error, 1, static_cast<u32>(i + 1), "unexpected text after the file kind");
        return false;
    }
    if (version > kCyberTextVersion)
    {
        SetError(error, 1, static_cast<u32>(versionStart + 1),
                 "format version %u is newer than this engine reads (%u); update Cyber Engine", version,
                 kCyberTextVersion);
        return false;
    }
    out.version = version;
    out.kind = source.Substr(start + kindStart, kindEnd - kindStart);
    out.bodyOffset = NextLine(source, start);
    out.bodyLine = 2;
    return true;
}

// ---------------------------------------------------------------------------
// Parser

class TextParser
{
public:
    TextParser(TextDocument& document, StringView source, TextError& error) noexcept
        : m_doc(document), m_source(source), m_error(error)
    {
    }

    bool Run() noexcept
    {
        if (m_source.Size() > kCyberTextMaxSource)
        {
            SetError(m_error, 0, 0, "file is larger than %u MiB", static_cast<u32>(kCyberTextMaxSource >> 20));
            return false;
        }
        const usize bad = FindInvalidUtf8(m_source);
        if (bad != m_source.Size())
        {
            u32 line = 0;
            u32 column = 0;
            Locate(m_source, bad, line, column);
            SetError(m_error, line, column, "invalid UTF-8");
            return false;
        }
        CyberHeader header;
        if (!ParseCyberHeader(m_source, header, m_error))
        {
            return false;
        }
        m_doc.m_version = header.version;
        if (!Pool(header.kind, m_doc.m_kind))
        {
            return OutOfMemory();
        }
        m_pos = header.bodyOffset;
        m_line = header.bodyLine;
        m_lineStart = m_pos;
        if (!ParseHeaderFields())
        {
            return false;
        }
        TextDocument::Section root;
        root.firstEntry = 0;
        if (!m_doc.m_sections.TryPushBack(root))
        {
            return OutOfMemory();
        }
        return ParseBody();
    }

private:
    bool OutOfMemory() noexcept
    {
        SetError(m_error, m_line, Column(), "out of memory");
        return false;
    }

    [[nodiscard]] u32 Column() const noexcept
    {
        return static_cast<u32>(m_pos - m_lineStart + 1);
    }

    bool Fail(const char* message) noexcept
    {
        SetError(m_error, m_line, Column(), "%s", message);
        return false;
    }

    [[nodiscard]] bool AtEnd() const noexcept
    {
        return m_pos >= m_source.Size();
    }

    [[nodiscard]] char Peek(usize ahead = 0) const noexcept
    {
        return m_pos + ahead < m_source.Size() ? m_source[m_pos + ahead] : '\0';
    }

    [[nodiscard]] bool AtLineEnd() const noexcept
    {
        return AtEnd() || Peek() == '\n' || (Peek() == '\r' && Peek(1) == '\n');
    }

    void SkipSpaces() noexcept
    {
        while (!AtEnd() && (Peek() == ' ' || Peek() == '\t'))
        {
            ++m_pos;
        }
    }

    void SkipComment() noexcept
    {
        if (Peek() == '#')
        {
            while (!AtLineEnd())
            {
                ++m_pos;
            }
        }
    }

    // Consumes the line break at the current position.
    void EatLineBreak() noexcept
    {
        if (Peek() == '\r')
        {
            ++m_pos;
        }
        if (Peek() == '\n')
        {
            ++m_pos;
            ++m_line;
            m_lineStart = m_pos;
        }
    }

    // Spaces, an optional comment, then the end of the line.
    bool FinishLine() noexcept
    {
        SkipSpaces();
        SkipComment();
        if (!AtLineEnd())
        {
            if (Peek() == '\r')
            {
                return Fail("a carriage return must be followed by a line feed");
            }
            return Fail("expected the end of the line");
        }
        EatLineBreak();
        return true;
    }

    bool Pool(StringView text, TextDocument::Range& out) noexcept
    {
        if (m_doc.m_pool.Size() + text.Size() > 0xFFFFFFFFu)
        {
            return false;
        }
        out.first = static_cast<u32>(m_doc.m_pool.Size());
        out.count = static_cast<u32>(text.Size());
        return m_doc.m_pool.TryAppend(text);
    }

    bool ParseHeaderFields() noexcept
    {
        while (!AtEnd() && Peek() == '#' && IsKeyChar(Peek(1)))
        {
            ++m_pos;
            const usize keyStart = m_pos;
            while (!AtEnd() && IsKeyChar(Peek()))
            {
                ++m_pos;
            }
            const StringView key = m_source.Substr(keyStart, m_pos - keyStart);
            StringView value;
            if (Peek() == ' ')
            {
                ++m_pos;
                const usize valueStart = m_pos;
                while (!AtLineEnd())
                {
                    if (Peek() == '\r')
                    {
                        return Fail("a carriage return must be followed by a line feed");
                    }
                    ++m_pos;
                }
                usize end = m_pos;
                while (end > valueStart && (m_source[end - 1] == ' ' || m_source[end - 1] == '\t'))
                {
                    --end;
                }
                value = m_source.Substr(valueStart, end - valueStart);
            }
            else if (!AtLineEnd())
            {
                return Fail("expected a space between the header field's name and value");
            }
            StringView ignored;
            if (m_doc.HeaderField(key, ignored))
            {
                SetError(m_error, m_line, static_cast<u32>(keyStart - m_lineStart + 1),
                         "header field \"%.*s\" appears twice", static_cast<int>(key.Size()), key.Data());
                return false;
            }
            TextDocument::HeaderEntry entry;
            if (!Pool(key, entry.key) || !Pool(value, entry.value) || !m_doc.m_headerFields.TryPushBack(entry))
            {
                return OutOfMemory();
            }
            EatLineBreak();
        }
        return true;
    }

    bool ParseBareName(StringView& out, const char* what) noexcept
    {
        const usize start = m_pos;
        while (!AtEnd() && IsKeyChar(Peek()))
        {
            ++m_pos;
        }
        if (m_pos == start)
        {
            char message[96];
            std::snprintf(message, sizeof(message), "expected %s (letters, digits, '_' or '-')", what);
            return Fail(message);
        }
        out = m_source.Substr(start, m_pos - start);
        return true;
    }

    bool ParseBody() noexcept
    {
        while (!AtEnd())
        {
            SkipSpaces();
            if (AtLineEnd())
            {
                if (AtEnd())
                {
                    break;
                }
                EatLineBreak();
                continue;
            }
            if (Peek() == '#')
            {
                SkipComment();
                EatLineBreak();
                continue;
            }
            if (Peek() == '[')
            {
                if (!ParseSectionHeader())
                {
                    return false;
                }
                continue;
            }
            if (!ParseKeyValue())
            {
                return false;
            }
        }
        return true;
    }

    bool ParseSectionHeader() noexcept
    {
        ++m_pos;
        const bool isArray = Peek() == '[';
        if (isArray)
        {
            ++m_pos;
        }
        SkipSpaces();
        const usize nameColumn = Column();
        StringView name;
        if (!ParseBareName(name, "a section name"))
        {
            return false;
        }
        SkipSpaces();
        if (Peek() != ']' || (isArray && Peek(1) != ']'))
        {
            return Fail(isArray ? "expected \"]]\" after the section name" : "expected \"]\" after the section name");
        }
        m_pos += isArray ? 2 : 1;
        // A plain section may appear once; an array section only ever as an
        // array section.
        for (usize s = 1; s < m_doc.m_sections.Size(); ++s)
        {
            const TextDocument::Section& existing = m_doc.m_sections[s];
            if (!m_doc.View(existing.name).Equals(name))
            {
                continue;
            }
            if (!isArray || !existing.isArray)
            {
                SetError(m_error, m_line, static_cast<u32>(nameColumn),
                         existing.isArray == isArray ? "section [%.*s] appears twice"
                                                     : "\"%.*s\" is used both as [section] and [[array section]]",
                         static_cast<int>(name.Size()), name.Data());
                return false;
            }
            break;
        }
        TextDocument::Section section;
        section.isArray = isArray;
        section.firstEntry = static_cast<u32>(m_doc.m_entries.Size());
        if (!Pool(name, section.name) || !m_doc.m_sections.TryPushBack(section))
        {
            return OutOfMemory();
        }
        return FinishLine();
    }

    bool ParseKeyValue() noexcept
    {
        const u32 keyLine = m_line;
        const usize keyColumn = Column();
        StringView key;
        if (!ParseBareName(key, "a key"))
        {
            return false;
        }
        SkipSpaces();
        if (Peek() != '=')
        {
            return Fail("expected \"=\" after the key");
        }
        ++m_pos;
        SkipSpaces();
        const u32 section = static_cast<u32>(m_doc.m_sections.Size() - 1);
        if (m_doc.Find(section, key) != nullptr)
        {
            SetError(m_error, keyLine, static_cast<u32>(keyColumn), "key \"%.*s\" appears twice in this section",
                     static_cast<int>(key.Size()), key.Data());
            return false;
        }
        TextDocument::Entry entry;
        entry.section = section;
        entry.line = keyLine;
        if (!Pool(key, entry.key))
        {
            return OutOfMemory();
        }
        if (!ParseValue(entry.value, true))
        {
            return false;
        }
        if (!m_doc.m_entries.TryPushBack(entry))
        {
            return OutOfMemory();
        }
        ++m_doc.m_sections[section].entryCount;
        return FinishLine();
    }

    // Skips spaces, line breaks and comments inside an array.
    bool SkipArrayFiller() noexcept
    {
        for (;;)
        {
            SkipSpaces();
            if (Peek() == '#')
            {
                SkipComment();
            }
            if (AtEnd())
            {
                return Fail("unterminated array: expected \"]\"");
            }
            if (Peek() == '\n' || (Peek() == '\r' && Peek(1) == '\n'))
            {
                EatLineBreak();
                continue;
            }
            return true;
        }
    }

    bool ParseValue(TextValue& out, bool allowArray) noexcept
    {
        const char c = Peek();
        if (c == '"')
        {
            return ParseString(out);
        }
        if (c == '[')
        {
            if (!allowArray)
            {
                return Fail("arrays inside arrays are not supported");
            }
            return ParseArray(out);
        }
        if (c == '\'')
        {
            return Fail("literal strings ('...') are not supported; use \"...\"");
        }
        if (AtLineEnd() || c == '#')
        {
            return Fail("expected a value");
        }
        return ParseScalarToken(out);
    }

    bool ParseArray(TextValue& out) noexcept
    {
        ++m_pos;
        // Arrays never nest, so nothing else is appended to m_elements while
        // this array is read and its elements stay contiguous.
        out.type = TextValueType::Array;
        out.first = static_cast<u32>(m_doc.m_elements.Size());
        out.count = 0;
        for (;;)
        {
            if (!SkipArrayFiller())
            {
                return false;
            }
            if (Peek() == ']')
            {
                ++m_pos;
                return true;
            }
            TextValue element;
            if (!ParseValue(element, false))
            {
                return false;
            }
            if (!m_doc.m_elements.TryPushBack(element))
            {
                return OutOfMemory();
            }
            ++out.count;
            if (!SkipArrayFiller())
            {
                return false;
            }
            if (Peek() == ',')
            {
                ++m_pos;
                continue;
            }
            if (Peek() == ']')
            {
                ++m_pos;
                return true;
            }
            return Fail("expected \",\" or \"]\" in the array");
        }
    }

    static bool AppendUtf8(memory::String& out, u32 code) noexcept
    {
        char bytes[4];
        usize length = 0;
        if (code < 0x80)
        {
            bytes[length++] = static_cast<char>(code);
        }
        else if (code < 0x800)
        {
            bytes[length++] = static_cast<char>(0xC0 | (code >> 6));
            bytes[length++] = static_cast<char>(0x80 | (code & 0x3F));
        }
        else if (code < 0x10000)
        {
            bytes[length++] = static_cast<char>(0xE0 | (code >> 12));
            bytes[length++] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            bytes[length++] = static_cast<char>(0x80 | (code & 0x3F));
        }
        else
        {
            bytes[length++] = static_cast<char>(0xF0 | (code >> 18));
            bytes[length++] = static_cast<char>(0x80 | ((code >> 12) & 0x3F));
            bytes[length++] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            bytes[length++] = static_cast<char>(0x80 | (code & 0x3F));
        }
        return out.TryAppend(StringView(bytes, length));
    }

    bool ParseString(TextValue& out) noexcept
    {
        if (Peek(1) == '"' && Peek(2) == '"')
        {
            return Fail("multi-line strings (\"\"\") are not supported");
        }
        ++m_pos;
        memory::String& pool = m_doc.m_pool;
        out.type = TextValueType::String;
        out.first = static_cast<u32>(pool.Size());
        for (;;)
        {
            if (AtLineEnd())
            {
                return Fail("unterminated string: expected a closing \"");
            }
            const char c = Peek();
            if (c == '"')
            {
                ++m_pos;
                break;
            }
            const auto byte = static_cast<unsigned char>(c);
            if ((byte < 0x20 && c != '\t') || byte == 0x7F)
            {
                return Fail("control characters must be escaped in strings");
            }
            if (c != '\\')
            {
                if (!pool.TryAppend(c))
                {
                    return OutOfMemory();
                }
                ++m_pos;
                continue;
            }
            ++m_pos;
            const char e = Peek();
            char simple = '\0';
            switch (e)
            {
            case 'b':
                simple = '\b';
                break;
            case 't':
                simple = '\t';
                break;
            case 'n':
                simple = '\n';
                break;
            case 'f':
                simple = '\f';
                break;
            case 'r':
                simple = '\r';
                break;
            case '"':
                simple = '"';
                break;
            case '\\':
                simple = '\\';
                break;
            case 'u':
            case 'U':
            {
                const usize digits = e == 'u' ? 4 : 8;
                u32 code = 0;
                for (usize k = 0; k < digits; ++k)
                {
                    const char h = Peek(1 + k);
                    u32 v = 0;
                    if (h >= '0' && h <= '9')
                    {
                        v = static_cast<u32>(h - '0');
                    }
                    else if (h >= 'a' && h <= 'f')
                    {
                        v = static_cast<u32>(h - 'a' + 10);
                    }
                    else if (h >= 'A' && h <= 'F')
                    {
                        v = static_cast<u32>(h - 'A' + 10);
                    }
                    else
                    {
                        return Fail(e == 'u' ? "\\u needs 4 hex digits" : "\\U needs 8 hex digits");
                    }
                    code = (code << 4) | v;
                }
                if (code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
                {
                    return Fail("escape is not a Unicode scalar value");
                }
                if (!AppendUtf8(pool, code))
                {
                    return OutOfMemory();
                }
                m_pos += 1 + digits;
                continue;
            }
            default:
                return Fail("unknown escape in string");
            }
            if (!pool.TryAppend(simple))
            {
                return OutOfMemory();
            }
            ++m_pos;
        }
        const usize length = pool.Size() - out.first;
        if (length > 0xFFFFFFFFu)
        {
            return OutOfMemory();
        }
        out.count = static_cast<u32>(length);
        return true;
    }

    bool ParseScalarToken(TextValue& out) noexcept
    {
        const usize start = m_pos;
        while (!AtEnd())
        {
            const char c = Peek();
            if (IsKeyChar(c) || c == '.' || c == '+')
            {
                ++m_pos;
                continue;
            }
            break;
        }
        const StringView token = m_source.Substr(start, m_pos - start);
        const usize column = start - m_lineStart + 1;
        auto fail = [&](const char* message) {
            SetError(m_error, m_line, static_cast<u32>(column), "%s: \"%.*s\"", message,
                     static_cast<int>(token.Size()), token.Data());
            return false;
        };
        if (token.Empty())
        {
            return Fail("expected a value");
        }
        if (token.Equals("true") || token.Equals("false"))
        {
            out.type = TextValueType::Boolean;
            out.boolean = token.Equals("true");
            return true;
        }
        StringView body = token;
        bool negative = false;
        if (body[0] == '+' || body[0] == '-')
        {
            negative = body[0] == '-';
            body = body.Substr(1, body.Size() - 1);
        }
        if (body.Equals("inf") || body.Equals("nan"))
        {
            out.type = TextValueType::Float;
            if (body.Equals("inf"))
            {
                out.number = negative ? -std::numeric_limits<f64>::infinity() : std::numeric_limits<f64>::infinity();
            }
            else
            {
                out.number = std::numeric_limits<f64>::quiet_NaN();
            }
            return true;
        }
        if (body.Empty() || !(body[0] >= '0' && body[0] <= '9'))
        {
            return fail("expected a value (string, number, true, false or array)");
        }
        bool isFloat = false;
        for (usize i = 0; i < body.Size(); ++i)
        {
            const char c = body[i];
            if (c == '.' || c == 'e' || c == 'E')
            {
                isFloat = true;
            }
            else if (!((c >= '0' && c <= '9') || c == '+' || c == '-'))
            {
                return fail("invalid number");
            }
        }
        // TOML: no leading zeros on the integer part.
        if (body.Size() > 1 && body[0] == '0' && body[1] >= '0' && body[1] <= '9')
        {
            return fail("numbers may not have leading zeros");
        }
        const char* first = token.Data();
        const char* last = token.Data() + token.Size();
        if (token[0] == '+')
        {
            ++first;
        }
        if (isFloat)
        {
            // Digits on both sides of the point, as TOML requires.
            for (usize i = 0; i < body.Size(); ++i)
            {
                if (body[i] == '.' &&
                    (i == 0 || i + 1 >= body.Size() || !(body[i + 1] >= '0' && body[i + 1] <= '9')))
                {
                    return fail("a decimal point needs digits on both sides");
                }
            }
            f64 value = 0.0;
            const auto result = std::from_chars(first, last, value, std::chars_format::general);
            if (result.ec != std::errc{} || result.ptr != last)
            {
                return fail(result.ec == std::errc::result_out_of_range ? "number is out of range" : "invalid number");
            }
            // Keep the text, so 32-bit reads parse it directly and stay
            // bit-exact (no double rounding through f64).
            TextDocument::Range text;
            if (!Pool(StringView(first, static_cast<usize>(last - first)), text))
            {
                return OutOfMemory();
            }
            out.type = TextValueType::Float;
            out.number = value;
            out.first = text.first;
            out.count = text.count;
            return true;
        }
        i64 value = 0;
        const auto result = std::from_chars(first, last, value, 10);
        if (result.ec != std::errc{} || result.ptr != last)
        {
            return fail(result.ec == std::errc::result_out_of_range ? "integer is out of range" : "invalid number");
        }
        out.type = TextValueType::Integer;
        out.integer = value;
        out.number = static_cast<f64>(value);
        return true;
    }

    TextDocument& m_doc;
    StringView m_source;
    TextError& m_error;
    usize m_pos = 0;
    usize m_lineStart = 0;
    u32 m_line = 1;
};

// ---------------------------------------------------------------------------
// TextDocument

TextDocument::TextDocument(memory::Allocator& allocator) noexcept
    : m_pool(allocator), m_headerFields(allocator), m_sections(allocator), m_entries(allocator),
      m_elements(allocator)
{
}

void TextDocument::Clear() noexcept
{
    m_pool.Clear();
    m_kind = Range{};
    m_version = 0;
    m_headerFields.Clear();
    m_sections.Clear();
    m_entries.Clear();
    m_elements.Clear();
}

bool TextDocument::Parse(StringView source, TextError& error) noexcept
{
    Clear();
    error = TextError{};
    TextParser parser(*this, source, error);
    if (!parser.Run())
    {
        Clear();
        return false;
    }
    return true;
}

StringView TextDocument::View(Range range) const noexcept
{
    return StringView(m_pool.Data() + range.first, range.count);
}

f32 TextDocument::ToF32(const TextValue& value) const noexcept
{
    if (value.type == TextValueType::Float && value.count != 0)
    {
        const StringView text = View(Range{value.first, value.count});
        f32 result = 0.0f;
        const auto parsed =
            std::from_chars(text.Data(), text.Data() + text.Size(), result, std::chars_format::general);
        if (parsed.ec == std::errc{} && parsed.ptr == text.Data() + text.Size())
        {
            return result;
        }
    }
    return static_cast<f32>(value.number);
}

StringView TextDocument::Kind() const noexcept
{
    return View(m_kind);
}

bool TextDocument::HeaderField(StringView key, StringView& out) const noexcept
{
    for (usize i = 0; i < m_headerFields.Size(); ++i)
    {
        if (View(m_headerFields[i].key).Equals(key))
        {
            out = View(m_headerFields[i].value);
            return true;
        }
    }
    return false;
}

void TextDocument::HeaderFieldAt(usize index, StringView& key, StringView& value) const noexcept
{
    key = View(m_headerFields[index].key);
    value = View(m_headerFields[index].value);
}

StringView TextDocument::SectionName(u32 section) const noexcept
{
    return section < m_sections.Size() ? View(m_sections[section].name) : StringView();
}

bool TextDocument::IsArraySection(u32 section) const noexcept
{
    return section < m_sections.Size() && m_sections[section].isArray;
}

u32 TextDocument::FindSection(StringView name, u32 from) const noexcept
{
    for (usize s = from; s < m_sections.Size(); ++s)
    {
        if (s != 0 && View(m_sections[s].name).Equals(name))
        {
            return static_cast<u32>(s);
        }
    }
    return kNoSection;
}

u32 TextDocument::EntrySection(usize entry) const noexcept
{
    return m_entries[entry].section;
}

StringView TextDocument::EntryKey(usize entry) const noexcept
{
    return View(m_entries[entry].key);
}

const TextValue& TextDocument::EntryValue(usize entry) const noexcept
{
    return m_entries[entry].value;
}

u32 TextDocument::EntryLine(usize entry) const noexcept
{
    return m_entries[entry].line;
}

const TextValue* TextDocument::Find(u32 section, StringView key) const noexcept
{
    if (section >= m_sections.Size())
    {
        return nullptr;
    }
    const Section& s = m_sections[section];
    for (u32 i = 0; i < s.entryCount; ++i)
    {
        const Entry& entry = m_entries[s.firstEntry + i];
        if (View(entry.key).Equals(key))
        {
            return &entry.value;
        }
    }
    return nullptr;
}

StringView TextDocument::StringOf(const TextValue& value) const noexcept
{
    if (value.type != TextValueType::String)
    {
        return StringView();
    }
    return StringView(m_pool.Data() + value.first, value.count);
}

const TextValue& TextDocument::Element(const TextValue& array, u32 index) const noexcept
{
    return m_elements[array.first + index];
}

bool TextDocument::GetString(u32 section, StringView key, StringView& out) const noexcept
{
    const TextValue* value = Find(section, key);
    if (value == nullptr || value->type != TextValueType::String)
    {
        return false;
    }
    out = StringOf(*value);
    return true;
}

bool TextDocument::GetInteger(u32 section, StringView key, i64& out) const noexcept
{
    const TextValue* value = Find(section, key);
    if (value == nullptr || value->type != TextValueType::Integer)
    {
        return false;
    }
    out = value->integer;
    return true;
}

bool TextDocument::GetFloat(u32 section, StringView key, f64& out) const noexcept
{
    const TextValue* value = Find(section, key);
    if (value == nullptr || (value->type != TextValueType::Float && value->type != TextValueType::Integer))
    {
        return false;
    }
    out = value->number;
    return true;
}

bool TextDocument::GetFloat(u32 section, StringView key, f32& out) const noexcept
{
    f64 wide = 0.0;
    if (!GetFloat(section, key, wide))
    {
        return false;
    }
    out = ToF32(*Find(section, key));
    return true;
}

bool TextDocument::GetBool(u32 section, StringView key, bool& out) const noexcept
{
    const TextValue* value = Find(section, key);
    if (value == nullptr || value->type != TextValueType::Boolean)
    {
        return false;
    }
    out = value->boolean;
    return true;
}

bool TextDocument::GetFloats(u32 section, StringView key, f32* out, usize count) const noexcept
{
    const TextValue* value = Find(section, key);
    if (value == nullptr || value->type != TextValueType::Array || value->count != count)
    {
        return false;
    }
    for (u32 i = 0; i < value->count; ++i)
    {
        const TextValue& element = Element(*value, i);
        if (element.type != TextValueType::Float && element.type != TextValueType::Integer)
        {
            return false;
        }
    }
    for (u32 i = 0; i < value->count; ++i)
    {
        out[i] = ToF32(Element(*value, i));
    }
    return true;
}

// ---------------------------------------------------------------------------
// TextWriter

TextWriter::TextWriter(memory::String& out) noexcept : m_out(&out) {}

void TextWriter::Append(StringView text) noexcept
{
    if (m_ok && !m_out->TryAppend(text))
    {
        m_ok = false;
    }
}

void TextWriter::AppendChar(char c) noexcept
{
    if (m_ok && !m_out->TryAppend(c))
    {
        m_ok = false;
    }
}

void TextWriter::Begin(StringView kind, u32 version) noexcept
{
    bool validKind = !kind.Empty() && kind[0] >= 'a' && kind[0] <= 'z';
    for (usize i = 0; i < kind.Size() && validKind; ++i)
    {
        validKind = IsKindChar(kind[i]);
    }
    if (m_begun || !validKind || version == 0)
    {
        m_ok = false;
        return;
    }
    m_begun = true;
    m_inHeader = true;
    char line[32];
    std::snprintf(line, sizeof(line), "#cyber %u ", version);
    Append(line);
    Append(kind);
    AppendChar('\n');
}

void TextWriter::HeaderField(StringView key, StringView value) noexcept
{
    if (!m_inHeader || !IsBareKey(key) || value.Contains('\n') || value.Contains('\r'))
    {
        m_ok = false;
        return;
    }
    AppendChar('#');
    Append(key);
    if (!value.Empty())
    {
        AppendChar(' ');
        Append(value);
    }
    AppendChar('\n');
}

void TextWriter::EndHeader() noexcept
{
    if (!m_begun)
    {
        m_ok = false;
        return;
    }
    if (m_inHeader)
    {
        m_inHeader = false;
        AppendChar('\n');
    }
}

void TextWriter::Section(StringView name) noexcept
{
    EndHeader();
    if (!IsBareKey(name))
    {
        m_ok = false;
        return;
    }
    if (m_bodyContent)
    {
        AppendChar('\n');
    }
    AppendChar('[');
    Append(name);
    Append("]\n");
    m_bodyContent = true;
}

void TextWriter::ArraySection(StringView name) noexcept
{
    EndHeader();
    if (!IsBareKey(name))
    {
        m_ok = false;
        return;
    }
    if (m_bodyContent)
    {
        AppendChar('\n');
    }
    Append("[[");
    Append(name);
    Append("]]\n");
    m_bodyContent = true;
}

void TextWriter::Comment(StringView text) noexcept
{
    EndHeader();
    if (text.Contains('\n') || text.Contains('\r'))
    {
        m_ok = false;
        return;
    }
    Append("# ");
    Append(text);
    AppendChar('\n');
    m_bodyContent = true;
}

void TextWriter::Key(StringView key) noexcept
{
    EndHeader();
    if (!IsBareKey(key))
    {
        m_ok = false;
        return;
    }
    Append(key);
    Append(" = ");
    m_bodyContent = true;
}

void TextWriter::AppendQuoted(StringView text) noexcept
{
    AppendChar('"');
    for (usize i = 0; i < text.Size(); ++i)
    {
        const char c = text[i];
        switch (c)
        {
        case '"':
            Append("\\\"");
            break;
        case '\\':
            Append("\\\\");
            break;
        case '\n':
            Append("\\n");
            break;
        case '\r':
            Append("\\r");
            break;
        case '\t':
            Append("\\t");
            break;
        case '\b':
            Append("\\b");
            break;
        case '\f':
            Append("\\f");
            break;
        default:
            if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F)
            {
                char escape[8];
                std::snprintf(escape, sizeof(escape), "\\u%04X", static_cast<unsigned>(static_cast<unsigned char>(c)));
                Append(escape);
            }
            else
            {
                AppendChar(c);
            }
            break;
        }
    }
    AppendChar('"');
}

void TextWriter::AppendFloat(f64 value, bool single) noexcept
{
    if (std::isnan(value))
    {
        Append("nan");
        return;
    }
    if (std::isinf(value))
    {
        Append(value < 0.0 ? "-inf" : "inf");
        return;
    }
    char buffer[64];
    std::to_chars_result result{};
    if (single)
    {
        result = std::to_chars(buffer, buffer + sizeof(buffer), static_cast<f32>(value));
    }
    else
    {
        result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    }
    if (result.ec != std::errc{})
    {
        m_ok = false;
        return;
    }
    const usize length = static_cast<usize>(result.ptr - buffer);
    Append(StringView(buffer, length));
    // A float always reads back as a float: "1" becomes "1.0". Exponent
    // forms like "1e+20" are floats already.
    bool hasMark = false;
    for (usize i = 0; i < length; ++i)
    {
        if (buffer[i] == '.' || buffer[i] == 'e' || buffer[i] == 'E')
        {
            hasMark = true;
        }
    }
    if (!hasMark)
    {
        Append(".0");
    }
}

void TextWriter::String(StringView key, StringView value) noexcept
{
    Key(key);
    AppendQuoted(value);
    AppendChar('\n');
}

void TextWriter::Integer(StringView key, i64 value) noexcept
{
    Key(key);
    char buffer[32];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    Append(StringView(buffer, static_cast<usize>(result.ptr - buffer)));
    AppendChar('\n');
}

void TextWriter::Float(StringView key, f32 value) noexcept
{
    Key(key);
    AppendFloat(value, true);
    AppendChar('\n');
}

void TextWriter::Float(StringView key, f64 value) noexcept
{
    Key(key);
    AppendFloat(value, false);
    AppendChar('\n');
}

void TextWriter::Bool(StringView key, bool value) noexcept
{
    Key(key);
    Append(value ? "true" : "false");
    AppendChar('\n');
}

void TextWriter::Floats(StringView key, const f32* values, usize count) noexcept
{
    Key(key);
    AppendChar('[');
    for (usize i = 0; i < count; ++i)
    {
        if (i != 0)
        {
            Append(", ");
        }
        AppendFloat(values[i], true);
    }
    Append("]\n");
}

void TextWriter::Strings(StringView key, const StringView* values, usize count) noexcept
{
    Key(key);
    AppendChar('[');
    for (usize i = 0; i < count; ++i)
    {
        if (i != 0)
        {
            Append(", ");
        }
        AppendQuoted(values[i]);
    }
    Append("]\n");
}

}  // namespace cyber::serialization
