#include "render_service.h"

#include <cyber/editor/render_scene.h>
#include <cyber/render_bridge/conversion.h>
#include <cyber/platform/time.h>

#include <cyber/widgets/surface.h>

#include <cmath>
#include <cstring>
#include <cstdio>

namespace cyber::editor
{
namespace
{

constexpr f32 kDegreesToRadians = 0.017453292519943295f;
// Frames skipped before timing: pipelines warm up and the frame slots fill.
constexpr u32 kWarmupFrames = 8;

// The orbit `view` turned by `yawOffset`.
render_bridge::Camera OrbitCamera(const BenchmarkView& view, f32 yawOffset) noexcept
{
    const f32 yaw = (view.yawDegrees + yawOffset) * kDegreesToRadians;
    const f32 pitch = view.pitchDegrees * kDegreesToRadians;
    const f32 toEye[3] = {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
    render_bridge::Camera camera;
    for (int i = 0; i < 3; ++i)
    {
        camera.position[i] = view.target[i] + toEye[i] * view.distance;
        camera.forward[i] = -toEye[i];
    }
    camera.verticalFovDegrees = 60.0f;
    return camera;
}

void Accumulate(RendererTimings& timings, const render_bridge::FrameStats& stats) noexcept
{
    ++timings.frames;
    timings.total += stats.gpuMilliseconds;
    timings.peak = stats.gpuMilliseconds > timings.peak ? stats.gpuMilliseconds : timings.peak;
    timings.visibility += stats.visibilityMilliseconds;
    timings.lighting += stats.lightingMilliseconds;
    timings.denoise += stats.denoiseMilliseconds;
    timings.post += stats.postMilliseconds;
    timings.renderPixels += static_cast<f64>(stats.renderWidth) * static_cast<f64>(stats.renderHeight);
}

// Writes `<prefix>_<name>.bmp` from 0xAARRGGBB pixels; nothing without a prefix.
bool Dump(memory::Allocator& allocator, const char* prefix, const char* name, const u32* pixels, u32 width,
          u32 height) noexcept
{
    if (prefix == nullptr || prefix[0] == '\0')
    {
        return true;
    }
    char path[1024];
    if (std::snprintf(path, sizeof(path), "%s_%s.bmp", prefix, name) >= static_cast<int>(sizeof(path)))
    {
        return false;
    }
    widgets::Surface surface(allocator);
    if (!surface.Resize(static_cast<widgets::i32>(width), static_cast<widgets::i32>(height)))
    {
        return false;
    }
    const usize count = static_cast<usize>(width) * static_cast<usize>(height);
    for (usize i = 0; i < count; ++i)
    {
        surface.Pixels()[i] = pixels[i];
    }
    return surface.SaveBmp(path).IsOk();
}

void Average(RendererTimings& timings) noexcept
{
    if (timings.frames == 0)
    {
        return;
    }
    const auto n = static_cast<f64>(timings.frames);
    timings.total /= n;
    timings.visibility /= n;
    timings.lighting /= n;
    timings.denoise /= n;
    timings.post /= n;
    timings.renderPixels /= n;
    timings.cpuSubmit /= n;
    timings.cpuRead /= n;
}

}  // namespace

core::Status<core::Error> RunRendererBenchmark(memory::Allocator& allocator, u32 width, u32 height,
                                               render_bridge::Quality quality, u32 movingFrames, u32 stillFrames,
                                               f32 frameBudgetMs, const char* dumpPrefix,
                                               const BenchmarkView& view, RendererBenchmarkResult& out) noexcept
{
    using StatusType = core::Status<core::Error>;
    out = RendererBenchmarkResult{};
    RenderService service(allocator, true);
    render_bridge::Renderer* renderer = service.Acquire();
    if (renderer == nullptr)
    {
        return StatusType::Err(core::Error{core::ErrorCode::NotFound, service.Message()});
    }
    auto created = render_bridge::Viewport::Create(*renderer, width, height, allocator);
    if (created.IsError())
    {
        return StatusType::Err(created.Error());
    }
    render_bridge::Viewport viewport = static_cast<render_bridge::Viewport&&>(created.Value());
    if (viewport.SetQuality(quality).IsError())
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "the renderer refused the quality preset"});
    }
    viewport.SetFrameBudget(frameBudgetMs);

    Scene scene(allocator);
    scene.PopulateDefault();
    memory::DynamicArray<render_bridge::SceneItem> items(allocator);
    render_bridge::SceneDesc desc;
    if (!DescribeScene(scene, items, desc))
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "out of memory describing the scene"});
    }
    // The object the animated phase moves: the first box of the scene that is
    // not a wall (a cube), as a user dragging it would.
    render_bridge::ObjectId animatedId{};
    render_bridge::SceneItem animatedItem{};
    for (usize i = 0; i < desc.count; ++i)
    {
        const render_bridge::SceneItem& item = desc.items[i];
        auto added = viewport.AddObject(item.shape, item.transform, item.material, item.selection);
        if (added.IsError())
        {
            return StatusType::Err(core::Error{core::ErrorCode::Internal, "the renderer refused an object"});
        }
        const SceneObject& object = scene.Object(static_cast<usize>(item.key));
        if (!animatedId.IsValid() && std::strncmp(object.name.CStr(), "Cube", 4) == 0)
        {
            animatedId = added.Value();
            animatedItem = item;
        }
    }
    render_bridge::Sun sun = desc.sun;
    if (!desc.hasSun)
    {
        sun.intensity = 0.0f;
    }
    (void)viewport.SetSun(sun);
    // --hitboxes: every mesh's hitbox as debug lines (ADR 0018).
    if (view.showHitboxes && viewport.SupportsOverlays())
    {
        // Every visible mesh's hitbox, as the Hitboxes tab draws it for the
        // selection (ADR 0018); the ground's window sits around the view's target.
        memory::DynamicArray<render_bridge::DebugLine> lines(allocator);
        for (usize i = 0; i < scene.ObjectCount(); ++i)
        {
            const SceneObject& object = scene.Object(i);
            if (scene.IsVisibleInViewport(object) && !AppendHitboxLines(object, lines, view.target))
            {
                break;
            }
        }
        if (viewport.SetDebugLines(lines.Data(), lines.Size()).IsError())
        {
            return StatusType::Err(core::Error{core::ErrorCode::Internal, "the renderer refused the debug lines"});
        }
    }

    memory::DynamicArray<u32> pixels(allocator);
    if (!pixels.TryResize(static_cast<usize>(width) * static_cast<usize>(height)))
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "out of memory for the frame"});
    }
    // As the viewport's render thread does: with a renderer that reads back a
    // specific frame, two frames in flight (submit frame n, then read frame
    // n - 1 while the GPU renders n); otherwise submit, then read back.
    const bool pipelined = viewport.SupportsFrameCapture();
    // When the previous frame finished, for the longest frame-to-frame interval.
    f64 lastEnd = platform::Clock::NowSeconds();
    const auto frame = [&](u32 index, bool moving, RendererTimings& timings) noexcept -> bool {
        // Moving: the camera swings +-20 degrees around the default view
        // (up to about 1 degree per frame), so every frame moves while the
        // scene stays in view; still: the default view.
        const f32 swing = moving ? 20.0f * std::sin(static_cast<f32>(index) * 0.05f) : 0.0f;
        viewport.SetCamera(OrbitCamera(view, swing));
        const f64 t0 = platform::Clock::NowSeconds();
        if (viewport.Submit().IsError())
        {
            return false;
        }
        const f64 t1 = platform::Clock::NowSeconds();
        const u64 submitted = viewport.SubmittedFrames();
        if (pipelined)
        {
            if (submitted >= 2 && viewport.ReadFrame(submitted - 2, pixels.Data(), width).IsError())
            {
                return false;
            }
        }
        else if (viewport.ReadLatest(pixels.Data(), width).IsError())
        {
            return false;
        }
        const f64 t2 = platform::Clock::NowSeconds();
        if (index >= kWarmupFrames)
        {
            Accumulate(timings, viewport.Stats());
            timings.cpuSubmit += (t1 - t0) * 1000.0;
            timings.cpuRead += (t2 - t1) * 1000.0;
            const f64 interval = (t2 - lastEnd) * 1000.0;
            timings.wallPeak = interval > timings.wallPeak ? interval : timings.wallPeak;
        }
        lastEnd = t2;
        return true;
    };
    // The newest frame, for the dumps (waits for it).
    const auto latest = [&]() noexcept -> bool { return viewport.ReadLatest(pixels.Data(), width).IsOk(); };

    // Wall time over the timed frames only: the warm-up includes the first
    // frames at full resolution, before dynamic resolution has settled.
    f64 timedStart = platform::Clock::NowSeconds();
    for (u32 i = 0; i < movingFrames + kWarmupFrames; ++i)
    {
        if (i == kWarmupFrames)
        {
            timedStart = platform::Clock::NowSeconds();
        }
        if (!frame(i, true, out.moving))
        {
            return StatusType::Err(core::Error{core::ErrorCode::Internal, "the renderer failed a frame"});
        }
    }
    out.wallSecondsMoving = platform::Clock::NowSeconds() - timedStart;
    if (!latest() || !Dump(allocator, dumpPrefix, "moving", pixels.Data(), width, height))
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "could not write the moving frame"});
    }
    // Dumps only: the last moving view held still, so a temporal artefact
    // (gone once settled) and a shading one (still there) can be told apart.
    if (dumpPrefix != nullptr)
    {
        const f32 lastSwing = 20.0f * std::sin(static_cast<f32>(movingFrames + kWarmupFrames - 1) * 0.05f);
        for (u32 i = 0; i < 40; ++i)
        {
            viewport.SetCamera(OrbitCamera(view, lastSwing));
            if (viewport.Submit().IsError() || !latest())
            {
                return StatusType::Err(core::Error{core::ErrorCode::Internal, "the renderer failed a frame"});
            }
        }
        if (!Dump(allocator, dumpPrefix, "moving_settled", pixels.Data(), width, height))
        {
            return StatusType::Err(core::Error{core::ErrorCode::Internal, "could not write the settled frame"});
        }
    }
    for (u32 i = 0; i < stillFrames + kWarmupFrames; ++i)
    {
        if (!frame(i, false, out.still))
        {
            return StatusType::Err(core::Error{core::ErrorCode::Internal, "the renderer failed a frame"});
        }
    }
    if (!latest() || !Dump(allocator, dumpPrefix, "still", pixels.Data(), width, height))
    {
        return StatusType::Err(core::Error{core::ErrorCode::Internal, "could not write the still frame"});
    }
    // Animated (dumps only): the camera still while one object slides back
    // and forth, as when a user drags it; two consecutive frames show any
    // frame-to-frame noise the change causes elsewhere in the image.
    if (dumpPrefix != nullptr && animatedId.IsValid())
    {
        constexpr u32 kAnimatedFrames = 48;
        RendererTimings animated;
        for (u32 i = 0; i < kAnimatedFrames; ++i)
        {
            render_bridge::Transform moved = animatedItem.transform;
            moved.location[0] += 2.0f * std::sin(static_cast<f32>(i) * 0.08f);
            if (viewport.UpdateObject(animatedId, animatedItem.shape, moved, animatedItem.material).IsError() ||
                !frame(i, false, animated))
            {
                return StatusType::Err(core::Error{core::ErrorCode::Internal, "the renderer failed a frame"});
            }
            if (i + 2 >= kAnimatedFrames)
            {
                if (!latest() || !Dump(allocator, dumpPrefix, i + 2 == kAnimatedFrames ? "animated_a" : "animated_b",
                                       pixels.Data(), width, height))
                {
                    return StatusType::Err(core::Error{core::ErrorCode::Internal, "could not write an animated frame"});
                }
            }
        }
    }
    out.tier = viewport.Stats().tier;
    Average(out.moving);
    Average(out.still);
    return StatusType::Ok();
}

}  // namespace cyber::editor
