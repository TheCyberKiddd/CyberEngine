#pragma once

#include <cyber/application/types.h>

namespace cyber::application
{

// Physical keys, independent of keyboard layout for navigation and modifier
// keys. Text entry never uses Key; it uses WindowEventType::Text.
enum class Key : u16
{
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Escape,
    Enter,
    Tab,
    Space,
    Backspace,
    Delete,
    Insert,
    Home,
    End,
    PageUp,
    PageDown,
    Left,
    Right,
    Up,
    Down,
    Shift,
    Control,
    Alt,
    Super,
    Minus,
    Equals,
    Comma,
    Period,
    Slash,
    Semicolon,
    Apostrophe,
    LeftBracket,
    RightBracket,
    Backslash,
    Grave,
    Numpad0, Numpad1, Numpad2, Numpad3, Numpad4, Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
    NumpadAdd,
    NumpadSubtract,
    NumpadMultiply,
    NumpadDivide,
    NumpadDecimal,
    NumpadEnter,
    Count,
};

enum class MouseButton : u8
{
    Left = 0,
    Right,
    Middle,
    X1,
    X2,
    Count,
};

// Modifier keys held when an event was generated. A bit set.
enum class Modifiers : u8
{
    None = 0,
    Shift = 1 << 0,
    Control = 1 << 1,
    Alt = 1 << 2,
    Super = 1 << 3,
};

[[nodiscard]] constexpr Modifiers operator|(Modifiers lhs, Modifiers rhs) noexcept
{
    return static_cast<Modifiers>(static_cast<u8>(lhs) | static_cast<u8>(rhs));
}

[[nodiscard]] constexpr Modifiers operator&(Modifiers lhs, Modifiers rhs) noexcept
{
    return static_cast<Modifiers>(static_cast<u8>(lhs) & static_cast<u8>(rhs));
}

// True when every modifier in `required` is held in `held`.
[[nodiscard]] constexpr bool HasModifiers(Modifiers held, Modifiers required) noexcept
{
    return (held & required) == required && required != Modifiers::None;
}

enum class CursorShape : u8
{
    Arrow = 0,
    IBeam,
    Hand,
    ResizeHorizontal,
    ResizeVertical,
    ResizeAll,
    Crosshair,
    NotAllowed,
    Count,
};

// Stable English name of a key, for diagnostics and shortcut display.
[[nodiscard]] const char* KeyName(Key key) noexcept;

}  // namespace cyber::application
