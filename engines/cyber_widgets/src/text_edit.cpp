#include <cyber/application/utf8.h>
#include <cyber/widgets/context.h>
#include <cyber/widgets/text_edit.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace cyber::widgets
{
namespace
{

[[nodiscard]] bool IsWordCharacter(char c) noexcept
{
    const auto byte = static_cast<unsigned char>(c);
    return byte >= 0x80u || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

}  // namespace

TextEditor::TextEditor(memory::Allocator& allocator) noexcept : m_allocator(&allocator), m_text(allocator) {}

void TextEditor::Begin(memory::StringView text, bool selectAll) noexcept
{
    (void)m_text.TryAssign(text);
    m_scroll = 0.0f;
    m_caret = m_text.Size();
    m_anchor = selectAll ? 0 : m_caret;
}

void TextEditor::SelectAll() noexcept
{
    m_anchor = 0;
    m_caret = m_text.Size();
}

void TextEditor::SetCaret(usize index, bool extendSelection) noexcept
{
    m_caret = std::min(index, m_text.Size());
    if (!extendSelection)
    {
        m_anchor = m_caret;
    }
}

void TextEditor::DeleteRange(usize from, usize to) noexcept
{
    memory::String next(*m_allocator);
    const memory::StringView view = m_text.View();
    if (!next.TryReserve(view.Size()) || !next.TryAppend(view.Substr(0, from)) ||
        !next.TryAppend(view.Substr(to, view.Size() - to)))
    {
        return;
    }
    m_text = static_cast<memory::String&&>(next);
    m_caret = from;
    m_anchor = from;
}

void TextEditor::ReplaceSelection(memory::StringView insert) noexcept
{
    const usize from = std::min(m_caret, m_anchor);
    const usize to = std::max(m_caret, m_anchor);
    memory::String next(*m_allocator);
    const memory::StringView view = m_text.View();
    if (!next.TryReserve(view.Size() + insert.Size()) || !next.TryAppend(view.Substr(0, from)) ||
        !next.TryAppend(insert) || !next.TryAppend(view.Substr(to, view.Size() - to)))
    {
        return;
    }
    m_text = static_cast<memory::String&&>(next);
    m_caret = from + insert.Size();
    m_anchor = m_caret;
}

usize TextEditor::WordLeft(usize index) const noexcept
{
    const char* data = m_text.Data();
    while (index > 0 && !IsWordCharacter(data[index - 1]))
    {
        --index;
    }
    while (index > 0 && IsWordCharacter(data[index - 1]))
    {
        --index;
    }
    return index;
}

usize TextEditor::WordRight(usize index) const noexcept
{
    const char* data = m_text.Data();
    const usize size = m_text.Size();
    while (index < size && !IsWordCharacter(data[index]))
    {
        ++index;
    }
    while (index < size && IsWordCharacter(data[index]))
    {
        ++index;
    }
    return index;
}

EditResult TextEditor::InsertCodepoint(u32 codepoint) noexcept
{
    char encoded[4];
    const usize length = application::EncodeUtf8(codepoint, encoded);
    ReplaceSelection(memory::StringView(encoded, length));
    return EditResult::Changed;
}

EditResult TextEditor::InsertText(memory::StringView text) noexcept
{
    // Single-line: newlines and tabs become spaces.
    memory::String clean(*m_allocator);
    for (usize i = 0; i < text.Size(); ++i)
    {
        const char c = text[i];
        if (!clean.TryAppend((c == '\n' || c == '\r' || c == '\t') ? ' ' : c))
        {
            return EditResult::Ignored;
        }
    }
    ReplaceSelection(clean.View());
    return EditResult::Changed;
}

EditResult TextEditor::HandleKey(const Event& event, Context& context) noexcept
{
    const bool shift = event.Shift();
    const bool control = event.Control();
    const usize size = m_text.Size();
    const char* data = m_text.Data();

    switch (event.key)
    {
    case Key::Enter:
    case Key::NumpadEnter:
    case Key::Tab:
        return EditResult::Commit;
    case Key::Escape:
        return EditResult::Cancel;
    case Key::Left:
        if (!shift && HasSelection())
        {
            SetCaret(std::min(m_caret, m_anchor), false);
        }
        else
        {
            SetCaret(control ? WordLeft(m_caret) : application::PreviousUtf8Index(data, m_caret), shift);
        }
        return EditResult::Handled;
    case Key::Right:
        if (!shift && HasSelection())
        {
            SetCaret(std::max(m_caret, m_anchor), false);
        }
        else
        {
            SetCaret(control ? WordRight(m_caret) : application::NextUtf8Index(data, size, m_caret), shift);
        }
        return EditResult::Handled;
    case Key::Home:
        SetCaret(0, shift);
        return EditResult::Handled;
    case Key::End:
        SetCaret(size, shift);
        return EditResult::Handled;
    case Key::Backspace:
        if (HasSelection())
        {
            ReplaceSelection({});
        }
        else if (m_caret > 0)
        {
            const usize from = control ? WordLeft(m_caret) : application::PreviousUtf8Index(data, m_caret);
            DeleteRange(from, m_caret);
        }
        return EditResult::Changed;
    case Key::Delete:
        if (HasSelection())
        {
            ReplaceSelection({});
        }
        else if (m_caret < size)
        {
            const usize to = control ? WordRight(m_caret) : application::NextUtf8Index(data, size, m_caret);
            DeleteRange(m_caret, to);
        }
        return EditResult::Changed;
    case Key::A:
        if (control)
        {
            SelectAll();
            return EditResult::Handled;
        }
        return EditResult::Ignored;
    case Key::C:
    case Key::X:
        if (control && HasSelection())
        {
            const usize from = std::min(m_caret, m_anchor);
            const usize to = std::max(m_caret, m_anchor);
            (void)context.SetClipboardText(m_text.View().Substr(from, to - from));
            if (event.key == Key::X)
            {
                ReplaceSelection({});
                return EditResult::Changed;
            }
            return EditResult::Handled;
        }
        return control ? EditResult::Handled : EditResult::Ignored;
    case Key::V:
        if (control)
        {
            memory::String clipboard(*m_allocator);
            if (context.GetClipboardText(clipboard))
            {
                return InsertText(clipboard.View());
            }
            return EditResult::Handled;
        }
        return EditResult::Ignored;
    default:
        return EditResult::Ignored;
    }
}

void TextEditor::ClickAt(Font& font, f32 x, bool extendSelection) noexcept
{
    SetCaret(font.CaretIndexAt(m_text.View(), x - m_textX), extendSelection);
}

void TextEditor::SelectWordAt(Font& font, f32 x) noexcept
{
    const usize index = font.CaretIndexAt(m_text.View(), x - m_textX);
    m_anchor = WordLeft(std::min(index + 1, m_text.Size()));
    m_caret = WordRight(m_anchor);
}

void TextEditor::Paint(DrawList& list, Font& font, const Rect& textRect, Color text, Color selection, Color caret,
                       bool caretVisible) noexcept
{
    const memory::StringView view = m_text.View();
    const f32 caretOffset = font.CaretOffset(view, m_caret);
    const f32 textWidth = font.MeasureText(view);

    // Scroll so the caret stays inside the rect with a small margin.
    const f32 margin = 2.0f;
    if (caretOffset - m_scroll > textRect.w - margin)
    {
        m_scroll = caretOffset - textRect.w + margin;
    }
    if (caretOffset - m_scroll < 0.0f)
    {
        m_scroll = caretOffset;
    }
    m_scroll = std::clamp(m_scroll, 0.0f, std::max(0.0f, textWidth - textRect.w + margin));
    m_textX = std::round(textRect.x - m_scroll);

    list.PushClip(textRect.Inset(-1.0f, 0.0f, -1.0f, 0.0f));
    // Selection and caret span the letters, centred like the text itself.
    const f32 lineHeight = std::min(textRect.h, std::round(font.CapHeight() * 2.0f));
    const f32 lineTop = std::round(font.CenteredBaseline(textRect) - font.CapHeight() * 0.5f - lineHeight * 0.5f);
    if (HasSelection())
    {
        const f32 a = font.CaretOffset(view, std::min(m_caret, m_anchor));
        const f32 b = font.CaretOffset(view, std::max(m_caret, m_anchor));
        list.FillRect(Rect{m_textX + a, lineTop, b - a, lineHeight}, selection);
    }
    font.DrawText(list, m_textX, font.CenteredBaseline(textRect), view, text);
    if (caretVisible)
    {
        list.FillRect(Rect{std::round(m_textX + caretOffset), lineTop, std::max(1.0f, std::round(font.PixelHeight() / 12.0f)),
                           lineHeight},
                      caret);
    }
    list.PopClip();
}

// ---------------------------------------------------------------------------
// Expression evaluation
// ---------------------------------------------------------------------------

namespace
{

class ExpressionParser
{
public:
    explicit ExpressionParser(memory::StringView text) noexcept : m_text(text) {}

    bool Parse(f64& result) noexcept
    {
        result = ParseSum();
        SkipSpaces();
        return m_ok && m_position == m_text.Size() && std::isfinite(result);
    }

private:
    void SkipSpaces() noexcept
    {
        while (m_position < m_text.Size() && (m_text[m_position] == ' ' || m_text[m_position] == '\t'))
        {
            ++m_position;
        }
    }

    [[nodiscard]] char Peek() noexcept
    {
        SkipSpaces();
        return m_position < m_text.Size() ? m_text[m_position] : '\0';
    }

    f64 ParseSum() noexcept
    {
        f64 value = ParseProduct();
        for (;;)
        {
            const char op = Peek();
            if (op != '+' && op != '-')
            {
                return value;
            }
            ++m_position;
            const f64 rhs = ParseProduct();
            value = op == '+' ? value + rhs : value - rhs;
        }
    }

    f64 ParseProduct() noexcept
    {
        f64 value = ParseUnary();
        for (;;)
        {
            const char op = Peek();
            if (op != '*' && op != '/')
            {
                return value;
            }
            ++m_position;
            const f64 rhs = ParseUnary();
            if (op == '/')
            {
                if (rhs == 0.0)
                {
                    m_ok = false;
                    return 0.0;
                }
                value /= rhs;
            }
            else
            {
                value *= rhs;
            }
        }
    }

    f64 ParseUnary() noexcept
    {
        const char c = Peek();
        if (c == '-')
        {
            ++m_position;
            return -ParseUnary();
        }
        if (c == '+')
        {
            ++m_position;
            return ParseUnary();
        }
        return ParsePrimary();
    }

    f64 ParsePrimary() noexcept
    {
        if (++m_depth > 64)
        {
            m_ok = false;
            return 0.0;
        }
        const char c = Peek();
        f64 value = 0.0;
        if (c == '(')
        {
            ++m_position;
            value = ParseSum();
            if (Peek() != ')')
            {
                m_ok = false;
            }
            else
            {
                ++m_position;
            }
        }
        else
        {
            value = ParseNumber();
        }
        --m_depth;
        return value;
    }

    f64 ParseNumber() noexcept
    {
        char buffer[64];
        usize length = 0;
        bool digits = false;
        while (m_position < m_text.Size() && length + 1 < sizeof(buffer))
        {
            const char c = m_text[m_position];
            if ((c >= '0' && c <= '9') || c == '.')
            {
                digits = digits || c != '.';
                buffer[length++] = c;
                ++m_position;
            }
            else if ((c == 'e' || c == 'E') && digits)
            {
                buffer[length++] = c;
                ++m_position;
                if (m_position < m_text.Size() && (m_text[m_position] == '+' || m_text[m_position] == '-'))
                {
                    buffer[length++] = m_text[m_position++];
                }
            }
            else
            {
                break;
            }
        }
        buffer[length] = '\0';
        if (!digits)
        {
            m_ok = false;
            return 0.0;
        }
        char* end = nullptr;
        const f64 value = std::strtod(buffer, &end);
        if (end != buffer + length)
        {
            m_ok = false;
        }
        return value;
    }

    memory::StringView m_text;
    usize m_position = 0;
    i32 m_depth = 0;
    bool m_ok = true;
};

}  // namespace

bool EvaluateExpression(memory::StringView text, f64& result) noexcept
{
    ExpressionParser parser(text);
    f64 value = 0.0;
    if (!parser.Parse(value))
    {
        return false;
    }
    result = value;
    return true;
}

}  // namespace cyber::widgets
