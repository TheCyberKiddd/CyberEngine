// Cyber Editor entry point.
//
//   CyberEditor [--auto-orbit] [--stats-log <file.csv>] [--exit-after <seconds>] [--quality Q]
//                                              interactive editor; the options turn
//                                              the camera, log live statistics, and quit
//   CyberEditor --benchmark [--size WxH]      time the UI pipeline headless
//   CyberEditor --gpu-benchmark [--size WxH] [--frame-rate N] [--quality Q] [--dump <prefix>] [--hitboxes]
//                                              time the renderer headless (--quality low..cinematic|auto, default cinematic;
//                                              N > 0 holds N fps with dynamic resolution;
//                                              --hitboxes draws every mesh's hitbox as debug lines)
//   CyberEditor --capture <file.bmp> [--size WxH] [--scale S] [--theme ember|classic] [--preferences]
//               [--dialog new|open|save-changes]
//               [--capture-boot S]
//   CyberEditor --export-logo <file.obj>      write the 3D engine mark (icon pose) as OBJ + MTL
//                                              render one frame headless; --capture-boot
//                                              shows the boot screen S seconds in, with
//                                              the renderer really starting

#include <cyber/application/application.h>
#include <cyber/application/child_window.h>
#include <cyber/application/file_system.h>
#include <cyber/application/paths.h>
#include <cyber/application/system_font.h>
#include <cyber/application/window.h>
#include <cyber/core/log.h>
#include <cyber/core/log_sinks.h>
#include <cyber/editor/editor_shell.h>
#include <cyber/editor/logo_export.h>
#include <cyber/editor/render_scene.h>
#include <cyber/editor/scene.h>
#include <cyber/engine/version_generated.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/platform/time.h>
#include <cyber/widgets/widgets.h>


#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>


using namespace cyber;

namespace
{

struct Options
{
    const char* capturePath = nullptr;
    widgets::i32 width = 1600;
    widgets::i32 height = 900;
    widgets::f32 scale = 0.0f;
    bool classicTheme = false;
    bool benchmark = false;
    bool gpuBenchmark = false;
    int frameRate = 0;  // --frame-rate: dynamic resolution target for --gpu-benchmark (0 = off)
    const char* dumpPrefix = nullptr;  // --dump: --gpu-benchmark saves its last frames
    render_bridge::Quality quality = render_bridge::Quality::Cinematic;  // --quality: for --gpu-benchmark
    bool qualitySet = false;  // --quality given: also the interactive viewport's quality for this session
    bool showPreferences = false;
    double captureBootSeconds = -1.0;  // --capture-boot S: capture the boot screen S seconds in
    const char* exportLogoPath = nullptr;  // --export-logo: write the 3D mark as OBJ and exit
    int projectArgument = -1;  // index of a .cyber file or project folder to open (ADR 0021)
    const char* captureDialog = nullptr;  // --dialog: the project dialog --capture shows
    bool autoOrbit = false;
    const char* statsLogPath = nullptr;
    double exitAfterSeconds = 0.0;
    editor::BenchmarkView view;
};

bool ParseOptions(int argc, char** argv, Options& options) noexcept
{
    for (int i = 1; i < argc; ++i)
    {
        const char* arg = argv[i];
        if (std::strcmp(arg, "--auto-orbit") == 0)
        {
            options.autoOrbit = true;
        }
        else if (std::strcmp(arg, "--stats-log") == 0 && i + 1 < argc)
        {
            options.statsLogPath = argv[++i];
        }
        else if (std::strcmp(arg, "--exit-after") == 0 && i + 1 < argc)
        {
            options.exitAfterSeconds = std::atof(argv[++i]);
        }
        else if (std::strcmp(arg, "--preferences") == 0)
        {
            options.showPreferences = true;
        }
        else if (std::strcmp(arg, "--dialog") == 0 && i + 1 < argc)
        {
            // --capture shows a project dialog: new, open or save-changes.
            options.captureDialog = argv[++i];
        }
        else if (std::strcmp(arg, "--gpu-benchmark") == 0)
        {
            options.gpuBenchmark = true;
        }
        else if (std::strcmp(arg, "--quality") == 0 && i + 1 < argc)
        {
            const char* name = argv[++i];
            const char* names[] = {"low", "medium", "high", "epic", "cinematic", "auto"};
            bool known = false;
            for (int q = 0; q < 6; ++q)
            {
                if (std::strcmp(name, names[q]) == 0)
                {
                    options.quality = static_cast<render_bridge::Quality>(q);
                    options.qualitySet = true;
                    known = true;
                }
            }
            if (!known)
            {
                return false;
            }
        }
        else if (std::strcmp(arg, "--view") == 0 && i + 1 < argc)
        {
            // --view x,y,z,distance,yaw,pitch: the benchmark's orbit view.
            editor::BenchmarkView& v = options.view;
            float* fields[6] = {&v.target[0], &v.target[1], &v.target[2], &v.distance, &v.yawDegrees, &v.pitchDegrees};
            const char* cursor = argv[++i];
            for (int f = 0; f < 6; ++f)
            {
                char* end = nullptr;
                *fields[f] = std::strtof(cursor, &end);
                if (end == cursor || (f < 5 && *end != ','))
                {
                    return false;
                }
                cursor = end + (f < 5 ? 1 : 0);
            }
        }
        else if (std::strcmp(arg, "--hitboxes") == 0)
        {
            options.view.showHitboxes = true;
        }
        else if (std::strcmp(arg, "--dump") == 0 && i + 1 < argc)
        {
            options.dumpPrefix = argv[++i];
        }
        else if (std::strcmp(arg, "--frame-rate") == 0 && i + 1 < argc)
        {
            options.frameRate = std::atoi(argv[++i]);
            if (options.frameRate < 0 || options.frameRate > 1000)
            {
                return false;
            }
        }
        else if (std::strcmp(arg, "--benchmark") == 0)
        {
            options.benchmark = true;
        }
        else if (std::strcmp(arg, "--export-logo") == 0 && i + 1 < argc)
        {
            options.exportLogoPath = argv[++i];
        }
        else if (std::strcmp(arg, "--capture-boot") == 0 && i + 1 < argc)
        {
            options.captureBootSeconds = std::atof(argv[++i]);
        }
        else if (std::strcmp(arg, "--capture") == 0 && i + 1 < argc)
        {
            options.capturePath = argv[++i];
        }
        else if (std::strcmp(arg, "--size") == 0 && i + 1 < argc)
        {
            char* end = nullptr;
            const long width = std::strtol(argv[++i], &end, 10);
            if (end == nullptr || *end != 'x')
            {
                return false;
            }
            const long height = std::strtol(end + 1, &end, 10);
            if (*end != '\0' || width < 320 || height < 240 || width > 16384 || height > 16384)
            {
                return false;
            }
            options.width = static_cast<widgets::i32>(width);
            options.height = static_cast<widgets::i32>(height);
        }
        else if (std::strcmp(arg, "--theme") == 0 && i + 1 < argc)
        {
            const char* theme = argv[++i];
            if (std::strcmp(theme, "classic") == 0)
            {
                options.classicTheme = true;
            }
            else if (std::strcmp(theme, "ember") != 0)
            {
                return false;
            }
        }
        else if (std::strcmp(arg, "--scale") == 0 && i + 1 < argc)
        {
            options.scale = static_cast<widgets::f32>(std::atof(argv[++i]));
        }
        else if (arg[0] != '-' && options.projectArgument < 0)
        {
            // A project to open: a .cyber file (double-clicked in Explorer)
            // or a project folder. Read again in UTF-8 when the shell opens.
            options.projectArgument = i;
        }
        else
        {
            return false;
        }
    }
    return true;
}

// Loads the fonts that ship beside the executable (fonts/) for this process.
// Missing files are not an error: the UI then falls back to the system face.
void LoadBundledFonts() noexcept
{
    static constexpr const char* kFonts[] = {"PTSans-Regular.ttf", "PTSans-Bold.ttf"};
    char directory[1024];
    if (!application::ExecutableDirectory(directory, sizeof(directory)))
    {
        return;
    }
    for (const char* font : kFonts)
    {
        char path[1200];
        if (std::snprintf(path, sizeof(path), "%s/fonts/%s", directory, font) < static_cast<int>(sizeof(path)) &&
            !application::LoadPrivateFont(path))
        {
            CG_LOG(Warning, Core, "font: %s could not be loaded", path);
        }
    }
}

// Applies the interface preferences (size, font, theme) to a context before
// the shell is created; the shell applies later changes itself.
bool ApplyInterfacePreferences(widgets::Context& context, const editor::Preferences& preferences) noexcept
{
    context.SetTheme(preferences.classicTheme ? widgets::Theme::Classic() : widgets::Theme::Ember(), false);
    return context.SetInterfaceScale(preferences.interfaceScale).IsOk() &&
           context
               .SetFontStyle(editor::InterfaceFontStyle(preferences.font))
               .IsOk();
}

// Renders the current UI state into `surface` and returns the part of it that
// changed: the whole surface, or only the damage the context asked for (the
// rest keeps last frame's pixels).
widgets::Rect RenderFrame(widgets::Context& context, widgets::DrawList& list, widgets::Surface& surface) noexcept
{
    const widgets::i32 width = context.ViewportWidth();
    const widgets::i32 height = context.ViewportHeight();
    const bool resized = surface.Width() != width || surface.Height() != height;
    if (width <= 0 || height <= 0 || !surface.Resize(width, height))
    {
        return widgets::Rect{};
    }
    const widgets::Rect full{0.0f, 0.0f, static_cast<widgets::f32>(width), static_cast<widgets::f32>(height)};
    const widgets::Rect damage = resized ? full : context.DamageRect();
    context.Layout();
    list.Clear();
    context.Paint(list);
    if (damage.w >= full.w && damage.h >= full.h)
    {
        surface.Clear(context.Colors().windowGap);
        widgets::Rasterize(list, surface);
        return full;
    }
    widgets::Rasterize(list, surface, damage);
    return damage;
}

int RunCapture(const Options& options, memory::Allocator& allocator) noexcept
{
    widgets::OffscreenHost host(allocator);
    widgets::Context context(host, allocator,
                             options.classicTheme ? widgets::Theme::Classic() : widgets::Theme::Ember());
    if (context.Initialize(options.scale > 0.0f ? options.scale : 1.0f).IsError())
    {
        CG_LOG(Error, Core, "capture: font initialization failed");
        return 1;
    }
    // Captures use the default preferences, not the user's, so they are
    // reproducible.
    editor::EditorShell::Options shellOptions;
    shellOptions.preferences.classicTheme = options.classicTheme;
    if (!ApplyInterfacePreferences(context, shellOptions.preferences))
    {
        CG_LOG(Error, Core, "capture: font initialization failed");
        return 1;
    }
    editor::Scene scene(allocator);
    scene.PopulateDefault();
    auto* shell = context.Create<editor::EditorShell>(scene, shellOptions);
    context.SetRoot(shell);
    context.SetViewportSize(options.width, options.height);
    widgets::DrawList list(allocator);
    widgets::Surface surface(allocator);
    if (options.captureBootSeconds >= 0.0)
    {
        // The boot screen in real time, as a launch shows it.
        const platform::Clock started;
        while (started.Seconds() < options.captureBootSeconds)
        {
            host.Advance(1.0 / 60.0);
            context.Update();
            context.Layout();
            list.Clear();
            context.Paint(list);
            platform::SleepUntilSeconds(platform::Clock::NowSeconds() + 1.0 / 60.0);
        }
        RenderFrame(context, list, surface);
        const auto status = surface.SaveBmp(options.capturePath);
        if (status.IsError())
        {
            CG_LOG(Error, Core, "capture: cannot write %s (%s)", options.capturePath, status.Error().message);
            return 1;
        }
        return 0;
    }
    if (shell != nullptr)
    {
        shell->SkipIntro();
        if (options.showPreferences)
        {
            shell->OpenPreferences();
        }
        if (options.captureDialog != nullptr)
        {
            // Through the same keys and calls a user would use.
            const char* dialog = options.captureDialog;
            if (std::strcmp(dialog, "new") == 0)
            {
                context.HandleKeyDown(widgets::Key::N, widgets::Modifiers::Control, false);
            }
            else if (std::strcmp(dialog, "open") == 0)
            {
                context.HandleKeyDown(widgets::Key::O, widgets::Modifiers::Control, false);
            }
            else if (std::strcmp(dialog, "save-changes") == 0)
            {
                scene.NotifyChanged(editor::SceneChange::Values);
                shell->RequestQuit();
            }
        }
    }
    // Let entrance animations settle and the viewport converge so the capture
    // shows the resting state. The viewport renders on its own thread, so the
    // wait is in real time, with a bound for slow GPUs.
    constexpr int kSettleFrames = 90;
    constexpr double kMaximumSeconds = 600.0;
    const platform::Clock started;
    for (int frame = 0;; ++frame)
    {
        const double elapsed = started.Seconds();
        if (frame >= kSettleFrames && (!context.IsAnimating() || elapsed > kMaximumSeconds))
        {
            break;
        }
        if (frame >= kSettleFrames)
        {
            platform::SleepUntilSeconds(platform::Clock::NowSeconds() + 0.01);
        }
        host.Advance(1.0 / 60.0);
        context.Update();
        context.Layout();
        list.Clear();
        context.Paint(list);
    }
    RenderFrame(context, list, surface);
    const auto status = surface.SaveBmp(options.capturePath);
    if (status.IsError())
    {
        CG_LOG(Error, Core, "capture: cannot write %s (%s)", options.capturePath, status.Error().message);
        return 1;
    }
    return 0;
}

// Times the UI pipeline over full-window redraws of the settled editor and
// prints the averages: layout, paint (draw-list recording), and rasterize.
int RunBenchmark(const Options& options, memory::Allocator& allocator) noexcept
{
    widgets::OffscreenHost host(allocator);
    widgets::Context context(host, allocator);
    if (context.Initialize(options.scale > 0.0f ? options.scale : 1.0f).IsError())
    {
        CG_LOG(Error, Core, "benchmark: font initialization failed");
        return 1;
    }
    editor::Scene scene(allocator);
    scene.PopulateDefault();
    auto* shell = context.Create<editor::EditorShell>(scene);
    context.SetRoot(shell);
    context.SetViewportSize(options.width, options.height);
    if (shell != nullptr)
    {
        shell->SkipIntro();
    }
    widgets::DrawList list(allocator);
    widgets::Surface surface(allocator);
    for (int frame = 0; frame < 900 && (frame < 90 || context.IsAnimating()); ++frame)
    {
        host.Advance(1.0 / 60.0);
        context.Update();
        context.Layout();
        list.Clear();
        context.Paint(list);
    }
    if (!surface.Resize(options.width, options.height))
    {
        return 1;
    }

    using platform::Clock;
    constexpr int kFrames = 120;
    double layout = 0.0;
    double paint = 0.0;
    double raster = 0.0;
    for (int frame = 0; frame < kFrames; ++frame)
    {
        const widgets::f64 t0 = Clock::NowSeconds();
        context.Layout();
        const widgets::f64 t1 = Clock::NowSeconds();
        list.Clear();
        context.Paint(list);
        const widgets::f64 t2 = Clock::NowSeconds();
        surface.Clear(context.Colors().windowGap);
        widgets::Rasterize(list, surface);
        const widgets::f64 t3 = Clock::NowSeconds();
        layout += (t1 - t0) * 1000.0;
        paint += (t2 - t1) * 1000.0;
        raster += (t3 - t2) * 1000.0;
    }
    std::printf("benchmark %dx%d, %d frames: layout %.3f ms, paint %.3f ms, rasterize %.3f ms\n", options.width,
                options.height, kFrames, layout / kFrames, paint / kFrames, raster / kFrames);
    return 0;
}

// Times the path tracer on the default scene at full quality: the camera
// orbiting (the camera moves every frame, as while navigating), then still.
// Prints GPU milliseconds per frame by stage and the average render
// resolution (which dynamic resolution lowers to hold --frame-rate).
int RunGpuBenchmark(const Options& options, memory::Allocator& allocator) noexcept
{
    editor::RendererBenchmarkResult result;
    const float budget = options.frameRate > 0 ? 1000.0f / static_cast<float>(options.frameRate) : 0.0f;
    const auto status = editor::RunRendererBenchmark(allocator, static_cast<render_bridge::u32>(options.width),
                                                     static_cast<render_bridge::u32>(options.height),
                                                     options.quality, 120, 60, budget,
                                                     options.dumpPrefix, options.view, result);
    if (status.IsError())
    {
        std::fprintf(stderr, "gpu benchmark: %s\n", status.Error().message);
        return 1;
    }
    const auto print = [](const char* name, const editor::RendererTimings& t) noexcept {
        std::printf("%-7s %3u frames: total %7.2f ms  visibility %6.2f  lighting %7.2f  denoise %6.2f  post %6.2f  "
                    "render %.3f Mpx  cpu submit %.2f read %.2f  worst gpu %.2f wall %.2f\n",
                    name, t.frames, t.total, t.visibility, t.lighting, t.denoise, t.post, t.renderPixels * 1.0e-6,
                    t.cpuSubmit, t.cpuRead, t.peak, t.wallPeak);
    };
    const char* tierNames[] = {"Low", "Medium", "High", "Epic", "Cinematic", "Auto"};
    char quality[48];
    if (options.quality == render_bridge::Quality::Auto)
    {
        std::snprintf(quality, sizeof(quality), "Auto (%s)", tierNames[static_cast<int>(result.tier)]);
    }
    else
    {
        std::snprintf(quality, sizeof(quality), "%s", tierNames[static_cast<int>(options.quality)]);
    }
    if (options.frameRate > 0)
    {
        std::printf("gpu benchmark %dx%d, %s, dynamic resolution at %d fps\n", options.width, options.height, quality,
                    options.frameRate);
    }
    else
    {
        std::printf("gpu benchmark %dx%d, %s, full resolution\n", options.width, options.height, quality);
    }
    print("moving", result.moving);
    print("still", result.still);
    std::printf("moving wall time: %.1f fps\n",
                result.wallSecondsMoving > 0.0 ? result.moving.frames / result.wallSecondsMoving : 0.0);
    return 0;
}

class EditorWindow final : public application::WindowEventHandler
{
public:
    EditorWindow(application::NativeWindow& window, widgets::WindowHost& host, widgets::Context& context,
                 memory::Allocator& allocator) noexcept
        : m_window(window), m_host(host), m_context(context), m_list(allocator), m_surface(allocator)
    {
    }

    void OnWindowEvent(application::NativeWindow& window, const application::WindowEvent& event) noexcept override
    {
        (void)window;
        using application::WindowEventType;
        switch (event.type)
        {
        case WindowEventType::CloseRequested:
            // The shell asks to save unsaved changes first.
            if (shell != nullptr)
            {
                shell->RequestQuit();
            }
            else
            {
                m_host.RequestClose();
            }
            break;
        case WindowEventType::Resized:
            m_context.SetViewportSize(event.width, event.height);
            // Rendering here keeps the window live during a modal resize.
            Render();
            break;
        case WindowEventType::Paint:
            // The OS lost the window's contents: everything is redrawn.
            m_context.RequestRedraw();
            Render();
            break;
        case WindowEventType::DpiChanged:
            if (m_context.SetScale(event.dpiScale).IsError())
            {
                CG_LOG(Warning, Core, "font rebuild failed after a DPI change");
            }
            break;
        default:
            widgets::DispatchWindowEvent(m_context, event);
            break;
        }
    }

    void Render() noexcept
    {
        if (m_window.IsMinimized())
        {
            return;
        }
        const widgets::f64 start = platform::Clock::NowSeconds();
        const widgets::Rect changed = RenderFrame(m_context, m_list, m_surface);
        const widgets::f64 drawn = platform::Clock::NowSeconds();
        const bool presented =
            m_surface.Width() > 0 && changed.w > 0.0f && changed.h > 0.0f &&
            m_window
                .PresentRegion(m_surface.View(), static_cast<widgets::i32>(changed.x), static_cast<widgets::i32>(changed.y),
                               static_cast<widgets::i32>(changed.w), static_cast<widgets::i32>(changed.h))
                .IsOk();
        if (presented)
        {
            m_context.FramePresented();
            const widgets::f64 milliseconds = (platform::Clock::NowSeconds() - start) * 1000.0;
            ++frames;
            frameMilliseconds += milliseconds;
            peakMilliseconds = milliseconds > peakMilliseconds ? milliseconds : peakMilliseconds;
            presentMilliseconds += (platform::Clock::NowSeconds() - drawn) * 1000.0;
        }
    }

    // Frames presented since the main loop last read them, with their summed
    // and longest time (layout, paint, rasterize, present).
    widgets::u32 frames = 0;
    // The editor, which decides whether the close button may close (unsaved
    // changes); nullptr in headless runs.
    editor::EditorShell* shell = nullptr;
    widgets::f64 frameMilliseconds = 0.0;
    widgets::f64 peakMilliseconds = 0.0;
    widgets::f64 presentMilliseconds = 0.0;  // the part spent presenting

private:
    application::NativeWindow& m_window;
    widgets::WindowHost& m_host;
    widgets::Context& m_context;
    widgets::DrawList m_list;
    widgets::Surface m_surface;
};

// The viewport's native surfaces (ADR 0016): a child window the renderer's
// swapchain presents into and two layered overlays above it for the readout
// and the gizmo. Created on first use; when the platform refuses them the
// viewport keeps reading frames back.
class EditorViewportSurfaces final : public editor::ViewportSurfaces
{
public:
    EditorViewportSurfaces(application::NativeWindow& window, memory::Allocator& allocator) noexcept
        : m_window(window), m_allocator(allocator)
    {
    }

    const void* PresentWindow() noexcept override
    {
        if (!m_tried)
        {
            m_tried = true;
            auto present = application::ChildWindow::Create(m_window, application::ChildWindowKind::Presentation,
                                                            m_allocator);
            if (present.IsError())
            {
                CG_LOG(Warning, Core, "viewport: no present window (%s); reading frames back", present.Error().message);
                return nullptr;
            }
            m_present = static_cast<application::ChildWindow&&>(present.Value());
            for (application::ChildWindow& overlay : m_overlays)
            {
                auto created = application::ChildWindow::Create(m_window, application::ChildWindowKind::Overlay,
                                                                m_allocator);
                if (created.IsError())
                {
                    // Without overlays the readout would vanish: stay on read-back.
                    CG_LOG(Warning, Core, "viewport: no overlay window (%s); reading frames back",
                           created.Error().message);
                    m_present = application::ChildWindow{};
                    return nullptr;
                }
                overlay = static_cast<application::ChildWindow&&>(created.Value());
            }
            CG_LOG(Info, Core, "viewport: presenting straight to the window");
        }
        return m_present.NativeHandle();
    }

    void PlacePresentWindow(widgets::i32 x, widgets::i32 y, widgets::i32 width, widgets::i32 height,
                            bool visible) noexcept override
    {
        m_present.SetBounds(x, y, width, height);
        m_present.SetVisible(visible);
    }

    void ShowOverlay(widgets::u32 layer, const widgets::u32* premultiplied, widgets::i32 width, widgets::i32 height,
                     widgets::i32 x, widgets::i32 y) noexcept override
    {
        if (layer >= 2 || !m_overlays[layer].IsValid())
        {
            return;
        }
        application::SurfaceView image;
        image.pixels = premultiplied;
        image.width = width;
        image.height = height;
        image.strideInPixels = width;
        (void)m_overlays[layer].ShowOverlay(image, x, y);
    }

    void HideAll() noexcept override
    {
        m_present.SetVisible(false);
        for (application::ChildWindow& overlay : m_overlays)
        {
            overlay.SetVisible(false);
        }
    }

private:
    application::NativeWindow& m_window;
    memory::Allocator& m_allocator;
    application::ChildWindow m_present;
    application::ChildWindow m_overlays[2];
    bool m_tried = false;
};

int RunInteractive(const Options& options, memory::Allocator& allocator) noexcept
{
    auto app = application::Application::Create({"Cyber Editor"}, allocator);
    if (app.IsError())
    {
        CG_LOG(Error, Core, "application: %s", app.Error().message);
        return 1;
    }
    application::Application& application = app.Value();

    char title[96];
    std::snprintf(title, sizeof(title), "Cyber Editor %s", CE_VERSION_STRING);
    application::WindowDesc desc;
    desc.title = title;
    desc.width = options.width;
    desc.height = options.height;
    auto created = application::NativeWindow::Create(application, desc, allocator);
    if (created.IsError())
    {
        CG_LOG(Error, Core, "window: %s", created.Error().message);
        return 1;
    }
    application::NativeWindow& window = created.Value();
    // Outlives the shell (declared before the context), so the renderer has
    // let go of its window before the window goes.
    EditorViewportSurfaces surfaces(window, allocator);

    widgets::WindowHost host(application, window);
    widgets::Context context(host, allocator);
    if (context.Initialize(options.scale > 0.0f ? options.scale : window.DpiScale()).IsError())
    {
        CG_LOG(Error, Core, "font initialization failed");
        return 1;
    }
    // The user's preferences (Edit > Preferences), saved as they change.
    editor::EditorShell::Options shellOptions;
    shellOptions.savePreferences = true;
    shellOptions.viewportSurfaces = &surfaces;
    (void)editor::LoadPreferences(shellOptions.preferences);
    if (options.qualitySet)
    {
        shellOptions.preferences.viewportQuality = options.quality;
    }
    if (options.frameRate > 0)
    {
        shellOptions.preferences.viewportFrameRate = static_cast<widgets::u32>(options.frameRate);
    }
    if (!ApplyInterfacePreferences(context, shellOptions.preferences))
    {
        CG_LOG(Error, Core, "font initialization failed");
        return 1;
    }

    editor::Scene scene(allocator);
    scene.PopulateDefault();
    auto* shell = context.Create<editor::EditorShell>(scene, shellOptions);
    context.SetRoot(shell);
    context.SetViewportSize(window.ClientWidth(), window.ClientHeight());
    if (shell != nullptr && options.autoOrbit)
    {
        shell->SetAutoOrbit(true);
    }

    EditorWindow handler(window, host, context, allocator);
    handler.shell = shell;
    window.SetEventHandler(&handler);
    if (shell != nullptr && options.projectArgument > 0)
    {
        memory::DynamicArray<memory::String> arguments(allocator);
        if (application::CommandLineArguments(allocator, arguments) &&
            static_cast<widgets::usize>(options.projectArgument) < arguments.Size())
        {
            shell->OpenProjectAt(arguments[static_cast<widgets::usize>(options.projectArgument)].View());
        }
    }
    widgets::u32 titleSerial = 0;

    // Live statistics, once a second: the status bar, and the log when asked.
    std::FILE* statsLog = nullptr;
    if (options.statsLogPath != nullptr && fopen_s(&statsLog, options.statsLogPath, "w") == 0 && statsLog != nullptr)
    {
        std::fprintf(statsLog, "seconds,ui_frames_per_second,ui_frame_ms_average,ui_frame_ms_peak,ui_present_ms_average,viewport_fps\n");
    }
    const platform::Clock runClock;
    widgets::f64 nextStats = 1.0;

    const widgets::f64 frameSeconds = 1.0 / application.DisplayRefreshHz();
    widgets::f64 nextFrame = host.NowSeconds();
    while (window.IsOpen() && !host.CloseRequested())
    {
        const widgets::f64 elapsed = runClock.Seconds();
        if (elapsed >= nextStats)
        {
            const widgets::f64 windowSeconds = 1.0 + (elapsed - nextStats);
            const widgets::f64 average = handler.frames > 0 ? handler.frameMilliseconds / handler.frames : 0.0;
            if (shell != nullptr)
            {
                shell->SetUiStats(static_cast<widgets::f32>(handler.frames / windowSeconds),
                                  static_cast<widgets::f32>(average));
            }
            if (statsLog != nullptr)
            {
                std::fprintf(statsLog, "%.1f,%.1f,%.2f,%.2f,%.2f,%.2f\n", elapsed, handler.frames / windowSeconds, average,
                             handler.peakMilliseconds,
                             handler.frames > 0 ? handler.presentMilliseconds / handler.frames : 0.0,
                             shell != nullptr ? static_cast<double>(shell->ViewportFps()) : 0.0);
                std::fflush(statsLog);
            }
            handler.frames = 0;
            handler.frameMilliseconds = 0.0;
            handler.peakMilliseconds = 0.0;
            handler.presentMilliseconds = 0.0;
            nextStats = elapsed + 1.0;
        }
        if (options.exitAfterSeconds > 0.0 && elapsed >= options.exitAfterSeconds)
        {
            host.RequestClose();
        }
        if (shell != nullptr)
        {
            shell->PollAutoSave();
            if (shell->TitleSerial() != titleSerial)
            {
                titleSerial = shell->TitleSerial();
                window.SetTitle(shell->WindowTitle().Data());
            }
        }
        context.Update();
        if (context.NeedsFrame())
        {
            handler.Render();
        }
        if (context.IsAnimating() || context.NeedsFrame())
        {
            // Animating: pace to the display, but wake immediately for input.
            nextFrame += frameSeconds;
            const widgets::f64 now = host.NowSeconds();
            if (nextFrame < now)
            {
                nextFrame = now;
            }
            application.WaitMessages(nextFrame - now);
        }
        else
        {
            widgets::f64 wait = context.SecondsUntilWake();
            // Wake for auto save even when nothing else happens.
            const widgets::f64 autoSave = shell != nullptr ? shell->SecondsUntilAutoSave() : -1.0;
            if (autoSave >= 0.0)
            {
                wait = wait < 0.0 ? autoSave : std::min(wait, autoSave);
            }
            if (statsLog != nullptr || options.exitAfterSeconds > 0.0)
            {
                // Keep logging (and honour --exit-after) while idle.
                wait = wait < 0.0 || wait > 0.5 ? 0.5 : wait;
            }
            application.WaitMessages(wait);
            nextFrame = host.NowSeconds();
        }
    }

    if (statsLog != nullptr)
    {
        std::fclose(statsLog);
    }
    window.SetEventHandler(nullptr);
    context.SetRoot(nullptr);
    window.Close();
    return 0;
}

}  // namespace

int main(int argc, char** argv)
{
    core::ConsoleSink console;
    (void)core::DefaultLogger().AddSink(&console);

    Options options;
    if (!ParseOptions(argc, argv, options))
    {
        std::fprintf(stderr, "usage: CyberEditor [project.cyber | project folder] [--benchmark | --gpu-benchmark [--frame-rate N] [--quality Q] [--hitboxes] | --capture <file.bmp> [--capture-boot S]] [--size WxH] "
                             "[--scale S] "
                             "[--theme ember|classic]\n");
        return 2;
    }

    LoadBundledFonts();
    memory::HeapAllocator allocator;
    int result = 0;
    if (options.exportLogoPath != nullptr)
    {
        result = editor::ExportLogoModel(options.exportLogoPath, allocator) ? 0 : 1;
        if (result != 0)
        {
            CG_LOG(Error, Core, "export: cannot write %s", options.exportLogoPath);
        }
    }
    else if (options.gpuBenchmark)
    {
        result = RunGpuBenchmark(options, allocator);
    }
    else if (options.benchmark)
    {
        result = RunBenchmark(options, allocator);
    }
    else if (options.capturePath != nullptr)
    {
        result = RunCapture(options, allocator);
    }
    else
    {
        result = RunInteractive(options, allocator);
    }
    core::DefaultLogger().Flush();
    (void)core::DefaultLogger().RemoveSink(&console);
    return result;
}
