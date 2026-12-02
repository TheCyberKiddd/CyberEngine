#include <cyber/application/child_window.h>

#include "win32_internal.h"

#include <new>

#if CE_PLATFORM_WINDOWS

namespace cyber::application
{

class ChildWindowImpl
{
public:
    memory::Allocator* allocator = nullptr;
    HWND hwnd = nullptr;
    ChildWindowKind kind = ChildWindowKind::Presentation;
    bool visible = false;
    i32 x = 0;
    i32 y = 0;
    i32 width = 0;
    i32 height = 0;
    // Overlay: a DIB section the image is copied into for UpdateLayeredWindow.
    HDC memoryDc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previousBitmap = nullptr;
    void* bits = nullptr;
    i32 bitmapWidth = 0;
    i32 bitmapHeight = 0;

    void ReleaseBitmap() noexcept
    {
        if (memoryDc != nullptr)
        {
            if (previousBitmap != nullptr)
            {
                SelectObject(memoryDc, previousBitmap);
            }
            DeleteDC(memoryDc);
            memoryDc = nullptr;
        }
        if (bitmap != nullptr)
        {
            DeleteObject(bitmap);
            bitmap = nullptr;
        }
        previousBitmap = nullptr;
        bits = nullptr;
        bitmapWidth = 0;
        bitmapHeight = 0;
    }
};

namespace
{

constexpr const wchar_t* kChildClassName = L"CyberEngineChildWindow";

LRESULT CALLBACK ChildProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_NCHITTEST:
        // Input goes to the window underneath in the same thread: the parent.
        return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;  // the swapchain or the layered image covers every pixel
    case WM_PAINT:
        ValidateRect(hwnd, nullptr);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

bool RegisterChildClass() noexcept
{
    static bool registered = false;
    if (registered)
    {
        return true;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = ChildProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = nullptr;  // the parent sets the cursor
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kChildClassName;
    registered = RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    return registered;
}

}  // namespace

ChildWindow::~ChildWindow()
{
    if (m_impl == nullptr)
    {
        return;
    }
    m_impl->ReleaseBitmap();
    if (m_impl->hwnd != nullptr && IsWindow(m_impl->hwnd))
    {
        DestroyWindow(m_impl->hwnd);
    }
    memory::Allocator* allocator = m_impl->allocator;
    m_impl->~ChildWindowImpl();
    allocator->Deallocate(m_impl);
    m_impl = nullptr;
}

ChildWindow::ChildWindow(ChildWindow&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

ChildWindow& ChildWindow::operator=(ChildWindow&& other) noexcept
{
    if (this != &other)
    {
        this->~ChildWindow();
        m_impl = other.m_impl;
        other.m_impl = nullptr;
    }
    return *this;
}

core::Result<ChildWindow, core::Error> ChildWindow::Create(NativeWindow& parent, ChildWindowKind kind,
                                                           memory::Allocator& allocator) noexcept
{
    using ResultType = core::Result<ChildWindow, core::Error>;
    HWND parentHwnd = static_cast<HWND>(parent.NativeHandle());
    if (parentHwnd == nullptr || !RegisterChildClass())
    {
        return ResultType::Err(core::Error{core::ErrorCode::InvalidArgument, "child window needs an open parent"});
    }
    void* memory = allocator.Allocate(sizeof(ChildWindowImpl), alignof(ChildWindowImpl));
    if (memory == nullptr)
    {
        return ResultType::Err(core::Error{core::ErrorCode::Internal, "out of memory creating a child window"});
    }
    auto* impl = new (memory) ChildWindowImpl();
    impl->allocator = &allocator;
    impl->kind = kind;
    // The parent must not paint over its children (GDI clips them out).
    const LONG_PTR parentStyle = GetWindowLongPtrW(parentHwnd, GWL_STYLE);
    if ((parentStyle & WS_CLIPCHILDREN) == 0)
    {
        SetWindowLongPtrW(parentHwnd, GWL_STYLE, parentStyle | WS_CLIPCHILDREN);
    }
    const DWORD exStyle = kind == ChildWindowKind::Overlay
                              ? static_cast<DWORD>(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)
                              : static_cast<DWORD>(WS_EX_NOACTIVATE);
    impl->hwnd = CreateWindowExW(exStyle, kChildClassName, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, parentHwnd,
                                 nullptr, GetModuleHandleW(nullptr), nullptr);
    if (impl->hwnd == nullptr)
    {
        impl->~ChildWindowImpl();
        allocator.Deallocate(impl);
        return ResultType::Err(core::Error{core::ErrorCode::Unsupported,
                                           kind == ChildWindowKind::Overlay
                                               ? "layered child windows need Windows 8 and a manifest"
                                               : "CreateWindowExW failed for a child window"});
    }
    // Presentation windows sit beneath every overlay.
    SetWindowPos(impl->hwnd, kind == ChildWindowKind::Overlay ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return ResultType::Ok(ChildWindow(impl));
}

void ChildWindow::SetBounds(i32 x, i32 y, i32 width, i32 height) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    if (width < 1 || height < 1)
    {
        SetVisible(false);
        return;
    }
    if (x == m_impl->x && y == m_impl->y && width == m_impl->width && height == m_impl->height)
    {
        return;
    }
    m_impl->x = x;
    m_impl->y = y;
    m_impl->width = width;
    m_impl->height = height;
    SetWindowPos(m_impl->hwnd, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}

void ChildWindow::SetVisible(bool visible) noexcept
{
    if (m_impl == nullptr || m_impl->visible == visible)
    {
        return;
    }
    m_impl->visible = visible;
    ShowWindow(m_impl->hwnd, visible ? SW_SHOWNA : SW_HIDE);
    if (visible)
    {
        SetWindowPos(m_impl->hwnd, m_impl->kind == ChildWindowKind::Overlay ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

bool ChildWindow::IsVisible() const noexcept
{
    return m_impl != nullptr && m_impl->visible;
}

core::Status<core::Error> ChildWindow::ShowOverlay(const SurfaceView& image, i32 x, i32 y) noexcept
{
    using StatusType = core::Status<core::Error>;
    if (m_impl == nullptr || m_impl->kind != ChildWindowKind::Overlay)
    {
        return StatusType::Err(core::Error{core::ErrorCode::InvalidArgument, "not an overlay window"});
    }
    if (image.pixels == nullptr || image.width <= 0 || image.height <= 0 || image.strideInPixels < image.width)
    {
        return StatusType::Err(core::Error{core::ErrorCode::InvalidArgument, "invalid overlay image"});
    }
    if (m_impl->bitmapWidth != image.width || m_impl->bitmapHeight != image.height)
    {
        m_impl->ReleaseBitmap();
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = image.width;
        info.bmiHeader.biHeight = -image.height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        HDC screen = GetDC(nullptr);
        m_impl->memoryDc = CreateCompatibleDC(screen);
        m_impl->bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &m_impl->bits, nullptr, 0);
        ReleaseDC(nullptr, screen);
        if (m_impl->memoryDc == nullptr || m_impl->bitmap == nullptr || m_impl->bits == nullptr)
        {
            m_impl->ReleaseBitmap();
            return StatusType::Err(core::Error{core::ErrorCode::Internal, "overlay bitmap creation failed"});
        }
        m_impl->previousBitmap = SelectObject(m_impl->memoryDc, m_impl->bitmap);
        m_impl->bitmapWidth = image.width;
        m_impl->bitmapHeight = image.height;
    }
    auto* out = static_cast<u32*>(m_impl->bits);
    for (i32 row = 0; row < image.height; ++row)
    {
        const u32* in = image.pixels + static_cast<usize>(row) * static_cast<usize>(image.strideInPixels);
        u32* dst = out + static_cast<usize>(row) * static_cast<usize>(image.width);
        for (i32 column = 0; column < image.width; ++column)
        {
            dst[column] = in[column];
        }
    }
    GdiFlush();
    // A child's position is in its parent's client area: placed with
    // SetWindowPos, while UpdateLayeredWindow only supplies the image.
    SetBounds(x, y, image.width, image.height);
    SIZE size{image.width, image.height};
    POINT source{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(m_impl->hwnd, nullptr, nullptr, &size, m_impl->memoryDc, &source, 0, &blend, ULW_ALPHA))
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "UpdateLayeredWindow failed"});
    }
    SetVisible(true);
    return StatusType::Ok();
}

void* ChildWindow::NativeHandle() const noexcept
{
    return m_impl != nullptr ? m_impl->hwnd : nullptr;
}

}  // namespace cyber::application

#else

namespace cyber::application
{

class ChildWindowImpl
{
};

ChildWindow::~ChildWindow() = default;

ChildWindow::ChildWindow(ChildWindow&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

ChildWindow& ChildWindow::operator=(ChildWindow&& other) noexcept
{
    m_impl = other.m_impl;
    other.m_impl = nullptr;
    return *this;
}

core::Result<ChildWindow, core::Error> ChildWindow::Create(NativeWindow&, ChildWindowKind, memory::Allocator&) noexcept
{
    return core::Result<ChildWindow, core::Error>::Err(
        core::Error{core::ErrorCode::Unsupported, "child windows are not implemented on this platform"});
}

void ChildWindow::SetBounds(i32, i32, i32, i32) noexcept {}
void ChildWindow::SetVisible(bool) noexcept {}
bool ChildWindow::IsVisible() const noexcept
{
    return false;
}
core::Status<core::Error> ChildWindow::ShowOverlay(const SurfaceView&, i32, i32) noexcept
{
    return core::Status<core::Error>::Err(core::Error{core::ErrorCode::Unsupported, "no overlays on this platform"});
}
void* ChildWindow::NativeHandle() const noexcept
{
    return nullptr;
}

}  // namespace cyber::application

#endif
