#include <cyber/widgets/context.h>
#include <cyber/widgets/controls.h>
#include <cyber/widgets/menu.h>

#include <algorithm>
#include <cmath>

namespace cyber::widgets
{
namespace
{

class Spacer final : public Widget
{
public:
    explicit Spacer(Context& context) noexcept : Widget(context)
    {
        m_hitTestSelf = false;
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// Control
// ---------------------------------------------------------------------------

Control::Control(Context& context) noexcept : Widget(context), m_tooltip(context.Allocator()) {}

void Control::SetCorners(Corners corners) noexcept
{
    if (m_corners != corners)
    {
        m_corners = corners;
        RequestRedraw();
    }
}

void Control::SetTooltip(memory::StringView text) noexcept
{
    (void)m_tooltip.TryAssign(text);
}

memory::StringView Control::TooltipText() const noexcept
{
    return m_tooltip.View();
}

CornerRadii Control::Radii() const noexcept
{
    return RadiiFor(m_corners, m_context.Px(m_context.Metrics().widgetRadius));
}

// ---------------------------------------------------------------------------
// Label
// ---------------------------------------------------------------------------

Label::Label(Context& context, memory::StringView text, TextAlign align, LabelStyle style) noexcept
    : Widget(context), m_text(context.Allocator(), text), m_align(align), m_style(style)
{
    m_hitTestSelf = false;
}

void Label::SetText(memory::StringView text) noexcept
{
    (void)m_text.TryAssign(text);
    RequestRedraw();
}

void Label::SetIcon(Icon icon, Color color) noexcept
{
    m_icon = icon;
    m_iconColor = color;
    RequestRedraw();
}

f32 Label::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return m_context.Px(m_context.Metrics().widgetHeight);
}

f32 Label::PreferredWidth() noexcept
{
    Font& font = m_style == LabelStyle::Small ? m_context.SmallFont() : m_context.UiFont();
    f32 width = std::ceil(font.MeasureText(m_text.View())) + m_context.Px(4.0f);
    if (m_icon != Icon::None)
    {
        width += m_context.Px(m_context.Metrics().iconSize + 4.0f);
    }
    return width;
}

void Label::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    Font& font = m_style == LabelStyle::Small ? m_context.SmallFont() : m_context.UiFont();
    Rect area = m_bounds;
    if (m_icon != Icon::None)
    {
        const f32 iconSize = m_context.Px(m_context.Metrics().iconSize);
        DrawIcon(list, m_icon, Rect{area.x, area.y + (area.h - iconSize) * 0.5f, iconSize, iconSize}, m_iconColor);
        area = area.Inset(iconSize + m_context.Px(4.0f), 0.0f, 0.0f, 0.0f);
    }
    const Color color = m_style == LabelStyle::Normal ? colors.text : colors.textDim;
    font.DrawTextInRect(list, area, m_text.View(), color, m_align);
}

// ---------------------------------------------------------------------------
// Button
// ---------------------------------------------------------------------------

Button::Button(Context& context, memory::StringView text, Icon icon, ButtonStyle style) noexcept
    : Control(context), m_text(context.Allocator(), text), m_icon(icon), m_iconColor(context.Colors().text),
      m_style(style)
{
    m_animateHover = true;
}

Button::~Button()
{
    if (m_menu != nullptr)
    {
        PopupMenu* menu = m_menu;
        m_menu = nullptr;
        m_context.Destroy(menu);
    }
}

void Button::SetText(memory::StringView text) noexcept
{
    (void)m_text.TryAssign(text);
    RequestRedraw();
}

void Button::SetIcon(Icon icon, Color color) noexcept
{
    m_icon = icon;
    m_iconColor = color.a == 0 ? m_context.Colors().text : color;
    RequestRedraw();
}

void Button::SetShowChevron(bool show) noexcept
{
    m_chevron = show;
    RequestRedraw();
}

void Button::SetMenu(PopupMenu* menu) noexcept
{
    if (m_menu != nullptr)
    {
        m_context.Destroy(m_menu);
    }
    m_menu = menu;
}

f32 Button::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return m_context.Px(m_context.Metrics().widgetHeight);
}

f32 Button::PreferredWidth() noexcept
{
    const f32 padding = m_context.Px(m_text.Empty() ? 4.0f : 8.0f);
    const f32 iconSize = m_context.Px(m_context.Metrics().iconSize);
    const f32 gap = m_context.Px(4.0f);
    f32 width = padding * 2.0f;
    if (m_icon != Icon::None)
    {
        width += iconSize;
    }
    if (!m_text.Empty())
    {
        width += std::ceil(m_context.UiFont().MeasureText(m_text.View())) + (m_icon != Icon::None ? gap : 0.0f);
    }
    if (m_chevron)
    {
        width += m_context.Px(12.0f);
    }
    return width;
}

void Button::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    const bool menuOpen = m_menu != nullptr && m_menu->IsOpen();
    const bool active = (m_pressed && IsHovered()) || menuOpen;
    const f32 hover = HoverAmount();

    if (m_style == ButtonStyle::Regular)
    {
        Color fill = Color::Lerp(colors.buttonBackground, colors.buttonHover, hover);
        if (active)
        {
            fill = colors.buttonPressed;
        }
        list.FillRoundRect(m_bounds, Radii(), fill);
        list.StrokeRoundRect(m_bounds, Radii(), 1.0f, colors.fieldOutline);
    }
    else
    {
        const f32 amount = active ? 1.0f : hover;
        if (amount > 0.0f)
        {
            const Color base = active ? colors.headerButtonHover.Shade(14) : colors.headerButtonHover;
            list.FillRoundRect(m_bounds, Radii(),
                               base.WithAlpha(static_cast<u8>(static_cast<f32>(base.a) * amount)));
        }
    }

    const f32 iconSize = m_context.Px(m_context.Metrics().iconSize);
    const f32 gap = m_context.Px(5.0f);
    const f32 chevronWidth = m_chevron ? m_context.Px(12.0f) : 0.0f;
    Font& font = m_context.UiFont();
    const f32 textWidth = m_text.Empty() ? 0.0f : std::ceil(font.MeasureText(m_text.View()));
    f32 contentWidth = textWidth + chevronWidth;
    if (m_icon != Icon::None)
    {
        contentWidth += iconSize + (textWidth > 0.0f ? gap : 0.0f);
    }

    const Color textColor = m_enabled ? (active && m_style == ButtonStyle::Regular ? colors.textOnAccent : colors.text)
                                      : colors.textDisabled;
    f32 x = std::round(m_bounds.x + std::max(m_context.Px(4.0f), (m_bounds.w - contentWidth) * 0.5f));
    if (m_icon != Icon::None)
    {
        DrawIcon(list, m_icon, Rect{x, m_bounds.y + (m_bounds.h - iconSize) * 0.5f, iconSize, iconSize},
                 m_enabled ? m_iconColor : colors.textDisabled);
        x += iconSize + (textWidth > 0.0f ? gap : 0.0f);
    }
    if (textWidth > 0.0f)
    {
        const f32 available = m_bounds.Right() - x - chevronWidth - m_context.Px(2.0f);
        font.DrawText(list, x, font.CenteredBaseline(m_bounds), m_text.View(), textColor, available);
        x += std::min(textWidth, available);
    }
    if (m_chevron)
    {
        // The chevron turns to point down while the button's menu is open.
        const f32 angle = menuOpen ? 4.712389f : 1.5707963f;
        DrawChevron(list, Vec2{x + chevronWidth * 0.5f, m_bounds.y + m_bounds.h * 0.5f}, m_context.Px(9.0f), angle,
                    std::max(1.1f, m_context.Px(1.4f)), Color::Lerp(colors.textDim, colors.text, hover));
    }
}

bool Button::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseDown:
        if (event.button != MouseButton::Left)
        {
            return false;
        }
        if (m_menu != nullptr)
        {
            m_menu->OpenBelow(m_bounds, this);
            return true;
        }
        m_pressed = true;
        RequestRedraw();
        return true;
    case EventType::MouseUp:
        if (m_pressed && event.button == MouseButton::Left)
        {
            m_pressed = false;
            RequestRedraw();
            if (m_bounds.Contains(event.position))
            {
                m_onClick();
            }
            return true;
        }
        return false;
    case EventType::MouseMove:
        if (m_pressed)
        {
            RequestRedraw();
        }
        return false;
    default:
        return false;
    }
}

// ---------------------------------------------------------------------------
// Checkbox
// ---------------------------------------------------------------------------

Checkbox::Checkbox(Context& context, memory::StringView text, bool* value) noexcept
    : Control(context), m_text(context.Allocator(), text), m_value(value)
{
    m_animateHover = true;
    m_check.Snap(value != nullptr && *value ? 1.0f : 0.0f);
}

void Checkbox::SetValuePointer(bool* value) noexcept
{
    m_value = value;
    m_check.Snap(value != nullptr && *value ? 1.0f : 0.0f);
    RequestRedraw();
}

void Checkbox::OnArrange() noexcept
{
    // Values changed elsewhere (undo, scripts) snap rather than animate.
    const f32 actual = m_value != nullptr && *m_value ? 1.0f : 0.0f;
    if (m_check.target != actual)
    {
        m_check.Snap(actual);
    }
}

bool Checkbox::Tick(f64 deltaSeconds) noexcept
{
    const bool hovering = Widget::Tick(deltaSeconds);
    const bool checking = m_check.Tick(deltaSeconds, 14.0f);
    RequestRedraw();
    return hovering || checking;
}

f32 Checkbox::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return m_context.Px(m_context.Metrics().widgetHeight);
}

void Checkbox::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    const f32 hover = HoverAmount();
    const f32 checked = m_check.value;
    const f32 size = m_context.Px(15.0f);
    const Rect box{m_bounds.x + m_context.Px(1.0f), std::round(m_bounds.y + (m_bounds.h - size) * 0.5f), size, size};
    const CornerRadii radii = CornerRadii::All(m_context.Px(4.0f));
    const Color off = Color::Lerp(colors.checkboxBackground, colors.checkboxHover, hover);
    const Color on = Color::Lerp(colors.accent, colors.accentHover, hover);
    list.FillRoundRect(box, radii, Color::Lerp(off, on, checked));
    list.StrokeRoundRect(box, radii, 1.0f, colors.fieldOutline);
    DrawCheckmark(list, box.Inset(m_context.Px(1.0f)), EaseOutCubic(checked), std::max(1.4f, m_context.Px(1.8f)),
                  colors.checkMark.WithAlpha(static_cast<u8>(255.0f * Saturate01(checked * 1.5f))));
    const Rect textRect = m_bounds.Inset(size + m_context.Px(8.0f), 0.0f, 0.0f, 0.0f);
    m_context.UiFont().DrawTextInRect(list, textRect, m_text.View(), m_enabled ? colors.text : colors.textDisabled);
}

bool Checkbox::OnEvent(const Event& event) noexcept
{
    if (event.type == EventType::MouseDown && event.button == MouseButton::Left)
    {
        m_pressed = true;
        return true;
    }
    if (event.type == EventType::MouseUp && m_pressed && event.button == MouseButton::Left)
    {
        m_pressed = false;
        if (m_bounds.Contains(event.position) && m_value != nullptr)
        {
            *m_value = !*m_value;
            m_check.target = *m_value ? 1.0f : 0.0f;
            m_context.StartAnimation(this);
            m_onChanged(*m_value);
            RequestRedraw();
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Stack
// ---------------------------------------------------------------------------

Stack::Stack(Context& context, f32 spacing, f32 padding) noexcept
    : Widget(context), m_spacing(spacing), m_padLeft(padding), m_padTop(padding), m_padRight(padding),
      m_padBottom(padding)
{
    m_hitTestSelf = false;
}

void Stack::SetSpacing(f32 logicalSpacing) noexcept
{
    m_spacing = logicalSpacing;
    RequestRedraw();
}

void Stack::SetPadding(f32 left, f32 top, f32 right, f32 bottom) noexcept
{
    m_padLeft = left;
    m_padTop = top;
    m_padRight = right;
    m_padBottom = bottom;
    RequestRedraw();
}

f32 Stack::ChildHeight(Widget* child, f32 width) noexcept
{
    const f32 preferred = child->PreferredHeight(width);
    return preferred > 0.0f ? preferred : m_context.Px(m_context.Metrics().widgetHeight);
}

f32 Stack::PreferredHeight(f32 width) noexcept
{
    const f32 innerWidth = width - m_context.Px(m_padLeft) - m_context.Px(m_padRight);
    f32 height = m_context.Px(m_padTop) + m_context.Px(m_padBottom);
    usize visible = 0;
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        if (m_children[i]->IsVisible())
        {
            height += ChildHeight(m_children[i], innerWidth);
            ++visible;
        }
    }
    if (visible > 1)
    {
        height += m_context.Px(m_spacing) * static_cast<f32>(visible - 1);
    }
    return height;
}

void Stack::OnArrange() noexcept
{
    const Rect inner = m_bounds.Inset(m_context.Px(m_padLeft), m_context.Px(m_padTop), m_context.Px(m_padRight),
                                      m_context.Px(m_padBottom));
    f32 y = inner.y;
    const f32 spacing = m_context.Px(m_spacing);
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        Widget* child = m_children[i];
        if (!child->IsVisible())
        {
            child->Arrange(Rect{inner.x, y, 0.0f, 0.0f});
            continue;
        }
        const f32 height = std::round(ChildHeight(child, inner.w));
        child->Arrange(Rect{inner.x, y, inner.w, height});
        y += height + spacing;
    }
}

// ---------------------------------------------------------------------------
// Row
// ---------------------------------------------------------------------------

Row::Row(Context& context, f32 spacing, f32 padding) noexcept
    : Widget(context), m_spacing(spacing), m_padding(padding)
{
    m_hitTestSelf = false;
}

void Row::AddSpacer() noexcept
{
    AddChild(m_context.Create<Spacer>());
}

f32 Row::PreferredHeight(f32 width) noexcept
{
    f32 height = 0.0f;
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        height = std::max(height, m_children[i]->PreferredHeight(width));
    }
    return height > 0.0f ? height : m_context.Px(m_context.Metrics().widgetHeight);
}

void Row::OnArrange() noexcept
{
    const f32 padding = m_context.Px(m_padding);
    const f32 spacing = m_context.Px(m_spacing);
    const Rect inner = m_bounds.Inset(padding, 0.0f, padding, 0.0f);

    f32 fixed = 0.0f;
    usize flexible = 0;
    usize visible = 0;
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        Widget* child = m_children[i];
        if (!child->IsVisible())
        {
            continue;
        }
        ++visible;
        const f32 width = child->PreferredWidth();
        if (width > 0.0f)
        {
            fixed += width;
        }
        else
        {
            ++flexible;
        }
    }
    const f32 totalSpacing = visible > 1 ? spacing * static_cast<f32>(visible - 1) : 0.0f;
    const f32 flexWidth =
        flexible > 0 ? std::max(0.0f, (inner.w - fixed - totalSpacing) / static_cast<f32>(flexible)) : 0.0f;

    f32 x = inner.x;
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        Widget* child = m_children[i];
        if (!child->IsVisible())
        {
            child->Arrange(Rect{x, inner.y, 0.0f, 0.0f});
            continue;
        }
        const f32 preferred = child->PreferredWidth();
        const f32 width = std::round(preferred > 0.0f ? preferred : flexWidth);
        const f32 preferredHeight = child->PreferredHeight(width);
        const f32 height = preferredHeight > 0.0f ? std::min(preferredHeight, inner.h) : inner.h;
        child->Arrange(Rect{x, std::round(inner.y + (inner.h - height) * 0.5f), width, height});
        x += width + spacing;
    }
}

// ---------------------------------------------------------------------------
// PropertyRow
// ---------------------------------------------------------------------------

PropertyRow::PropertyRow(Context& context, memory::StringView label) noexcept
    : Widget(context), m_label(context.Allocator(), label)
{
    m_hitTestSelf = false;
}

void PropertyRow::AddField(Control* field) noexcept
{
    if (!AddChild(field))
    {
        return;
    }
    const usize count = m_children.Size();
    for (usize i = 0; i < count; ++i)
    {
        auto* control = static_cast<Control*>(m_children[i]);
        Corners corners = Corners::None;
        if (count == 1)
        {
            corners = Corners::All;
        }
        else if (i == 0)
        {
            corners = Corners::Top;
        }
        else if (i + 1 == count)
        {
            corners = Corners::Bottom;
        }
        control->SetCorners(corners);
    }
}

f32 PropertyRow::PreferredHeight(f32 width) noexcept
{
    (void)width;
    const f32 fieldHeight = m_context.Px(m_context.Metrics().widgetHeight);
    const usize count = std::max<usize>(m_children.Size(), 1);
    return fieldHeight * static_cast<f32>(count);
}

void PropertyRow::OnArrange() noexcept
{
    const f32 labelWidth = std::round(m_bounds.w * m_context.Metrics().labelColumn);
    const f32 gap = m_context.Px(6.0f);
    const f32 fieldHeight = m_context.Px(m_context.Metrics().widgetHeight);
    const f32 x = m_bounds.x + labelWidth + gap;
    const f32 width = std::max(0.0f, m_bounds.Right() - x);
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        m_children[i]->Arrange(Rect{x, m_bounds.y + fieldHeight * static_cast<f32>(i), width, fieldHeight});
    }
}

void PropertyRow::Paint(DrawList& list) noexcept
{
    if (!m_label.Empty())
    {
        const f32 labelWidth = std::round(m_bounds.w * m_context.Metrics().labelColumn);
        const Rect labelRect{m_bounds.x, m_bounds.y, labelWidth, m_context.Px(m_context.Metrics().widgetHeight)};
        m_context.UiFont().DrawTextInRect(list, labelRect, m_label.View(), m_context.Colors().fieldLabel,
                                          TextAlign::Right);
    }
    PaintChildren(list);
}

}  // namespace cyber::widgets
