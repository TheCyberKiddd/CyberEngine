#pragma once

#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/widgets/animation.h>
#include <cyber/widgets/callback.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/event.h>
#include <cyber/widgets/font.h>
#include <cyber/widgets/host.h>
#include <cyber/widgets/theme.h>
#include <cyber/widgets/widget.h>

#include <cmath>
#include <new>
#include <utility>

namespace cyber::widgets
{

// The typeface family the UI uses.
enum class FontStyle : u8
{
    Sans = 0,     // PT Sans (shipped with the engine, loaded privately); Segoe UI if absent
    Handwritten,  // soft, semi-handwritten (Segoe Print)
    System,       // the plain system face (Segoe UI)
};

// The UI runtime for one window: owns the widget tree root, fonts, and theme,
// routes input (hover, focus, implicit mouse capture, popups, relative mouse
// mode), runs animations, tooltips, and deferred actions, and decides when a
// frame is needed. Single-threaded.
class Context
{
public:
    // The range SetInterfaceScale accepts.
    static constexpr f32 kMinInterfaceScale = 0.5f;
    static constexpr f32 kMaxInterfaceScale = 2.0f;

    Context(Host& host, memory::Allocator& allocator, const Theme& theme = Theme::Default()) noexcept;
    ~Context();

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // Creates the fonts for the display's DPI scale. Must succeed before the
    // first frame.
    [[nodiscard]] core::Status<core::Error> Initialize(f32 displayScale) noexcept;
    // The display's DPI scale changed; rebuilds fonts.
    [[nodiscard]] core::Status<core::Error> SetScale(f32 displayScale) noexcept;
    // The user's interface size, multiplied with the display scale (1 = the
    // theme's sizes at 96 DPI). Clamped to [kMinInterfaceScale,
    // kMaxInterfaceScale]; rebuilds fonts and relayouts.
    [[nodiscard]] core::Status<core::Error> SetInterfaceScale(f32 interfaceScale) noexcept;
    [[nodiscard]] f32 InterfaceScale() const noexcept
    {
        return m_interfaceScale;
    }
    [[nodiscard]] core::Status<core::Error> SetFontStyle(FontStyle style) noexcept;
    [[nodiscard]] FontStyle GetFontStyle() const noexcept
    {
        return m_fontStyle;
    }

    // The effective scale: display scale times interface scale.
    [[nodiscard]] f32 Scale() const noexcept
    {
        return m_scale;
    }

    // Converts logical pixels to physical pixels at the current scale, rounded.
    // Positive sizes never round below one pixel.
    [[nodiscard]] f32 Px(f32 logical) const noexcept
    {
        const f32 value = std::round(logical * m_scale);
        return (logical > 0.0f && value < 1.0f) ? 1.0f : value;
    }

    [[nodiscard]] const Theme& GetTheme() const noexcept
    {
        return m_theme;
    }

    [[nodiscard]] const ThemeColors& Colors() const noexcept
    {
        return m_theme.colors;
    }

    [[nodiscard]] const ThemeMetrics& Metrics() const noexcept
    {
        return m_theme.metrics;
    }

    [[nodiscard]] Font& UiFont() noexcept
    {
        return *m_uiFont;
    }

    [[nodiscard]] Font& SmallFont() noexcept
    {
        return *m_smallFont;
    }

    // Semibold UI font for headings, active tabs, and panel titles.
    [[nodiscard]] Font& BoldFont() noexcept
    {
        return *m_boldFont;
    }

    // Switches theme; with `animate`, colors and metrics cross-fade.
    void SetTheme(const Theme& theme, bool animate) noexcept;
    [[nodiscard]] const Theme& TargetTheme() const noexcept
    {
        return m_themeTo;
    }

    [[nodiscard]] memory::Allocator& Allocator() const noexcept
    {
        return *m_allocator;
    }

    [[nodiscard]] Host& GetHost() const noexcept
    {
        return *m_host;
    }

    // ---- Widget lifetime ---------------------------------------------------
    template <typename T, typename... Args>
    [[nodiscard]] T* Create(Args&&... args) noexcept
    {
        void* memory = m_allocator->Allocate(sizeof(T), alignof(T));
        if (memory == nullptr)
        {
            return nullptr;
        }
        return new (memory) T(*this, std::forward<Args>(args)...);
    }

    void Destroy(Widget* widget) noexcept;

    // Takes ownership of the root widget, destroying any previous root.
    void SetRoot(Widget* root) noexcept;
    [[nodiscard]] Widget* Root() const noexcept
    {
        return m_root;
    }

    void SetViewportSize(i32 width, i32 height) noexcept;
    [[nodiscard]] i32 ViewportWidth() const noexcept
    {
        return m_viewportWidth;
    }

    [[nodiscard]] i32 ViewportHeight() const noexcept
    {
        return m_viewportHeight;
    }

    // ---- Input from the host -----------------------------------------------
    void HandleMouseMove(Vec2 position, Modifiers modifiers) noexcept;
    void HandleMouseDown(Vec2 position, MouseButton button, Modifiers modifiers) noexcept;
    void HandleMouseUp(Vec2 position, MouseButton button, Modifiers modifiers) noexcept;
    void HandleMouseWheel(Vec2 position, f32 wheelX, f32 wheelY, Modifiers modifiers) noexcept;
    void HandleMouseLeave() noexcept;
    void HandleKeyDown(Key key, Modifiers modifiers, bool repeat) noexcept;
    void HandleKeyUp(Key key, Modifiers modifiers) noexcept;
    void HandleText(u32 codepoint, Modifiers modifiers) noexcept;
    // The window lost focus: ends drags and releases capture.
    void HandleFocusLost() noexcept;

    // ---- Frame -------------------------------------------------------------
    // Runs deferred actions, animations, tooltips, and caret blinking.
    void Update() noexcept;
    void Layout() noexcept;
    void Paint(DrawList& list) noexcept;
    // Call after presenting; clears the redraw request.
    void FramePresented() noexcept;

    // Requests a frame that redraws the whole window.
    void RequestRedraw() noexcept;
    // Requests a frame that only needs `rect` redrawn (physical pixels). Several
    // requests before a frame merge into their bounding rectangle; any full
    // request wins.
    void RequestRedrawRect(const Rect& rect) noexcept;
    [[nodiscard]] bool NeedsFrame() const noexcept
    {
        return m_dirty;
    }
    // The part of the window the next frame must redraw: the whole viewport
    // unless only rectangles were requested.
    [[nodiscard]] Rect DamageRect() const noexcept;

    [[nodiscard]] bool IsAnimating() const noexcept
    {
        return !m_animations.Empty() || m_relative != nullptr || m_themeTimeline.Running() ||
               m_tooltipFade.Moving();
    }

    // Seconds the host may sleep before calling Update again; negative means
    // "until the next input event".
    [[nodiscard]] f64 SecondsUntilWake() const noexcept;

    // ---- Interaction state -------------------------------------------------
    [[nodiscard]] Widget* Hovered() const noexcept
    {
        return m_hovered;
    }

    [[nodiscard]] Widget* Focused() const noexcept
    {
        return m_focused;
    }

    [[nodiscard]] Widget* Captured() const noexcept
    {
        return m_captured;
    }

    [[nodiscard]] Vec2 MousePosition() const noexcept
    {
        return m_mouse;
    }

    [[nodiscard]] Modifiers CurrentModifiers() const noexcept
    {
        return m_modifiers;
    }

    void SetFocus(Widget* widget) noexcept;
    void ClearFocus() noexcept
    {
        SetFocus(nullptr);
    }

    // Infinite dragging: hides the cursor and keeps it anchored; the widget
    // receives MouseMove events whose `delta` is the motion. Ending restores
    // the cursor where the drag began.
    void BeginRelativeMouse(Widget* widget) noexcept;
    void EndRelativeMouse() noexcept;
    [[nodiscard]] bool IsRelativeMouse() const noexcept
    {
        return m_relative != nullptr;
    }

    // Ticks `widget` every frame until its Tick returns false.
    void StartAnimation(Widget* widget) noexcept;

    // Runs `action` at the start of the next Update, outside event dispatch.
    // When `owner` is destroyed first, the action is dropped.
    void Defer(Widget* owner, Callback<> action) noexcept;

    // Popups are owned by their opener; the context only layers and routes.
    // A click outside every popup closes them all and is consumed.
    void OpenPopup(Widget* popup, Widget* owner) noexcept;
    void ClosePopup(Widget* popup) noexcept;
    void CloseAllPopups() noexcept;
    [[nodiscard]] bool IsPopupOpen(const Widget* popup) const noexcept;
    [[nodiscard]] bool HasPopups() const noexcept
    {
        return m_popupCount > 0;
    }

    [[nodiscard]] bool CaretVisible() const noexcept;
    void ResetCaretBlink() noexcept;

    [[nodiscard]] bool SetClipboardText(memory::StringView text) noexcept
    {
        return m_host->SetClipboardText(text);
    }

    [[nodiscard]] bool GetClipboardText(memory::String& out) noexcept
    {
        return m_host->GetClipboardText(out);
    }

    [[nodiscard]] f64 Now() const noexcept
    {
        return m_host->NowSeconds();
    }

    // Called by ~Widget so the context never holds a dangling pointer.
    void NotifyDestroyed(Widget* widget) noexcept;

private:
    struct PopupEntry
    {
        Widget* popup = nullptr;
        Widget* owner = nullptr;
    };

    struct DeferredAction
    {
        Widget* owner = nullptr;
        Callback<> action;
    };

    [[nodiscard]] Widget* HitTest(Vec2 position) noexcept;
    [[nodiscard]] Widget* PopupAt(Vec2 position) noexcept;
    Widget* Dispatch(Widget* target, const Event& event) noexcept;
    void UpdateHover(Vec2 position) noexcept;
    void UpdateCursor() noexcept;
    void HideTooltip() noexcept;
    void PaintTooltip(DrawList& list) noexcept;
    [[nodiscard]] core::Status<core::Error> CreateFonts() noexcept;
    [[nodiscard]] core::Status<core::Error> ApplyScale() noexcept;
    void DestroyFonts() noexcept;

    static constexpr usize kMaxPopups = 8;

    Host* m_host = nullptr;
    memory::Allocator* m_allocator = nullptr;
    Theme m_theme;
    f32 m_scale = 1.0f;
    f32 m_displayScale = 1.0f;
    f32 m_interfaceScale = 1.0f;
    FontStyle m_fontStyle = FontStyle::Sans;
    Font* m_uiFont = nullptr;
    Font* m_smallFont = nullptr;
    Font* m_boldFont = nullptr;
    Theme m_themeFrom;
    Theme m_themeTo;
    Timeline m_themeTimeline;
    Smoothed m_tooltipFade;

    Widget* m_root = nullptr;
    i32 m_viewportWidth = 0;
    i32 m_viewportHeight = 0;

    Widget* m_hovered = nullptr;
    Widget* m_focused = nullptr;
    Widget* m_captured = nullptr;
    Widget* m_relative = nullptr;
    Vec2 m_relativeAnchor{};
    Vec2 m_mouse{-1.0f, -1.0f};
    Modifiers m_modifiers = Modifiers::None;
    u32 m_buttonsDown = 0;

    MouseButton m_lastClickButton = MouseButton::Left;
    f64 m_lastClickTime = -10.0;
    Vec2 m_lastClickPosition{};
    u8 m_clickCount = 0;

    PopupEntry m_popups[kMaxPopups]{};
    usize m_popupCount = 0;

    memory::DynamicArray<Widget*> m_animations;
    memory::DynamicArray<DeferredAction> m_deferred;
    memory::DynamicArray<DeferredAction> m_deferredRunning;

    f64 m_lastUpdate = 0.0;
    f64 m_hoverStillSince = 0.0;
    bool m_tooltipVisible = false;
    Widget* m_tooltipWidget = nullptr;
    memory::String m_tooltipText;
    Vec2 m_tooltipPosition{};

    f64 m_caretStart = 0.0;
    i64 m_caretPhase = -1;

    bool m_dirty = true;
    // What the next frame redraws: everything, or the union of requested rects.
    bool m_damageFull = true;
    Rect m_damage{};
};

}  // namespace cyber::widgets
