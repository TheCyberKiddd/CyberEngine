#pragma once

#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/editor/scene.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/render_bridge/async_viewport.h>
#include <cyber/render_bridge/types.h>

namespace cyber::editor
{

// Describes what the renderer draws for `scene`: every mesh visible in the
// viewport (keyed by its index in the scene) and the first visible light as the
// sun. Selected meshes carry their selection, which the renderer outlines
// (ADR 0018). `desc` points into `items`, which must outlive its use.
[[nodiscard]] bool DescribeScene(const Scene& scene, memory::DynamicArray<render_bridge::SceneItem>& items,
                                 render_bridge::SceneDesc& desc) noexcept;

// The index of the visible, selectable mesh a ray from `origin` along
// `direction` (any length) meets first, or -1: what a click in the viewport
// selects (ADR 0018).
[[nodiscard]] i32 PickSceneObject(const Scene& scene, const f32 origin[3], const f32 direction[3]) noexcept;

// Appends the wireframe of an object's hitbox (ADR 0018): the box, three
// circles for a sphere, two rings and four sides for a cylinder. The ground
// plane is infinite, so, as Unreal draws infinite planes, it shows a 60 m
// window around `anchor` (the camera), snapped to a world-aligned 10 m grid,
// with grid lines every 10 m; without an anchor, around the plane's origin.
// Nothing for objects without a hitbox.
// False when out of memory.
[[nodiscard]] bool AppendHitboxLines(const SceneObject& object,
                                     memory::DynamicArray<render_bridge::DebugLine>& lines,
                                     const f32* anchor = nullptr) noexcept;

// GPU time per frame by stage, averaged, in milliseconds.
struct RendererTimings
{
    u32 frames = 0;
    f64 total = 0.0;
    f64 visibility = 0.0;
    f64 lighting = 0.0;
    f64 denoise = 0.0;
    f64 post = 0.0;
    f64 renderPixels = 0.0;  // average render resolution (dynamic resolution)
    f64 cpuSubmit = 0.0;     // host milliseconds recording and submitting a frame
    f64 cpuRead = 0.0;       // host milliseconds reading a frame back (including any wait)
    f64 peak = 0.0;          // the slowest frame's GPU milliseconds (hitches)
    f64 wallPeak = 0.0;      // the longest host frame interval, submit to submit
};

struct RendererBenchmarkResult
{
    // The camera orbiting every frame (no accumulation), then standing still.
    RendererTimings moving;
    RendererTimings still;
    f64 wallSecondsMoving = 0.0;  // the timed moving frames, after the warm-up
    // The tier the last frame was rendered at (what Quality::Auto chose).
    render_bridge::Quality tier = render_bridge::Quality::Medium;
};

// An orbit view: the eye is target + (yaw, pitch) direction * distance, as
// the viewport's "User Perspective" camera. The defaults are the editor's
// startup view.
struct BenchmarkView
{
    f32 target[3] = {0.0f, 0.0f, 1.0f};
    f32 distance = 22.0f;
    f32 yawDegrees = -118.0f;
    f32 pitchDegrees = 28.0f;
    bool showHitboxes = false;  // draw every mesh's hitbox as debug lines (ADR 0018)
};

// Renders the default scene headless at `quality` with the editor's renderer
// plugin: `movingFrames` frames orbiting the camera, then `stillFrames` still
// frames. `frameBudgetMs` > 0 turns on dynamic resolution with that GPU budget;
// `dumpPrefix` (optional) saves the last moving and still frames as
// <prefix>_moving.bmp and <prefix>_still.bmp. The camera swings around `view`.
// Blocks; meant for the command line.
[[nodiscard]] core::Status<core::Error> RunRendererBenchmark(memory::Allocator& allocator, u32 width, u32 height,
                                                             render_bridge::Quality quality, u32 movingFrames,
                                                             u32 stillFrames, f32 frameBudgetMs, const char* dumpPrefix,
                                                             const BenchmarkView& view,
                                                             RendererBenchmarkResult& out) noexcept;

}  // namespace cyber::editor
