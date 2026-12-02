#pragma once

#include <cyber/editor/preferences.h>
#include <cyber/widgets/animation.h>
#include <cyber/widgets/callback.h>
#include <cyber/widgets/containers.h>
#include <cyber/widgets/controls.h>
#include <cyber/widgets/fields.h>
#include <cyber/widgets/widget.h>

namespace cyber::editor
{

// The Preferences window: a modal card over the editor with category tabs
// (Interface, Viewport, Save) and the settings of the chosen category. It edits a
// Preferences in place and reports every change; the shell applies and saves.
class PreferencesWindow final : public widgets::Widget
{
public:
    PreferencesWindow(widgets::Context& context, Preferences& preferences, widgets::Callback<> onChanged,
                      widgets::Callback<> onClose) noexcept;

    [[nodiscard]] widgets::Widget* HitTest(widgets::Vec2 point) noexcept override;
    void Paint(widgets::DrawList& list) noexcept override;
    bool OnEvent(const widgets::Event& event) noexcept override;
    bool Tick(widgets::f64 deltaSeconds) noexcept override;

    // Refreshes the controls after the preferences changed elsewhere.
    void Refresh() noexcept;

protected:
    void OnArrange() noexcept override;

private:
    enum class Category : u8
    {
        Interface = 0,
        Viewport,
        Save,
    };

    [[nodiscard]] widgets::Rect CardRect() const noexcept;
    void Rebuild() noexcept;
    void BuildInterface(widgets::Stack& column) noexcept;
    void BuildViewport(widgets::Stack& column) noexcept;
    void BuildSave(widgets::Stack& column) noexcept;
    [[nodiscard]] widgets::Button* Dropdown(const char* text) noexcept;
    void AddRow(widgets::Panel& panel, const char* label, widgets::Control* field) noexcept;
    void UpdateLabels() noexcept;
    void Changed() noexcept;

    void OnCategory(usize index) noexcept;
    void OnScaleEdited(f32 value) noexcept;
    void SetSize(InterfaceSize size) noexcept;
    void SizeCompact() noexcept;
    void SizeSmall() noexcept;
    void SizeMedium() noexcept;
    void SizeLarge() noexcept;
    void ThemeEmber() noexcept;
    void ThemeClassic() noexcept;
    void FontPtSans() noexcept;
    void FontHandwritten() noexcept;
    void FontSystem() noexcept;
    void SetQuality(render_bridge::Quality quality) noexcept;
    void QualityAuto() noexcept;
    void QualityLow() noexcept;
    void QualityMedium() noexcept;
    void QualityHigh() noexcept;
    void QualityEpic() noexcept;
    void QualityCinematic() noexcept;
    void SetFrameRate(u32 rate) noexcept;
    void FrameRate30() noexcept;
    void FrameRate60() noexcept;
    void FrameRate120() noexcept;
    void FrameRateOff() noexcept;
    void ShareLight() noexcept;
    void ShareBalanced() noexcept;
    void ShareMaximum() noexcept;
    void OnAutoSaveToggled(bool value) noexcept;
    void SetAutoSaveMinutes(u32 minutes) noexcept;
    void AutoSave1() noexcept;
    void AutoSave2() noexcept;
    void AutoSave5() noexcept;
    void AutoSave10() noexcept;
    void AutoSave15() noexcept;
    void AutoSave30() noexcept;
    void ResetDefaults() noexcept;
    void Close() noexcept;

    Preferences& m_preferences;
    widgets::Callback<> m_onChanged;
    widgets::Callback<> m_onClose;
    Category m_category = Category::Interface;
    widgets::TabBar* m_tabs = nullptr;
    widgets::Button* m_close = nullptr;
    widgets::Button* m_reset = nullptr;
    widgets::ScrollView* m_scroll = nullptr;
    widgets::Button* m_sizeButton = nullptr;
    widgets::Button* m_themeButton = nullptr;
    widgets::Button* m_fontButton = nullptr;
    widgets::Button* m_qualityButton = nullptr;
    widgets::Button* m_frameRateButton = nullptr;
    widgets::Button* m_shareButton = nullptr;
    widgets::Button* m_autoSaveButton = nullptr;
    widgets::Timeline m_open;
};

}  // namespace cyber::editor
