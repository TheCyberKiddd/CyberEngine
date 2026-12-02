#include <cyber/application/window.h>

#include "win32_internal.h"

#include <cmath>
#include <new>

#if CE_PLATFORM_WINDOWS

namespace cyber::application
{

class NativeWindowImpl
{
public:
    memory::Allocator* allocator = nullptr;
    HWND hwnd = nullptr;
    NativeWindow* owner = nullptr;
    WindowEventHandler* handler = nullptr;
    HCURSOR cursors[static_cast<usize>(CursorShape::Count)]{};
    CursorShape cursor = CursorShape::Arrow;
    bool cursorVisible = true;
    bool trackingMouse = false;
    bool focused = false;
    bool minimized = false;
    bool captured = false;
    i32 width = 0;
    i32 height = 0;
    i32 minWidth = 0;
    i32 minHeight = 0;
    f32 dpiScale = 1.0f;
    wchar_t highSurrogate = 0;

    void Emit(const WindowEvent& event) noexcept
    {
        if (handler != nullptr && owner != nullptr)
        {
            handler->OnWindowEvent(*owner, event);
        }
    }

    void ApplyCursor() noexcept
    {
        ::SetCursor(cursorVisible ? cursors[static_cast<usize>(cursor)] : nullptr);
    }
};

namespace
{

Modifiers CurrentModifiers() noexcept
{
    Modifiers modifiers = Modifiers::None;
    if ((GetKeyState(VK_SHIFT) & 0x8000) != 0)
    {
        modifiers = modifiers | Modifiers::Shift;
    }
    if ((GetKeyState(VK_CONTROL) & 0x8000) != 0)
    {
        modifiers = modifiers | Modifiers::Control;
    }
    if ((GetKeyState(VK_MENU) & 0x8000) != 0)
    {
        modifiers = modifiers | Modifiers::Alt;
    }
    if ((GetKeyState(VK_LWIN) & 0x8000) != 0 || (GetKeyState(VK_RWIN) & 0x8000) != 0)
    {
        modifiers = modifiers | Modifiers::Super;
    }
    return modifiers;
}

Key TranslateKey(WPARAM virtualKey, LPARAM lParam) noexcept
{
    const bool extended = (lParam & (1 << 24)) != 0;
    if (virtualKey >= 'A' && virtualKey <= 'Z')
    {
        return static_cast<Key>(static_cast<u16>(Key::A) + (virtualKey - 'A'));
    }
    if (virtualKey >= '0' && virtualKey <= '9')
    {
        return static_cast<Key>(static_cast<u16>(Key::Digit0) + (virtualKey - '0'));
    }
    if (virtualKey >= VK_F1 && virtualKey <= VK_F12)
    {
        return static_cast<Key>(static_cast<u16>(Key::F1) + (virtualKey - VK_F1));
    }
    if (virtualKey >= VK_NUMPAD0 && virtualKey <= VK_NUMPAD9)
    {
        return static_cast<Key>(static_cast<u16>(Key::Numpad0) + (virtualKey - VK_NUMPAD0));
    }
    switch (virtualKey)
    {
    case VK_ESCAPE: return Key::Escape;
    case VK_RETURN: return extended ? Key::NumpadEnter : Key::Enter;
    case VK_TAB: return Key::Tab;
    case VK_SPACE: return Key::Space;
    case VK_BACK: return Key::Backspace;
    case VK_DELETE: return Key::Delete;
    case VK_INSERT: return Key::Insert;
    case VK_HOME: return Key::Home;
    case VK_END: return Key::End;
    case VK_PRIOR: return Key::PageUp;
    case VK_NEXT: return Key::PageDown;
    case VK_LEFT: return Key::Left;
    case VK_RIGHT: return Key::Right;
    case VK_UP: return Key::Up;
    case VK_DOWN: return Key::Down;
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT: return Key::Shift;
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL: return Key::Control;
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU: return Key::Alt;
    case VK_LWIN:
    case VK_RWIN: return Key::Super;
    case VK_OEM_MINUS: return Key::Minus;
    case VK_OEM_PLUS: return Key::Equals;
    case VK_OEM_COMMA: return Key::Comma;
    case VK_OEM_PERIOD: return Key::Period;
    case VK_OEM_2: return Key::Slash;
    case VK_OEM_1: return Key::Semicolon;
    case VK_OEM_7: return Key::Apostrophe;
    case VK_OEM_4: return Key::LeftBracket;
    case VK_OEM_6: return Key::RightBracket;
    case VK_OEM_5: return Key::Backslash;
    case VK_OEM_3: return Key::Grave;
    case VK_ADD: return Key::NumpadAdd;
    case VK_SUBTRACT: return Key::NumpadSubtract;
    case VK_MULTIPLY: return Key::NumpadMultiply;
    case VK_DIVIDE: return Key::NumpadDivide;
    case VK_DECIMAL: return Key::NumpadDecimal;
    default: return Key::Unknown;
    }
}

WindowEvent MouseEvent(WindowEventType type, LPARAM lParam) noexcept
{
    WindowEvent event;
    event.type = type;
    event.x = static_cast<f32>(GET_X_LPARAM(lParam));
    event.y = static_cast<f32>(GET_Y_LPARAM(lParam));
    event.modifiers = CurrentModifiers();
    return event;
}

void UpdateClientSize(NativeWindowImpl& impl) noexcept
{
    RECT client{};
    GetClientRect(impl.hwnd, &client);
    impl.width = client.right - client.left;
    impl.height = client.bottom - client.top;
}

void HandleButton(NativeWindowImpl& impl, WindowEventType type, MouseButton button, LPARAM lParam) noexcept
{
    WindowEvent event = MouseEvent(type, lParam);
    event.button = button;
    impl.Emit(event);
}

MouseButton XButtonFromWParam(WPARAM wParam) noexcept
{
    return GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2;
}

}  // namespace

namespace win32
{

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE)
    {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* impl = static_cast<NativeWindowImpl*>(create->lpCreateParams);
        impl->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl));
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    auto* impl = reinterpret_cast<NativeWindowImpl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (impl == nullptr)
    {
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    switch (message)
    {
    case WM_CLOSE:
    {
        WindowEvent event;
        event.type = WindowEventType::CloseRequested;
        impl->Emit(event);
        return 0;
    }
    case WM_DESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        impl->hwnd = nullptr;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT paint;
        BeginPaint(hwnd, &paint);
        EndPaint(hwnd, &paint);
        WindowEvent event;
        event.type = WindowEventType::Paint;
        impl->Emit(event);
        return 0;
    }
    case WM_SIZE:
    {
        if (wParam == SIZE_MINIMIZED)
        {
            impl->minimized = true;
            WindowEvent event;
            event.type = WindowEventType::Minimized;
            impl->Emit(event);
            return 0;
        }
        const bool wasMinimized = impl->minimized;
        impl->minimized = false;
        UpdateClientSize(*impl);
        if (wasMinimized)
        {
            WindowEvent restored;
            restored.type = WindowEventType::Restored;
            impl->Emit(restored);
        }
        WindowEvent event;
        event.type = WindowEventType::Resized;
        event.width = impl->width;
        event.height = impl->height;
        impl->Emit(event);
        return 0;
    }
    case WM_GETMINMAXINFO:
    {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        RECT frame{0, 0, static_cast<LONG>(static_cast<f32>(impl->minWidth) * impl->dpiScale),
                   static_cast<LONG>(static_cast<f32>(impl->minHeight) * impl->dpiScale)};
        AdjustWindowRectEx(&frame, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)), FALSE, 0);
        info->ptMinTrackSize.x = frame.right - frame.left;
        info->ptMinTrackSize.y = frame.bottom - frame.top;
        return 0;
    }
    case WM_DPICHANGED:
    {
        impl->dpiScale = static_cast<f32>(HIWORD(wParam)) / 96.0f;
        const auto* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        WindowEvent event;
        event.type = WindowEventType::DpiChanged;
        event.dpiScale = impl->dpiScale;
        impl->Emit(event);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            impl->ApplyCursor();
            return TRUE;
        }
        break;
    case WM_SETFOCUS:
    {
        impl->focused = true;
        WindowEvent event;
        event.type = WindowEventType::FocusGained;
        impl->Emit(event);
        return 0;
    }
    case WM_KILLFOCUS:
    {
        impl->focused = false;
        WindowEvent event;
        event.type = WindowEventType::FocusLost;
        impl->Emit(event);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        if (!impl->trackingMouse)
        {
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = hwnd;
            impl->trackingMouse = TrackMouseEvent(&track) != FALSE;
        }
        impl->Emit(MouseEvent(WindowEventType::MouseMove, lParam));
        return 0;
    }
    case WM_MOUSELEAVE:
    {
        impl->trackingMouse = false;
        WindowEvent event;
        event.type = WindowEventType::MouseLeave;
        impl->Emit(event);
        return 0;
    }
    case WM_LBUTTONDOWN:
        HandleButton(*impl, WindowEventType::MouseDown, MouseButton::Left, lParam);
        return 0;
    case WM_LBUTTONUP:
        HandleButton(*impl, WindowEventType::MouseUp, MouseButton::Left, lParam);
        return 0;
    case WM_RBUTTONDOWN:
        HandleButton(*impl, WindowEventType::MouseDown, MouseButton::Right, lParam);
        return 0;
    case WM_RBUTTONUP:
        HandleButton(*impl, WindowEventType::MouseUp, MouseButton::Right, lParam);
        return 0;
    case WM_MBUTTONDOWN:
        HandleButton(*impl, WindowEventType::MouseDown, MouseButton::Middle, lParam);
        return 0;
    case WM_MBUTTONUP:
        HandleButton(*impl, WindowEventType::MouseUp, MouseButton::Middle, lParam);
        return 0;
    case WM_XBUTTONDOWN:
        HandleButton(*impl, WindowEventType::MouseDown, XButtonFromWParam(wParam), lParam);
        return TRUE;
    case WM_XBUTTONUP:
        HandleButton(*impl, WindowEventType::MouseUp, XButtonFromWParam(wParam), lParam);
        return TRUE;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd, &point);
        WindowEvent event;
        event.type = WindowEventType::MouseWheel;
        event.x = static_cast<f32>(point.x);
        event.y = static_cast<f32>(point.y);
        event.modifiers = CurrentModifiers();
        const f32 notches = static_cast<f32>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
        if (message == WM_MOUSEWHEEL)
        {
            event.wheelY = notches;
        }
        else
        {
            event.wheelX = notches;
        }
        impl->Emit(event);
        return 0;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    {
        WindowEvent event;
        event.type = WindowEventType::KeyDown;
        event.key = TranslateKey(wParam, lParam);
        event.repeat = (lParam & (1 << 30)) != 0;
        event.modifiers = CurrentModifiers();
        impl->Emit(event);
        // Let the system handle Alt+F4; swallow everything else so Alt and F10
        // do not enter the system menu loop.
        if (message == WM_SYSKEYDOWN && wParam == VK_F4)
        {
            break;
        }
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP:
    {
        WindowEvent event;
        event.type = WindowEventType::KeyUp;
        event.key = TranslateKey(wParam, lParam);
        event.modifiers = CurrentModifiers();
        impl->Emit(event);
        return 0;
    }
    case WM_CHAR:
    {
        const auto unit = static_cast<wchar_t>(wParam);
        u32 codepoint = 0;
        if (unit >= 0xD800 && unit <= 0xDBFF)
        {
            impl->highSurrogate = unit;
            return 0;
        }
        if (unit >= 0xDC00 && unit <= 0xDFFF)
        {
            if (impl->highSurrogate == 0)
            {
                return 0;
            }
            codepoint = 0x10000u + ((static_cast<u32>(impl->highSurrogate) - 0xD800u) << 10) +
                        (static_cast<u32>(unit) - 0xDC00u);
            impl->highSurrogate = 0;
        }
        else
        {
            impl->highSurrogate = 0;
            codepoint = static_cast<u32>(unit);
        }
        if (codepoint < 0x20u || codepoint == 0x7Fu)
        {
            return 0;
        }
        WindowEvent event;
        event.type = WindowEventType::Text;
        event.codepoint = codepoint;
        event.modifiers = CurrentModifiers();
        impl->Emit(event);
        return 0;
    }
    case WM_SYSCHAR:
        return 0;
    case WM_CAPTURECHANGED:
        impl->captured = reinterpret_cast<HWND>(lParam) == hwnd;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

}  // namespace win32

NativeWindow::NativeWindow(NativeWindowImpl* impl) noexcept : m_impl(impl)
{
    if (m_impl != nullptr)
    {
        m_impl->owner = this;
    }
}

NativeWindow::~NativeWindow()
{
    if (m_impl == nullptr)
    {
        return;
    }
    Close();
    memory::Allocator* allocator = m_impl->allocator;
    m_impl->~NativeWindowImpl();
    allocator->Deallocate(m_impl);
    m_impl = nullptr;
}

NativeWindow::NativeWindow(NativeWindow&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
    if (m_impl != nullptr)
    {
        m_impl->owner = this;
    }
}

NativeWindow& NativeWindow::operator=(NativeWindow&& other) noexcept
{
    if (this != &other)
    {
        this->~NativeWindow();
        m_impl = other.m_impl;
        other.m_impl = nullptr;
        if (m_impl != nullptr)
        {
            m_impl->owner = this;
        }
    }
    return *this;
}

core::Result<NativeWindow, core::Error> NativeWindow::Create(Application& application,
                                                             const WindowDesc& desc,
                                                             memory::Allocator& allocator) noexcept
{
    using ResultType = core::Result<NativeWindow, core::Error>;
    if (!application.IsValid())
    {
        return ResultType::Err(core::Error{core::ErrorCode::InvalidArgument, "invalid application"});
    }

    void* memory = allocator.Allocate(sizeof(NativeWindowImpl), alignof(NativeWindowImpl));
    if (memory == nullptr)
    {
        return ResultType::Err(core::Error{core::ErrorCode::Internal, "out of memory creating a window"});
    }
    auto* impl = new (memory) NativeWindowImpl();
    impl->allocator = &allocator;
    impl->minWidth = desc.minWidth;
    impl->minHeight = desc.minHeight;

    static constexpr WORD kCursorIds[] = {32512, 32513, 32649, 32644, 32645, 32646, 32515, 32648};
    static_assert(sizeof(kCursorIds) / sizeof(kCursorIds[0]) == static_cast<usize>(CursorShape::Count));
    for (usize i = 0; i < static_cast<usize>(CursorShape::Count); ++i)
    {
        impl->cursors[i] = LoadCursorW(nullptr, MAKEINTRESOURCEW(kCursorIds[i]));
    }

    wchar_t title[512];
    const char* utf8Title = desc.title != nullptr ? desc.title : "";
    win32::Utf8ToWide(utf8Title, -1, title, 512);

    DWORD style = WS_OVERLAPPEDWINDOW;
    if (!desc.resizable)
    {
        style &= ~static_cast<DWORD>(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }

    HWND hwnd = CreateWindowExW(0, win32::kWindowClassName, title, style, CW_USEDEFAULT,
                                CW_USEDEFAULT, desc.width, desc.height, nullptr, nullptr,
                                GetModuleHandleW(nullptr), impl);
    if (hwnd == nullptr)
    {
        impl->~NativeWindowImpl();
        allocator.Deallocate(impl);
        return ResultType::Err(core::Error{core::ErrorCode::Internal, "CreateWindowExW failed"});
    }

    impl->dpiScale = win32::WindowDpiScale(hwnd);

    if (desc.darkTitleBar)
    {
        const BOOL dark = TRUE;
        constexpr DWORD kUseImmersiveDarkMode = 20;
        DwmSetWindowAttribute(hwnd, kUseImmersiveDarkMode, &dark, sizeof(dark));
    }

    // Size the client area in logical pixels scaled to the monitor, centred on
    // the monitor's work area.
    RECT frame{0, 0, static_cast<LONG>(std::lround(static_cast<f32>(desc.width) * impl->dpiScale)),
               static_cast<LONG>(std::lround(static_cast<f32>(desc.height) * impl->dpiScale))};
    AdjustWindowRectEx(&frame, style, FALSE, 0);
    const LONG frameWidth = frame.right - frame.left;
    const LONG frameHeight = frame.bottom - frame.top;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT work = monitor.rcWork;
    const LONG workWidth = work.right - work.left;
    const LONG workHeight = work.bottom - work.top;
    const LONG width = frameWidth < workWidth ? frameWidth : workWidth;
    const LONG height = frameHeight < workHeight ? frameHeight : workHeight;
    SetWindowPos(hwnd, nullptr, work.left + (workWidth - width) / 2,
                 work.top + (workHeight - height) / 2, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE);

    UpdateClientSize(*impl);

    NativeWindow window(impl);
    if (desc.visible)
    {
        ShowWindow(hwnd, desc.maximized ? SW_SHOWMAXIMIZED : SW_SHOW);
        UpdateClientSize(*impl);
    }
    return ResultType::Ok(static_cast<NativeWindow&&>(window));
}

void NativeWindow::SetEventHandler(WindowEventHandler* handler) noexcept
{
    if (m_impl != nullptr)
    {
        m_impl->handler = handler;
    }
}

bool NativeWindow::IsOpen() const noexcept
{
    return m_impl != nullptr && m_impl->hwnd != nullptr;
}

void NativeWindow::Close() noexcept
{
    if (IsOpen())
    {
        ReleaseMouse();
        DestroyWindow(m_impl->hwnd);
        m_impl->hwnd = nullptr;
    }
}

void NativeWindow::Show() noexcept
{
    if (IsOpen())
    {
        ShowWindow(m_impl->hwnd, SW_SHOW);
        UpdateClientSize(*m_impl);
    }
}

void NativeWindow::SetTitle(const char* utf8Title) noexcept
{
    if (!IsOpen())
    {
        return;
    }
    wchar_t title[512];
    win32::Utf8ToWide(utf8Title != nullptr ? utf8Title : "", -1, title, 512);
    SetWindowTextW(m_impl->hwnd, title);
}

i32 NativeWindow::ClientWidth() const noexcept
{
    return m_impl != nullptr ? m_impl->width : 0;
}

i32 NativeWindow::ClientHeight() const noexcept
{
    return m_impl != nullptr ? m_impl->height : 0;
}

f32 NativeWindow::DpiScale() const noexcept
{
    return m_impl != nullptr ? m_impl->dpiScale : 1.0f;
}

bool NativeWindow::IsMinimized() const noexcept
{
    return m_impl != nullptr && m_impl->minimized;
}

bool NativeWindow::IsFocused() const noexcept
{
    return m_impl != nullptr && m_impl->focused;
}

void NativeWindow::SetCursor(CursorShape shape) noexcept
{
    if (m_impl == nullptr || shape >= CursorShape::Count || m_impl->cursor == shape)
    {
        return;
    }
    m_impl->cursor = shape;
    if (m_impl->trackingMouse || m_impl->captured)
    {
        m_impl->ApplyCursor();
    }
}

void NativeWindow::SetCursorVisible(bool visible) noexcept
{
    if (m_impl == nullptr || m_impl->cursorVisible == visible)
    {
        return;
    }
    m_impl->cursorVisible = visible;
    m_impl->ApplyCursor();
}

void NativeWindow::CaptureMouse() noexcept
{
    if (IsOpen())
    {
        SetCapture(m_impl->hwnd);
        m_impl->captured = true;
    }
}

void NativeWindow::ReleaseMouse() noexcept
{
    if (IsOpen() && GetCapture() == m_impl->hwnd)
    {
        ReleaseCapture();
    }
    if (m_impl != nullptr)
    {
        m_impl->captured = false;
    }
}

void NativeWindow::SetCursorPosition(f32 x, f32 y) noexcept
{
    if (!IsOpen())
    {
        return;
    }
    POINT point{static_cast<LONG>(std::lround(x)), static_cast<LONG>(std::lround(y))};
    ClientToScreen(m_impl->hwnd, &point);
    SetCursorPos(point.x, point.y);
}

core::Status<core::Error> NativeWindow::Present(const SurfaceView& surface) noexcept
{
    using StatusType = core::Status<core::Error>;
    if (!IsOpen())
    {
        return StatusType::Err(core::Error{core::ErrorCode::Unsupported, "window is closed"});
    }
    if (surface.pixels == nullptr || surface.width <= 0 || surface.height <= 0 ||
        surface.strideInPixels < surface.width)
    {
        return StatusType::Err(core::Error{core::ErrorCode::InvalidArgument, "invalid surface"});
    }
    if (m_impl->minimized)
    {
        return StatusType::Ok();
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = surface.strideInPixels;
    info.bmiHeader.biHeight = -surface.height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    HDC dc = GetDC(m_impl->hwnd);
    const int lines = SetDIBitsToDevice(dc, 0, 0, static_cast<DWORD>(surface.width),
                                        static_cast<DWORD>(surface.height), 0, 0, 0,
                                        static_cast<UINT>(surface.height), surface.pixels, &info,
                                        DIB_RGB_COLORS);
    ReleaseDC(m_impl->hwnd, dc);
    if (lines == 0)
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "SetDIBitsToDevice failed"});
    }
    return StatusType::Ok();
}

core::Status<core::Error> NativeWindow::PresentRegion(const SurfaceView& surface, i32 x, i32 y, i32 width,
                                                      i32 height) noexcept
{
    using StatusType = core::Status<core::Error>;
    if (!IsOpen())
    {
        return StatusType::Err(core::Error{core::ErrorCode::Unsupported, "window is closed"});
    }
    if (surface.pixels == nullptr || surface.width <= 0 || surface.height <= 0 ||
        surface.strideInPixels < surface.width)
    {
        return StatusType::Err(core::Error{core::ErrorCode::InvalidArgument, "invalid surface"});
    }
    // Clamp to the surface.
    const i32 x0 = x < 0 ? 0 : x;
    const i32 y0 = y < 0 ? 0 : y;
    const i32 x1 = x + width > surface.width ? surface.width : x + width;
    const i32 y1 = y + height > surface.height ? surface.height : y + height;
    if (x1 <= x0 || y1 <= y0 || m_impl->minimized)
    {
        return StatusType::Ok();
    }

    // A top-down bitmap that starts at the region's first row: the rows above
    // it are not touched, and only the region's columns are copied.
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = surface.strideInPixels;
    info.bmiHeader.biHeight = -(y1 - y0);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    const u32* rows = surface.pixels + static_cast<usize>(y0) * static_cast<usize>(surface.strideInPixels);

    HDC dc = GetDC(m_impl->hwnd);
    const int lines = SetDIBitsToDevice(dc, x0, y0, static_cast<DWORD>(x1 - x0), static_cast<DWORD>(y1 - y0), x0, 0,
                                        0, static_cast<UINT>(y1 - y0), rows, &info, DIB_RGB_COLORS);
    ReleaseDC(m_impl->hwnd, dc);
    if (lines == 0)
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "SetDIBitsToDevice failed"});
    }
    return StatusType::Ok();
}

void NativeWindow::RequestPaint() noexcept
{
    if (IsOpen())
    {
        InvalidateRect(m_impl->hwnd, nullptr, FALSE);
    }
}

void* NativeWindow::NativeHandle() const noexcept
{
    return m_impl != nullptr ? m_impl->hwnd : nullptr;
}

}  // namespace cyber::application

#else

namespace cyber::application
{

class NativeWindowImpl
{
};

NativeWindow::NativeWindow(NativeWindowImpl* impl) noexcept : m_impl(impl) {}
NativeWindow::~NativeWindow() = default;
NativeWindow::NativeWindow(NativeWindow&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}
NativeWindow& NativeWindow::operator=(NativeWindow&& other) noexcept
{
    m_impl = other.m_impl;
    other.m_impl = nullptr;
    return *this;
}
core::Result<NativeWindow, core::Error> NativeWindow::Create(Application&, const WindowDesc&,
                                                             memory::Allocator&) noexcept
{
    return core::Result<NativeWindow, core::Error>::Err(
        core::Error{core::ErrorCode::Unsupported, "no window backend on this platform"});
}
void NativeWindow::SetEventHandler(WindowEventHandler*) noexcept {}
bool NativeWindow::IsOpen() const noexcept { return false; }
void NativeWindow::Close() noexcept {}
void NativeWindow::Show() noexcept {}
void NativeWindow::SetTitle(const char*) noexcept {}
i32 NativeWindow::ClientWidth() const noexcept { return 0; }
i32 NativeWindow::ClientHeight() const noexcept { return 0; }
f32 NativeWindow::DpiScale() const noexcept { return 1.0f; }
bool NativeWindow::IsMinimized() const noexcept { return false; }
bool NativeWindow::IsFocused() const noexcept { return false; }
void NativeWindow::SetCursor(CursorShape) noexcept {}
void NativeWindow::SetCursorVisible(bool) noexcept {}
void NativeWindow::CaptureMouse() noexcept {}
void NativeWindow::ReleaseMouse() noexcept {}
void NativeWindow::SetCursorPosition(f32, f32) noexcept {}
core::Status<core::Error> NativeWindow::Present(const SurfaceView&) noexcept
{
    return core::Status<core::Error>::Err(core::Error{core::ErrorCode::Unsupported, "no window backend"});
}
core::Status<core::Error> NativeWindow::PresentRegion(const SurfaceView&, i32, i32, i32, i32) noexcept
{
    return core::Status<core::Error>::Err(core::Error{core::ErrorCode::Unsupported, "no window backend"});
}
void NativeWindow::RequestPaint() noexcept {}
void* NativeWindow::NativeHandle() const noexcept { return nullptr; }

}  // namespace cyber::application

#endif
