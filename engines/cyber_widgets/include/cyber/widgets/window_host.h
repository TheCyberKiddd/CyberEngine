#pragma once

#include <cyber/application/application.h>
#include <cyber/application/events.h>
#include <cyber/application/window.h>
#include <cyber/platform/time.h>
#include <cyber/widgets/host.h>

namespace cyber::widgets
{

class Context;

// Connects a Context to a native window: cursor, capture, warping, clipboard,
// and timing go to the application layer.
class WindowHost final : public Host
{
public:
    WindowHost(application::Application& application, application::NativeWindow& window) noexcept;

    void SetCursor(CursorShape shape) noexcept override;
    void SetCursorVisible(bool visible) noexcept override;
    void SetMouseCapture(bool captured) noexcept override;
    void WarpCursor(Vec2 position) noexcept override;
    void RequestFrame() noexcept override;
    void RequestClose() noexcept override;
    [[nodiscard]] bool SetClipboardText(memory::StringView text) noexcept override;
    [[nodiscard]] bool GetClipboardText(memory::String& out) noexcept override;
    [[nodiscard]] f64 NowSeconds() const noexcept override;
    [[nodiscard]] f64 DoubleClickSeconds() const noexcept override;
    [[nodiscard]] f64 CaretBlinkSeconds() const noexcept override;

    [[nodiscard]] bool CloseRequested() const noexcept
    {
        return m_closeRequested;
    }

    void ClearCloseRequest() noexcept
    {
        m_closeRequested = false;
    }

private:
    application::Application* m_application;
    application::NativeWindow* m_window;
    platform::Clock m_clock;
    f64 m_doubleClickSeconds;
    f64 m_caretBlinkSeconds;
    bool m_closeRequested = false;
    // The thread that runs the window's loop: requests from it need no wake.
    u64 m_loopThread = 0;
};

// Forwards an input or focus event from the application layer to the context.
// Returns true when the event was an input event the context consumed; window
// management events (resize, paint, DPI, close) are left to the caller.
bool DispatchWindowEvent(Context& context, const application::WindowEvent& event) noexcept;

}  // namespace cyber::widgets
