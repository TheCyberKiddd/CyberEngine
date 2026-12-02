#pragma once

#include <cyber/memory/allocator.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

// Everything the UI needs from the outside world. Implemented by WindowHost
// for a native window and by OffscreenHost for tests and captures.
class Host
{
public:
    virtual void SetCursor(CursorShape shape) noexcept = 0;
    virtual void SetCursorVisible(bool visible) noexcept = 0;
    virtual void SetMouseCapture(bool captured) noexcept = 0;
    virtual void WarpCursor(Vec2 position) noexcept = 0;
    // Wakes the host loop so it produces a frame soon.
    virtual void RequestFrame() noexcept = 0;
    virtual void RequestClose() noexcept = 0;
    [[nodiscard]] virtual bool SetClipboardText(memory::StringView text) noexcept = 0;
    [[nodiscard]] virtual bool GetClipboardText(memory::String& out) noexcept = 0;
    [[nodiscard]] virtual f64 NowSeconds() const noexcept = 0;
    [[nodiscard]] virtual f64 DoubleClickSeconds() const noexcept = 0;
    [[nodiscard]] virtual f64 CaretBlinkSeconds() const noexcept = 0;

protected:
    Host() = default;
    ~Host() = default;
    Host(const Host&) = default;
    Host& operator=(const Host&) = default;
};

// A host with no window: a manual clock, an in-memory clipboard, and recorded
// cursor state. Drives the kit headless in tests and captures.
class OffscreenHost final : public Host
{
public:
    explicit OffscreenHost(memory::Allocator& allocator) noexcept : m_clipboard(allocator) {}

    void SetCursor(CursorShape shape) noexcept override
    {
        cursor = shape;
    }

    void SetCursorVisible(bool visible) noexcept override
    {
        cursorVisible = visible;
    }

    void SetMouseCapture(bool captured) noexcept override
    {
        mouseCaptured = captured;
    }

    void WarpCursor(Vec2 position) noexcept override
    {
        lastWarp = position;
        ++warpCount;
    }

    void RequestFrame() noexcept override
    {
        ++frameRequests;
    }

    void RequestClose() noexcept override
    {
        closeRequested = true;
    }

    [[nodiscard]] bool SetClipboardText(memory::StringView text) noexcept override
    {
        return m_clipboard.TryAssign(text);
    }

    [[nodiscard]] bool GetClipboardText(memory::String& out) noexcept override
    {
        return out.TryAppend(m_clipboard.View());
    }

    [[nodiscard]] f64 NowSeconds() const noexcept override
    {
        return time;
    }

    [[nodiscard]] f64 DoubleClickSeconds() const noexcept override
    {
        return 0.5;
    }

    [[nodiscard]] f64 CaretBlinkSeconds() const noexcept override
    {
        return 0.53;
    }

    void Advance(f64 seconds) noexcept
    {
        time += seconds;
    }

    f64 time = 0.0;
    CursorShape cursor = CursorShape::Arrow;
    bool cursorVisible = true;
    bool mouseCaptured = false;
    bool closeRequested = false;
    Vec2 lastWarp{};
    u32 warpCount = 0;
    u32 frameRequests = 0;

private:
    memory::String m_clipboard;
};

}  // namespace cyber::widgets
