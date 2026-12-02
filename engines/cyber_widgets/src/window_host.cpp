#include <cyber/application/clipboard.h>
#include <cyber/widgets/context.h>
#include <cyber/widgets/window_host.h>

#include <cyber/platform/thread.h>

namespace cyber::widgets
{

WindowHost::WindowHost(application::Application& application, application::NativeWindow& window) noexcept
    : m_application(&application), m_window(&window), m_doubleClickSeconds(application.DoubleClickSeconds()),
      m_caretBlinkSeconds(application.CaretBlinkSeconds()), m_loopThread(platform::Thread::CurrentThreadId())
{
}

void WindowHost::SetCursor(CursorShape shape) noexcept
{
    m_window->SetCursor(shape);
}

void WindowHost::SetCursorVisible(bool visible) noexcept
{
    m_window->SetCursorVisible(visible);
}

void WindowHost::SetMouseCapture(bool captured) noexcept
{
    if (captured)
    {
        m_window->CaptureMouse();
    }
    else
    {
        m_window->ReleaseMouse();
    }
}

void WindowHost::WarpCursor(Vec2 position) noexcept
{
    m_window->SetCursorPosition(position.x, position.y);
}

void WindowHost::RequestFrame() noexcept
{
    // The loop checks for a needed frame after every message and update, so a
    // request from its own thread needs no wake. Posting one anyway made every
    // wait return at once and the loop redraw hundreds of times a second.
    if (platform::Thread::CurrentThreadId() != m_loopThread)
    {
        m_application->Wake();
    }
}

void WindowHost::RequestClose() noexcept
{
    m_closeRequested = true;
    m_application->Wake();
}

bool WindowHost::SetClipboardText(memory::StringView text) noexcept
{
    return application::SetClipboardText(text);
}

bool WindowHost::GetClipboardText(memory::String& out) noexcept
{
    return application::GetClipboardText(out);
}

f64 WindowHost::NowSeconds() const noexcept
{
    return m_clock.Seconds();
}

f64 WindowHost::DoubleClickSeconds() const noexcept
{
    return m_doubleClickSeconds;
}

f64 WindowHost::CaretBlinkSeconds() const noexcept
{
    return m_caretBlinkSeconds;
}

bool DispatchWindowEvent(Context& context, const application::WindowEvent& event) noexcept
{
    using application::WindowEventType;
    const Vec2 position{event.x, event.y};
    switch (event.type)
    {
    case WindowEventType::MouseMove:
        context.HandleMouseMove(position, event.modifiers);
        return true;
    case WindowEventType::MouseDown:
        context.HandleMouseDown(position, event.button, event.modifiers);
        return true;
    case WindowEventType::MouseUp:
        context.HandleMouseUp(position, event.button, event.modifiers);
        return true;
    case WindowEventType::MouseWheel:
        context.HandleMouseWheel(position, event.wheelX, event.wheelY, event.modifiers);
        return true;
    case WindowEventType::MouseLeave:
        context.HandleMouseLeave();
        return true;
    case WindowEventType::KeyDown:
        context.HandleKeyDown(event.key, event.modifiers, event.repeat);
        return true;
    case WindowEventType::KeyUp:
        context.HandleKeyUp(event.key, event.modifiers);
        return true;
    case WindowEventType::Text:
        context.HandleText(event.codepoint, event.modifiers);
        return true;
    case WindowEventType::FocusLost:
        context.HandleFocusLost();
        return true;
    default:
        return false;
    }
}

}  // namespace cyber::widgets
