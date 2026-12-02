#pragma once

#if CE_PLATFORM_WINDOWS

#include <cyber/application/types.h>

#include <windows.h>

#include <dwmapi.h>
#include <windowsx.h>

// <windowsx.h> defines these as macros; they collide with engine method names.
#undef IsMinimized
#undef IsMaximized

namespace cyber::application::win32
{

inline constexpr const wchar_t* kWindowClassName = L"CyberEngineWindow";

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

// Converts UTF-8 into a caller buffer, always null-terminated and truncated to
// fit. Returns the number of UTF-16 units written, excluding the terminator.
i32 Utf8ToWide(const char* text, i32 length, wchar_t* out, i32 capacity) noexcept;

// Effective DPI scale of a window (1.0 = 96 DPI).
f32 WindowDpiScale(HWND hwnd) noexcept;

}  // namespace cyber::application::win32

#endif
