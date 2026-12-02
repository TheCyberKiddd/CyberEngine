#include "boot_screen.h"
#include "editors.h"
#include "log_editor.h"
#include "preferences_window.h"
#include "project_dialogs.h"
#include "render_service.h"

#include <cyber/application/icon.h>
#include <cyber/editor/editor_shell.h>
#include <cyber/engine/version_generated.h>
#include <cyber/widgets/context.h>

#include <cmath>
#include <cstdio>
#include <new>

namespace cyber::editor
{

const char* EditorTypeName(EditorType type) noexcept
{
    switch (type)
    {
    case EditorType::Viewport3D:
        return "3D Viewport";
    case EditorType::Outliner:
        return "Outliner";
    case EditorType::Properties:
        return "Properties";
    case EditorType::Log:
        return "Log";
    case EditorType::Count:
        break;
    }
    return "Editor";
}

widgets::Icon EditorTypeIcon(EditorType type) noexcept
{
    switch (type)
    {
    case EditorType::Viewport3D:
        return widgets::Icon::EditorViewport;
    case EditorType::Outliner:
        return widgets::Icon::EditorOutliner;
    case EditorType::Properties:
        return widgets::Icon::EditorProperties;
    case EditorType::Log:
        return widgets::Icon::EditorLog;
    case EditorType::Count:
        break;
    }
    return widgets::Icon::None;
}

const char* WorkspaceName(Workspace workspace) noexcept
{
    switch (workspace)
    {
    case Workspace::Layout:
        return "Layout";
    case Workspace::Modeling:
        return "Modeling";
    case Workspace::Overview:
        return "Overview";
    case Workspace::Count:
        break;
    }
    return "Workspace";
}

widgets::FontStyle InterfaceFontStyle(InterfaceFont font) noexcept
{
    switch (font)
    {
    case InterfaceFont::PtSans:
        return widgets::FontStyle::Sans;
    case InterfaceFont::SegoeUi:
        return widgets::FontStyle::System;
    case InterfaceFont::Handwritten:
        return widgets::FontStyle::Handwritten;
    }
    return widgets::FontStyle::Sans;
}

// ---------------------------------------------------------------------------
// EditorContent
// ---------------------------------------------------------------------------

EditorContent::EditorContent(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept
    : Widget(context), m_scene(scene), m_resources(resources)
{
    m_hitTestSelf = true;
}

void EditorContent::BuildHeader(widgets::Row& header) noexcept
{
    (void)header;
}

// ---------------------------------------------------------------------------
// EditorArea
// ---------------------------------------------------------------------------

EditorArea::EditorArea(widgets::Context& context, Scene& scene, EditorResources& resources, EditorType type) noexcept
    : Widget(context), m_scene(scene), m_resources(resources)
{
    m_hitTestSelf = false;
    m_area = context.Create<widgets::Area>();
    AddChild(m_area);
    SetType(type);
    m_enter.progress = 1.0f;
}

void EditorArea::OnArrange() noexcept
{
    if (m_area != nullptr)
    {
        m_area->Arrange(m_bounds);
    }
}

void EditorArea::Paint(widgets::DrawList& list) noexcept
{
    if (m_area == nullptr)
    {
        return;
    }
    if (!m_enter.Running())
    {
        m_area->Paint(list);
        return;
    }
    // A freshly chosen editor fades in over the area's own background.
    list.FillRoundRect(m_bounds, widgets::CornerRadii::All(m_context.Px(m_context.Metrics().areaRadius)),
                       m_context.Colors().areaHeader);
    list.PushOpacity(widgets::EaseOutCubic(m_enter.progress));
    m_area->Paint(list);
    list.PopOpacity();
}

bool EditorArea::Tick(f64 deltaSeconds) noexcept
{
    const bool running = m_enter.Tick(deltaSeconds);
    RequestRedraw();
    return running;
}

void EditorArea::SwitchToViewport() noexcept
{
    SetType(EditorType::Viewport3D);
}

void EditorArea::SwitchToOutliner() noexcept
{
    SetType(EditorType::Outliner);
}

void EditorArea::SwitchToProperties() noexcept
{
    SetType(EditorType::Properties);
}

void EditorArea::SwitchToLog() noexcept
{
    SetType(EditorType::Log);
}

void EditorArea::SetType(EditorType type) noexcept
{
    if (m_area == nullptr || type == m_type || type == EditorType::Count)
    {
        return;
    }
    m_type = type;

    // The header goes first: its controls may reference the old editor.
    m_area->ResetHeader();
    widgets::Row& header = m_area->Header();

    auto* typeButton = m_context.Create<widgets::Button>("", EditorTypeIcon(type), widgets::ButtonStyle::Flat);
    auto* menu = m_context.Create<widgets::PopupMenu>();
    if (typeButton != nullptr && menu != nullptr)
    {
        menu->AddItem(EditorTypeName(EditorType::Viewport3D),
                      widgets::Callback<>::Bind<&EditorArea::SwitchToViewport>(this), {},
                      EditorTypeIcon(EditorType::Viewport3D));
        menu->AddItem(EditorTypeName(EditorType::Outliner),
                      widgets::Callback<>::Bind<&EditorArea::SwitchToOutliner>(this), {},
                      EditorTypeIcon(EditorType::Outliner));
        menu->AddItem(EditorTypeName(EditorType::Properties),
                      widgets::Callback<>::Bind<&EditorArea::SwitchToProperties>(this), {},
                      EditorTypeIcon(EditorType::Properties));
        menu->AddItem(EditorTypeName(EditorType::Log), widgets::Callback<>::Bind<&EditorArea::SwitchToLog>(this), {},
                      EditorTypeIcon(EditorType::Log));
        typeButton->SetMenu(menu);
        typeButton->SetShowChevron(true);
        typeButton->SetTooltip(EditorTypeName(type));
        header.AddChild(typeButton);
    }
    else if (menu != nullptr)
    {
        m_context.Destroy(menu);
    }

    EditorContent* editor = nullptr;
    switch (type)
    {
    case EditorType::Viewport3D:
        editor = m_context.Create<ViewportEditor>(m_scene, m_resources);
        break;
    case EditorType::Outliner:
        editor = m_context.Create<OutlinerEditor>(m_scene, m_resources);
        break;
    case EditorType::Properties:
        editor = m_context.Create<PropertiesEditor>(m_scene, m_resources);
        break;
    case EditorType::Log:
        editor = m_context.Create<LogEditor>(m_scene, m_resources);
        break;
    case EditorType::Count:
        break;
    }
    m_editor = editor;
    m_area->SetContent(editor);
    if (editor != nullptr)
    {
        editor->BuildHeader(header);
    }
    header.AddSpacer();

    m_enter.Start(0.3f);
    m_context.StartAnimation(this);
    RequestRedraw();
}

// ---------------------------------------------------------------------------
// EditorShell
// ---------------------------------------------------------------------------

EditorShell::EditorShell(widgets::Context& context, Scene& scene) noexcept
    : EditorShell(context, scene, Options{})
{
}

EditorShell::EditorShell(widgets::Context& context, Scene& scene, const Options& options) noexcept
    : Widget(context), m_scene(scene), m_resources(context.Allocator()), m_log(context.Allocator()),
      m_project(context.Allocator()), m_pendingPath(context.Allocator()), m_title(context.Allocator()),
      m_status(context.Allocator()), m_hint(context.Allocator()), m_preferences(options.preferences),
      m_savePreferences(options.savePreferences)
{
    m_hitTestSelf = true;
    m_resources.preferences = &m_preferences;
    m_resources.log = &m_log;
    m_scene.AddListener(widgets::Callback<SceneChange>::Bind<&EditorShell::OnSceneChanged>(this));
    UpdateTitle();
    m_resources.surfaces = options.viewportSurfaces;
    m_ember = !m_preferences.classicTheme;
    memory::Allocator& allocator = context.Allocator();
    if (void* memory = allocator.Allocate(sizeof(RenderService), alignof(RenderService)))
    {
        m_resources.renderer = new (memory) RenderService(allocator, options.realtimeRendering);
    }
    (void)m_hint.TryAssign("Drag a value to change it  \xC2\xB7  Shift: precise  \xC2\xB7  Ctrl: snap  \xC2\xB7  "
                           "Click: type a value");
    char status[160];
    std::snprintf(status, sizeof(status), "Cyber Engine %s  \xC2\xB7  Photon %s", CE_VERSION_STRING,
                  CE_PHOTON_VERSION_STRING);
    (void)m_status.TryAssign(status);

    LoadLogos();
    BuildTopBar();
    for (usize i = 0; i < static_cast<usize>(Workspace::Count); ++i)
    {
        m_workspaces[i] = BuildWorkspace(static_cast<Workspace>(i));
        if (m_workspaces[i] != nullptr)
        {
            m_workspaces[i]->SetVisible(i == static_cast<usize>(m_active));
            AddChild(m_workspaces[i]);
        }
    }

    m_switch.progress = 1.0f;
    m_statusFade.progress = 1.0f;
    // The boot screen runs while the renderer starts; the editor's own
    // entrance plays once it hands over.
    if (void* memory = allocator.Allocate(sizeof(BootScreen), alignof(BootScreen)))
    {
        m_boot = new (memory) BootScreen(context);
        m_intro.progress = 0.0f;
    }
    else
    {
        m_intro.Start(1.15f);
    }
    context.StartAnimation(this);
}

EditorShell::~EditorShell()
{
    m_destroying = true;
    m_scene.RemoveListener(this);
    DestroyBoot();
    // Viewports use the shared render view: destroy them before the renderer.
    DestroyChildren();
    if (m_resources.renderer != nullptr)
    {
        memory::Allocator& allocator = m_resources.renderer->Allocator();
        m_resources.renderer->~RenderService();
        allocator.Deallocate(m_resources.renderer);
        m_resources.renderer = nullptr;
    }
}

void EditorShell::LoadLogos() noexcept
{
    const auto load = [&](widgets::Image& image, f32 logical) noexcept {
        const auto size = static_cast<widgets::i32>(m_context.Px(logical));
        if (image.Width() == size)
        {
            return;
        }
        if (!image.Resize(size, size) || !application::LoadApplicationIcon(size, image.Storage()))
        {
            (void)image.Resize(0, 0);
        }
    };
    load(m_resources.logoSmall, 22.0f);
    load(m_resources.logoLarge, 128.0f);
}

void EditorShell::BuildTopBar() noexcept
{
    m_menus = m_context.Create<widgets::MenuBar>();
    if (m_menus != nullptr)
    {
        if (widgets::PopupMenu* file = m_menus->AddMenu("File"))
        {
            file->AddItem("New Project\xE2\x80\xA6", widgets::Callback<>::Bind<&EditorShell::MenuNewProject>(this),
                          "Ctrl N");
            file->AddItem("Open Project\xE2\x80\xA6", widgets::Callback<>::Bind<&EditorShell::MenuOpenProject>(this),
                          "Ctrl O");
            file->AddSeparator();
            file->AddItem("Save", widgets::Callback<>::Bind<&EditorShell::MenuSave>(this), "Ctrl S");
            file->AddItem("Save As\xE2\x80\xA6", widgets::Callback<>::Bind<&EditorShell::MenuSaveAs>(this),
                          "Ctrl Shift S");
            file->AddSeparator();
            file->AddItem("Export Project Link\xE2\x80\xA6",
                          widgets::Callback<>::Bind<&EditorShell::MenuExportLink>(this));
            file->AddItem("Show Project in Explorer",
                          widgets::Callback<>::Bind<&EditorShell::MenuRevealProject>(this));
            file->AddSeparator();
            file->AddItem("Quit", widgets::Callback<>::Bind<&EditorShell::Quit>(this), "Ctrl Q");
        }
        if (widgets::PopupMenu* edit = m_menus->AddMenu("Edit"))
        {
            edit->AddItem("Preferences\xE2\x80\xA6",widgets::Callback<>::Bind<&EditorShell::OpenPreferences>(this),
                          "Ctrl ,");
        }
        m_windowMenu = m_menus->AddMenu("Window");
        RebuildThemeMenu();
        if (widgets::PopupMenu* help = m_menus->AddMenu("Help"))
        {
            help->AddItem("About Cyber Engine", widgets::Callback<>::Bind<&EditorShell::About>(this));
        }
        AddChild(m_menus);
    }

    m_tabs = m_context.Create<widgets::TabBar>();
    if (m_tabs != nullptr)
    {
        for (usize i = 0; i < static_cast<usize>(Workspace::Count); ++i)
        {
            m_tabs->AddTab(WorkspaceName(static_cast<Workspace>(i)));
        }
        m_tabs->SetOnChanged(widgets::Callback<usize>::Bind<&EditorShell::OnWorkspaceTab>(this));
        AddChild(m_tabs);
    }

    m_themeButton = m_context.Create<widgets::Button>("", widgets::Icon::Palette, widgets::ButtonStyle::Flat);
    if (m_themeButton != nullptr)
    {
        m_themeButton->SetTooltip("Switch theme");
        m_themeButton->SetOnClick(widgets::Callback<>::Bind<&EditorShell::ToggleTheme>(this));
        AddChild(m_themeButton);
    }
}

void EditorShell::RebuildThemeMenu() noexcept
{
    if (m_windowMenu == nullptr)
    {
        return;
    }
    m_windowMenu->ClearItems();
    m_windowMenu->AddItem("Reset Layout", widgets::Callback<>::Bind<&EditorShell::ResetLayout>(this), {},
                          widgets::Icon::Layout);
    m_windowMenu->AddSeparator();
    m_windowMenu->AddItem("Ember Theme", widgets::Callback<>::Bind<&EditorShell::UseEmberTheme>(this), {},
                          m_ember ? widgets::Icon::Check : widgets::Icon::None);
    m_windowMenu->AddItem("Classic Theme", widgets::Callback<>::Bind<&EditorShell::UseClassicTheme>(this), {},
                          m_ember ? widgets::Icon::None : widgets::Icon::Check);
}

widgets::Widget* EditorShell::BuildWorkspace(Workspace workspace) noexcept
{
    auto area = [&](EditorType type) noexcept { return m_context.Create<EditorArea>(m_scene, m_resources, type); };
    switch (workspace)
    {
    case Workspace::Layout:
    {
        auto* right = m_context.Create<widgets::AreaSplit>(widgets::Orientation::Vertical, 0.36f);
        auto* root = m_context.Create<widgets::AreaSplit>(widgets::Orientation::Horizontal, 0.74f);
        if (right == nullptr || root == nullptr)
        {
            m_context.Destroy(right);
            m_context.Destroy(root);
            return nullptr;
        }
        right->SetMinimumSize(80.0f, 140.0f);
        right->SetChildren(area(EditorType::Outliner), area(EditorType::Properties));
        root->SetMinimumSize(220.0f, 240.0f);
        root->SetChildren(area(EditorType::Viewport3D), right);
        return root;
    }
    case Workspace::Modeling:
    {
        auto* root = m_context.Create<widgets::AreaSplit>(widgets::Orientation::Horizontal, 0.78f);
        if (root == nullptr)
        {
            return nullptr;
        }
        root->SetMinimumSize(220.0f, 240.0f);
        root->SetChildren(area(EditorType::Viewport3D), area(EditorType::Properties));
        return root;
    }
    case Workspace::Overview:
    {
        auto* right = m_context.Create<widgets::AreaSplit>(widgets::Orientation::Horizontal, 0.58f);
        auto* root = m_context.Create<widgets::AreaSplit>(widgets::Orientation::Horizontal, 0.26f);
        if (right == nullptr || root == nullptr)
        {
            m_context.Destroy(right);
            m_context.Destroy(root);
            return nullptr;
        }
        right->SetMinimumSize(200.0f, 240.0f);
        right->SetChildren(area(EditorType::Viewport3D), area(EditorType::Properties));
        root->SetMinimumSize(160.0f, 460.0f);
        root->SetChildren(area(EditorType::Outliner), right);
        return root;
    }
    case Workspace::Count:
        break;
    }
    return nullptr;
}

void EditorShell::ResetLayout() noexcept
{
    const auto index = static_cast<usize>(m_active);
    if (m_workspaces[index] != nullptr)
    {
        DestroyChild(m_workspaces[index]);
    }
    m_workspaces[index] = BuildWorkspace(m_active);
    if (m_workspaces[index] != nullptr)
    {
        AddChild(m_workspaces[index]);
    }
    m_previous = m_active;
    m_switchDirection = 0.0f;
    m_switch.Start(0.32f);
    m_context.StartAnimation(this);
}

void EditorShell::SetWorkspace(Workspace workspace) noexcept
{
    if (workspace == m_active || workspace == Workspace::Count)
    {
        return;
    }
    m_switchDirection = static_cast<f32>(workspace) > static_cast<f32>(m_active) ? 1.0f : -1.0f;
    m_previous = m_active;
    m_active = workspace;
    for (usize i = 0; i < static_cast<usize>(Workspace::Count); ++i)
    {
        if (m_workspaces[i] != nullptr)
        {
            m_workspaces[i]->SetVisible(i == static_cast<usize>(m_active));
        }
    }
    if (m_tabs != nullptr)
    {
        m_tabs->SetActive(static_cast<usize>(m_active));
    }
    // The workspace is part of the saved view.
    EditorView view = m_scene.View();
    view.workspace = static_cast<u8>(m_active);
    m_scene.RecordView(view);
    // A presenting viewport's window sits above the UI: hide it until the new
    // workspace's viewport (if any) places it again when it paints.
    if (m_resources.surfaces != nullptr)
    {
        m_resources.surfaces->HideAll();
    }
    // The renderer keeps running: the new workspace's viewport takes over the
    // shared view instead of starting a device of its own.
    ActivateWorkspaceViewport();
    m_context.CloseAllPopups();
    m_switch.Start(0.42f);
    m_context.StartAnimation(this);
}

void EditorShell::OnWorkspaceTab(usize index) noexcept
{
    SetWorkspace(static_cast<Workspace>(index));
}

void EditorShell::SetStatusMessage(memory::StringView message) noexcept
{
    (void)m_hint.TryAssign(message);
    m_statusFade.Start(0.35f);
    m_context.StartAnimation(this);
}


void EditorShell::SetUiStats(f32 framesPerSecond, f32 frameMilliseconds) noexcept
{
    m_uiFps = framesPerSecond;
    m_uiFrameMilliseconds = frameMilliseconds;
    RequestRedraw();
}

void EditorShell::SetAutoOrbit(bool enabled) noexcept
{
    m_resources.autoOrbit = enabled;
    RequestRedraw();
}

void EditorShell::ActivateWorkspaceViewport() noexcept
{
    if (EditorArea* area = FindArea(EditorType::Viewport3D))
    {
        if (area->Editor() != nullptr)
        {
            static_cast<ViewportEditor*>(area->Editor())->Activate();
            return;
        }
    }
    // No 3D viewport here: the view idles until one is shown.
    if (m_resources.renderer != nullptr)
    {
        m_resources.renderer->Release();
    }
}

void EditorShell::TickBoot(f64 deltaSeconds) noexcept
{
    RenderService* renderer = m_resources.renderer;
    if (renderer != nullptr && renderer->Owner() == nullptr &&
        renderer->BootStage() == RenderBootStage::LoadingPlugin)
    {
        // Start the renderer at the viewport's real size, once laid out, so the
        // first frame needs no resize.
        if (EditorArea* area = FindArea(EditorType::Viewport3D))
        {
            if (area->Editor() != nullptr && area->Editor()->Bounds().w >= 16.0f &&
                area->Editor()->Bounds().h >= 16.0f)
            {
                static_cast<ViewportEditor*>(area->Editor())->Activate();
            }
        }
        else
        {
            // A layout without a viewport: bring the renderer up anyway.
            (void)renderer->StartView(1280, 720, m_preferences.viewportQuality);
        }
    }
    m_boot->Tick(deltaSeconds, renderer != nullptr ? renderer->BootStage() : RenderBootStage::Disabled);
    if (!m_bootExiting && m_boot->IsComplete())
    {
        // Hand over: the screen fades and zooms away as the editor rises in.
        m_bootExiting = true;
        m_bootExit.Start(0.65f);
        m_intro.Start(0.9f);
    }
    if (m_bootExiting && !m_bootExit.Tick(deltaSeconds))
    {
        DestroyBoot();
    }
}

void EditorShell::DestroyBoot() noexcept
{
    if (m_boot == nullptr)
    {
        return;
    }
    m_boot->~BootScreen();
    m_context.Allocator().Deallocate(m_boot);
    m_boot = nullptr;
    m_bootExiting = false;
    // A project opened during boot moves to its saved workspace now.
    ApplyRestoredWorkspace();
    RequestRedraw();
}

void EditorShell::SkipIntro() noexcept
{
    DestroyBoot();
    m_intro.progress = 1.0f;
    m_switch.progress = 1.0f;
    m_statusFade.progress = 1.0f;
    RequestRedraw();
}

EditorArea* EditorShell::FindArea(EditorType type) noexcept
{
    // A workspace is a tree of AreaSplit nodes (two children) with EditorArea
    // leaves (one child: their widgets::Area).
    struct Walker
    {
        static EditorArea* Visit(widgets::Widget* node, EditorType wanted) noexcept
        {
            if (node == nullptr)
            {
                return nullptr;
            }
            if (node->ChildCount() == 2)
            {
                if (EditorArea* found = Visit(node->ChildAt(0), wanted))
                {
                    return found;
                }
                return Visit(node->ChildAt(1), wanted);
            }
            auto* area = static_cast<EditorArea*>(node);
            return area->Type() == wanted ? area : nullptr;
        }
    };
    return Walker::Visit(m_workspaces[static_cast<usize>(m_active)], type);
}

widgets::Rect EditorShell::LayoutRect() const noexcept
{
    const widgets::ThemeMetrics& metrics = m_context.Metrics();
    const f32 top = m_context.Px(metrics.topBarHeight);
    const f32 bottom = m_context.Px(metrics.statusBarHeight);
    const f32 gap = m_context.Px(metrics.areaGap);
    return widgets::Rect{m_bounds.x + gap, m_bounds.y + top, m_bounds.w - gap * 2.0f, m_bounds.h - top - bottom - gap};
}

void EditorShell::OnArrange() noexcept
{
    LoadLogos();
    const widgets::ThemeMetrics& metrics = m_context.Metrics();
    const f32 top = m_context.Px(metrics.topBarHeight);
    const f32 padding = m_context.Px(10.0f);
    const f32 logo = m_context.Px(22.0f);

    f32 x = m_bounds.x + padding + logo + m_context.Px(10.0f);
    if (m_menus != nullptr)
    {
        m_menus->Arrange(widgets::Rect{x, m_bounds.y, 1.0f, top});
        const f32 width = m_menus->PreferredWidth();
        m_menus->Arrange(widgets::Rect{x, m_bounds.y, width, top});
        x += width;
    }
    if (m_tabs != nullptr)
    {
        // The workspace switcher sits centred in the top bar.
        const f32 height = m_context.Px(metrics.topBarHeight - 10.0f);
        m_tabs->Arrange(widgets::Rect{0.0f, 0.0f, 1.0f, height});
        const f32 width = m_tabs->PreferredWidth();
        const f32 tabsX = std::max(x + m_context.Px(16.0f), std::round(m_bounds.x + (m_bounds.w - width) * 0.5f));
        m_tabs->Arrange(widgets::Rect{tabsX, std::round(m_bounds.y + (top - height) * 0.5f), width, height});
    }
    if (m_themeButton != nullptr)
    {
        const f32 size = m_context.Px(metrics.widgetHeight + 4.0f);
        m_themeButton->Arrange(widgets::Rect{m_bounds.Right() - padding - size, std::round(m_bounds.y + (top - size) * 0.5f),
                                             size, size});
    }

    // Workspaces: the incoming one slides in, the outgoing one slides away.
    const widgets::Rect layout = LayoutRect();
    const f32 eased = widgets::EaseOutCubic(m_switch.progress);
    const f32 travel = m_context.Px(48.0f) * m_switchDirection;
    const f32 intro = widgets::EaseOutCubic(widgets::Saturate01((m_intro.progress - 0.25f) / 0.75f));
    const f32 rise = std::round((1.0f - intro) * m_context.Px(14.0f));
    for (usize i = 0; i < static_cast<usize>(Workspace::Count); ++i)
    {
        widgets::Widget* workspace = m_workspaces[i];
        if (workspace == nullptr)
        {
            continue;
        }
        f32 offset = 0.0f;
        if (i == static_cast<usize>(m_active))
        {
            offset = std::round((1.0f - eased) * travel);
        }
        else if (i == static_cast<usize>(m_previous) && m_switch.Running())
        {
            offset = std::round(-eased * travel);
        }
        workspace->Arrange(widgets::Rect{layout.x + offset, layout.y + rise, layout.w, layout.h});
    }
    if (m_preferencesWindow != nullptr)
    {
        m_preferencesWindow->Arrange(m_bounds);
    }
    if (m_dialog != nullptr)
    {
        m_dialog->Arrange(m_bounds);
    }
}

widgets::Widget* EditorShell::HitTest(Vec2 point) noexcept
{
    if (!m_visible || !m_bounds.Contains(point))
    {
        return nullptr;
    }
    // Nothing is interactive until the boot screen has gone.
    if (m_boot != nullptr)
    {
        return this;
    }
    // Dialogs and the Preferences window are modal.
    if (m_dialog != nullptr && m_dialog->IsVisible())
    {
        return m_dialog->HitTest(point);
    }
    if (m_preferencesWindow != nullptr)
    {
        return m_preferencesWindow->HitTest(point);
    }
    widgets::Widget* candidates[] = {m_themeButton, m_tabs, m_menus, m_workspaces[static_cast<usize>(m_active)]};
    for (widgets::Widget* widget : candidates)
    {
        if (widget != nullptr)
        {
            if (widgets::Widget* hit = widget->HitTest(point))
            {
                return hit;
            }
        }
    }
    return this;
}

bool EditorShell::Tick(f64 deltaSeconds) noexcept
{
    const bool booting = m_boot != nullptr;
    if (booting)
    {
        TickBoot(deltaSeconds);
    }
    // The editor's entrance waits for the boot screen to hand over.
    const bool intro = booting && !m_bootExiting ? true : m_intro.Tick(deltaSeconds);
    const bool switching = m_switch.Tick(deltaSeconds);
    const bool status = m_statusFade.Tick(deltaSeconds);
    RequestRedraw();
    return booting || intro || switching || status;
}

void EditorShell::PaintStatusBar(widgets::DrawList& list) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    const f32 bottom = m_context.Px(m_context.Metrics().statusBarHeight);
    const widgets::Rect status{m_bounds.x, m_bounds.Bottom() - bottom, m_bounds.w, bottom};
    list.FillRect(status, colors.statusBar);

    widgets::Font& small = m_context.SmallFont();
    const widgets::Rect text = status.Inset(m_context.Px(12.0f), 0.0f, m_context.Px(12.0f), 0.0f);
    const f32 statusWidth = std::ceil(small.MeasureText(m_status.View()));

    // Right: a dot marks the renderer state (green when Photon is live), then
    // versions.
    const f32 dot = m_context.Px(3.5f);
    const RenderService* renderer = m_resources.renderer;
    char renderBuffer[160];
    const char* renderText = renderer != nullptr ? renderer->StatusText() : "Renderer unavailable";
    if (m_uiFps > 0.0f)
    {
        // Live statistics once the window measures them.
        std::snprintf(renderBuffer, sizeof(renderBuffer), "UI frame %.1f ms  \xC2\xB7  Viewport %.1f fps  \xC2\xB7  %s",
                      static_cast<double>(m_uiFrameMilliseconds),
                      static_cast<double>(m_resources.viewportFps), renderText);
        renderText = renderBuffer;
    }
    const bool live = renderer != nullptr && renderer->IsReady();
    const f32 renderWidth = std::ceil(small.MeasureText(renderText));
    const f32 renderX = text.Right() - statusWidth - m_context.Px(22.0f) - renderWidth;
    list.FillCircle(widgets::Vec2{renderX - dot - m_context.Px(6.0f), text.y + text.h * 0.5f}, dot,
                    live ? widgets::Color::Hex(0x6CC24A) : colors.accent.WithAlpha(220));
    small.DrawTextInRect(list, widgets::Rect{renderX, text.y, renderWidth + 2.0f, text.h}, renderText,
                         colors.textDim);
    small.DrawTextInRect(list, text, m_status.View(), colors.textDim, widgets::TextAlign::Right);

    // Left: the hint or the latest message, fading in when it changes.
    const f32 fade = widgets::EaseOutCubic(m_statusFade.progress);
    list.PushOpacity(fade);
    small.DrawTextInRect(list,
                         widgets::Rect{text.x + std::round((1.0f - fade) * m_context.Px(8.0f)), text.y,
                                       renderX - text.x - m_context.Px(30.0f), text.h},
                         m_hint.View(), colors.textDim);
    list.PopOpacity();
}

void EditorShell::Paint(widgets::DrawList& list) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    const widgets::ThemeMetrics& metrics = m_context.Metrics();
    const f32 top = m_context.Px(metrics.topBarHeight);

    const RenderService* renderer = m_resources.renderer;
    const char* failure = renderer != nullptr ? renderer->Message() : "No renderer is available";
    if (m_boot != nullptr && !m_bootExiting)
    {
        // Boot: only the boot screen; the editor is laid out behind it.
        m_boot->Paint(list, m_bounds, m_status.CStr(), failure, 1.0f);
        return;
    }

    list.FillRect(m_bounds, colors.windowGap);

    // Entrance: the UI fades in and rises into place.
    const f32 uiAlpha = widgets::EaseOutCubic(widgets::Saturate01((m_intro.progress - 0.15f) / 0.85f));
    list.PushOpacity(uiAlpha);

    // Top bar with the engine mark.
    list.FillRect(widgets::Rect{m_bounds.x, m_bounds.y, m_bounds.w, top}, colors.topBar);
    if (m_resources.logoSmall.IsValid())
    {
        const f32 size = static_cast<f32>(m_resources.logoSmall.Width());
        list.DrawImage(m_resources.logoSmall,
                       widgets::Rect{m_bounds.x + m_context.Px(10.0f), std::round(m_bounds.y + (top - size) * 0.5f), size, size});
    }
    if (m_menus != nullptr)
    {
        m_menus->Paint(list);
    }
    if (m_tabs != nullptr)
    {
        m_tabs->Paint(list);
    }
    if (m_themeButton != nullptr)
    {
        m_themeButton->Paint(list);
    }

    // Workspaces cross-fade while they slide.
    const widgets::Rect layout = LayoutRect();
    list.PushClip(widgets::Rect{m_bounds.x, layout.y, m_bounds.w, layout.h + m_context.Px(metrics.areaGap)});
    const f32 eased = widgets::EaseOutCubic(m_switch.progress);
    if (m_switch.Running() && m_previous != m_active && m_workspaces[static_cast<usize>(m_previous)] != nullptr)
    {
        list.PushOpacity(1.0f - eased);
        m_workspaces[static_cast<usize>(m_previous)]->Paint(list);
        list.PopOpacity();
    }
    if (widgets::Widget* active = m_workspaces[static_cast<usize>(m_active)])
    {
        list.PushOpacity(m_switch.Running() ? eased : 1.0f);
        active->Paint(list);
        list.PopOpacity();
    }
    list.PopClip();

    PaintStatusBar(list);
    list.PopOpacity();

    if (m_preferencesWindow != nullptr)
    {
        m_preferencesWindow->Paint(list);
    }
    if (m_dialog != nullptr && m_dialog->IsVisible())
    {
        m_dialog->Paint(list);
    }

    if (m_boot != nullptr)
    {
        // The boot screen fades and zooms away over the rising editor.
        m_boot->Paint(list, m_bounds, m_status.CStr(), failure,
                      1.0f - widgets::EaseInOutCubic(m_bootExit.progress));
    }
}

bool EditorShell::OnEvent(const widgets::Event& event) noexcept
{
    if (m_boot != nullptr)
    {
        // During boot only Ctrl+Q works.
        if (event.type == widgets::EventType::KeyDown && event.Control() && event.key == widgets::Key::Q)
        {
            Quit();
        }
        return true;
    }
    if (event.type == widgets::EventType::KeyDown && event.key == widgets::Key::Escape &&
        m_preferencesWindow != nullptr)
    {
        ClosePreferences();
        return true;
    }
    // A dialog takes every key that reaches the shell (keys for its text
    // field go to the field first).
    if (m_dialog != nullptr && m_dialog->IsVisible() &&
        (event.type == widgets::EventType::KeyDown || event.type == widgets::EventType::KeyUp))
    {
        return m_dialog->OnEvent(event);
    }
    if (event.type != widgets::EventType::KeyDown || !event.Control())
    {
        return false;
    }
    if (event.key == widgets::Key::Comma)
    {
        OpenPreferences();
        return true;
    }
    if (event.key == widgets::Key::S)
    {
        if (event.Shift())
        {
            MenuSaveAs();
        }
        else
        {
            MenuSave();
        }
        return true;
    }
    if (event.key == widgets::Key::N && !event.Shift())
    {
        MenuNewProject();
        return true;
    }
    if (event.key == widgets::Key::O && !event.Shift())
    {
        MenuOpenProject();
        return true;
    }
    if (event.key == widgets::Key::Q)
    {
        Quit();
        return true;
    }
    const auto count = static_cast<i32>(Workspace::Count);
    const auto current = static_cast<i32>(m_active);
    if (event.key == widgets::Key::PageDown)
    {
        SetWorkspace(static_cast<Workspace>((current + 1) % count));
        return true;
    }
    if (event.key == widgets::Key::PageUp)
    {
        SetWorkspace(static_cast<Workspace>((current + count - 1) % count));
        return true;
    }
    return false;
}

void EditorShell::Quit() noexcept
{
    RequestQuit();
}

void EditorShell::About() noexcept
{
    char message[160];
    std::snprintf(message, sizeof(message), "Cyber Engine %s, made by Cyber Labs", CE_VERSION_STRING);
    SetStatusMessage(message);
}

void EditorShell::UseEmberTheme() noexcept
{
    m_ember = true;
    m_context.SetTheme(widgets::Theme::Ember(), true);
    RebuildThemeMenu();
    m_preferences.classicTheme = false;
    SavePreferencesIfEnabled();
    if (m_preferencesWindow != nullptr)
    {
        m_preferencesWindow->Refresh();
    }
    SetStatusMessage("Theme: Ember");
}

void EditorShell::UseClassicTheme() noexcept
{
    m_ember = false;
    m_context.SetTheme(widgets::Theme::Classic(), true);
    RebuildThemeMenu();
    m_preferences.classicTheme = true;
    SavePreferencesIfEnabled();
    if (m_preferencesWindow != nullptr)
    {
        m_preferencesWindow->Refresh();
    }
    SetStatusMessage("Theme: Classic");
}

void EditorShell::ToggleTheme() noexcept
{
    if (m_ember)
    {
        UseClassicTheme();
    }
    else
    {
        UseEmberTheme();
    }
}


void EditorShell::OpenPreferences() noexcept
{
    if (m_preferencesWindow != nullptr)
    {
        return;
    }
    m_context.CloseAllPopups();
    m_preferencesWindow = m_context.Create<PreferencesWindow>(
        m_preferences, widgets::Callback<>::Bind<&EditorShell::OnPreferencesChanged>(this),
        widgets::Callback<>::Bind<&EditorShell::ClosePreferences>(this));
    if (m_preferencesWindow != nullptr && !AddChild(m_preferencesWindow))
    {
        m_context.Destroy(m_preferencesWindow);
        m_preferencesWindow = nullptr;
    }
    UpdateModal();
    RequestRedraw();
}

void EditorShell::ClosePreferences() noexcept
{
    // Usually called from one of the window's own controls: destroy it once
    // that event has finished.
    if (m_preferencesWindow != nullptr)
    {
        m_preferencesWindow->SetVisible(false);
        UpdateModal();
        m_context.Defer(this, widgets::Callback<>::Bind<&EditorShell::DestroyPreferencesWindow>(this));
    }
}

void EditorShell::DestroyPreferencesWindow() noexcept
{
    if (m_preferencesWindow != nullptr)
    {
        PreferencesWindow* window = m_preferencesWindow;
        m_preferencesWindow = nullptr;
        DestroyChild(window);
        UpdateModal();
        RequestRedraw();
    }
}

void EditorShell::OnPreferencesChanged() noexcept
{
    if (m_context.SetInterfaceScale(m_preferences.interfaceScale).IsError() ||
        m_context.SetFontStyle(InterfaceFontStyle(m_preferences.font))
            .IsError())
    {
        SetStatusMessage("The interface fonts could not be rebuilt");
    }
    if (m_ember == m_preferences.classicTheme)
    {
        m_ember = !m_preferences.classicTheme;
        m_context.SetTheme(m_ember ? widgets::Theme::Ember() : widgets::Theme::Classic(), true);
        RebuildThemeMenu();
    }
    SavePreferencesIfEnabled();
}

void EditorShell::SavePreferencesIfEnabled() noexcept
{
    if (m_savePreferences && !SavePreferences(m_preferences))
    {
        SetStatusMessage("Preferences could not be saved");
    }
}
}  // namespace cyber::editor
