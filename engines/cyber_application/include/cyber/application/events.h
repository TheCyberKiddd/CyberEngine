#pragma once

#include <cyber/application/input.h>
#include <cyber/application/types.h>

namespace cyber::application
{

class NativeWindow;

enum class WindowEventType : u8
{
    None = 0,
    // The user asked to close the window (title-bar button, Alt+F4). The window
    // stays open until NativeWindow::Close is called.
    CloseRequested,
    // Client size changed. Delivered during a modal resize, so the host can
    // render immediately and the window repaints live.
    Resized,
    DpiChanged,
    FocusGained,
    FocusLost,
    Minimized,
    Restored,
    // The OS needs the client area repainted.
    Paint,
    MouseMove,
    MouseDown,
    MouseUp,
    MouseWheel,
    MouseLeave,
    KeyDown,
    KeyUp,
    // One Unicode code point of entered text. Control characters are not sent.
    Text,
};

// One window event. Mouse coordinates are physical pixels in the client area.
// Fields not relevant to the event type are zero.
struct WindowEvent
{
    WindowEventType type = WindowEventType::None;
    Modifiers modifiers = Modifiers::None;
    MouseButton button = MouseButton::Left;
    Key key = Key::Unknown;
    bool repeat = false;
    f32 x = 0.0f;
    f32 y = 0.0f;
    // Wheel movement in notches; positive is away from the user / to the right.
    f32 wheelX = 0.0f;
    f32 wheelY = 0.0f;
    i32 width = 0;
    i32 height = 0;
    f32 dpiScale = 1.0f;
    u32 codepoint = 0;
};

// Receives a window's events synchronously from the OS message handler.
// Implementations must not destroy the window from inside OnWindowEvent.
class WindowEventHandler
{
public:
    virtual void OnWindowEvent(NativeWindow& window, const WindowEvent& event) noexcept = 0;

protected:
    WindowEventHandler() = default;
    ~WindowEventHandler() = default;
    WindowEventHandler(const WindowEventHandler&) = default;
    WindowEventHandler& operator=(const WindowEventHandler&) = default;
};

}  // namespace cyber::application
