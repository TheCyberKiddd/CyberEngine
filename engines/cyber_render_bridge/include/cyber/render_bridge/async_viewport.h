#pragma once

#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/render_bridge/renderer.h>
#include <cyber/render_bridge/types.h>

namespace cyber::render_bridge
{

class AsyncViewportImpl;

// One object of a scene description. `key` identifies the object across
// descriptions; a different sequence of keys rebuilds the renderer's scene,
// the same sequence updates only the objects whose values changed.
struct SceneItem
{
    u64 key = 0;
    Shape shape = Shape::Box;
    Transform transform{};
    Material material{};
    // Outlined on screen (engine ADR 0018); a change re-renders nothing but
    // the outline.
    SelectionState selection = SelectionState::None;
};

// What a viewport draws. The items and lines are copied; the caller keeps
// ownership.
struct SceneDesc
{
    const SceneItem* items = nullptr;
    usize count = 0;
    bool hasSun = false;
    Sun sun{};
    // Debug lines over the image (engine ADR 0018), drawn until the next
    // description; ignored by renderers without overlays.
    const DebugLine* lines = nullptr;
    usize lineCount = 0;
};

enum class AsyncViewportState : u8
{
    Starting,  // the render thread is creating the device (a cold start compiles pipelines)
    Running,
    Failed,    // FailureMessage() says why
};

// A viewport rendered on its own thread.
//
// The render thread owns the renderer device and makes every renderer call:
// device creation, scene updates, submission, and read-back. The owner thread
// only describes what to draw and collects finished frames, so the UI never
// waits for the GPU, and the GPU never waits for the UI. Descriptions coalesce:
// the render thread applies the latest one before each frame.
//
// The render thread refines while the image is not converged and sleeps once
// it is, until the description changes. The wake callback runs on the render
// thread whenever a new frame or a state change is ready; it must be safe to
// call from any thread (for example widgets::Host::RequestFrame).
//
// Not movable. Destroying it stops and joins the render thread.
class AsyncViewport
{
public:
    using WakeFunction = void (*)(void* user) noexcept;

    explicit AsyncViewport(memory::Allocator& allocator) noexcept;
    ~AsyncViewport();

    AsyncViewport(const AsyncViewport&) = delete;
    AsyncViewport& operator=(const AsyncViewport&) = delete;

    // Starts the render thread. `renderer` must outlive this object. Fails
    // only when the thread cannot start; renderer failures arrive later as the
    // Failed state.
    [[nodiscard]] core::Status<core::Error> Start(Renderer& renderer, u32 width, u32 height, Quality quality,
                                                  WakeFunction wake, void* user) noexcept;
    // Stops and joins the render thread and destroys the device. Idempotent.
    void Stop() noexcept;

    [[nodiscard]] bool IsStarted() const noexcept;

    void SetScene(const SceneDesc& scene) noexcept;
    void SetCamera(const Camera& camera) noexcept;
    void SetQuality(Quality quality) noexcept;
    void SetExposure(f32 ev) noexcept;
    // Selection outline and debug line colours and widths (engine ADR 0018).
    void SetOverlayStyle(const OverlayStyle& style) noexcept;
    // See Viewport::SetFrameBudget.
    void SetFrameBudget(f32 milliseconds) noexcept;
    // The share of the GPU (0.2..1) the render thread uses while it refines an
    // unchanged image: after each such frame it pauses so the desktop and the
    // UI, which need the same GPU, stay responsive. 1 renders back to back.
    // Frames for a change (camera, scene, size) are never delayed.
    void SetGpuShare(f32 share) noexcept;
    // Sizes below 16 are ignored.
    void Resize(u32 width, u32 height) noexcept;

    // When a frame newer than the last one taken is ready, exchanges it with
    // `pixels` (0xAARRGGBB, tightly packed) without copying and returns true;
    // `pixels` then holds width x height texels. The array handed in is
    // reused for a later frame.
    [[nodiscard]] bool TakeFrame(memory::DynamicArray<u32>& pixels, u32& width, u32& height,
                                 FrameStats& stats) noexcept;

    // Presents frames straight into `window` (an HWND on Windows, sized to the
    // viewport and owned by the caller, who keeps it alive until it is
    // detached) instead of reading them back (ADR 0016). nullptr returns to
    // read-back. Applied on the render thread; IsPresenting says when it took
    // effect. Renderers that cannot present keep reading back.
    void SetPresentTarget(const void* window) noexcept;
    [[nodiscard]] bool IsPresenting() const noexcept;
    // Frames presented to the window since the last call, with the latest
    // statistics in `stats` when there were any.
    [[nodiscard]] u32 TakePresentedFrames(FrameStats& stats) noexcept;

    [[nodiscard]] AsyncViewportState State() const noexcept;
    // Static text for display; empty unless the state is Failed.
    [[nodiscard]] const char* FailureMessage() const noexcept;
    // True while the render thread has work: refining, or a change not yet drawn.
    [[nodiscard]] bool IsBusy() const noexcept;

private:
    memory::Allocator* m_allocator;
    AsyncViewportImpl* m_impl = nullptr;
};

}  // namespace cyber::render_bridge
