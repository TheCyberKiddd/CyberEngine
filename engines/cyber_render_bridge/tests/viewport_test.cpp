#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/platform/time.h>
#include <cyber/render_bridge/async_viewport.h>
#include <cyber/render_bridge/renderer.h>


#include <cstdio>
#include <cstdlib>

#include <vector>

using namespace cyber;
using namespace cyber::render_bridge;

#if defined(CYBER_TEST_RENDERER_PLUGIN)

CE_TEST(MissingPluginFailsWithAMessage)
{
    memory::HeapAllocator allocator;
    auto renderer = Renderer::Load("definitely_not_a_renderer.dll", allocator);
    CE_EXPECT_TRUE(renderer.IsError());
}

CE_TEST(ViewportRendersAPathTracedSceneFromEngineSpace)
{
    memory::HeapAllocator allocator;
    auto renderer = Renderer::Load(CYBER_TEST_RENDERER_PLUGIN, allocator);
    CE_REQUIRE(renderer.IsOk());
    CE_EXPECT_TRUE(renderer.Value().Name()[0] != '\0');

    constexpr u32 kWidth = 192;
    constexpr u32 kHeight = 120;
    auto created = Viewport::Create(renderer.Value(), kWidth, kHeight, allocator);
    if (created.IsError() && created.Error().code == core::ErrorCode::Unsupported)
    {
        std::printf("    skipped: %s\n", created.Error().message);
        return;
    }
    CE_REQUIRE(created.IsOk());
    Viewport& viewport = created.Value();

    // Engine space: Z up. A ground plane and an orange box resting on it.
    Material ground;
    ground.baseColor[0] = ground.baseColor[1] = ground.baseColor[2] = 0.55f;
    auto plane = viewport.AddObject(Shape::Plane, Transform{}, ground);
    CE_REQUIRE(plane.IsOk());
    Material orange;
    orange.baseColor[0] = 0.9f;
    orange.baseColor[1] = 0.25f;
    orange.baseColor[2] = 0.05f;
    Transform box;
    box.location[2] = 1.0f;
    auto cube = viewport.AddObject(Shape::Box, box, orange);
    CE_REQUIRE(cube.IsOk());

    Camera camera;
    camera.position[0] = 0.0f;
    camera.position[1] = -8.0f;
    camera.position[2] = 1.5f;
    camera.forward[0] = 0.0f;
    camera.forward[1] = 1.0f;
    camera.forward[2] = -0.05f;
    viewport.SetCamera(camera);

    std::vector<u32> pixels(kWidth * kHeight);
    for (int frame = 0; frame < 16; ++frame)
    {
        if (viewport.HasPendingFrame())
        {
            CE_REQUIRE(viewport.ReadLatest(pixels.data(), kWidth).IsOk());
        }
        CE_REQUIRE(viewport.Submit().IsOk());
    }
    CE_REQUIRE(viewport.ReadLatest(pixels.data(), kWidth).IsOk());
    CE_EXPECT_FALSE(viewport.HasPendingFrame());

    auto channel = [](u32 pixel, int shift) { return static_cast<int>((pixel >> shift) & 0xFFu); };
    // Sky above the horizon is blue-dominant; the box in the middle is
    // orange-dominant (red channel well above blue).
    const u32 sky = pixels[3 * kWidth + kWidth / 2];
    CE_EXPECT_TRUE(channel(sky, 0) > channel(sky, 16));
    const u32 center = pixels[(kHeight / 2 + 6) * kWidth + kWidth / 2];
    CE_EXPECT_TRUE(channel(center, 16) > channel(center, 0) + 30);
    CE_EXPECT_EQ(center >> 24, 0xFFu);

    // Updating and removing objects keeps the scene consistent.
    orange.baseColor[2] = 0.9f;
    CE_EXPECT_TRUE(viewport.UpdateObject(cube.Value(), Shape::Box, box, orange).IsOk());
    CE_EXPECT_TRUE(viewport.RemoveObject(cube.Value()).IsOk());
    CE_EXPECT_TRUE(viewport.RemoveObject(cube.Value()).IsError());
    CE_EXPECT_TRUE(viewport.Resize(160, 100).IsOk());
    CE_EXPECT_TRUE(viewport.Submit().IsOk());
    std::vector<u32> small(160 * 100);
    CE_EXPECT_TRUE(viewport.ReadLatest(small.data(), 160).IsOk());
    const FrameStats stats = viewport.Stats();
    CE_EXPECT_TRUE(stats.framesSubmitted >= 17u);
}

// ADR 0018: a selected object gets an outline in the style's colour, and
// debug lines are drawn over the image; neither appears without a selection
// or lines.
CE_TEST(ViewportOutlinesTheSelectionAndDrawsDebugLines)
{
    memory::HeapAllocator allocator;
    auto renderer = Renderer::Load(CYBER_TEST_RENDERER_PLUGIN, allocator);
    CE_REQUIRE(renderer.IsOk());
    constexpr u32 kWidth = 192;
    constexpr u32 kHeight = 120;
    auto created = Viewport::Create(renderer.Value(), kWidth, kHeight, allocator);
    if (created.IsError() && created.Error().code == core::ErrorCode::Unsupported)
    {
        std::printf("    skipped: %s\n", created.Error().message);
        return;
    }
    CE_REQUIRE(created.IsOk());
    Viewport& viewport = created.Value();
    if (!viewport.SupportsOverlays())
    {
        std::printf("    skipped: the renderer draws no overlays\n");
        return;
    }
    // Colours no grey box, grey ground or blue sky can produce.
    OverlayStyle style;
    style.activeColor[0] = 0.0f;
    style.activeColor[1] = 1.0f;
    style.activeColor[2] = 0.0f;
    viewport.SetOverlayStyle(style);

    Material grey;
    grey.baseColor[0] = grey.baseColor[1] = grey.baseColor[2] = 0.5f;
    CE_REQUIRE(viewport.AddObject(Shape::Plane, Transform{}, grey).IsOk());
    Transform box;
    box.location[2] = 1.0f;
    auto cube = viewport.AddObject(Shape::Box, box, grey);
    CE_REQUIRE(cube.IsOk());
    // In front of the box, looking at it (the default camera stands elsewhere).
    Camera camera;
    camera.position[0] = 0.0f;
    camera.position[1] = -8.0f;
    camera.position[2] = 1.5f;
    camera.forward[0] = 0.0f;
    camera.forward[1] = 1.0f;
    camera.forward[2] = -0.05f;
    viewport.SetCamera(camera);

    std::vector<u32> pixels(kWidth * kHeight);
    auto render = [&]() -> bool {
        for (int frame = 0; frame < 6; ++frame)
        {
            if (!viewport.Submit().IsOk())
            {
                return false;
            }
        }
        return viewport.ReadLatest(pixels.data(), kWidth).IsOk();
    };
    auto count = [&](int r, int g, int b) {
        int n = 0;
        for (u32 pixel : pixels)
        {
            const int pr = static_cast<int>((pixel >> 16) & 0xFFu);
            const int pg = static_cast<int>((pixel >> 8) & 0xFFu);
            const int pb = static_cast<int>(pixel & 0xFFu);
            n += (std::abs(pr - r) < 40 && std::abs(pg - g) < 40 && std::abs(pb - b) < 40) ? 1 : 0;
        }
        return n;
    };

    CE_REQUIRE(render());
    CE_EXPECT_EQ(count(0, 255, 0), 0);

    CE_REQUIRE(viewport.UpdateObject(cube.Value(), Shape::Box, box, grey, SelectionState::Active).IsOk());
    CE_REQUIRE(render());
    const int outline = count(0, 255, 0);
    // Stable: a still view outlines exactly the same pixels frame after
    // frame (no temporal jitter reaches the outline).
    std::vector<u32> first = pixels;
    CE_REQUIRE(render());
    int changed = 0;
    for (usize i = 0; i < pixels.size(); ++i)
    {
        const bool wasGreen = ((first[i] >> 8) & 0xFFu) > 200 && ((first[i] >> 16) & 0xFFu) < 60;
        const bool isGreen = ((pixels[i] >> 8) & 0xFFu) > 200 && ((pixels[i] >> 16) & 0xFFu) < 60;
        changed += wasGreen != isGreen ? 1 : 0;
    }
    CE_EXPECT_EQ(changed, 0);
    // The box covers about 30 x 30 pixels: its outline is over a hundred.
    CE_EXPECT_TRUE(outline > 80);

    // A magenta line across the sky above the box (3 m up is inside the
    // 40 degree view; 4 m would be just above its top edge).
    DebugLine line;
    line.start[0] = -20.0f;
    line.start[2] = 3.0f;
    line.end[0] = 20.0f;
    line.end[2] = 3.0f;
    line.color[0] = 1.0f;
    line.color[1] = 0.0f;
    line.color[2] = 1.0f;
    CE_REQUIRE(viewport.SetDebugLines(&line, 1).IsOk());
    CE_REQUIRE(render());
    // Unbroken: exactly one line pixel in every column.
    CE_EXPECT_EQ(count(255, 0, 255), static_cast<int>(kWidth));
    CE_REQUIRE(viewport.SetDebugLines(nullptr, 0).IsOk());
    CE_REQUIRE(render());
    CE_EXPECT_EQ(count(255, 0, 255), 0);

    // Deselecting removes the outline.
    CE_REQUIRE(viewport.UpdateObject(cube.Value(), Shape::Box, box, grey, SelectionState::None).IsOk());
    CE_REQUIRE(render());
    CE_EXPECT_EQ(count(0, 255, 0), 0);
}

CE_TEST(FrameReadinessIsReportedWithoutWaiting)
{
    memory::HeapAllocator allocator;
    auto renderer = Renderer::Load(CYBER_TEST_RENDERER_PLUGIN, allocator);
    CE_REQUIRE(renderer.IsOk());
    auto created = Viewport::Create(renderer.Value(), 96, 64, allocator);
    if (created.IsError() && created.Error().code == core::ErrorCode::Unsupported)
    {
        std::printf("    skipped: %s\n", created.Error().message);
        return;
    }
    CE_REQUIRE(created.IsOk());
    Viewport& viewport = created.Value();
    CE_EXPECT_TRUE(viewport.IsFrameReady());  // nothing in flight
    CE_REQUIRE(viewport.Submit().IsOk());
    // Polling never blocks; the frame finishes eventually.
    bool ready = false;
    for (int i = 0; i < 2000000 && !ready; ++i)
    {
        ready = viewport.IsFrameReady();
    }
    std::vector<u32> pixels(96 * 64);
    CE_REQUIRE(viewport.ReadLatest(pixels.data(), 96).IsOk());
    CE_EXPECT_TRUE(viewport.IsFrameReady());
    const FrameStats stats = viewport.Stats();
    CE_EXPECT_TRUE(stats.gpuMilliseconds <= 0.0f ||
                   stats.lightingMilliseconds <= stats.gpuMilliseconds + 0.001f);
}

CE_TEST(PipelinedReadBackKeepsTwoFramesInFlight)
{
    memory::HeapAllocator allocator;
    auto renderer = Renderer::Load(CYBER_TEST_RENDERER_PLUGIN, allocator);
    CE_REQUIRE(renderer.IsOk());
    auto created = Viewport::Create(renderer.Value(), 96, 64, allocator);
    if (created.IsError() && created.Error().code == core::ErrorCode::Unsupported)
    {
        std::printf("    skipped: %s\n", created.Error().message);
        return;
    }
    CE_REQUIRE(created.IsOk());
    Viewport& viewport = created.Value();
    if (!viewport.SupportsFrameCapture())
    {
        std::printf("    skipped: the renderer has no frame capture\n");
        return;
    }
    viewport.SetFrameBudget(16.0f);
    std::vector<u32> pixels(96 * 64);
    CE_EXPECT_EQ(viewport.SubmittedFrames(), static_cast<u64>(0));
    // Submit frame n, then read frame n - 1 while the GPU renders n.
    for (u64 n = 0; n < 6; ++n)
    {
        CE_REQUIRE(viewport.Submit().IsOk());
        CE_EXPECT_EQ(viewport.SubmittedFrames(), n + 1);
        if (n > 0)
        {
            CE_REQUIRE(viewport.ReadFrame(n - 1, pixels.data(), 96).IsOk());
            CE_EXPECT_TRUE(viewport.IsFrameDone(n - 1));
        }
    }
    // Frames older than the last two are gone; the latest one reads fine.
    CE_EXPECT_TRUE(viewport.ReadFrame(2, pixels.data(), 96).IsError());
    CE_REQUIRE(viewport.ReadFrame(5, pixels.data(), 96).IsOk());
    CE_EXPECT_FALSE(viewport.HasPendingFrame());
    // A resize drops the frames in flight.
    CE_REQUIRE(viewport.Resize(80, 48).IsOk());
    CE_EXPECT_TRUE(viewport.ReadFrame(5, pixels.data(), 96).IsError());
}

CE_TEST(AsyncViewportRendersOnItsOwnThreadAndConverges)
{
    memory::HeapAllocator allocator;
    auto renderer = Renderer::Load(CYBER_TEST_RENDERER_PLUGIN, allocator);
    CE_REQUIRE(renderer.IsOk());

    AsyncViewport viewport(allocator);
    CE_REQUIRE(viewport.Start(renderer.Value(), 128, 80, Quality::Medium, nullptr, nullptr).IsOk());
    SceneItem items[2];
    items[0].key = 1;
    items[0].shape = Shape::Plane;
    items[1].key = 2;
    items[1].shape = Shape::Box;
    items[1].transform.location[2] = 1.0f;
    items[1].material.baseColor[0] = 0.9f;
    items[1].material.baseColor[1] = 0.25f;
    items[1].material.baseColor[2] = 0.05f;
    SceneDesc scene;
    scene.items = items;
    scene.count = 2;
    scene.hasSun = true;
    viewport.SetScene(scene);
    Camera camera;
    camera.position[0] = 0.0f;
    camera.position[1] = -8.0f;
    camera.position[2] = 1.5f;
    camera.forward[0] = 0.0f;
    camera.forward[1] = 1.0f;
    camera.forward[2] = -0.05f;
    viewport.SetCamera(camera);

    // Frames arrive while the owner keeps going; the thread goes idle once
    // the image converges (bounded wait for slow or cold GPUs).
    memory::DynamicArray<u32> pixels(allocator);
    u32 width = 0;
    u32 height = 0;
    FrameStats stats;
    u32 frames = 0;
    const platform::Clock clock;
    while (clock.Seconds() < 240.0)
    {
        if (viewport.State() == AsyncViewportState::Failed)
        {
            std::printf("    skipped: %s\n", viewport.FailureMessage());
            return;
        }
        if (viewport.TakeFrame(pixels, width, height, stats))
        {
            ++frames;
        }
        if (frames > 0 && !viewport.IsBusy() && !viewport.TakeFrame(pixels, width, height, stats))
        {
            break;
        }
        platform::SleepUntilSeconds(platform::Clock::NowSeconds() + 0.002);
    }
    CE_REQUIRE(frames > 0u);
    CE_EXPECT_EQ(width, 128u);
    CE_EXPECT_EQ(height, 80u);
    CE_EXPECT_TRUE(stats.converged);
    CE_EXPECT_FALSE(viewport.IsBusy());
    const u32 center = pixels[(height / 2 + 4) * width + width / 2];
    CE_EXPECT_TRUE(((center >> 16) & 0xFFu) > (center & 0xFFu) + 30u);  // the orange box

    // A resize produces frames at the new size.
    viewport.Resize(96, 64);
    bool resized = false;
    const platform::Clock again;
    while (!resized && again.Seconds() < 60.0)
    {
        resized = viewport.TakeFrame(pixels, width, height, stats) && width == 96u && height == 64u;
        platform::SleepUntilSeconds(platform::Clock::NowSeconds() + 0.002);
    }
    CE_EXPECT_TRUE(resized);
    viewport.Stop();
    CE_EXPECT_FALSE(viewport.IsStarted());
}

#else

CE_TEST(RendererPluginUnavailableInThisBuild)
{
    std::printf("    skipped: no renderer plugin in this build\n");
}

#endif
