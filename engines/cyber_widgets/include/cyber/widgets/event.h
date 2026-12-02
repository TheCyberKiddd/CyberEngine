#pragma once

#include <cyber/widgets/types.h>

namespace cyber::widgets
{

enum class EventType : u8
{
    MouseMove,
    MouseDown,
    MouseUp,
    MouseWheel,
    MouseEnter,
    MouseLeave,
    KeyDown,
    KeyUp,
    Text,
    FocusIn,
    FocusOut,
};

// A UI event. Mouse positions are physical pixels in the viewport. In relative
// mouse mode (infinite dragging) `delta` carries the motion and `position`
// stays at the anchor.
struct Event
{
    EventType type = EventType::MouseMove;
    Vec2 position{};
    Vec2 delta{};
    MouseButton button = MouseButton::Left;
    Key key = Key::Unknown;
    Modifiers modifiers = Modifiers::None;
    u32 codepoint = 0;
    f32 wheelX = 0.0f;
    f32 wheelY = 0.0f;
    u8 clickCount = 0;
    bool repeat = false;

    [[nodiscard]] bool Shift() const noexcept
    {
        return application::HasModifiers(modifiers, Modifiers::Shift);
    }

    [[nodiscard]] bool Control() const noexcept
    {
        return application::HasModifiers(modifiers, Modifiers::Control);
    }

    [[nodiscard]] bool Alt() const noexcept
    {
        return application::HasModifiers(modifiers, Modifiers::Alt);
    }
};

}  // namespace cyber::widgets
