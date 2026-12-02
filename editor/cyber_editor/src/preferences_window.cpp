#include "preferences_window.h"

#include <cyber/widgets/context.h>
#include <cyber/widgets/icons.h>
#include <cyber/widgets/menu.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cyber::editor
{
namespace
{

const char* QualityLabel(render_bridge::Quality quality) noexcept
{
    switch (quality)
    {
    case render_bridge::Quality::Low:
        return "Low";
    case render_bridge::Quality::Medium:
        return "Medium";
    case render_bridge::Quality::High:
        return "High";
    case render_bridge::Quality::Epic:
        return "Epic";
    case render_bridge::Quality::Cinematic:
        return "Cinematic";
    case render_bridge::Quality::Auto:
        return "Auto";
    }
    return "Auto";
}

constexpr f32 kTitleHeight = 46.0f;
constexpr f32 kFooterHeight = 46.0f;

}  // namespace

PreferencesWindow::PreferencesWindow(widgets::Context& context, Preferences& preferences,
                                     widgets::Callback<> onChanged, widgets::Callback<> onClose) noexcept
    : Widget(context), m_preferences(preferences), m_onChanged(onChanged), m_onClose(onClose)
{
    // The window is modal: it takes every press, including outside its card.
    m_hitTestSelf = true;
    m_tabs = context.Create<widgets::TabBar>();
    if (m_tabs != nullptr)
    {
        m_tabs->AddTab("Interface");
        m_tabs->AddTab("Viewport");
        m_tabs->AddTab("Save");
        m_tabs->SetOnChanged(widgets::Callback<usize>::Bind<&PreferencesWindow::OnCategory>(this));
        AddChild(m_tabs);
    }
    m_close = context.Create<widgets::Button>("", widgets::Icon::Close, widgets::ButtonStyle::Flat);
    if (m_close != nullptr)
    {
        m_close->SetTooltip("Close (Esc)");
        m_close->SetOnClick(widgets::Callback<>::Bind<&PreferencesWindow::Close>(this));
        AddChild(m_close);
    }
    m_reset = context.Create<widgets::Button>("Reset to Defaults");
    if (m_reset != nullptr)
    {
        m_reset->SetOnClick(widgets::Callback<>::Bind<&PreferencesWindow::ResetDefaults>(this));
        AddChild(m_reset);
    }
    m_scroll = context.Create<widgets::ScrollView>();
    if (m_scroll != nullptr)
    {
        m_scroll->SetBackground(context.Colors().propertiesBackground);
        AddChild(m_scroll);
    }
    Rebuild();
    m_open.Start(0.22f);
    context.StartAnimation(this);
}

widgets::Rect PreferencesWindow::CardRect() const noexcept
{
    const f32 margin = m_context.Px(24.0f);
    const f32 width = std::min(m_context.Px(620.0f), m_bounds.w - margin * 2.0f);
    const f32 height = std::min(m_context.Px(470.0f), m_bounds.h - margin * 2.0f);
    const f32 rise = std::round((1.0f - widgets::EaseOutCubic(m_open.progress)) * m_context.Px(12.0f));
    return widgets::Rect{std::round(m_bounds.x + (m_bounds.w - width) * 0.5f),
                         std::round(m_bounds.y + (m_bounds.h - height) * 0.5f) + rise, width, height};
}

void PreferencesWindow::OnArrange() noexcept
{
    const widgets::Rect card = CardRect();
    const f32 title = m_context.Px(kTitleHeight);
    const f32 footer = m_context.Px(kFooterHeight);
    const f32 pad = m_context.Px(14.0f);
    const f32 button = m_context.Px(m_context.Metrics().widgetHeight + 4.0f);
    if (m_close != nullptr)
    {
        m_close->Arrange(widgets::Rect{card.Right() - pad - button, std::round(card.y + (title - button) * 0.5f), button,
                                       button});
    }
    if (m_tabs != nullptr)
    {
        const f32 height = m_context.Px(kTitleHeight - 14.0f);
        m_tabs->Arrange(widgets::Rect{0.0f, 0.0f, 1.0f, height});
        const f32 width = m_tabs->PreferredWidth();
        m_tabs->Arrange(widgets::Rect{std::round(card.x + (card.w - width) * 0.5f),
                                      std::round(card.y + (title - height) * 0.5f), width, height});
    }
    if (m_reset != nullptr)
    {
        const f32 width = m_reset->PreferredWidth() + m_context.Px(16.0f);
        const f32 height = m_context.Px(m_context.Metrics().widgetHeight);
        m_reset->Arrange(widgets::Rect{card.Right() - pad - width, std::round(card.Bottom() - (footer + height) * 0.5f),
                                       width, height});
    }
    if (m_scroll != nullptr)
    {
        m_scroll->Arrange(widgets::Rect{card.x, card.y + title, card.w, std::max(0.0f, card.h - title - footer)});
    }
}

widgets::Widget* PreferencesWindow::HitTest(widgets::Vec2 point) noexcept
{
    if (!m_visible)
    {
        return nullptr;
    }
    widgets::Widget* candidates[] = {m_close, m_tabs, m_reset, m_scroll};
    for (widgets::Widget* widget : candidates)
    {
        if (widget != nullptr)
        {
            if (widgets::Widget* hit = widget->HitTest(point))
            {
                return hit;
            }
        }
    }
    return this;
}

void PreferencesWindow::Paint(widgets::DrawList& list) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    const f32 fade = widgets::EaseOutCubic(m_open.progress);
    // Dim the editor behind the window.
    list.FillRect(m_bounds, widgets::Color{0, 0, 0, static_cast<u8>(110.0f * fade)});
    list.PushOpacity(fade);
    const widgets::Rect card = CardRect();
    const f32 radius = m_context.Px(m_context.Metrics().panelRadius + 2.0f);
    const widgets::CornerRadii radii = widgets::CornerRadii::All(radius);
    list.FillShadow(widgets::Rect{card.x, card.y + m_context.Px(6.0f), card.w, card.h}, radius, m_context.Px(26.0f),
                    colors.shadow);
    list.FillRoundRect(card, radii, colors.areaHeader);
    const f32 title = m_context.Px(kTitleHeight);
    const f32 footer = m_context.Px(kFooterHeight);
    const f32 pad = m_context.Px(16.0f);
    m_context.BoldFont().DrawTextInRect(list, widgets::Rect{card.x + pad, card.y, card.w * 0.3f, title}, "Preferences",
                                        colors.text);
    if (m_scroll != nullptr)
    {
        m_scroll->Paint(list);
    }
    m_context.SmallFont().DrawTextInRect(
        list, widgets::Rect{card.x + pad, card.Bottom() - footer, card.w * 0.55f, footer},
        "Changes apply at once and are saved automatically.", colors.textDim);
    if (m_tabs != nullptr)
    {
        m_tabs->Paint(list);
    }
    if (m_close != nullptr)
    {
        m_close->Paint(list);
    }
    if (m_reset != nullptr)
    {
        m_reset->Paint(list);
    }
    list.StrokeRoundRect(card, radii, 1.0f, colors.areaOutline);
    list.PopOpacity();
}

bool PreferencesWindow::OnEvent(const widgets::Event& event) noexcept
{
    if (event.type == widgets::EventType::KeyDown && event.key == widgets::Key::Escape)
    {
        Close();
        return true;
    }
    if (event.type == widgets::EventType::MouseDown)
    {
        // A press on the dimmed backdrop closes the window; one on the card
        // outside any control does nothing.
        if (!CardRect().Contains(event.position))
        {
            Close();
        }
        return true;
    }
    return event.type == widgets::EventType::MouseUp || event.type == widgets::EventType::MouseWheel;
}

bool PreferencesWindow::Tick(widgets::f64 deltaSeconds) noexcept
{
    const bool opening = m_open.Tick(deltaSeconds);
    RequestRedraw();
    return opening;
}

void PreferencesWindow::Refresh() noexcept
{
    UpdateLabels();
}

widgets::Button* PreferencesWindow::Dropdown(const char* text) noexcept
{
    auto* button = m_context.Create<widgets::Button>(text);
    if (button != nullptr)
    {
        button->SetShowChevron(true);
    }
    return button;
}

void PreferencesWindow::AddRow(widgets::Panel& panel, const char* label, widgets::Control* field) noexcept
{
    auto* row = m_context.Create<widgets::PropertyRow>(label);
    if (row == nullptr || field == nullptr)
    {
        m_context.Destroy(row);
        m_context.Destroy(field);
        return;
    }
    row->AddField(field);
    panel.Content().AddChild(row);
}

void PreferencesWindow::Rebuild() noexcept
{
    if (m_scroll == nullptr)
    {
        return;
    }
    m_sizeButton = nullptr;
    m_themeButton = nullptr;
    m_fontButton = nullptr;
    m_qualityButton = nullptr;
    m_frameRateButton = nullptr;
    m_shareButton = nullptr;
    m_autoSaveButton = nullptr;
    const widgets::ThemeMetrics& metrics = m_context.Metrics();
    auto* column = m_context.Create<widgets::Stack>(metrics.panelSpacing, 8.0f);
    if (column == nullptr)
    {
        return;
    }
    column->SetPadding(12.0f, 10.0f, 12.0f, 16.0f);
    if (m_category == Category::Interface)
    {
        BuildInterface(*column);
    }
    else if (m_category == Category::Viewport)
    {
        BuildViewport(*column);
    }
    else
    {
        BuildSave(*column);
    }
    m_scroll->SetContent(column);
    UpdateLabels();
}

void PreferencesWindow::BuildInterface(widgets::Stack& column) noexcept
{
    if (auto* panel = m_context.Create<widgets::Panel>("Size", true))
    {
        m_sizeButton = Dropdown("");
        if (auto* menu = m_sizeButton != nullptr ? m_context.Create<widgets::PopupMenu>() : nullptr)
        {
            menu->AddItem("Compact  (75%)", widgets::Callback<>::Bind<&PreferencesWindow::SizeCompact>(this));
            menu->AddItem("Small  (85%)", widgets::Callback<>::Bind<&PreferencesWindow::SizeSmall>(this));
            menu->AddItem("Medium  (100%)", widgets::Callback<>::Bind<&PreferencesWindow::SizeMedium>(this));
            menu->AddItem("Large  (125%)", widgets::Callback<>::Bind<&PreferencesWindow::SizeLarge>(this));
            m_sizeButton->SetMenu(menu);
            m_sizeButton->SetTooltip("How big the whole interface is drawn");
        }
        AddRow(*panel, "UI Size", m_sizeButton);

        widgets::NumberFieldDesc desc;
        desc.minimum = 0.5;
        desc.maximum = 2.0;
        desc.dragStep = 0.004;
        desc.clickStep = 0.05;
        desc.snapStep = 0.05;
        desc.decimals = 2;
        auto* scale = m_context.Create<widgets::NumberField>(desc, &m_preferences.interfaceScale);
        if (scale != nullptr)
        {
            scale->SetOnChanged(widgets::Callback<f32>::Bind<&PreferencesWindow::OnScaleEdited>(this));
            scale->SetTooltip("Fine control over the interface size (1.00 = 100%)");
        }
        AddRow(*panel, "Resolution Scale", scale);
        column.AddChild(panel);
    }
    if (auto* panel = m_context.Create<widgets::Panel>("Appearance", true))
    {
        m_themeButton = Dropdown("");
        if (auto* menu = m_themeButton != nullptr ? m_context.Create<widgets::PopupMenu>() : nullptr)
        {
            menu->AddItem("Ember", widgets::Callback<>::Bind<&PreferencesWindow::ThemeEmber>(this));
            menu->AddItem("Classic", widgets::Callback<>::Bind<&PreferencesWindow::ThemeClassic>(this));
            m_themeButton->SetMenu(menu);
        }
        AddRow(*panel, "Theme", m_themeButton);
        m_fontButton = Dropdown("");
        if (auto* menu = m_fontButton != nullptr ? m_context.Create<widgets::PopupMenu>() : nullptr)
        {
            menu->AddItem("PT Sans", widgets::Callback<>::Bind<&PreferencesWindow::FontPtSans>(this));
            menu->AddItem("Segoe UI", widgets::Callback<>::Bind<&PreferencesWindow::FontSystem>(this));
            menu->AddItem("Handwritten", widgets::Callback<>::Bind<&PreferencesWindow::FontHandwritten>(this));
            m_fontButton->SetMenu(menu);
        }
        AddRow(*panel, "Font", m_fontButton);
        column.AddChild(panel);
    }
}

void PreferencesWindow::BuildViewport(widgets::Stack& column) noexcept
{
    if (auto* panel = m_context.Create<widgets::Panel>("Rendering", true))
    {
        m_qualityButton = Dropdown("");
        if (auto* menu = m_qualityButton != nullptr ? m_context.Create<widgets::PopupMenu>() : nullptr)
        {
            menu->AddItem("Auto", widgets::Callback<>::Bind<&PreferencesWindow::QualityAuto>(this));
            menu->AddItem("Low", widgets::Callback<>::Bind<&PreferencesWindow::QualityLow>(this));
            menu->AddItem("Medium", widgets::Callback<>::Bind<&PreferencesWindow::QualityMedium>(this));
            menu->AddItem("High", widgets::Callback<>::Bind<&PreferencesWindow::QualityHigh>(this));
            menu->AddItem("Epic", widgets::Callback<>::Bind<&PreferencesWindow::QualityEpic>(this));
            menu->AddItem("Cinematic", widgets::Callback<>::Bind<&PreferencesWindow::QualityCinematic>(this));
            m_qualityButton->SetMenu(menu);
            m_qualityButton->SetTooltip("The render quality new 3D viewports start with");
        }
        AddRow(*panel, "Default Quality", m_qualityButton);

        m_frameRateButton = Dropdown("");
        if (auto* menu = m_frameRateButton != nullptr ? m_context.Create<widgets::PopupMenu>() : nullptr)
        {
            menu->AddItem("30 fps", widgets::Callback<>::Bind<&PreferencesWindow::FrameRate30>(this));
            menu->AddItem("60 fps", widgets::Callback<>::Bind<&PreferencesWindow::FrameRate60>(this));
            menu->AddItem("120 fps", widgets::Callback<>::Bind<&PreferencesWindow::FrameRate120>(this));
            menu->AddItem("Off  (full resolution)", widgets::Callback<>::Bind<&PreferencesWindow::FrameRateOff>(this));
            m_frameRateButton->SetMenu(menu);
            m_frameRateButton->SetTooltip(
                "Dynamic resolution: the viewport lowers its render resolution to hold this frame rate and "
                "the temporal upscaler rebuilds full resolution; the quality's features never change");
        }
        AddRow(*panel, "Frame Rate Target", m_frameRateButton);

        m_shareButton = Dropdown("");
        if (auto* menu = m_shareButton != nullptr ? m_context.Create<widgets::PopupMenu>() : nullptr)
        {
            menu->AddItem("Light  (50%)", widgets::Callback<>::Bind<&PreferencesWindow::ShareLight>(this));
            menu->AddItem("Balanced  (70%)", widgets::Callback<>::Bind<&PreferencesWindow::ShareBalanced>(this));
            menu->AddItem("Maximum  (100%)", widgets::Callback<>::Bind<&PreferencesWindow::ShareMaximum>(this));
            m_shareButton->SetMenu(menu);
            m_shareButton->SetTooltip(
                "How much of the GPU a still view may use while it settles; the rest keeps the desktop smooth");
        }
        AddRow(*panel, "GPU While Settling", m_shareButton);
        if (auto* note = m_context.Create<widgets::Label>("Every frame is final: moving and still views render alike.",
                                                          widgets::TextAlign::Left, widgets::LabelStyle::Small))
        {
            panel->Content().AddChild(note);
        }
        column.AddChild(panel);
    }
}

void PreferencesWindow::BuildSave(widgets::Stack& column) noexcept
{
    if (auto* panel = m_context.Create<widgets::Panel>("Auto Save", true))
    {
        auto* enabled = m_context.Create<widgets::Checkbox>("Save the project automatically", &m_preferences.autoSave);
        if (enabled != nullptr)
        {
            enabled->SetOnChanged(widgets::Callback<bool>::Bind<&PreferencesWindow::OnAutoSaveToggled>(this));
            enabled->SetTooltip("Saves the open project on its own while it has unsaved changes");
        }
        AddRow(*panel, "Auto Save", enabled);

        m_autoSaveButton = Dropdown("");
        if (auto* menu = m_autoSaveButton != nullptr ? m_context.Create<widgets::PopupMenu>() : nullptr)
        {
            menu->AddItem("Every minute", widgets::Callback<>::Bind<&PreferencesWindow::AutoSave1>(this));
            menu->AddItem("Every 2 minutes", widgets::Callback<>::Bind<&PreferencesWindow::AutoSave2>(this));
            menu->AddItem("Every 5 minutes", widgets::Callback<>::Bind<&PreferencesWindow::AutoSave5>(this));
            menu->AddItem("Every 10 minutes", widgets::Callback<>::Bind<&PreferencesWindow::AutoSave10>(this));
            menu->AddItem("Every 15 minutes", widgets::Callback<>::Bind<&PreferencesWindow::AutoSave15>(this));
            menu->AddItem("Every 30 minutes", widgets::Callback<>::Bind<&PreferencesWindow::AutoSave30>(this));
            m_autoSaveButton->SetMenu(menu);
            m_autoSaveButton->SetTooltip("How often the project is saved while it has unsaved changes");
        }
        AddRow(*panel, "Interval", m_autoSaveButton);
        if (auto* note = m_context.Create<widgets::Label>(
                "A project that was never saved is not saved on its own: use File > Save As first.",
                widgets::TextAlign::Left, widgets::LabelStyle::Small))
        {
            panel->Content().AddChild(note);
        }
        column.AddChild(panel);
    }
}

void PreferencesWindow::OnAutoSaveToggled(bool value) noexcept
{
    (void)value;
    Changed();
}

void PreferencesWindow::SetAutoSaveMinutes(u32 minutes) noexcept
{
    m_preferences.autoSaveMinutes = minutes;
    Changed();
}

void PreferencesWindow::AutoSave1() noexcept
{
    SetAutoSaveMinutes(1);
}

void PreferencesWindow::AutoSave2() noexcept
{
    SetAutoSaveMinutes(2);
}

void PreferencesWindow::AutoSave5() noexcept
{
    SetAutoSaveMinutes(5);
}

void PreferencesWindow::AutoSave10() noexcept
{
    SetAutoSaveMinutes(10);
}

void PreferencesWindow::AutoSave15() noexcept
{
    SetAutoSaveMinutes(15);
}

void PreferencesWindow::AutoSave30() noexcept
{
    SetAutoSaveMinutes(30);
}

void PreferencesWindow::UpdateLabels() noexcept
{
    if (m_autoSaveButton != nullptr)
    {
        char text[40];
        const unsigned minutes = static_cast<unsigned>(m_preferences.autoSaveMinutes);
        if (minutes == 1)
        {
            std::snprintf(text, sizeof(text), "Every minute");
        }
        else
        {
            std::snprintf(text, sizeof(text), "Every %u minutes", minutes);
        }
        m_autoSaveButton->SetText(text);
        m_autoSaveButton->SetEnabled(m_preferences.autoSave);
    }
    if (m_sizeButton != nullptr)
    {
        char text[48];
        const InterfaceSize size = InterfaceSizeFor(m_preferences.interfaceScale);
        std::snprintf(text, sizeof(text), "%s  (%.0f%%)", InterfaceSizeName(size),
                      static_cast<double>(m_preferences.interfaceScale * 100.0f));
        m_sizeButton->SetText(text);
    }
    if (m_themeButton != nullptr)
    {
        m_themeButton->SetText(m_preferences.classicTheme ? "Classic" : "Ember");
    }
    if (m_fontButton != nullptr)
    {
        m_fontButton->SetText(InterfaceFontName(m_preferences.font));
    }
    if (m_qualityButton != nullptr)
    {
        m_qualityButton->SetText(QualityLabel(m_preferences.viewportQuality));
    }
    if (m_frameRateButton != nullptr)
    {
        char text[32];
        if (m_preferences.viewportFrameRate == 0)
        {
            std::snprintf(text, sizeof(text), "Off  (full resolution)");
        }
        else
        {
            std::snprintf(text, sizeof(text), "%u fps", static_cast<unsigned>(m_preferences.viewportFrameRate));
        }
        m_frameRateButton->SetText(text);
    }
    if (m_shareButton != nullptr)
    {
        char text[32];
        const f32 share = m_preferences.refineGpuShare;
        const char* name = share < 0.6f ? "Light" : (share < 0.95f ? "Balanced" : "Maximum");
        std::snprintf(text, sizeof(text), "%s  (%.0f%%)", name, static_cast<double>(share * 100.0f));
        m_shareButton->SetText(text);
    }
}

void PreferencesWindow::Changed() noexcept
{
    UpdateLabels();
    m_onChanged();
    RequestRedraw();
}

void PreferencesWindow::OnCategory(usize index) noexcept
{
    const Category category =
        index == 0 ? Category::Interface : (index == 1 ? Category::Viewport : Category::Save);
    if (category != m_category)
    {
        m_category = category;
        Rebuild();
    }
}

void PreferencesWindow::OnScaleEdited(f32 value) noexcept
{
    (void)value;
    Changed();
}

void PreferencesWindow::SetSize(InterfaceSize size) noexcept
{
    m_preferences.interfaceScale = InterfaceSizeScale(size);
    Changed();
}

void PreferencesWindow::SizeCompact() noexcept
{
    SetSize(InterfaceSize::Compact);
}

void PreferencesWindow::SizeSmall() noexcept
{
    SetSize(InterfaceSize::Small);
}

void PreferencesWindow::SizeMedium() noexcept
{
    SetSize(InterfaceSize::Medium);
}

void PreferencesWindow::SizeLarge() noexcept
{
    SetSize(InterfaceSize::Large);
}

void PreferencesWindow::ThemeEmber() noexcept
{
    m_preferences.classicTheme = false;
    Changed();
}

void PreferencesWindow::ThemeClassic() noexcept
{
    m_preferences.classicTheme = true;
    Changed();
}

void PreferencesWindow::FontPtSans() noexcept
{
    m_preferences.font = InterfaceFont::PtSans;
    Changed();
}

void PreferencesWindow::FontHandwritten() noexcept
{
    m_preferences.font = InterfaceFont::Handwritten;
    Changed();
}

void PreferencesWindow::FontSystem() noexcept
{
    m_preferences.font = InterfaceFont::SegoeUi;
    Changed();
}

void PreferencesWindow::SetQuality(render_bridge::Quality quality) noexcept
{
    m_preferences.viewportQuality = quality;
    Changed();
}

void PreferencesWindow::QualityAuto() noexcept
{
    SetQuality(render_bridge::Quality::Auto);
}

void PreferencesWindow::QualityLow() noexcept
{
    SetQuality(render_bridge::Quality::Low);
}

void PreferencesWindow::QualityMedium() noexcept
{
    SetQuality(render_bridge::Quality::Medium);
}

void PreferencesWindow::QualityHigh() noexcept
{
    SetQuality(render_bridge::Quality::High);
}

void PreferencesWindow::QualityEpic() noexcept
{
    SetQuality(render_bridge::Quality::Epic);
}

void PreferencesWindow::QualityCinematic() noexcept
{
    SetQuality(render_bridge::Quality::Cinematic);
}

void PreferencesWindow::SetFrameRate(u32 rate) noexcept
{
    m_preferences.viewportFrameRate = rate;
    Changed();
}

void PreferencesWindow::FrameRate30() noexcept
{
    SetFrameRate(30);
}

void PreferencesWindow::FrameRate60() noexcept
{
    SetFrameRate(60);
}

void PreferencesWindow::FrameRate120() noexcept
{
    SetFrameRate(120);
}

void PreferencesWindow::FrameRateOff() noexcept
{
    SetFrameRate(0);
}

void PreferencesWindow::ShareLight() noexcept
{
    m_preferences.refineGpuShare = 0.5f;
    Changed();
}

void PreferencesWindow::ShareBalanced() noexcept
{
    m_preferences.refineGpuShare = 0.7f;
    Changed();
}

void PreferencesWindow::ShareMaximum() noexcept
{
    m_preferences.refineGpuShare = 1.0f;
    Changed();
}

void PreferencesWindow::ResetDefaults() noexcept
{
    m_preferences = Preferences{};
    Changed();
}

void PreferencesWindow::Close() noexcept
{
    m_onClose();
}

}  // namespace cyber::editor
