#pragma once

#include <cyber/memory/string.h>
#include <cyber/widgets/callback.h>
#include <cyber/widgets/controls.h>
#include <cyber/widgets/text_edit.h>

namespace cyber::widgets
{

struct NumberFieldDesc
{
    // Shown inside the field on the left ("X"); empty centres the value.
    const char* label = "";
    // Appended to the displayed value (" m", "°"); accepted when typing.
    const char* unit = "";
    f64 minimum = -1.0e30;
    f64 maximum = 1.0e30;
    // Value change per logical pixel of horizontal drag.
    f64 dragStep = 0.01;
    // Step for the hover arrows and Ctrl+Wheel.
    f64 clickStep = 0.1;
    // Increment that Ctrl snaps to while dragging.
    f64 snapStep = 1.0;
    i32 decimals = 3;
    // Remove trailing zeros from the displayed value ("1.5 m" not "1.500 m").
    bool trimZeros = false;
};

// Blender-style number field.
//
//   drag left/right   change the value (cursor hidden, unbounded drag);
//                     Shift = 10x finer, Ctrl = snap to snapStep
//   click             type a value; arithmetic expressions are accepted
//   hover arrows      click < > to step by clickStep
//   Ctrl+Wheel        step by clickStep
//   Esc               cancel a drag or edit, restoring the original value
class NumberField final : public Control
{
public:
    NumberField(Context& context, const NumberFieldDesc& desc, f32* value) noexcept;

    void SetValuePointer(f32* value) noexcept;
    void SetOnChanged(Callback<f32> callback) noexcept
    {
        m_onChanged = callback;
    }

    [[nodiscard]] bool IsDragging() const noexcept
    {
        return m_state == State::Dragging;
    }

    [[nodiscard]] bool IsEditing() const noexcept
    {
        return m_state == State::Editing;
    }

    // Formats `value` the way the field displays it (with unit).
    void FormatValue(f64 value, bool withUnit, char* out, usize capacity) const noexcept;

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    [[nodiscard]] CursorShape CursorAt(Vec2 point) const noexcept override;
    [[nodiscard]] bool WantsCaret() const noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

private:
    enum class State : u8
    {
        Idle,
        Pressed,
        Dragging,
        Editing,
    };

    enum class Zone : u8
    {
        None,
        Decrement,
        Increment,
        Body,
    };

    [[nodiscard]] f64 Value() const noexcept;
    void SetValue(f64 value) noexcept;
    [[nodiscard]] Zone ZoneAt(Vec2 point) const noexcept;
    void BeginEditing() noexcept;
    void CommitEditing() noexcept;
    void CancelEditing() noexcept;
    void EndDrag(bool cancel) noexcept;

    NumberFieldDesc m_desc;
    memory::String m_label;
    memory::String m_unit;
    f32* m_value;
    Callback<f32> m_onChanged;
    TextEditor m_editor;
    State m_state = State::Idle;
    Zone m_hoverZone = Zone::None;
    Zone m_pressZone = Zone::None;
    Vec2 m_pressPosition{};
    f64 m_dragStartValue = 0.0;
    f64 m_dragAccumulated = 0.0;
    f64 m_dragFactor = 1.0;
    // Eased "engaged" amount (dragging or editing): accent glow and focus ring.
    Smoothed m_engaged;
};

// Single-line text field. Click to edit (all text selected); Enter commits,
// Esc cancels, clicking elsewhere commits.
class TextField final : public Control
{
public:
    TextField(Context& context, memory::String* text, memory::StringView placeholder = {},
              Icon icon = Icon::None) noexcept;

    void SetTextPointer(memory::String* text) noexcept;
    // Called after every edit while typing (for live filters).
    void SetOnEdited(Callback<> callback) noexcept
    {
        m_onEdited = callback;
    }

    // Called when an edit is committed.
    void SetOnCommit(Callback<> callback) noexcept
    {
        m_onCommit = callback;
    }

    // Live mode writes every keystroke to the bound string.
    void SetLive(bool live) noexcept
    {
        m_live = live;
    }

    [[nodiscard]] bool IsEditing() const noexcept
    {
        return m_editing;
    }

    // Starts editing with all text selected and the keyboard focus here, as
    // a click would (a dialog's name field is ready to type into).
    void StartEditing() noexcept
    {
        if (!m_editing)
        {
            BeginEditing(Vec2{});
        }
    }

    // Ends editing, keeping the text (Enter).
    void CommitEditing() noexcept
    {
        Finish(true);
    }

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    [[nodiscard]] CursorShape CursorAt(Vec2 point) const noexcept override;
    [[nodiscard]] bool WantsCaret() const noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

private:
    [[nodiscard]] Rect TextRect() const noexcept;
    void BeginEditing(Vec2 position) noexcept;
    void Finish(bool commit) noexcept;

    memory::String* m_text;
    memory::String m_placeholder;
    memory::String m_original;
    Icon m_icon;
    TextEditor m_editor;
    Callback<> m_onEdited;
    Callback<> m_onCommit;
    bool m_editing = false;
    bool m_selecting = false;
    bool m_live = false;
    Smoothed m_focus;
};

}  // namespace cyber::widgets
