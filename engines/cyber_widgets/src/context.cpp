#include <cyber/widgets/context.h>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace cyber::widgets
{
namespace
{

constexpr f64 kTooltipDelaySeconds = 0.55;

[[nodiscard]] u32 ButtonBit(MouseButton button) noexcept
{
    return 1u << static_cast<u32>(button);
}

}  // namespace

Context::Context(Host& host, memory::Allocator& allocator, const Theme& theme) noexcept
    : m_host(&host), m_allocator(&allocator), m_theme(theme), m_themeFrom(theme), m_themeTo(theme),
      m_animations(allocator),
      m_deferred(allocator), m_deferredRunning(allocator), m_tooltipText(allocator)
{
    m_lastUpdate = host.NowSeconds();
}

Context::~Context()
{
    m_popupCount = 0;
    if (m_root != nullptr)
    {
        Widget* root = m_root;
        m_root = nullptr;
        Destroy(root);
    }
    DestroyFonts();
}

core::Status<core::Error> Context::CreateFonts() noexcept
{
    DestroyFonts();
    void* uiMemory = m_allocator->Allocate(sizeof(Font), alignof(Font));
    void* smallMemory = m_allocator->Allocate(sizeof(Font), alignof(Font));
    void* boldMemory = m_allocator->Allocate(sizeof(Font), alignof(Font));
    if (uiMemory == nullptr || smallMemory == nullptr || boldMemory == nullptr)
    {
        m_allocator->Deallocate(uiMemory);
        m_allocator->Deallocate(smallMemory);
        m_allocator->Deallocate(boldMemory);
        return core::Status<core::Error>::Err(core::Error{core::ErrorCode::Internal, "out of memory creating fonts"});
    }
    m_uiFont = new (uiMemory) Font(*m_allocator);
    m_smallFont = new (smallMemory) Font(*m_allocator);
    m_boldFont = new (boldMemory) Font(*m_allocator);

    // Every list ends with the plain system face, which always exists. PT Sans
    // ships with the engine and is loaded privately by the program.
    static constexpr const char* kSans[] = {"PT Sans", "Segoe UI"};
    static constexpr const char* kHandwritten[] = {"Segoe Print", "Ink Free", "Segoe UI"};
    static constexpr const char* kSystem[] = {"Segoe UI"};
    const char* const* families = kSans;
    usize familyCount = std::size(kSans);
    if (m_fontStyle == FontStyle::Handwritten)
    {
        families = kHandwritten;
        familyCount = std::size(kHandwritten);
    }
    else if (m_fontStyle == FontStyle::System)
    {
        families = kSystem;
        familyCount = std::size(kSystem);
    }
    application::FontDesc desc;
    desc.pixelHeight = std::round(m_theme.metrics.fontSize * m_scale);
    auto status = core::Status<core::Error>::Err(core::Error{core::ErrorCode::NotFound, "no UI font family"});
    for (usize i = 0; i < familyCount; ++i)
    {
        desc.family = families[i];
        desc.exactFamily = i + 1 < familyCount;
        status = m_uiFont->Initialize(desc);
        if (status.IsOk())
        {
            break;
        }
    }
    if (status.IsError())
    {
        return status;
    }
    desc.exactFamily = false;
    desc.pixelHeight = std::round(m_theme.metrics.smallFontSize * m_scale);
    status = m_smallFont->Initialize(desc);
    if (status.IsError())
    {
        return status;
    }
    desc.pixelHeight = std::round(m_theme.metrics.fontSize * m_scale);
    desc.weight = 700;
    return m_boldFont->Initialize(desc);
}

void Context::DestroyFonts() noexcept
{
    if (m_uiFont != nullptr)
    {
        m_uiFont->~Font();
        m_allocator->Deallocate(m_uiFont);
        m_uiFont = nullptr;
    }
    if (m_smallFont != nullptr)
    {
        m_smallFont->~Font();
        m_allocator->Deallocate(m_smallFont);
        m_smallFont = nullptr;
    }
    if (m_boldFont != nullptr)
    {
        m_boldFont->~Font();
        m_allocator->Deallocate(m_boldFont);
        m_boldFont = nullptr;
    }
}

core::Status<core::Error> Context::Initialize(f32 displayScale) noexcept
{
    m_displayScale = displayScale > 0.25f ? displayScale : 1.0f;
    m_scale = m_displayScale * m_interfaceScale;
    return CreateFonts();
}

core::Status<core::Error> Context::SetScale(f32 displayScale) noexcept
{
    if (displayScale <= 0.25f || displayScale == m_displayScale)
    {
        return core::Status<core::Error>::Ok();
    }
    m_displayScale = displayScale;
    return ApplyScale();
}

core::Status<core::Error> Context::SetInterfaceScale(f32 interfaceScale) noexcept
{
    const f32 clamped = std::clamp(interfaceScale, kMinInterfaceScale, kMaxInterfaceScale);
    if (clamped == m_interfaceScale)
    {
        return core::Status<core::Error>::Ok();
    }
    m_interfaceScale = clamped;
    return ApplyScale();
}

core::Status<core::Error> Context::SetFontStyle(FontStyle style) noexcept
{
    if (style == m_fontStyle)
    {
        return core::Status<core::Error>::Ok();
    }
    m_fontStyle = style;
    if (m_uiFont == nullptr)
    {
        return core::Status<core::Error>::Ok();
    }
    RequestRedraw();
    return CreateFonts();
}

core::Status<core::Error> Context::ApplyScale() noexcept
{
    const f32 scale = m_displayScale * m_interfaceScale;
    if (scale == m_scale)
    {
        return core::Status<core::Error>::Ok();
    }
    m_scale = scale;
    // Popups were placed for the old size.
    CloseAllPopups();
    RequestRedraw();
    return m_uiFont != nullptr ? CreateFonts() : core::Status<core::Error>::Ok();
}

void Context::SetTheme(const Theme& theme, bool animate) noexcept
{
    m_themeFrom = m_theme;
    m_themeTo = theme;
    if (animate)
    {
        m_themeTimeline.Start(0.45f);
    }
    else
    {
        m_themeTimeline.progress = 1.0f;
        m_theme = theme;
    }
    RequestRedraw();
}

void Context::Destroy(Widget* widget) noexcept
{
    if (widget == nullptr)
    {
        return;
    }
    widget->~Widget();
    m_allocator->Deallocate(widget);
}

void Context::SetRoot(Widget* root) noexcept
{
    if (m_root != nullptr)
    {
        Widget* old = m_root;
        m_root = nullptr;
        Destroy(old);
    }
    m_root = root;
    RequestRedraw();
}

void Context::SetViewportSize(i32 width, i32 height) noexcept
{
    if (width != m_viewportWidth || height != m_viewportHeight)
    {
        m_viewportWidth = width;
        m_viewportHeight = height;
        CloseAllPopups();
        RequestRedraw();
    }
}

// ---------------------------------------------------------------------------
// Routing
// ---------------------------------------------------------------------------

Widget* Context::PopupAt(Vec2 position) noexcept
{
    for (usize i = m_popupCount; i > 0; --i)
    {
        Widget* popup = m_popups[i - 1].popup;
        if (popup->Bounds().Contains(position))
        {
            return popup;
        }
    }
    return nullptr;
}

Widget* Context::HitTest(Vec2 position) noexcept
{
    if (Widget* popup = PopupAt(position))
    {
        Widget* hit = popup->HitTest(position);
        return hit != nullptr ? hit : popup;
    }
    if (m_popupCount > 0)
    {
        // The widget that opened the first popup still receives the pointer
        // (a menu bar switches menus as the pointer moves across titles).
        Widget* owner = m_popups[0].owner;
        if (owner != nullptr && owner->Bounds().Contains(position))
        {
            return owner->HitTest(position);
        }
        return nullptr;
    }
    return m_root != nullptr ? m_root->HitTest(position) : nullptr;
}

Widget* Context::Dispatch(Widget* target, const Event& event) noexcept
{
    for (Widget* widget = target; widget != nullptr; widget = widget->Parent())
    {
        if (widget->IsEnabled() && widget->OnEvent(event))
        {
            return widget;
        }
    }
    return nullptr;
}

void Context::UpdateHover(Vec2 position) noexcept
{
    Widget* hit = HitTest(position);
    if (hit == m_hovered)
    {
        return;
    }
    Widget* previous = m_hovered;
    m_hovered = hit;
    Event event;
    event.position = position;
    event.modifiers = m_modifiers;
    if (previous != nullptr)
    {
        event.type = EventType::MouseLeave;
        previous->OnEvent(event);
        previous->NotifyHoverChanged();
    }
    if (m_hovered != nullptr)
    {
        event.type = EventType::MouseEnter;
        m_hovered->OnEvent(event);
        m_hovered->NotifyHoverChanged();
    }
    HideTooltip();
    RequestRedraw();
}

void Context::UpdateCursor() noexcept
{
    Widget* widget = m_captured != nullptr ? m_captured : m_hovered;
    m_host->SetCursor(widget != nullptr ? widget->CursorAt(m_mouse) : CursorShape::Arrow);
}

void Context::HandleMouseMove(Vec2 position, Modifiers modifiers) noexcept
{
    m_modifiers = modifiers;
    if (m_relative != nullptr)
    {
        const Vec2 delta{position.x - m_relativeAnchor.x, position.y - m_relativeAnchor.y};
        if (delta.x == 0.0f && delta.y == 0.0f)
        {
            return;
        }
        Event event;
        event.type = EventType::MouseMove;
        event.position = m_relativeAnchor;
        event.delta = delta;
        event.modifiers = modifiers;
        m_relative->OnEvent(event);
        if (m_relative != nullptr)
        {
            m_host->WarpCursor(m_relativeAnchor);
        }
        return;
    }

    const Vec2 delta{position.x - m_mouse.x, position.y - m_mouse.y};
    m_mouse = position;
    if (m_captured == nullptr)
    {
        UpdateHover(position);
    }

    Event event;
    event.type = EventType::MouseMove;
    event.position = position;
    event.delta = delta;
    event.modifiers = modifiers;
    Widget* target = m_captured != nullptr ? m_captured : m_hovered;
    if (target != nullptr)
    {
        target->OnEvent(event);
    }

    UpdateCursor();
    m_hoverStillSince = Now();
    if (m_tooltipVisible)
    {
        HideTooltip();
    }
}

void Context::HandleMouseDown(Vec2 position, MouseButton button, Modifiers modifiers) noexcept
{
    m_modifiers = modifiers;
    m_mouse = position;
    const bool firstButton = m_buttonsDown == 0;
    m_buttonsDown |= ButtonBit(button);
    HideTooltip();

    Event event;
    event.type = EventType::MouseDown;
    event.position = position;
    event.button = button;
    event.modifiers = modifiers;

    if (m_relative != nullptr)
    {
        m_relative->OnEvent(event);
        return;
    }
    if (!firstButton && m_captured != nullptr)
    {
        m_captured->OnEvent(event);
        return;
    }

    if (m_popupCount > 0 && PopupAt(position) == nullptr)
    {
        CloseAllPopups();
        m_buttonsDown &= ~ButtonBit(button);
        UpdateHover(position);
        return;
    }

    Widget* hit = HitTest(position);
    if (m_focused != nullptr && (hit == nullptr || !m_focused->IsAncestorOf(hit)))
    {
        ClearFocus();
        hit = HitTest(position);
    }

    const f64 now = Now();
    const f32 dx = position.x - m_lastClickPosition.x;
    const f32 dy = position.y - m_lastClickPosition.y;
    const f32 slop = Px(4.0f);
    if (button == m_lastClickButton && now - m_lastClickTime <= m_host->DoubleClickSeconds() &&
        dx * dx + dy * dy <= slop * slop)
    {
        m_clickCount = static_cast<u8>(std::min<u32>(m_clickCount + 1u, 3u));
    }
    else
    {
        m_clickCount = 1;
    }
    m_lastClickButton = button;
    m_lastClickTime = now;
    m_lastClickPosition = position;
    event.clickCount = m_clickCount;

    Widget* handler = Dispatch(hit, event);
    if (handler != nullptr)
    {
        m_captured = handler;
        m_host->SetMouseCapture(true);
    }
    UpdateCursor();
    RequestRedraw();
}

void Context::HandleMouseUp(Vec2 position, MouseButton button, Modifiers modifiers) noexcept
{
    m_modifiers = modifiers;
    m_buttonsDown &= ~ButtonBit(button);

    Event event;
    event.type = EventType::MouseUp;
    event.position = m_relative != nullptr ? m_relativeAnchor : position;
    event.button = button;
    event.modifiers = modifiers;

    if (m_relative != nullptr)
    {
        m_relative->OnEvent(event);
    }
    else if (m_captured != nullptr)
    {
        m_mouse = position;
        m_captured->OnEvent(event);
    }
    else
    {
        m_mouse = position;
        Dispatch(HitTest(position), event);
    }

    if (m_buttonsDown == 0 && m_captured != nullptr)
    {
        m_captured->NotifyHoverChanged();
        m_captured = nullptr;
        m_host->SetMouseCapture(false);
        if (m_relative == nullptr)
        {
            UpdateHover(m_mouse);
        }
    }
    UpdateCursor();
    RequestRedraw();
}

void Context::HandleMouseWheel(Vec2 position, f32 wheelX, f32 wheelY, Modifiers modifiers) noexcept
{
    m_modifiers = modifiers;
    if (m_relative != nullptr)
    {
        // An infinite drag owns the wheel too (a fly camera sets its speed with it).
        Event event;
        event.type = EventType::MouseWheel;
        event.position = m_relativeAnchor;
        event.wheelX = wheelX;
        event.wheelY = wheelY;
        event.modifiers = modifiers;
        m_relative->OnEvent(event);
        return;
    }
    if (m_captured != nullptr)
    {
        return;
    }
    HideTooltip();
    Event event;
    event.type = EventType::MouseWheel;
    event.position = position;
    event.wheelX = wheelX;
    event.wheelY = wheelY;
    event.modifiers = modifiers;
    Dispatch(HitTest(position), event);
}

void Context::HandleMouseLeave() noexcept
{
    if (m_captured != nullptr || m_relative != nullptr)
    {
        return;
    }
    m_mouse = Vec2{-1.0f, -1.0f};
    if (m_hovered != nullptr)
    {
        Event event;
        event.type = EventType::MouseLeave;
        Widget* previous = m_hovered;
        m_hovered = nullptr;
        previous->OnEvent(event);
        RequestRedraw();
    }
    HideTooltip();
}

void Context::HandleKeyDown(Key key, Modifiers modifiers, bool repeat) noexcept
{
    m_modifiers = modifiers;
    HideTooltip();
    Event event;
    event.type = EventType::KeyDown;
    event.key = key;
    event.modifiers = modifiers;
    event.repeat = repeat;
    event.position = m_mouse;

    if (m_relative != nullptr && m_relative->OnEvent(event))
    {
        return;
    }
    if (m_captured != nullptr && m_captured->OnEvent(event))
    {
        return;
    }
    if (m_popupCount > 0)
    {
        Widget* top = m_popups[m_popupCount - 1].popup;
        if (!top->OnEvent(event) && key == Key::Escape)
        {
            ClosePopup(top);
        }
        return;
    }
    if (m_focused != nullptr && Dispatch(m_focused, event) != nullptr)
    {
        return;
    }
    if (m_focused == nullptr && m_root != nullptr)
    {
        Dispatch(m_root, event);
    }
}

void Context::HandleKeyUp(Key key, Modifiers modifiers) noexcept
{
    m_modifiers = modifiers;
    Event event;
    event.type = EventType::KeyUp;
    event.key = key;
    event.modifiers = modifiers;
    event.position = m_mouse;
    if (m_relative != nullptr)
    {
        m_relative->OnEvent(event);
        return;
    }
    Widget* target = m_focused != nullptr ? m_focused : m_root;
    if (target != nullptr)
    {
        Dispatch(target, event);
    }
}

void Context::HandleText(u32 codepoint, Modifiers modifiers) noexcept
{
    Event event;
    event.type = EventType::Text;
    event.codepoint = codepoint;
    event.modifiers = modifiers;
    if (m_popupCount > 0)
    {
        m_popups[m_popupCount - 1].popup->OnEvent(event);
        return;
    }
    if (m_focused != nullptr)
    {
        Dispatch(m_focused, event);
    }
}

void Context::HandleFocusLost() noexcept
{
    if (m_captured != nullptr || m_relative != nullptr)
    {
        Event event;
        event.type = EventType::MouseUp;
        event.position = m_relative != nullptr ? m_relativeAnchor : m_mouse;
        Widget* target = m_relative != nullptr ? m_relative : m_captured;
        target->OnEvent(event);
    }
    if (m_relative != nullptr)
    {
        EndRelativeMouse();
    }
    if (m_captured != nullptr)
    {
        m_captured = nullptr;
        m_host->SetMouseCapture(false);
    }
    m_buttonsDown = 0;
    m_modifiers = Modifiers::None;
    HideTooltip();
    RequestRedraw();
}

// ---------------------------------------------------------------------------
// Focus, relative mouse, animation, deferral, popups
// ---------------------------------------------------------------------------

void Context::SetFocus(Widget* widget) noexcept
{
    if (m_focused == widget)
    {
        return;
    }
    Widget* previous = m_focused;
    m_focused = widget;
    Event event;
    event.position = m_mouse;
    if (previous != nullptr)
    {
        event.type = EventType::FocusOut;
        previous->OnEvent(event);
    }
    if (m_focused != nullptr && m_focused == widget)
    {
        event.type = EventType::FocusIn;
        m_focused->OnEvent(event);
    }
    ResetCaretBlink();
    RequestRedraw();
}

void Context::BeginRelativeMouse(Widget* widget) noexcept
{
    if (widget == nullptr || m_relative != nullptr)
    {
        return;
    }
    m_relative = widget;
    m_relativeAnchor = m_mouse;
    m_host->SetCursorVisible(false);
    HideTooltip();
}

void Context::EndRelativeMouse() noexcept
{
    if (m_relative == nullptr)
    {
        return;
    }
    m_relative = nullptr;
    m_host->WarpCursor(m_relativeAnchor);
    m_host->SetCursorVisible(true);
    m_mouse = m_relativeAnchor;
    RequestRedraw();
}

void Context::StartAnimation(Widget* widget) noexcept
{
    for (usize i = 0; i < m_animations.Size(); ++i)
    {
        if (m_animations[i] == widget)
        {
            return;
        }
    }
    (void)m_animations.TryPushBack(widget);
    RequestRedraw();
}

void Context::Defer(Widget* owner, Callback<> action) noexcept
{
    if (action)
    {
        (void)m_deferred.TryPushBack(DeferredAction{owner, action});
        RequestRedraw();
    }
}

void Context::OpenPopup(Widget* popup, Widget* owner) noexcept
{
    if (popup == nullptr || IsPopupOpen(popup) || m_popupCount >= kMaxPopups)
    {
        return;
    }
    m_popups[m_popupCount++] = PopupEntry{popup, owner};
    HideTooltip();
    UpdateHover(m_mouse);
    RequestRedraw();
}

void Context::ClosePopup(Widget* popup) noexcept
{
    for (usize i = 0; i < m_popupCount; ++i)
    {
        if (m_popups[i].popup == popup)
        {
            // Closing a popup also closes the popups stacked above it.
            m_popupCount = i;
            if (m_hovered != nullptr && m_popupCount == 0)
            {
                m_hovered = nullptr;
            }
            UpdateHover(m_mouse);
            RequestRedraw();
            return;
        }
    }
}

void Context::CloseAllPopups() noexcept
{
    if (m_popupCount == 0)
    {
        return;
    }
    ClosePopup(m_popups[0].popup);
}

bool Context::IsPopupOpen(const Widget* popup) const noexcept
{
    for (usize i = 0; i < m_popupCount; ++i)
    {
        if (m_popups[i].popup == popup)
        {
            return true;
        }
    }
    return false;
}

bool Context::CaretVisible() const noexcept
{
    const f64 blink = m_host->CaretBlinkSeconds();
    if (blink <= 0.0)
    {
        return true;
    }
    const f64 elapsed = Now() - m_caretStart;
    return static_cast<i64>(std::floor(elapsed / blink)) % 2 == 0;
}

void Context::ResetCaretBlink() noexcept
{
    m_caretStart = Now();
    m_caretPhase = 0;
}

void Context::NotifyDestroyed(Widget* widget) noexcept
{
    if (m_hovered == widget)
    {
        m_hovered = nullptr;
    }
    if (m_focused == widget)
    {
        m_focused = nullptr;
    }
    if (m_captured == widget)
    {
        m_captured = nullptr;
        m_host->SetMouseCapture(false);
    }
    if (m_relative == widget)
    {
        EndRelativeMouse();
    }
    if (m_tooltipWidget == widget)
    {
        HideTooltip();
    }
    for (usize i = m_animations.Size(); i > 0; --i)
    {
        if (m_animations[i - 1] == widget)
        {
            m_animations[i - 1] = m_animations.Back();
            m_animations.PopBack();
        }
    }
    for (usize i = 0; i < m_deferred.Size(); ++i)
    {
        if (m_deferred[i].owner == widget)
        {
            m_deferred[i].action = Callback<>();
        }
    }
    for (usize i = 0; i < m_deferredRunning.Size(); ++i)
    {
        if (m_deferredRunning[i].owner == widget)
        {
            m_deferredRunning[i].action = Callback<>();
        }
    }
    for (usize i = 0; i < m_popupCount; ++i)
    {
        if (m_popups[i].popup == widget || m_popups[i].owner == widget)
        {
            m_popupCount = i;
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void Context::RequestRedraw() noexcept
{
    m_damageFull = true;
    if (!m_dirty)
    {
        m_dirty = true;
        m_host->RequestFrame();
    }
}

void Context::RequestRedrawRect(const Rect& rect) noexcept
{
    if (rect.w <= 0.0f || rect.h <= 0.0f)
    {
        return;
    }
    if (!m_dirty)
    {
        m_dirty = true;
        m_damageFull = false;
        m_damage = rect;
        m_host->RequestFrame();
        return;
    }
    if (!m_damageFull)
    {
        const f32 x0 = std::min(m_damage.x, rect.x);
        const f32 y0 = std::min(m_damage.y, rect.y);
        const f32 x1 = std::max(m_damage.Right(), rect.Right());
        const f32 y1 = std::max(m_damage.Bottom(), rect.Bottom());
        m_damage = Rect{x0, y0, x1 - x0, y1 - y0};
    }
}

Rect Context::DamageRect() const noexcept
{
    const Rect viewport{0.0f, 0.0f, static_cast<f32>(m_viewportWidth), static_cast<f32>(m_viewportHeight)};
    if (m_damageFull)
    {
        return viewport;
    }
    // Whole pixels, grown by one so anti-aliased edges are repainted too, and
    // kept inside the window.
    const f32 x0 = std::max(0.0f, std::floor(m_damage.x) - 1.0f);
    const f32 y0 = std::max(0.0f, std::floor(m_damage.y) - 1.0f);
    const f32 x1 = std::min(viewport.w, std::ceil(m_damage.Right()) + 1.0f);
    const f32 y1 = std::min(viewport.h, std::ceil(m_damage.Bottom()) + 1.0f);
    return Rect{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}

void Context::HideTooltip() noexcept
{
    m_hoverStillSince = Now();
    if (m_tooltipVisible)
    {
        m_tooltipVisible = false;
        m_tooltipWidget = nullptr;
        RequestRedraw();
    }
}

void Context::Update() noexcept
{
    const f64 now = Now();
    f64 delta = now - m_lastUpdate;
    delta = delta < 0.0 ? 0.0 : (delta > 0.1 ? 0.1 : delta);
    m_lastUpdate = now;

    // Deferred actions may defer further actions; those run next Update.
    if (!m_deferred.Empty())
    {
        m_deferredRunning.Clear();
        for (usize i = 0; i < m_deferred.Size(); ++i)
        {
            (void)m_deferredRunning.TryPushBack(m_deferred[i]);
        }
        m_deferred.Clear();
        for (usize i = 0; i < m_deferredRunning.Size(); ++i)
        {
            const Callback<> action = m_deferredRunning[i].action;
            action();
        }
        m_deferredRunning.Clear();
        RequestRedraw();
    }

    if (!m_animations.Empty())
    {
        for (usize i = m_animations.Size(); i > 0; --i)
        {
            if (i - 1 >= m_animations.Size())
            {
                continue;
            }
            Widget* widget = m_animations[i - 1];
            if (!widget->Tick(delta))
            {
                for (usize j = 0; j < m_animations.Size(); ++j)
                {
                    if (m_animations[j] == widget)
                    {
                        m_animations[j] = m_animations.Back();
                        m_animations.PopBack();
                        break;
                    }
                }
            }
        }
        // Widgets request a redraw from Tick when their appearance changed. An
        // animation that only waits (a viewport polling its renderer) must not
        // cost a full repaint every tick.
    }

    if (m_themeTimeline.Running())
    {
        m_themeTimeline.Tick(delta);
        m_theme = Theme::Lerp(m_themeFrom, m_themeTo, EaseInOutCubic(m_themeTimeline.progress));
        if (!m_themeTimeline.Running() && m_uiFont != nullptr &&
            std::round(m_theme.metrics.fontSize * m_scale) != m_uiFont->PixelHeight())
        {
            (void)CreateFonts();
        }
        RequestRedraw();
    }
    if (m_tooltipFade.Moving())
    {
        m_tooltipFade.Tick(delta, 16.0f);
        RequestRedraw();
    }

    if (!m_tooltipVisible && m_hovered != nullptr && m_buttonsDown == 0 && m_relative == nullptr &&
        now - m_hoverStillSince >= kTooltipDelaySeconds)
    {
        const memory::StringView text = m_hovered->TooltipText();
        if (!text.Empty() && m_tooltipText.TryAssign(text))
        {
            m_tooltipVisible = true;
            m_tooltipFade.value = 0.0f;
            m_tooltipFade.target = 1.0f;
            m_tooltipWidget = m_hovered;
            m_tooltipPosition = m_mouse;
            RequestRedraw();
        }
    }

    if (m_focused != nullptr && m_focused->WantsCaret())
    {
        const f64 blink = m_host->CaretBlinkSeconds();
        if (blink > 0.0)
        {
            const i64 phase = static_cast<i64>(std::floor((now - m_caretStart) / blink));
            if (phase != m_caretPhase)
            {
                m_caretPhase = phase;
                RequestRedraw();
            }
        }
    }
}

f64 Context::SecondsUntilWake() const noexcept
{
    if (m_dirty || IsAnimating() || !m_deferred.Empty())
    {
        return 0.0;
    }
    f64 wake = -1.0;
    const f64 now = Now();
    if (!m_tooltipVisible && m_hovered != nullptr && !m_hovered->TooltipText().Empty() && m_buttonsDown == 0)
    {
        wake = std::max(0.0, kTooltipDelaySeconds - (now - m_hoverStillSince));
    }
    if (m_focused != nullptr && m_focused->WantsCaret())
    {
        const f64 blink = m_host->CaretBlinkSeconds();
        if (blink > 0.0)
        {
            const f64 elapsed = now - m_caretStart;
            const f64 next = (std::floor(elapsed / blink) + 1.0) * blink - elapsed;
            wake = wake < 0.0 ? next : std::min(wake, next);
        }
    }
    return wake;
}

void Context::Layout() noexcept
{
    const Rect viewport{0.0f, 0.0f, static_cast<f32>(m_viewportWidth), static_cast<f32>(m_viewportHeight)};
    if (m_root != nullptr)
    {
        m_root->Arrange(viewport);
    }
    for (usize i = 0; i < m_popupCount; ++i)
    {
        Widget* popup = m_popups[i].popup;
        Rect bounds = popup->Bounds();
        bounds.x = std::clamp(bounds.x, 0.0f, std::max(0.0f, viewport.w - bounds.w));
        bounds.y = std::clamp(bounds.y, 0.0f, std::max(0.0f, viewport.h - bounds.h));
        popup->Arrange(bounds);
    }
}

void Context::PaintTooltip(DrawList& list) noexcept
{
    Font& font = SmallFont();
    const f32 padding = Px(7.0f);
    const f32 width = std::ceil(font.MeasureText(m_tooltipText.View())) + padding * 2.0f;
    const f32 height = Px(24.0f);
    Rect box{m_tooltipPosition.x + Px(4.0f), m_tooltipPosition.y + Px(20.0f), width, height};
    box.x = std::clamp(box.x, 0.0f, std::max(0.0f, static_cast<f32>(m_viewportWidth) - box.w));
    if (box.Bottom() > static_cast<f32>(m_viewportHeight))
    {
        box.y = m_tooltipPosition.y - Px(8.0f) - box.h;
    }
    const f32 fade = EaseOutCubic(m_tooltipFade.value);
    box.y += std::round((1.0f - fade) * Px(4.0f));
    const CornerRadii radii = CornerRadii::All(Px(6.0f));
    list.PushOpacity(fade);
    list.FillShadow(Rect{box.x, box.y + Px(2.0f), box.w, box.h}, Px(6.0f), Px(10.0f), Colors().shadow);
    list.FillRoundRect(box, radii, Colors().tooltipBackground);
    list.StrokeRoundRect(box, radii, 1.0f, Colors().tooltipOutline);
    font.DrawTextInRect(list, box.Inset(padding, 0.0f, padding, 0.0f), m_tooltipText.View(), Colors().text);
    list.PopOpacity();
}

void Context::Paint(DrawList& list) noexcept
{
    if (m_root != nullptr)
    {
        m_root->Paint(list);
    }
    for (usize i = 0; i < m_popupCount; ++i)
    {
        m_popups[i].popup->Paint(list);
    }
    if (m_tooltipVisible)
    {
        PaintTooltip(list);
    }
}

void Context::FramePresented() noexcept
{
    m_dirty = false;
    m_damageFull = false;
    m_damage = Rect{};
}

}  // namespace cyber::widgets
