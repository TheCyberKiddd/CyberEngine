#include <cyber/application/file_system.h>
#include <cyber/core/log.h>
#include <cyber/editor/editor_shell.h>
#include <cyber/editor/render_scene.h>
#include <cyber/editor/scene.h>
#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/platform/filesystem.h>
#include <cyber/platform/time.h>
#include <cyber/widgets/widgets.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace cyber;
using namespace cyber::editor;

CE_TEST(SceneSelectionTracksActiveObject)
{
    memory::HeapAllocator allocator;
    Scene scene(allocator);
    scene.PopulateDefault();
    CE_EXPECT_EQ(scene.ObjectCount(), usize{22});
    CE_REQUIRE(scene.ActiveObject() != nullptr);
    CE_EXPECT_EQ(std::string(scene.ActiveObject()->name.CStr()), std::string("Sphere"));

    scene.Select(0, true);
    CE_EXPECT_TRUE(scene.Object(0).selected && scene.Object(1).selected);
    CE_EXPECT_EQ(scene.ActiveIndex(), 0);
    scene.Select(0, true);
    CE_EXPECT_FALSE(scene.Object(0).selected);
    CE_EXPECT_EQ(scene.ActiveIndex(), -1);
    scene.ClearSelection();
    CE_EXPECT_FALSE(scene.Object(1).selected);
}

// ADR 0018: each mesh shape's hitbox wireframe, and none once removed.
CE_TEST(HitboxWireframesFollowTheShapeAndCanBeRemoved)
{
    memory::HeapAllocator allocator;
    memory::DynamicArray<render_bridge::DebugLine> lines(allocator);
    SceneObject box(allocator);
    box.shape = MeshShape::Box;
    CE_REQUIRE(AppendHitboxLines(box, lines));
    CE_EXPECT_EQ(lines.Size(), usize{12});
    SceneObject sphere(allocator);
    sphere.shape = MeshShape::Sphere;
    sphere.location[2] = 3.0f;
    lines.Clear();
    CE_REQUIRE(AppendHitboxLines(sphere, lines));
    CE_EXPECT_EQ(lines.Size(), usize{96});  // three circles of 32 segments
    for (usize i = 0; i < lines.Size(); ++i)
    {
        const render_bridge::DebugLine& line = lines[i];
        const f32 dx = line.start[0];
        const f32 dy = line.start[1];
        const f32 dz = line.start[2] - 3.0f;
        CE_EXPECT_NEAR(std::sqrt(dx * dx + dy * dy + dz * dz), 1.0, 1e-4);
    }
    sphere.hasHitbox = false;
    lines.Clear();
    CE_REQUIRE(AppendHitboxLines(sphere, lines));
    CE_EXPECT_EQ(lines.Size(), usize{0});

    Scene scene(allocator);
    scene.PopulateDefault();
    CE_EXPECT_FALSE(scene.ShowHitboxes());
    scene.SetShowHitboxes(true);
    CE_EXPECT_TRUE(scene.ShowHitboxes());

    // Every mesh starts with a hitbox, including ones added later.
    SceneObject* added = scene.AddObject("Cube", ObjectKind::Mesh);
    CE_REQUIRE(added != nullptr);
    CE_EXPECT_TRUE(added->hasHitbox);
    lines.Clear();
    CE_REQUIRE(AppendHitboxLines(*added, lines));
    CE_EXPECT_EQ(lines.Size(), usize{12});

    // The infinite ground: a window of grid lines around the anchor, on the
    // world's 10 m grid.
    SceneObject ground(allocator);
    ground.shape = MeshShape::Plane;
    const f32 anchor[3] = {123.0f, -47.0f, 5.0f};
    lines.Clear();
    CE_REQUIRE(AppendHitboxLines(ground, lines, anchor));
    CE_EXPECT_EQ(lines.Size(), usize{14});
    f32 minX = 1e9f;
    f32 maxX = -1e9f;
    for (usize i = 0; i < lines.Size(); ++i)
    {
        minX = std::min(minX, std::min(lines[i].start[0], lines[i].end[0]));
        maxX = std::max(maxX, std::max(lines[i].start[0], lines[i].end[0]));
        CE_EXPECT_NEAR(lines[i].start[2], 0.0, 1e-5);
    }
    CE_EXPECT_NEAR(minX, 90.0, 1e-3);   // centred on x = 120
    CE_EXPECT_NEAR(maxX, 150.0, 1e-3);
}

// ADR 0018: a click selects the mesh the renderer shows under the cursor.
CE_TEST(PickingFindsTheNearestVisibleMesh)
{
    memory::HeapAllocator allocator;
    Scene scene(allocator);
    scene.PopulateDefault();
    // Straight down onto the sphere on the dais (it sits above the dais).
    const f32 above[3] = {0.0f, 0.0f, 20.0f};
    const f32 down[3] = {0.0f, 0.0f, -1.0f};
    const i32 sphere = PickSceneObject(scene, above, down);
    CE_REQUIRE(sphere >= 0);
    CE_EXPECT_EQ(std::string(scene.Object(static_cast<usize>(sphere)).name.CStr()), std::string("Sphere"));
    // From the side, level with the sphere: the sphere again, not what is behind it.
    const f32 side[3] = {-12.0f, 0.0f, scene.Object(static_cast<usize>(sphere)).location[2]};
    const f32 east[3] = {1.0f, 0.0f, 0.0f};
    CE_EXPECT_EQ(PickSceneObject(scene, side, east), sphere);
    // Up into the sky: nothing.
    const f32 up[3] = {0.0f, 0.0f, 1.0f};
    CE_EXPECT_EQ(PickSceneObject(scene, above, up), -1);
}

CE_TEST(DefaultSceneIsASimpleArenaInOneCollection)
{
    memory::HeapAllocator allocator;
    Scene scene(allocator);
    scene.PopulateDefault();
    CE_REQUIRE(scene.CollectionCount() == usize{1});
    CE_EXPECT_EQ(std::string(scene.Collection(0).name.CStr()), std::string("Arena"));
    usize lights = 0;
    usize planes = 0;
    usize gridSurfaces = 0;
    usize ramps = 0;
    for (usize i = 0; i < scene.ObjectCount(); ++i)
    {
        const SceneObject& object = scene.Object(i);
        // Every default object is in the Arena collection.
        CE_EXPECT_EQ(object.collection, 0u);
        if (object.kind == ObjectKind::Light)
        {
            ++lights;
            CE_EXPECT_TRUE(object.sun.strength > 0.0f);
            // Aimed downwards: tilted between the horizon and the zenith.
            CE_EXPECT_TRUE(object.rotation[0] > 10.0f && object.rotation[0] < 80.0f);
        }
        if (object.kind != ObjectKind::Mesh)
        {
            continue;
        }
        planes += object.shape == MeshShape::Plane ? 1u : 0u;
        gridSurfaces += object.material.pattern == SurfacePattern::Grid ? 1u : 0u;
        const std::string name(object.name.CStr());
        if (name.rfind("Ramp", 0) == 0)
        {
            ++ramps;
            CE_EXPECT_TRUE(std::fabs(object.rotation[0]) > 5.0f && std::fabs(object.rotation[0]) < 45.0f);
        }
        // Mesh objects rest on or above the floor.
        CE_EXPECT_TRUE(object.location[2] >= 0.0f);
    }
    CE_EXPECT_EQ(lights, usize{1});
    CE_EXPECT_EQ(planes, usize{1});
    CE_EXPECT_EQ(ramps, usize{2});
    CE_EXPECT_TRUE(gridSurfaces >= 6u);
    CE_EXPECT_EQ(std::string(scene.CollectionNameOf(kSceneCollection)), std::string("Scene Collection"));
    CE_EXPECT_EQ(std::string(SurfacePatternName(SurfacePattern::Grid)), std::string("Grid"));
}

CE_TEST(HiddenCollectionHidesItsObjects)
{
    memory::HeapAllocator allocator;
    Scene scene(allocator);
    scene.PopulateDefault();
    const SceneObject& floor = scene.Object(3);
    CE_EXPECT_TRUE(scene.IsVisibleInViewport(floor));
    scene.Collection(0).visibleInViewport = false;
    CE_EXPECT_FALSE(scene.IsVisibleInViewport(floor));
    // New objects follow the active collection.
    scene.SetActiveCollection(kSceneCollection);
    SceneObject* loose = scene.AddObject("Loose", ObjectKind::Mesh);
    CE_REQUIRE(loose != nullptr);
    CE_EXPECT_EQ(loose->collection, kSceneCollection);
    CE_EXPECT_TRUE(scene.IsVisibleInViewport(*loose));
}
#if CE_PLATFORM_WINDOWS

#include <windows.h>
// <windows.h> maps this name to its own function.
#undef DeleteFile

namespace
{

struct ShellFixture
{
    memory::HeapAllocator allocator;
    widgets::OffscreenHost host{allocator};
    widgets::Context context{host, allocator};
    Scene scene{allocator};
    EditorShell* shell = nullptr;
    widgets::DrawList list{allocator};
    widgets::Surface surface{allocator};

    ShellFixture()
    {
        CE_REQUIRE(context.Initialize(1.0f).IsOk());
        scene.PopulateDefault();
        // Deterministic: no GPU work, the viewport shows its placeholder.
        EditorShell::Options options;
        options.realtimeRendering = false;
        shell = context.Create<EditorShell>(scene, options);
        context.SetRoot(shell);
        shell->SkipIntro();
        context.SetViewportSize(1600, 900);
        Frame();
    }

    void Frame()
    {
        host.Advance(1.0 / 60.0);
        context.Update();
        context.Layout();
        list.Clear();
        context.Paint(list);
        CE_REQUIRE(surface.Resize(1600, 900));
        widgets::Rasterize(list, surface);
        context.FramePresented();
    }
};

}  // namespace

CE_TEST(EditorShellBuildsDefaultLayout)
{
    ShellFixture f;
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Viewport3D) != nullptr);
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Outliner) != nullptr);
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Properties) != nullptr);

    // The viewport is the largest area, on the left.
    const widgets::Rect viewport = f.shell->FindArea(EditorType::Viewport3D)->Bounds();
    const widgets::Rect properties = f.shell->FindArea(EditorType::Properties)->Bounds();
    CE_EXPECT_TRUE(viewport.w > properties.w * 2.0f);
    CE_EXPECT_TRUE(properties.x > viewport.x);
    CE_EXPECT_TRUE(f.list.Commands().Size() > 50u);
}

CE_TEST(EditorAreaSwitchesEditorType)
{
    ShellFixture f;
    EditorArea* area = f.shell->FindArea(EditorType::Outliner);
    CE_REQUIRE(area != nullptr);
    area->SetType(EditorType::Properties);
    f.Frame();
    CE_EXPECT_TRUE(area->Type() == EditorType::Properties);
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Outliner) == nullptr);
    f.shell->ResetLayout();
    f.Frame();
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Outliner) != nullptr);
}

CE_TEST(SelectionChangeRebuildsPropertiesSafely)
{
    ShellFixture f;
    EditorArea* properties = f.shell->FindArea(EditorType::Properties);
    CE_REQUIRE(properties != nullptr);

    for (usize i = 0; i < f.scene.ObjectCount(); ++i)
    {
        f.scene.Select(i, false);
        f.Frame();
    }
    f.scene.ClearSelection();
    f.Frame();
    f.scene.Select(1, false);
    f.Frame();
    CE_EXPECT_EQ(std::string(f.scene.ActiveObject()->name.CStr()), std::string("Sphere"));
}

CE_TEST(WorkspacesSlideAndSettle)
{
    ShellFixture f;
    CE_EXPECT_TRUE(f.shell->ActiveWorkspace() == Workspace::Layout);
    f.shell->SetWorkspace(Workspace::Modeling);
    CE_EXPECT_TRUE(f.context.IsAnimating());
    f.Frame();
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Outliner) == nullptr);
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Viewport3D) != nullptr);
    for (int i = 0; i < 90; ++i)
    {
        f.Frame();
    }
    CE_EXPECT_FALSE(f.context.IsAnimating());

    // Each workspace keeps its own layout state.
    f.shell->SetWorkspace(Workspace::Overview);
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Outliner) != nullptr);
    f.shell->SetWorkspace(Workspace::Layout);
    for (int i = 0; i < 90; ++i)
    {
        f.Frame();
    }
    CE_EXPECT_TRUE(f.shell->FindArea(EditorType::Properties) != nullptr);
}

CE_TEST(PreferencesWindowIsModalAndAppliesTheInterfaceSize)
{
    ShellFixture f;
    CE_EXPECT_FALSE(f.shell->IsPreferencesOpen());
    f.context.HandleKeyDown(widgets::Key::Comma, widgets::Modifiers::Control, false);
    f.Frame();
    CE_REQUIRE(f.shell->IsPreferencesOpen());

    // Modal: a press on the viewport goes to the window, not the editor.
    const widgets::Rect viewport = f.shell->FindArea(EditorType::Viewport3D)->Bounds();
    widgets::Widget* hit = f.shell->HitTest(widgets::Vec2{viewport.x + 6.0f, viewport.Bottom() - 6.0f});
    CE_EXPECT_TRUE(hit != nullptr && hit != f.shell->FindArea(EditorType::Viewport3D));

    // The size preference drives the context's interface scale.
    const f32 before = f.context.Scale();
    CE_REQUIRE(f.context.SetInterfaceScale(InterfaceSizeScale(InterfaceSize::Compact)).IsOk());
    f.Frame();
    CE_EXPECT_NEAR(f.context.Scale(), before * 0.75f, 1.0e-4);
    CE_EXPECT_TRUE(InterfaceSizeFor(0.85f) == InterfaceSize::Small);
    CE_EXPECT_TRUE(InterfaceSizeFor(0.9f) == InterfaceSize::Custom);

    // Esc closes it; it goes away on the next update.
    f.context.HandleKeyDown(widgets::Key::Escape, widgets::Modifiers::None, false);
    f.Frame();
    f.Frame();
    CE_EXPECT_FALSE(f.shell->IsPreferencesOpen());
}

namespace
{

// Counts renderer device creations from the render thread's log line.
class DeviceCounter final : public core::LogSink
{
public:
    void Write(const core::LogRecord& record) noexcept override
    {
        if (std::strstr(record.message, "renderer device ready") != nullptr)
        {
            ready.fetch_add(1);
        }
    }

    std::atomic<int> ready{0};
};

}  // namespace

CE_TEST(EditorShellBootScreenHandsOverToTheEditor)
{
    memory::HeapAllocator allocator;
    widgets::OffscreenHost host{allocator};
    widgets::Context context{host, allocator};
    CE_REQUIRE(context.Initialize(1.0f).IsOk());
    Scene scene{allocator};
    scene.PopulateDefault();
    EditorShell::Options options;
    options.realtimeRendering = false;  // the boot screen reports it and ends
    auto* shell = context.Create<EditorShell>(scene, options);
    context.SetRoot(shell);
    context.SetViewportSize(1600, 900);
    widgets::DrawList list{allocator};
    const auto frame = [&]() {
        host.Advance(1.0 / 60.0);
        context.Update();
        context.Layout();
        list.Clear();
        context.Paint(list);
    };

    frame();
    CE_EXPECT_TRUE(shell->IsBooting());
    // The editor is not interactive behind the boot screen.
    CE_EXPECT_TRUE(shell->HitTest(widgets::Vec2{400.0f, 400.0f}) == shell);

    // It stays up for its minimum time even when there is nothing to wait for.
    for (int i = 0; i < 60; ++i)
    {
        frame();
    }
    CE_EXPECT_TRUE(shell->IsBooting());

    for (int i = 0; i < 6 * 60 && shell->IsBooting(); ++i)
    {
        frame();
    }
    CE_EXPECT_FALSE(shell->IsBooting());
    CE_EXPECT_TRUE(shell->HitTest(widgets::Vec2{400.0f, 400.0f}) != shell);
}

// With the GPU renderer: the boot screen waits for the first image, and
// switching workspaces reuses the one device instead of creating another.
CE_TEST(EditorShellSharesOneRendererAcrossWorkspaces)
{
    DeviceCounter devices;
    CE_REQUIRE(core::DefaultLogger().AddSink(&devices));
    {
        memory::HeapAllocator allocator;
        widgets::OffscreenHost host{allocator};
        widgets::Context context{host, allocator};
        CE_REQUIRE(context.Initialize(1.0f).IsOk());
        Scene scene{allocator};
        scene.PopulateDefault();
        auto* shell = context.Create<EditorShell>(scene);
        context.SetRoot(shell);
        context.SetViewportSize(1280, 720);
        widgets::DrawList list{allocator};
        const auto frame = [&]() {
            host.Advance(1.0 / 60.0);
            context.Update();
            context.Layout();
            list.Clear();
            context.Paint(list);
            platform::SleepUntilSeconds(platform::Clock::NowSeconds() + 0.005);
        };

        // A cold start compiles the GPU pipelines; allow for slow machines.
        const platform::Clock clock;
        while (shell->IsBooting() && clock.Seconds() < 300.0)
        {
            frame();
        }
        CE_EXPECT_FALSE(shell->IsBooting());
        if (devices.ready.load() == 0)
        {
            std::printf("    no renderer plugin or GPU here: sharing not exercised\n");
        }
        else
        {
            CE_EXPECT_EQ(devices.ready.load(), 1);
            const Workspace order[] = {Workspace::Modeling, Workspace::Overview, Workspace::Layout,
                                       Workspace::Modeling};
            for (Workspace workspace : order)
            {
                shell->SetWorkspace(workspace);
                for (int i = 0; i < 40; ++i)
                {
                    frame();
                }
            }
            // Still the one device the boot screen started.
            CE_EXPECT_EQ(devices.ready.load(), 1);
        }
    }
    (void)core::DefaultLogger().RemoveSink(&devices);
}

CE_TEST(EditorShellFrameStaysWithinBudget)
{
    ShellFixture f;
    platform::Clock clock;
    constexpr int kFrames = 20;
    const double start = clock.Seconds();
    for (int i = 0; i < kFrames; ++i)
    {
        f.context.RequestRedraw();
        f.Frame();
    }
    const double milliseconds = (clock.Seconds() - start) * 1000.0 / kFrames;
    std::printf("    full frame at 1600x900: %.2f ms\n", milliseconds);
    // Generous ceiling so debug and sanitizer builds pass; the release budget
    // (8 ms) is tracked in the design note.
    CE_EXPECT_TRUE(milliseconds < 200.0);
}

// --- Projects in the shell (ADR 0021) ---

namespace
{

void Press(ShellFixture& f, widgets::Key key, widgets::Modifiers modifiers = widgets::Modifiers::None)
{
    f.context.HandleKeyDown(key, modifiers, false);
    f.context.HandleKeyUp(key, modifiers);
    f.Frame();
}

void Click(ShellFixture& f, widgets::Widget* widget)
{
    CE_REQUIRE(widget != nullptr);
    const widgets::Rect b = widget->Bounds();
    const widgets::Vec2 point{b.x + b.w * 0.5f, b.y + b.h * 0.5f};
    f.context.HandleMouseMove(point, widgets::Modifiers::None);
    f.context.HandleMouseDown(point, widgets::MouseButton::Left, widgets::Modifiers::None);
    f.context.HandleMouseUp(point, widgets::MouseButton::Left, widgets::Modifiers::None);
    f.Frame();
}

// The open dialog: the shell's last visible child that is not a workspace.
widgets::Widget* OpenDialog(ShellFixture& f)
{
    for (usize i = f.shell->ChildCount(); i-- > 0;)
    {
        widgets::Widget* child = f.shell->ChildAt(i);
        if (child->IsVisible() && child->ChildCount() >= 2 && child->Bounds().w == f.shell->Bounds().w &&
            child->Bounds().h == f.shell->Bounds().h)
        {
            return child;
        }
    }
    return nullptr;
}

bool TitleHas(ShellFixture& f, const char* text)
{
    return std::strstr(f.shell->WindowTitle().Data(), text) != nullptr;
}

// Deletes a folder and everything in it (test cleanup).
bool RemoveTree(const std::string& path);

struct TreeRemoval
{
    std::string parent;
    bool ok = true;
};

bool RemoveEntry(void* user, const application::DirectoryEntry& entry)
{
    auto* removal = static_cast<TreeRemoval*>(user);
    const std::string child = removal->parent + "\\" + std::string(entry.name.Data(), entry.name.Size());
    removal->ok = (entry.isDirectory ? RemoveTree(child) : platform::DeleteFile(child.c_str()).IsOk()) && removal->ok;
    return true;
}

bool RemoveTree(const std::string& path)
{
    TreeRemoval removal{path};
    return application::ListDirectory(path.c_str(), RemoveEntry, &removal) &&
           application::RemoveEmptyDirectory(path.c_str()) && removal.ok;
}

}  // namespace

CE_TEST(UnsavedChangesMarkTheTitleAndAskBeforeQuitting)
{
    ShellFixture f;
    CE_EXPECT_TRUE(TitleHas(f, "Untitled - Cyber Engine"));
    CE_EXPECT_FALSE(f.shell->HasUnsavedChanges());

    // Nothing changed: quitting closes at once.
    // (Use a second fixture so this one stays open for the rest.)
    {
        ShellFixture clean;
        clean.shell->RequestQuit();
        CE_EXPECT_TRUE(clean.host.closeRequested);
    }

    const widgets::u32 serial = f.shell->TitleSerial();
    f.scene.Object(1).location[0] += 1.0f;
    f.scene.NotifyChanged(SceneChange::Values);
    CE_EXPECT_TRUE(f.shell->HasUnsavedChanges());
    CE_EXPECT_TRUE(TitleHas(f, "Untitled* - Cyber Engine"));
    CE_EXPECT_TRUE(f.shell->TitleSerial() != serial);

    // Quitting asks first; Esc cancels and the editor stays.
    f.shell->RequestQuit();
    f.Frame();
    CE_EXPECT_FALSE(f.host.closeRequested);
    CE_REQUIRE(OpenDialog(f) != nullptr);
    Press(f, widgets::Key::Escape);
    f.Frame();
    CE_EXPECT_FALSE(f.host.closeRequested);
    CE_EXPECT_TRUE(OpenDialog(f) == nullptr);

    // Asked again: "Don't Save" (the second button) closes.
    f.shell->RequestQuit();
    f.Frame();
    widgets::Widget* dialog = OpenDialog(f);
    CE_REQUIRE(dialog != nullptr);
    // Children: the body, then Save, Don't Save, Cancel.
    CE_REQUIRE(dialog->ChildCount() == 4);
    Click(f, dialog->ChildAt(2));
    CE_EXPECT_TRUE(f.host.closeRequested);
}

CE_TEST(LogEditorShowsTheLog)
{
    ShellFixture f;
    EditorArea* area = f.shell->FindArea(EditorType::Outliner);
    CE_REQUIRE(area != nullptr);
    area->SetType(EditorType::Log);
    f.Frame();
    CE_EXPECT_TRUE(area->Type() == EditorType::Log);
    // Empty, then many messages of every kind (more than fit), then cleared.
    for (int i = 0; i < 200; ++i)
    {
        f.shell->Log().Info("message %d", i);
    }
    f.shell->Log().Warning("a warning");
    f.shell->Log().Error("an error");
    f.Frame();
    CE_EXPECT_EQ(f.shell->Log().Count(), usize{202});
    f.shell->Log().Clear();
    f.Frame();
    CE_EXPECT_EQ(f.shell->Log().Count(), usize{0});
}

CE_TEST(OpeningAndSavingAProjectThroughTheShell)
{
    memory::HeapAllocator heap;
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    char base[MAX_PATH * 3];
    WideCharToMultiByte(CP_UTF8, 0, temp, -1, base, sizeof(base), nullptr, nullptr);
    char parent[MAX_PATH * 3 + 64];
    std::snprintf(parent, sizeof(parent), "%scyber_shell_project_%lu", base, GetCurrentProcessId());
    (void)platform::CreateDirectories(parent);

    // A project on disk, saved from another scene with a view to restore.
    {
        Scene source(heap);
        source.PopulateDefault();
        (void)source.Object(0).name.TryAssign("Saved Camera");
        EditorView view;
        view.workspace = static_cast<u8>(Workspace::Modeling);
        view.distance = 7.0f;
        source.RecordView(view);
        EditorLog log(heap);
        Project project(heap);
        CE_REQUIRE(project.Create(parent, "Shell Test", source, log));
    }
    const std::string folder = std::string(parent) + "\\Shell Test";

    ShellFixture f;
    f.shell->OpenProjectAt(folder.c_str());
    f.Frame();
    CE_EXPECT_TRUE(f.shell->CurrentProject().IsOpen());
    CE_EXPECT_EQ(std::string(f.scene.Object(0).name.CStr()), std::string("Saved Camera"));
    CE_EXPECT_FALSE(f.shell->HasUnsavedChanges());
    CE_EXPECT_TRUE(TitleHas(f, "Shell Test - Cyber Engine"));
    // The saved workspace comes back.
    CE_EXPECT_TRUE(f.shell->ActiveWorkspace() == Workspace::Modeling);

    // Edit, then Ctrl+S saves in place and clears the mark.
    (void)f.scene.Object(0).name.TryAssign("Renamed Camera");
    f.scene.NotifyChanged(SceneChange::Structure);
    CE_EXPECT_TRUE(TitleHas(f, "Shell Test* - Cyber Engine"));
    Press(f, widgets::Key::S, widgets::Modifiers::Control);
    CE_EXPECT_FALSE(f.shell->HasUnsavedChanges());
    CE_EXPECT_TRUE(platform::Exists((folder + "\\Objects\\Renamed Camera\\object.cyber").c_str()));
    CE_EXPECT_FALSE(platform::Exists((folder + "\\Objects\\Saved Camera").c_str()));

    // Auto save: off by default; nothing is scheduled.
    f.scene.NotifyChanged(SceneChange::Values);
    CE_EXPECT_TRUE(f.shell->SecondsUntilAutoSave() < 0.0);

    CE_EXPECT_TRUE(RemoveTree(parent));
}

#endif
