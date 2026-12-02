#include <cyber/widgets/context.h>
#include <cyber/widgets/fields.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cyber::widgets
{
namespace
{

void TrimZeros(char* text) noexcept
{
    char* dot = std::strchr(text, '.');
    if (dot == nullptr)
    {
        return;
    }
    char* end = text + std::strlen(text) - 1;
    while (end > dot && *end == '0')
    {
        *end-- = '\0';
    }
    if (end == dot)
    {
        *end = '\0';
    }
}

void FixNegativeZero(char* text) noexcept
{
    if (text[0] == '-')
    {
        bool allZero = true;
        for (const char* c = text + 1; *c != '\0'; ++c)
        {
            if (*c != '0' && *c != '.')
            {
                allZero = false;
                break;
            }
        }
        if (allZero)
        {
            std::memmove(text, text + 1, std::strlen(text));
        }
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// NumberField
// ---------------------------------------------------------------------------

NumberField::NumberField(Context& context, const NumberFieldDesc& desc, f32* value) noexcept
    : Control(context), m_desc(desc), m_label(context.Allocator(), desc.label != nullptr ? desc.label : ""),
      m_unit(context.Allocator(), desc.unit != nullptr ? desc.unit : ""), m_value(value),
      m_editor(context.Allocator())
{
    m_desc.label = nullptr;
    m_desc.unit = nullptr;
    m_animateHover = true;
}

void NumberField::SetValuePointer(f32* value) noexcept
{
    m_value = value;
    RequestRedraw();
}

f64 NumberField::Value() const noexcept
{
    return m_value != nullptr ? static_cast<f64>(*m_value) : 0.0;
}

void NumberField::SetValue(f64 value) noexcept
{
    if (m_value == nullptr || !std::isfinite(value))
    {
        return;
    }
    value = std::clamp(value, m_desc.minimum, m_desc.maximum);
    const auto stored = static_cast<f32>(value);
    if (*m_value != stored)
    {
        *m_value = stored;
        m_onChanged(stored);
    }
    RequestRedraw();
}

void NumberField::FormatValue(f64 value, bool withUnit, char* out, usize capacity) const noexcept
{
    if (capacity == 0)
    {
        return;
    }
    const i32 decimals = withUnit ? m_desc.decimals : std::max(m_desc.decimals, 6);
    std::snprintf(out, capacity, "%.*f", decimals, value);
    if (m_desc.trimZeros || !withUnit)
    {
        TrimZeros(out);
    }
    FixNegativeZero(out);
    if (withUnit && !m_unit.Empty())
    {
        const usize length = std::strlen(out);
        std::snprintf(out + length, capacity - length, "%s", m_unit.CStr());
    }
}

NumberField::Zone NumberField::ZoneAt(Vec2 point) const noexcept
{
    if (!m_bounds.Contains(point))
    {
        return Zone::None;
    }
    const f32 arrow = m_context.Px(14.0f);
    if (point.x < m_bounds.x + arrow)
    {
        return Zone::Decrement;
    }
    if (point.x >= m_bounds.Right() - arrow)
    {
        return Zone::Increment;
    }
    return Zone::Body;
}

f32 NumberField::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return m_context.Px(m_context.Metrics().widgetHeight);
}

CursorShape NumberField::CursorAt(Vec2 point) const noexcept
{
    if (m_state == State::Editing)
    {
        return CursorShape::IBeam;
    }
    const Zone zone = ZoneAt(point);
    return (zone == Zone::Decrement || zone == Zone::Increment) ? CursorShape::Arrow : CursorShape::ResizeHorizontal;
}

bool NumberField::WantsCaret() const noexcept
{
    return m_state == State::Editing;
}

bool NumberField::Tick(f64 deltaSeconds) noexcept
{
    const bool hovering = Widget::Tick(deltaSeconds);
    m_engaged.target = (m_state == State::Dragging || m_state == State::Editing) ? 1.0f : 0.0f;
    const bool engaging = m_engaged.Tick(deltaSeconds, 16.0f);
    RequestRedraw();
    return hovering || engaging;
}

void NumberField::BeginEditing() noexcept
{
    char buffer[64];
    FormatValue(Value(), false, buffer, sizeof(buffer));
    m_editor.Begin(buffer, true);
    m_state = State::Editing;
    m_context.StartAnimation(this);
    m_context.SetFocus(this);
    m_context.ResetCaretBlink();
    RequestRedraw();
}

void NumberField::CommitEditing() noexcept
{
    if (m_state != State::Editing)
    {
        return;
    }
    m_state = State::Idle;
    m_context.StartAnimation(this);

    char buffer[128];
    const memory::StringView text = m_editor.Text();
    usize length = std::min(text.Size(), sizeof(buffer) - 1);
    std::memcpy(buffer, text.Data(), length);
    buffer[length] = '\0';

    // Accept the unit suffix the field displays ("2 m", "90°").
    while (length > 0 && buffer[length - 1] == ' ')
    {
        buffer[--length] = '\0';
    }
    const char* unit = m_unit.CStr();
    while (*unit == ' ')
    {
        ++unit;
    }
    const usize unitLength = std::strlen(unit);
    if (unitLength > 0 && length >= unitLength && std::memcmp(buffer + length - unitLength, unit, unitLength) == 0)
    {
        length -= unitLength;
        buffer[length] = '\0';
    }

    f64 result = 0.0;
    if (EvaluateExpression(memory::StringView(buffer, length), result))
    {
        SetValue(result);
    }
    if (m_context.Focused() == this)
    {
        m_context.ClearFocus();
    }
    RequestRedraw();
}

void NumberField::CancelEditing() noexcept
{
    if (m_state != State::Editing)
    {
        return;
    }
    m_state = State::Idle;
    m_context.StartAnimation(this);
    if (m_context.Focused() == this)
    {
        m_context.ClearFocus();
    }
    RequestRedraw();
}

void NumberField::EndDrag(bool cancel) noexcept
{
    if (cancel)
    {
        SetValue(m_dragStartValue);
    }
    m_state = State::Idle;
    m_context.EndRelativeMouse();
    m_context.StartAnimation(this);
    RequestRedraw();
}

bool NumberField::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseEnter:
    case EventType::MouseMove:
    {
        if (m_state == State::Editing)
        {
            if (event.type == EventType::MouseMove && IsCaptured())
            {
                m_editor.ClickAt(m_context.UiFont(), event.position.x, true);
                RequestRedraw();
                return true;
            }
            return false;
        }
        if (m_state == State::Dragging)
        {
            const f64 factor = event.Shift() ? 0.1 : 1.0;
            if (factor != m_dragFactor)
            {
                // Rebase so toggling precision never makes the value jump.
                m_dragStartValue = Value();
                m_dragAccumulated = 0.0;
                m_dragFactor = factor;
            }
            m_dragAccumulated += static_cast<f64>(event.delta.x);
            f64 value = m_dragStartValue +
                        m_dragAccumulated / static_cast<f64>(m_context.Scale()) * m_desc.dragStep * m_dragFactor;
            if (event.Control() && m_desc.snapStep > 0.0)
            {
                value = std::round(value / m_desc.snapStep) * m_desc.snapStep;
            }
            SetValue(value);
            return true;
        }
        if (m_state == State::Pressed && m_pressZone == Zone::Body)
        {
            const f32 moved = event.position.x - m_pressPosition.x;
            if (std::fabs(moved) >= m_context.Px(m_context.Metrics().dragThreshold))
            {
                m_state = State::Dragging;
                m_context.StartAnimation(this);
                m_dragStartValue = Value();
                m_dragFactor = event.Shift() ? 0.1 : 1.0;
                m_dragAccumulated = static_cast<f64>(moved);
                m_context.BeginRelativeMouse(this);
                SetValue(m_dragStartValue + m_dragAccumulated / static_cast<f64>(m_context.Scale()) *
                                                m_desc.dragStep * m_dragFactor);
            }
            return true;
        }
        const Zone zone = ZoneAt(event.position);
        if (zone != m_hoverZone)
        {
            m_hoverZone = zone;
            RequestRedraw();
        }
        return false;
    }
    case EventType::MouseLeave:
        m_hoverZone = Zone::None;
        RequestRedraw();
        return false;
    case EventType::MouseDown:
        if (event.button != MouseButton::Left)
        {
            return m_state == State::Dragging;
        }
        if (m_state == State::Editing)
        {
            if (event.clickCount >= 2)
            {
                m_editor.SelectAll();
            }
            else
            {
                m_editor.ClickAt(m_context.UiFont(), event.position.x, event.Shift());
            }
            m_context.ResetCaretBlink();
            RequestRedraw();
            return true;
        }
        m_pressZone = ZoneAt(event.position);
        m_pressPosition = event.position;
        m_state = State::Pressed;
        RequestRedraw();
        return true;
    case EventType::MouseUp:
        if (event.button != MouseButton::Left)
        {
            return false;
        }
        if (m_state == State::Dragging)
        {
            EndDrag(false);
            return true;
        }
        if (m_state == State::Pressed)
        {
            m_state = State::Idle;
            if (m_pressZone == Zone::Decrement && ZoneAt(event.position) == Zone::Decrement)
            {
                SetValue(Value() - m_desc.clickStep);
            }
            else if (m_pressZone == Zone::Increment && ZoneAt(event.position) == Zone::Increment)
            {
                SetValue(Value() + m_desc.clickStep);
            }
            else if (m_pressZone == Zone::Body && m_bounds.Contains(event.position))
            {
                BeginEditing();
            }
            RequestRedraw();
            return true;
        }
        return m_state == State::Editing;
    case EventType::MouseWheel:
        if (event.Control() && m_state == State::Idle && event.wheelY != 0.0f)
        {
            const f64 step = m_desc.clickStep * (event.Shift() ? 0.1 : 1.0);
            SetValue(Value() + (event.wheelY > 0.0f ? step : -step));
            return true;
        }
        return false;
    case EventType::KeyDown:
        if (m_state == State::Dragging)
        {
            if (event.key == Key::Escape)
            {
                EndDrag(true);
            }
            return true;
        }
        if (m_state == State::Editing)
        {
            const EditResult result = m_editor.HandleKey(event, m_context);
            if (result == EditResult::Commit)
            {
                CommitEditing();
            }
            else if (result == EditResult::Cancel)
            {
                CancelEditing();
            }
            else
            {
                m_context.ResetCaretBlink();
                RequestRedraw();
            }
            return true;
        }
        return false;
    case EventType::Text:
        if (m_state == State::Editing)
        {
            m_editor.InsertCodepoint(event.codepoint);
            m_context.ResetCaretBlink();
            RequestRedraw();
            return true;
        }
        return false;
    case EventType::FocusOut:
        CommitEditing();
        return true;
    default:
        return false;
    }
}

void NumberField::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    Font& font = m_context.UiFont();
    const f32 hover = HoverAmount();
    const f32 engaged = m_engaged.value;
    const f32 padding = m_context.Px(7.0f);
    const CornerRadii radii = Radii();

    if (m_state == State::Editing)
    {
        list.FillRoundRect(m_bounds, radii, colors.fieldEditing);
        list.StrokeRoundRect(m_bounds, radii, std::max(1.0f, m_context.Px(1.5f)),
                             colors.focusRing.WithAlpha(static_cast<u8>(static_cast<f32>(colors.focusRing.a) * engaged)));
        m_editor.Paint(list, font, m_bounds.Inset(padding, 0.0f, padding, 0.0f), colors.text, colors.textSelection,
                       colors.caret, m_context.CaretVisible());
        return;
    }

    list.FillRoundRect(m_bounds, radii, Color::Lerp(colors.fieldBackground, colors.fieldHover, hover));
    if (engaged > 0.0f)
    {
        // While dragging, the field warms up with the accent.
        list.FillRoundRect(m_bounds, radii,
                           colors.accentSoft.WithAlpha(static_cast<u8>(static_cast<f32>(colors.accentSoft.a) * engaged)));
    }
    list.StrokeRoundRect(m_bounds, radii, 1.0f, colors.fieldOutline);

    const f32 arrow = m_context.Px(14.0f);
    const f32 arrows = (m_state == State::Idle && m_enabled) ? hover : 0.0f;
    if (arrows > 0.01f)
    {
        const f32 size = m_context.Px(9.0f);
        const f32 stroke = std::max(1.1f, m_context.Px(1.4f));
        const f32 cy = m_bounds.y + m_bounds.h * 0.5f;
        const f32 slide = (1.0f - arrows) * m_context.Px(3.0f);
        const auto alpha = [&](bool hot) noexcept {
            const Color base = hot ? colors.text : colors.textDim;
            return base.WithAlpha(static_cast<u8>(static_cast<f32>(base.a) * arrows));
        };
        DrawChevron(list, Vec2{m_bounds.x + arrow * 0.5f + slide, cy}, size, 3.1415927f, stroke,
                    alpha(m_hoverZone == Zone::Decrement));
        DrawChevron(list, Vec2{m_bounds.Right() - arrow * 0.5f - slide, cy}, size, 0.0f, stroke,
                    alpha(m_hoverZone == Zone::Increment));
    }
    const f32 inset = padding + (arrow - padding) * arrows;
    const Rect inner = m_bounds.Inset(inset, 0.0f, inset, 0.0f);

    char value[64];
    FormatValue(Value(), true, value, sizeof(value));
    const Color textColor = m_enabled ? colors.text : colors.textDisabled;
    if (m_label.Empty())
    {
        font.DrawTextInRect(list, inner, value, textColor, TextAlign::Center);
        return;
    }
    const f32 valueWidth = std::ceil(font.MeasureText(value));
    const f32 labelWidth = std::max(0.0f, inner.w - valueWidth - m_context.Px(6.0f));
    font.DrawTextInRect(list, Rect{inner.x, inner.y, labelWidth, inner.h}, m_label.View(),
                        Color::Lerp(colors.fieldLabel, colors.accent, engaged));
    font.DrawTextInRect(list, inner, value, textColor, TextAlign::Right);
}

// ---------------------------------------------------------------------------
// TextField
// ---------------------------------------------------------------------------

TextField::TextField(Context& context, memory::String* text, memory::StringView placeholder, Icon icon) noexcept
    : Control(context), m_text(text), m_placeholder(context.Allocator(), placeholder),
      m_original(context.Allocator()), m_icon(icon), m_editor(context.Allocator())
{
    m_animateHover = true;
}

void TextField::SetTextPointer(memory::String* text) noexcept
{
    if (m_editing)
    {
        Finish(false);
    }
    m_text = text;
    RequestRedraw();
}

f32 TextField::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return m_context.Px(m_context.Metrics().widgetHeight);
}

CursorShape TextField::CursorAt(Vec2 point) const noexcept
{
    (void)point;
    return CursorShape::IBeam;
}

bool TextField::WantsCaret() const noexcept
{
    return m_editing;
}

bool TextField::Tick(f64 deltaSeconds) noexcept
{
    const bool hovering = Widget::Tick(deltaSeconds);
    m_focus.target = m_editing ? 1.0f : 0.0f;
    const bool focusing = m_focus.Tick(deltaSeconds, 16.0f);
    RequestRedraw();
    return hovering || focusing;
}

Rect TextField::TextRect() const noexcept
{
    const f32 padding = m_context.Px(6.0f);
    f32 left = padding;
    if (m_icon != Icon::None)
    {
        left += m_context.Px(m_context.Metrics().iconSize) + m_context.Px(2.0f);
    }
    return m_bounds.Inset(left, 0.0f, padding, 0.0f);
}

void TextField::BeginEditing(Vec2 position) noexcept
{
    (void)position;
    if (m_text == nullptr)
    {
        return;
    }
    (void)m_original.TryAssign(m_text->View());
    m_editor.Begin(m_text->View(), true);
    m_editing = true;
    m_context.StartAnimation(this);
    m_context.SetFocus(this);
    m_context.ResetCaretBlink();
    RequestRedraw();
}

void TextField::Finish(bool commit) noexcept
{
    if (!m_editing)
    {
        return;
    }
    m_editing = false;
    m_selecting = false;
    m_context.StartAnimation(this);
    if (m_text != nullptr)
    {
        if (commit)
        {
            (void)m_text->TryAssign(m_editor.Text());
            m_onCommit();
        }
        else if (m_live)
        {
            (void)m_text->TryAssign(m_original.View());
            m_onEdited();
        }
    }
    if (m_context.Focused() == this)
    {
        m_context.ClearFocus();
    }
    RequestRedraw();
}

bool TextField::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseDown:
        if (event.button != MouseButton::Left)
        {
            return false;
        }
        if (!m_editing)
        {
            BeginEditing(event.position);
        }
        else if (event.clickCount >= 2)
        {
            m_editor.SelectWordAt(m_context.UiFont(), event.position.x);
        }
        else
        {
            m_editor.ClickAt(m_context.UiFont(), event.position.x, event.Shift());
            m_selecting = true;
        }
        m_context.ResetCaretBlink();
        RequestRedraw();
        return true;
    case EventType::MouseMove:
        if (m_editing && m_selecting && IsCaptured())
        {
            m_editor.ClickAt(m_context.UiFont(), event.position.x, true);
            RequestRedraw();
            return true;
        }
        return false;
    case EventType::MouseUp:
        m_selecting = false;
        return m_editing;
    case EventType::KeyDown:
    {
        if (!m_editing)
        {
            return false;
        }
        const EditResult result = m_editor.HandleKey(event, m_context);
        if (result == EditResult::Commit)
        {
            Finish(true);
        }
        else if (result == EditResult::Cancel)
        {
            Finish(false);
        }
        else
        {
            if (result == EditResult::Changed && m_live && m_text != nullptr)
            {
                (void)m_text->TryAssign(m_editor.Text());
                m_onEdited();
            }
            m_context.ResetCaretBlink();
            RequestRedraw();
        }
        return true;
    }
    case EventType::Text:
        if (!m_editing)
        {
            return false;
        }
        m_editor.InsertCodepoint(event.codepoint);
        if (m_live && m_text != nullptr)
        {
            (void)m_text->TryAssign(m_editor.Text());
            m_onEdited();
        }
        m_context.ResetCaretBlink();
        RequestRedraw();
        return true;
    case EventType::FocusOut:
        Finish(true);
        return true;
    default:
        return false;
    }
}

void TextField::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    Font& font = m_context.UiFont();
    const f32 hover = HoverAmount();
    const f32 focus = m_focus.value;
    const CornerRadii radii = Radii();
    Color fill = Color::Lerp(colors.textFieldBackground, colors.textFieldHover, hover);
    fill = Color::Lerp(fill, colors.fieldEditing, focus);
    list.FillRoundRect(m_bounds, radii, fill);
    list.StrokeRoundRect(m_bounds, radii, 1.0f, colors.fieldOutline);
    if (focus > 0.0f)
    {
        list.StrokeRoundRect(m_bounds, radii, std::max(1.0f, m_context.Px(1.5f)),
                             colors.focusRing.WithAlpha(static_cast<u8>(static_cast<f32>(colors.focusRing.a) * focus)));
    }

    if (m_icon != Icon::None)
    {
        const f32 size = m_context.Px(m_context.Metrics().iconSize - 2.0f);
        DrawIcon(list, m_icon,
                 Rect{m_bounds.x + m_context.Px(6.0f), m_bounds.y + (m_bounds.h - size) * 0.5f, size, size},
                 Color::Lerp(colors.textDim, colors.accent, focus));
    }

    const Rect textRect = TextRect();
    if (m_editing)
    {
        m_editor.Paint(list, font, textRect, colors.text, colors.textSelection, colors.caret, m_context.CaretVisible());
        return;
    }
    if (m_text != nullptr && !m_text->Empty())
    {
        font.DrawTextInRect(list, textRect, m_text->View(), m_enabled ? colors.text : colors.textDisabled);
    }
    else if (!m_placeholder.Empty())
    {
        font.DrawTextInRect(list, textRect, m_placeholder.View(), colors.textDisabled);
    }
}

}  // namespace cyber::widgets
