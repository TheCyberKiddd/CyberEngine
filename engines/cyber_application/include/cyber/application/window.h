#pragma once

#include <cyber/application/application.h>
#include <cyber/application/events.h>
#include <cyber/application/input.h>
#include <cyber/application/types.h>
#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>

namespace cyber::application
{

class NativeWindowImpl;

// A CPU image to show in a window. Pixels are 32-bit, top-down rows, packed as
// 0xAARRGGBB in a u32 (B, G, R, A in memory on little-endian machines).
// strideInPixels >= width.
struct SurfaceView
{
    const u32* pixels = nullptr;
    i32 width = 0;
    i32 height = 0;
    i32 strideInPixels = 0;
};

struct WindowDesc
{
    const char* title = "Cyber Engine";
    // Client size in logical pixels; scaled by the monitor DPI at creation.
    i32 width = 1600;
    i32 height = 900;
    i32 minWidth = 800;
    i32 minHeight = 500;
    bool resizable = true;
    bool maximized = false;
    bool visible = true;
    bool darkTitleBar = true;
};

// A native top-level window. Events go to the installed WindowEventHandler.
// Move-only; must not outlive its Application.
class NativeWindow
{
public:
    NativeWindow() noexcept = default;
    ~NativeWindow();

    NativeWindow(const NativeWindow&) = delete;
    NativeWindow& operator=(const NativeWindow&) = delete;
    NativeWindow(NativeWindow&& other) noexcept;
    NativeWindow& operator=(NativeWindow&& other) noexcept;

    [[nodiscard]] static core::Result<NativeWindow, core::Error>
    Create(Application& application, const WindowDesc& desc, memory::Allocator& allocator) noexcept;

    void SetEventHandler(WindowEventHandler* handler) noexcept;

    [[nodiscard]] bool IsOpen() const noexcept;
    // Destroys the native window. IsOpen becomes false.
    void Close() noexcept;
    void Show() noexcept;
    void SetTitle(const char* utf8Title) noexcept;

    [[nodiscard]] i32 ClientWidth() const noexcept;
    [[nodiscard]] i32 ClientHeight() const noexcept;
    [[nodiscard]] f32 DpiScale() const noexcept;
    [[nodiscard]] bool IsMinimized() const noexcept;
    [[nodiscard]] bool IsFocused() const noexcept;

    void SetCursor(CursorShape shape) noexcept;
    void SetCursorVisible(bool visible) noexcept;
    // While captured, the window receives mouse events outside its client area.
    void CaptureMouse() noexcept;
    void ReleaseMouse() noexcept;
    // Moves the OS cursor to a client-area position (physical pixels).
    void SetCursorPosition(f32 x, f32 y) noexcept;

    // Copies the surface into the client area at its top-left corner.
    [[nodiscard]] core::Status<core::Error> Present(const SurfaceView& surface) noexcept;
    // Copies only the given client rectangle of the surface (same position in
    // the window), for frames that changed part of the image.
    [[nodiscard]] core::Status<core::Error> PresentRegion(const SurfaceView& surface, i32 x, i32 y, i32 width,
                                                          i32 height) noexcept;

    // Asks the OS for a Paint event.
    void RequestPaint() noexcept;

    // HWND on Windows. Owned by the window.
    [[nodiscard]] void* NativeHandle() const noexcept;

private:
    explicit NativeWindow(NativeWindowImpl* impl) noexcept;

    NativeWindowImpl* m_impl = nullptr;
};

}  // namespace cyber::application
