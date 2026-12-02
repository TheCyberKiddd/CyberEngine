#pragma once

#include <cyber/memory/allocator.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/event.h>
#include <cyber/widgets/font.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

class Context;

enum class EditResult : u8
{
    Ignored = 0,
    Handled,
    Changed,
    Commit,
    Cancel,
};

// Single-line text editing state shared by every text-entry control: UTF-8
// buffer, caret and selection, word navigation, clipboard, and painting with
// horizontal scrolling that keeps the caret visible.
class TextEditor
{
public:
    explicit TextEditor(memory::Allocator& allocator) noexcept;

    void Begin(memory::StringView text, bool selectAll) noexcept;
    [[nodiscard]] memory::StringView Text() const noexcept
    {
        return m_text.View();
    }

    [[nodiscard]] usize Caret() const noexcept
    {
        return m_caret;
    }

    [[nodiscard]] bool HasSelection() const noexcept
    {
        return m_caret != m_anchor;
    }

    void SelectAll() noexcept;
    void SetCaret(usize index, bool extendSelection) noexcept;

    // Keyboard editing. Enter/Tab commit, Escape cancels.
    EditResult HandleKey(const Event& event, Context& context) noexcept;
    EditResult InsertCodepoint(u32 codepoint) noexcept;
    EditResult InsertText(memory::StringView text) noexcept;

    // Places the caret at a click position inside `textRect` (as last painted).
    void ClickAt(Font& font, f32 x, bool extendSelection) noexcept;
    void SelectWordAt(Font& font, f32 x) noexcept;

    void Paint(DrawList& list, Font& font, const Rect& textRect, Color text, Color selection, Color caret,
               bool caretVisible) noexcept;

private:
    void ReplaceSelection(memory::StringView insert) noexcept;
    void DeleteRange(usize from, usize to) noexcept;
    [[nodiscard]] usize WordLeft(usize index) const noexcept;
    [[nodiscard]] usize WordRight(usize index) const noexcept;

    memory::Allocator* m_allocator;
    memory::String m_text;
    usize m_caret = 0;
    usize m_anchor = 0;
    f32 m_scroll = 0.0f;
    f32 m_textX = 0.0f;
};

// Evaluates an arithmetic expression: numbers, + - * /, unary signs, and
// parentheses (for example "2*(3+1.5)"). Returns false on a syntax error,
// division by zero, or a non-finite result.
[[nodiscard]] bool EvaluateExpression(memory::StringView text, f64& result) noexcept;

}  // namespace cyber::widgets
