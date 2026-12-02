#pragma once

#include <cyber/application/types.h>
#include <cyber/application/window.h>
#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>

namespace cyber::application
{

class ChildWindowImpl;

enum class ChildWindowKind : u8
{
    // An opaque region another API draws into: a GPU swapchain presents its
    // frames there with no copy through the CPU (how a renderer's viewport
    // sits inside an editor window).
    Presentation,
    // A per-pixel-alpha image composited by the OS above its siblings (text
    // and widgets drawn over a Presentation window). Needs Windows 8 or later
    // and an application manifest that declares it.
    Overlay,
};

// A region of a NativeWindow's client area owned by a child native window.
// It never takes input: mouse events pass through to the parent window (and
// its handler) as if the child were not there, and it never takes focus.
// Created hidden. Move-only; must not outlive its parent.
class ChildWindow
{
public:
    ChildWindow() noexcept = default;
    ~ChildWindow();

    ChildWindow(const ChildWindow&) = delete;
    ChildWindow& operator=(const ChildWindow&) = delete;
    ChildWindow(ChildWindow&& other) noexcept;
    ChildWindow& operator=(ChildWindow&& other) noexcept;

    [[nodiscard]] static core::Result<ChildWindow, core::Error>
    Create(NativeWindow& parent, ChildWindowKind kind, memory::Allocator& allocator) noexcept;

    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_impl != nullptr;
    }

    // Position and size in the parent's client area, physical pixels. Sizes
    // below 1 hide the window.
    void SetBounds(i32 x, i32 y, i32 width, i32 height) noexcept;
    void SetVisible(bool visible) noexcept;
    [[nodiscard]] bool IsVisible() const noexcept;

    // Overlay windows: shows `premultiplied` (0xAARRGGBB with colour already
    // multiplied by alpha, top-down) at (x, y) in the parent's client area,
    // sized to the image, and makes the window visible.
    [[nodiscard]] core::Status<core::Error> ShowOverlay(const SurfaceView& premultiplied, i32 x, i32 y) noexcept;

    // HWND on Windows. Owned by the child window.
    [[nodiscard]] void* NativeHandle() const noexcept;

private:
    explicit ChildWindow(ChildWindowImpl* impl) noexcept : m_impl(impl) {}

    ChildWindowImpl* m_impl = nullptr;
};

}  // namespace cyber::application
