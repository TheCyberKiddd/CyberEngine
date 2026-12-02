#pragma once

#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>
#include <cyber/widgets/callback.h>
#include <cyber/widgets/icons.h>
#include <cyber/widgets/widget.h>

namespace cyber::widgets
{

class PopupMenu;

// A widget with rounded corners that can be joined into aligned groups.
class Control : public Widget
{
public:
    explicit Control(Context& context) noexcept;

    void SetCorners(Corners corners) noexcept;
    [[nodiscard]] Corners GetCorners() const noexcept
    {
        return m_corners;
    }

    void SetTooltip(memory::StringView text) noexcept;
    [[nodiscard]] memory::StringView TooltipText() const noexcept override;

protected:
    [[nodiscard]] CornerRadii Radii() const noexcept;

    Corners m_corners = Corners::All;
    memory::String m_tooltip;
};

enum class LabelStyle : u8
{
    Normal = 0,
    Dim,
    Small,
};

class Label final : public Widget
{
public:
    Label(Context& context, memory::StringView text, TextAlign align = TextAlign::Left,
          LabelStyle style = LabelStyle::Normal) noexcept;

    void SetText(memory::StringView text) noexcept;
    [[nodiscard]] memory::StringView Text() const noexcept
    {
        return m_text.View();
    }

    void SetIcon(Icon icon, Color color) noexcept;

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    [[nodiscard]] f32 PreferredWidth() noexcept override;
    void Paint(DrawList& list) noexcept override;

private:
    memory::String m_text;
    TextAlign m_align;
    LabelStyle m_style;
    Icon m_icon = Icon::None;
    Color m_iconColor{};
};

enum class ButtonStyle : u8
{
    // A filled rounded button (Blender's regular button).
    Regular = 0,
    // Transparent until hovered; used in headers and menu bars.
    Flat,
};

class Button : public Control
{
public:
    Button(Context& context, memory::StringView text, Icon icon = Icon::None,
           ButtonStyle style = ButtonStyle::Regular) noexcept;
    ~Button() override;

    void SetOnClick(Callback<> callback) noexcept
    {
        m_onClick = callback;
    }

    void SetText(memory::StringView text) noexcept;
    void SetIcon(Icon icon, Color color = Color{}) noexcept;
    void SetShowChevron(bool show) noexcept;
    // Takes ownership of `menu`; pressing the button opens it below the button.
    void SetMenu(PopupMenu* menu) noexcept;
    [[nodiscard]] PopupMenu* Menu() const noexcept
    {
        return m_menu;
    }

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    [[nodiscard]] f32 PreferredWidth() noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;

private:
    memory::String m_text;
    Icon m_icon;
    Color m_iconColor{};
    ButtonStyle m_style;
    bool m_chevron = false;
    bool m_pressed = false;
    Callback<> m_onClick;
    PopupMenu* m_menu = nullptr;
};

class Checkbox final : public Control
{
public:
    Checkbox(Context& context, memory::StringView text, bool* value) noexcept;

    void SetOnChanged(Callback<bool> callback) noexcept
    {
        m_onChanged = callback;
    }

    void SetValuePointer(bool* value) noexcept;

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    memory::String m_text;
    bool* m_value;
    bool m_pressed = false;
    Callback<bool> m_onChanged;
    // Eased checked state: drives the fill colour and the checkmark drawing in.
    Smoothed m_check;
};

// Vertical layout: children stacked top to bottom at their preferred heights.
class Stack : public Widget
{
public:
    explicit Stack(Context& context, f32 spacing = 0.0f, f32 padding = 0.0f) noexcept;

    void SetSpacing(f32 logicalSpacing) noexcept;
    void SetPadding(f32 left, f32 top, f32 right, f32 bottom) noexcept;

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    [[nodiscard]] f32 ChildHeight(Widget* child, f32 width) noexcept;

    f32 m_spacing;
    f32 m_padLeft;
    f32 m_padTop;
    f32 m_padRight;
    f32 m_padBottom;
};

// Horizontal layout: children at their preferred widths; children preferring
// zero width share the remaining space equally.
class Row : public Widget
{
public:
    explicit Row(Context& context, f32 spacing = 2.0f, f32 padding = 0.0f) noexcept;

    // Adds an invisible flexible spacer.
    void AddSpacer() noexcept;

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    f32 m_spacing;
    f32 m_padding;
};

// Blender-style property row: a right-aligned label in the left column and one
// or more controls in the right column. Several controls are joined into a
// single rounded column (Location X / Y / Z).
class PropertyRow final : public Widget
{
public:
    PropertyRow(Context& context, memory::StringView label) noexcept;

    // Adds a control to the right column; corners are assigned automatically.
    void AddField(Control* field) noexcept;

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    void Paint(DrawList& list) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    memory::String m_label;
};

}  // namespace cyber::widgets
