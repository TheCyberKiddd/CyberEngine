#pragma once

#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/render_bridge/types.h>

namespace cyber::render_bridge
{

class RendererImpl;
class ViewportImpl;

// A loaded renderer plugin. The Photon path tracer is required to provide
// scene rendering, PBR materials, analytic shapes, environment, headless
// read-back, and progressive refinement. Move-only; must outlive its viewports.
class Renderer
{
public:
    Renderer() noexcept = default;
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    Renderer(Renderer&& other) noexcept;
    Renderer& operator=(Renderer&& other) noexcept;

    // Loads the plugin at `path` and verifies its capabilities and function
    // table. Errors carry a static message suitable for display.
    [[nodiscard]] static core::Result<Renderer, core::Error> Load(const char* path,
                                                                 memory::Allocator& allocator) noexcept;

    [[nodiscard]] const char* Name() const noexcept;
    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_impl != nullptr;
    }

    [[nodiscard]] RendererImpl* Impl() const noexcept
    {
        return m_impl;
    }

private:
    explicit Renderer(RendererImpl* impl) noexcept : m_impl(impl) {}

    RendererImpl* m_impl = nullptr;
};

// Identifies an object in a viewport. Generation-checked.
struct ObjectId
{
    u32 index = 0xFFFFFFFFu;
    u32 generation = 0;

    [[nodiscard]] bool IsValid() const noexcept
    {
        return index != 0xFFFFFFFFu;
    }
};

// One rendered view of one scene: a renderer device, its scene, and a camera.
//
// Frames are pipelined: Submit queues a frame on the GPU; ReadLatest copies the
// most recently submitted frame into host pixels, waiting only if it has not
// finished. Read the previous frame before submitting the next so CPU and GPU
// work overlap.
class Viewport
{
public:
    Viewport() noexcept = default;
    ~Viewport();

    Viewport(const Viewport&) = delete;
    Viewport& operator=(const Viewport&) = delete;
    Viewport(Viewport&& other) noexcept;
    Viewport& operator=(Viewport&& other) noexcept;

    [[nodiscard]] static core::Result<Viewport, core::Error> Create(Renderer& renderer, u32 width, u32 height,
                                                                   memory::Allocator& allocator) noexcept;

    [[nodiscard]] core::Status<core::Error> Resize(u32 width, u32 height) noexcept;
    [[nodiscard]] u32 Width() const noexcept;
    [[nodiscard]] u32 Height() const noexcept;

    [[nodiscard]] core::Result<ObjectId, core::Error> AddObject(
        Shape shape, const Transform& transform, const Material& material,
        SelectionState selection = SelectionState::None) noexcept;
    [[nodiscard]] core::Status<core::Error> UpdateObject(ObjectId id, Shape shape, const Transform& transform,
                                                        const Material& material,
                                                        SelectionState selection = SelectionState::None) noexcept;
    [[nodiscard]] core::Status<core::Error> RemoveObject(ObjectId id) noexcept;
    void RemoveAllObjects() noexcept;

    [[nodiscard]] core::Status<core::Error> SetSun(const Sun& sun) noexcept;
    void SetCamera(const Camera& camera) noexcept;
    [[nodiscard]] core::Status<core::Error> SetQuality(Quality quality) noexcept;
    [[nodiscard]] Quality GetQuality() const noexcept;
    void SetExposure(f32 ev) noexcept;
    // GPU frame-time budget in milliseconds for dynamic resolution, in the
    // manner of Unreal's r.DynamicRes.FrameTimeBudget: the renderer steers its
    // render and lighting resolution every frame to hold it (down to 50%
    // screen percentage) and its temporal upscaler reconstructs the output.
    // The quality preset's features never change; moving and still frames
    // render alike. 0 renders at the preset's full resolution.
    void SetFrameBudget(f32 milliseconds) noexcept;

    // Editor overlays (engine ADR 0018). Whether the renderer draws
    // selection outlines and debug lines; without them both calls below do
    // nothing and selections are simply not shown.
    [[nodiscard]] bool SupportsOverlays() const noexcept;
    void SetOverlayStyle(const OverlayStyle& style) noexcept;
    // Replaces the debug lines; they stay drawn until replaced (count 0
    // clears them). Unsupported or over the renderer's limit: an error.
    [[nodiscard]] core::Status<core::Error> SetDebugLines(const DebugLine* lines, usize count) noexcept;

    [[nodiscard]] core::Status<core::Error> Submit() noexcept;
    // Copies the latest submitted frame into `pixels` (0xAARRGGBB words,
    // `strideInPixels` >= Width()). Fails if nothing has been submitted.
    [[nodiscard]] core::Status<core::Error> ReadLatest(u32* pixels, usize strideInPixels) noexcept;
    [[nodiscard]] bool HasPendingFrame() const noexcept;
    // True when ReadLatest would return without waiting for the GPU. Never
    // blocks; renderers without a frame status query report true.
    [[nodiscard]] bool IsFrameReady() const noexcept;

    // Pipelined read-back, so the GPU never waits for the host: submit frame
    // n + 1, then read frame n while the GPU renders n + 1. Frames count from 0
    // per viewport (SubmittedFrames() is the next one). Only the last two
    // submitted frames can be read, and a resize or quality change drops them.
    // Without renderer support (SupportsFrameCapture() false) use ReadLatest.
    [[nodiscard]] bool SupportsFrameCapture() const noexcept;
    [[nodiscard]] u64 SubmittedFrames() const noexcept;
    // True once the GPU has finished `frame`. Never blocks.
    [[nodiscard]] bool IsFrameDone(u64 frame) const noexcept;
    // Copies `frame` into `pixels` (as ReadLatest), waiting for it if needed.
    [[nodiscard]] core::Status<core::Error> ReadFrame(u64 frame, u32* pixels, usize strideInPixels) noexcept;

    // Direct presentation (CG_CAPABILITY_PRESENT, ADR 0016): frames render
    // straight into a native window's swapchain and are shown by the OS
    // compositor, with no read-back and no copy through the CPU. `window` is
    // an HWND on Windows, borrowed: it must outlive its attachment; its client
    // size is the viewport's (Resize follows). nullptr returns to read-back.
    [[nodiscard]] bool SupportsPresentation() const noexcept;
    [[nodiscard]] core::Status<core::Error> SetPresentTarget(const void* window) noexcept;
    [[nodiscard]] bool IsPresenting() const noexcept;
    // While presenting: blocks until the window can take the next frame (at
    // most `timeoutMilliseconds`), so a frame starts as late as it can and
    // shows the freshest input. Call it right before taking the camera.
    void WaitForNextFrame(u32 timeoutMilliseconds) noexcept;

    [[nodiscard]] FrameStats Stats() const noexcept;
    // The renderer's most recent diagnostic message, or an empty string.
    [[nodiscard]] const char* LastMessage() const noexcept;

    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_impl != nullptr;
    }

private:
    explicit Viewport(ViewportImpl* impl) noexcept : m_impl(impl) {}

    ViewportImpl* m_impl = nullptr;
};

}  // namespace cyber::render_bridge
