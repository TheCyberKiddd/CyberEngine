#include <cyber/application/application.h>

#include "win32_internal.h"

#include <atomic>
#include <new>

#if CE_PLATFORM_WINDOWS

namespace cyber::application
{

class ApplicationImpl
{
public:
    memory::Allocator* allocator = nullptr;
    HINSTANCE instance = nullptr;
    ATOM windowClass = 0;
};

namespace
{

std::atomic<bool> g_applicationAlive{false};

void EnablePerMonitorDpiAwareness() noexcept
{
    using SetContextFunction = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr)
    {
        const FARPROC procedure = GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (procedure != nullptr)
        {
            const auto setContext = reinterpret_cast<SetContextFunction>(
                reinterpret_cast<void*>(procedure));
            if (setContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) != FALSE)
            {
                return;
            }
        }
    }
    SetProcessDPIAware();
}

}  // namespace

namespace win32
{

i32 Utf8ToWide(const char* text, i32 length, wchar_t* out, i32 capacity) noexcept
{
    if (capacity <= 0)
    {
        return 0;
    }
    out[0] = L'\0';
    if (text == nullptr || length == 0)
    {
        return 0;
    }
    const i32 written = MultiByteToWideChar(CP_UTF8, 0, text, length, out, capacity - 1);
    const i32 count = written > 0 ? written : 0;
    out[count] = L'\0';
    return count;
}

f32 WindowDpiScale(HWND hwnd) noexcept
{
    using GetDpiFunction = UINT(WINAPI*)(HWND);
    static const GetDpiFunction getDpiForWindow = []() noexcept -> GetDpiFunction {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32 == nullptr)
        {
            return nullptr;
        }
        const FARPROC procedure = GetProcAddress(user32, "GetDpiForWindow");
        return procedure != nullptr
                   ? reinterpret_cast<GetDpiFunction>(reinterpret_cast<void*>(procedure))
                   : nullptr;
    }();

    UINT dpi = 96;
    if (getDpiForWindow != nullptr && hwnd != nullptr)
    {
        dpi = getDpiForWindow(hwnd);
    }
    else
    {
        HDC screen = GetDC(nullptr);
        dpi = static_cast<UINT>(GetDeviceCaps(screen, LOGPIXELSX));
        ReleaseDC(nullptr, screen);
    }
    return dpi == 0 ? 1.0f : static_cast<f32>(dpi) / 96.0f;
}

}  // namespace win32

Application::~Application()
{
    if (m_impl == nullptr)
    {
        return;
    }
    if (m_impl->windowClass != 0)
    {
        UnregisterClassW(win32::kWindowClassName, m_impl->instance);
    }
    memory::Allocator* allocator = m_impl->allocator;
    m_impl->~ApplicationImpl();
    allocator->Deallocate(m_impl);
    m_impl = nullptr;
    g_applicationAlive.store(false);
}

Application::Application(Application&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

Application& Application::operator=(Application&& other) noexcept
{
    if (this != &other)
    {
        this->~Application();
        m_impl = other.m_impl;
        other.m_impl = nullptr;
    }
    return *this;
}

core::Result<Application, core::Error> Application::Create(const ApplicationDesc& desc,
                                                           memory::Allocator& allocator) noexcept
{
    (void)desc;
    bool expected = false;
    if (!g_applicationAlive.compare_exchange_strong(expected, true))
    {
        return core::Result<Application, core::Error>::Err(
            core::Error{core::ErrorCode::AlreadyExists, "an Application already exists"});
    }

    void* memory = allocator.Allocate(sizeof(ApplicationImpl), alignof(ApplicationImpl));
    if (memory == nullptr)
    {
        g_applicationAlive.store(false);
        return core::Result<Application, core::Error>::Err(
            core::Error{core::ErrorCode::Internal, "out of memory creating the application"});
    }
    auto* impl = new (memory) ApplicationImpl();
    impl->allocator = &allocator;
    impl->instance = GetModuleHandleW(nullptr);

    EnablePerMonitorDpiAwareness();

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_OWNDC;
    windowClass.lpfnWndProc = &win32::WindowProc;
    windowClass.hInstance = impl->instance;
    windowClass.hCursor = nullptr;
    windowClass.hbrBackground = nullptr;
    windowClass.lpszClassName = win32::kWindowClassName;
    // The executable's own icon (resource 1) when present, else the system one.
    windowClass.hIcon = static_cast<HICON>(LoadImageW(impl->instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                      GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                                      LR_DEFAULTCOLOR));
    windowClass.hIconSm = static_cast<HICON>(LoadImageW(impl->instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                                        LR_DEFAULTCOLOR));
    if (windowClass.hIcon == nullptr)
    {
        windowClass.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    }
    impl->windowClass = RegisterClassExW(&windowClass);
    if (impl->windowClass == 0)
    {
        Application cleanup(impl);
        return core::Result<Application, core::Error>::Err(
            core::Error{core::ErrorCode::Internal, "RegisterClassExW failed"});
    }

    return core::Result<Application, core::Error>::Ok(Application(impl));
}

void Application::PumpMessages() noexcept
{
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void Application::WaitMessages(f64 timeoutSeconds) noexcept
{
    DWORD milliseconds = INFINITE;
    if (timeoutSeconds >= 0.0)
    {
        const f64 clamped = timeoutSeconds > 3600.0 ? 3600.0 : timeoutSeconds;
        milliseconds = static_cast<DWORD>(clamped * 1000.0 + 0.5);
    }
    MsgWaitForMultipleObjectsEx(0, nullptr, milliseconds, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    PumpMessages();
}

void Application::Wake() noexcept
{
    PostThreadMessageW(GetCurrentThreadId(), WM_NULL, 0, 0);
}

f64 Application::DoubleClickSeconds() const noexcept
{
    return static_cast<f64>(GetDoubleClickTime()) / 1000.0;
}

f32 Application::DoubleClickDistance() const noexcept
{
    const int width = GetSystemMetrics(SM_CXDOUBLECLK);
    return width > 0 ? static_cast<f32>(width) : 4.0f;
}

f64 Application::CaretBlinkSeconds() const noexcept
{
    const UINT blink = GetCaretBlinkTime();
    if (blink == INFINITE || blink == 0)
    {
        return 0.0;
    }
    return static_cast<f64>(blink) / 1000.0;
}

f64 Application::DisplayRefreshHz() const noexcept
{
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) != FALSE &&
        mode.dmDisplayFrequency > 1)
    {
        return static_cast<f64>(mode.dmDisplayFrequency);
    }
    return 60.0;
}

}  // namespace cyber::application

#else

namespace cyber::application
{

Application::~Application() = default;

Application::Application(Application&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

Application& Application::operator=(Application&& other) noexcept
{
    m_impl = other.m_impl;
    other.m_impl = nullptr;
    return *this;
}

core::Result<Application, core::Error> Application::Create(const ApplicationDesc&,
                                                           memory::Allocator&) noexcept
{
    return core::Result<Application, core::Error>::Err(
        core::Error{core::ErrorCode::Unsupported, "no window backend on this platform"});
}

void Application::PumpMessages() noexcept {}
void Application::WaitMessages(f64) noexcept {}
void Application::Wake() noexcept {}
f64 Application::DoubleClickSeconds() const noexcept { return 0.5; }
f32 Application::DoubleClickDistance() const noexcept { return 4.0f; }
f64 Application::CaretBlinkSeconds() const noexcept { return 0.53; }
f64 Application::DisplayRefreshHz() const noexcept { return 60.0; }

}  // namespace cyber::application

#endif
