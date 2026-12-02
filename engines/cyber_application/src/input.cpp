#include <cyber/application/input.h>

namespace cyber::application
{

const char* KeyName(Key key) noexcept
{
    static constexpr const char* kNames[] = {
        "Unknown",
        "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
        "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
        "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
        "Esc", "Enter", "Tab", "Space", "Backspace", "Delete", "Insert", "Home", "End",
        "Page Up", "Page Down", "Left", "Right", "Up", "Down",
        "Shift", "Ctrl", "Alt", "Super",
        "-", "=", ",", ".", "/", ";", "'", "[", "]", "\\", "`",
        "Numpad 0", "Numpad 1", "Numpad 2", "Numpad 3", "Numpad 4",
        "Numpad 5", "Numpad 6", "Numpad 7", "Numpad 8", "Numpad 9",
        "Numpad +", "Numpad -", "Numpad *", "Numpad /", "Numpad .", "Numpad Enter",
    };
    static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<usize>(Key::Count),
                  "KeyName table must cover every Key");

    const auto index = static_cast<usize>(key);
    return index < static_cast<usize>(Key::Count) ? kNames[index] : "Unknown";
}

}  // namespace cyber::application
