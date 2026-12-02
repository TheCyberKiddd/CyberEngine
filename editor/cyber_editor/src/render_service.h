#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/render_bridge/async_viewport.h>
#include <cyber/render_bridge/renderer.h>

namespace cyber::editor
{

using cyber::core::f32;
using cyber::core::f64;
using cyber::core::u32;
using cyber::core::u8;
using cyber::core::usize;

// Where the shared renderer is in its start-up, in order. The boot screen
// shows these; Ready, Failed and Disabled end it.
enum class RenderBootStage : u8
{
    LoadingPlugin = 0,  // nothing requested yet, or the plugin is loading
    CreatingDevice,     // the render thread is creating the device (a cold start compiles pipelines)
    FirstFrame,         // the device runs; the first image is on its way
    Ready,              // an image has been delivered
    Failed,             // Message() says why
    Disabled,           // real-time rendering is turned off
};

// The renderer the editor's viewports share: the plugin and one render view
// (an AsyncViewport: the device, its render thread and its scene). Like
// Unreal's single RHI device, it starts once, during the boot screen, and
// lives for the shell's lifetime, so switching workspaces or editors never
// creates a device again.
//
// One viewport at a time owns the view: it sends its camera, size, quality
// and scene and collects the frames. Others keep their last image (as
// Unreal's non-real-time viewports do) until they claim it: on the first
// paint after a workspace switch, or when the user clicks into them.
class RenderService
{
public:
    RenderService(memory::Allocator& allocator, bool enabled) noexcept;
    ~RenderService();

    RenderService(const RenderService&) = delete;
    RenderService& operator=(const RenderService&) = delete;

    // The loaded renderer, or nullptr when it is disabled or failed to load;
    // Message() then says why. Loading is attempted once.
    [[nodiscard]] render_bridge::Renderer* Acquire() noexcept;

    // Starts the shared view at the given size and quality, loading the
    // plugin first if needed. Does nothing once started or after a failure.
    // Returns false when the view is not running or starting.
    bool StartView(u32 width, u32 height, render_bridge::Quality quality) noexcept;

    // The shared view while it is starting or running, or nullptr.
    [[nodiscard]] render_bridge::AsyncViewport* View() noexcept
    {
        return m_view.IsStarted() ? &m_view : nullptr;
    }

    // Makes `owner` the viewport that drives the view. Returns true when the
    // owner changed, in which case the new owner must send everything again.
    bool Claim(const void* owner) noexcept;
    // Lets the next viewport that paints claim the view (a workspace switch).
    // With `owner`, only when it is the current owner (a viewport going away).
    void Release(const void* owner = nullptr) noexcept;
    [[nodiscard]] const void* Owner() const noexcept
    {
        return m_owner;
    }

    // The owner reports each delivered image and a failure of the view.
    void NoteFrameDelivered() noexcept
    {
        m_frameDelivered = true;
    }
    void NoteViewFailed() noexcept;

    [[nodiscard]] RenderBootStage BootStage() const noexcept;

    [[nodiscard]] const char* Message() const noexcept
    {
        return m_message;
    }

    // True once the plugin is loaded and verified.
    [[nodiscard]] bool IsReady() const noexcept
    {
        return m_renderer.IsValid();
    }

    // A short state for the status bar.
    [[nodiscard]] const char* StatusText() const noexcept;

    [[nodiscard]] memory::Allocator& Allocator() const noexcept
    {
        return *m_allocator;
    }

private:
    memory::Allocator* m_allocator;
    render_bridge::Renderer m_renderer;
    render_bridge::AsyncViewport m_view;
    const void* m_owner = nullptr;
    const char* m_message = "";
    bool m_enabled;
    bool m_attempted = false;
    bool m_viewFailed = false;
    bool m_frameDelivered = false;
};

}  // namespace cyber::editor
