#pragma once

#include <cyber/editor/log.h>
#include <cyber/editor/preferences.h>
#include <cyber/editor/project.h>
#include <cyber/editor/scene.h>
#include <cyber/memory/string.h>
#include <cyber/widgets/animation.h>
#include <cyber/widgets/area.h>
#include <cyber/widgets/containers.h>
#include <cyber/widgets/context.h>
#include <cyber/widgets/controls.h>
#include <cyber/widgets/icons.h>
#include <cyber/widgets/image.h>
#include <cyber/widgets/menu.h>
#include <cyber/widgets/widget.h>

namespace cyber::editor
{

enum class EditorType : u8
{
    Viewport3D = 0,
    Outliner,
    Properties,
    Log,
    Count,
};

[[nodiscard]] const char* EditorTypeName(EditorType type) noexcept;
[[nodiscard]] widgets::Icon EditorTypeIcon(EditorType type) noexcept;

class BootScreen;
class ModalDialog;
enum class SaveChoice : u8;
class RenderService;
class PreferencesWindow;

// Resources shared by the shell and its editors: the engine logo at the sizes
// the UI draws it (reloaded when the UI scale changes) and the renderer the
// viewports draw with.
// Native surfaces a 3D viewport presents through (ADR 0016), provided by the
// application that owns the window: the renderer draws straight into one
// window over the viewport's area, and up to two overlay layers above it
// carry the viewport's text and axis gizmo. Coordinates are the main window's
// client area in physical pixels (the widgets' own coordinates).
class ViewportSurfaces
{
public:
    virtual ~ViewportSurfaces() = default;
    // The window the renderer presents into (an HWND on Windows), or nullptr
    // when there is none.
    [[nodiscard]] virtual const void* PresentWindow() noexcept = 0;
    virtual void PlacePresentWindow(i32 x, i32 y, i32 width, i32 height, bool visible) noexcept = 0;
    // Shows overlay `layer` (0 or 1): a premultiplied-alpha image
    // (0xAARRGGBB, `width` x `height`, tightly packed) at (x, y).
    virtual void ShowOverlay(u32 layer, const u32* premultiplied, i32 width, i32 height, i32 x, i32 y) noexcept = 0;
    // Hides the present window and every overlay.
    virtual void HideAll() noexcept = 0;
};

struct EditorResources
{
    widgets::Image logoSmall;
    widgets::Image logoLarge;
    RenderService* renderer = nullptr;
    // The user's preferences (owned by the shell).
    const Preferences* preferences = nullptr;
    // Live statistics: the 3D viewport's delivered frames per second and GPU
    // time per frame, for the status bar.
    f32 viewportFps = 0.0f;
    f32 viewportGpuMilliseconds = 0.0f;
    // Turn the viewport camera continuously (measurements and demos).
    bool autoOrbit = false;
    // Where viewports present directly, or nullptr (read-back into the UI).
    ViewportSurfaces* surfaces = nullptr;
    // The editor's message log (owned by the shell), shown by Log editors.
    EditorLog* log = nullptr;
    // A modal card (a dialog or Preferences) is up: viewports draw inside the
    // UI instead of presenting through their own window, which would cover it.
    bool modalOpen = false;

    explicit EditorResources(memory::Allocator& allocator) noexcept : logoSmall(allocator), logoLarge(allocator) {}
};

// Base for the content of an area. An editor fills the area's header with its
// own controls after the editor-type button.
class EditorContent : public widgets::Widget
{
public:
    EditorContent(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept;

    virtual void BuildHeader(widgets::Row& header) noexcept;

protected:
    Scene& m_scene;
    EditorResources& m_resources;
};

// One screen area hosting a switchable editor. A newly chosen editor fades in.
class EditorArea final : public widgets::Widget
{
public:
    EditorArea(widgets::Context& context, Scene& scene, EditorResources& resources, EditorType type) noexcept;

    [[nodiscard]] EditorType Type() const noexcept
    {
        return m_type;
    }

    // Replaces the editor immediately. Call outside event dispatch (menu
    // actions already run deferred).
    void SetType(EditorType type) noexcept;

    [[nodiscard]] EditorContent* Editor() const noexcept
    {
        return m_editor;
    }

    void Paint(widgets::DrawList& list) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    void SwitchToViewport() noexcept;
    void SwitchToOutliner() noexcept;
    void SwitchToProperties() noexcept;
    void SwitchToLog() noexcept;

    Scene& m_scene;
    EditorResources& m_resources;
    widgets::Area* m_area = nullptr;
    EditorContent* m_editor = nullptr;
    EditorType m_type = EditorType::Count;
    widgets::Timeline m_enter;
};

enum class Workspace : u8
{
    Layout = 0,
    Modeling,
    Overview,
    Count,
};

[[nodiscard]] const char* WorkspaceName(Workspace workspace) noexcept;
// The UI kit's font style for a font preference.
[[nodiscard]] widgets::FontStyle InterfaceFontStyle(InterfaceFont font) noexcept;

// The editor window's root: top bar (logo, menus, workspace tabs, theme
// button), the active workspace's area layout, and the status bar. Workspaces
// keep their own layouts; switching slides between them.
//
// It opens on the boot screen while the shared renderer starts (ADR 0012) and
// shows the editor once the viewport has its first image.
class EditorShell final : public widgets::Widget
{
public:
    using Vec2 = widgets::Vec2;

    struct Options
    {
        // Draw viewports with the renderer plugin. When off, or when the
        // plugin cannot load, viewports show a placeholder with the reason.
        bool realtimeRendering = true;
        // The preferences the editor starts with. The caller applies the
        // interface ones (scale, font, theme) to the context before creating
        // the shell; the shell applies later changes itself.
        Preferences preferences{};
        // Save preferences.ini whenever the user changes a preference.
        bool savePreferences = false;
        // Native surfaces for direct presentation (owned by the caller, which
        // keeps them alive longer than the shell), or nullptr.
        ViewportSurfaces* viewportSurfaces = nullptr;
    };

    EditorShell(widgets::Context& context, Scene& scene) noexcept;
    EditorShell(widgets::Context& context, Scene& scene, const Options& options) noexcept;
    ~EditorShell() override;

    // Restores the active workspace's default layout.
    void ResetLayout() noexcept;
    void SetWorkspace(Workspace workspace) noexcept;
    [[nodiscard]] Workspace ActiveWorkspace() const noexcept
    {
        return m_active;
    }

    void SetStatusMessage(memory::StringView message) noexcept;
    // The window's measured UI frame rate and frame time, shown in the status
    // bar with the viewport's frame rate.
    void SetUiStats(f32 framesPerSecond, f32 frameMilliseconds) noexcept;
    [[nodiscard]] f32 ViewportFps() const noexcept
    {
        return m_resources.viewportFps;
    }
    // Turns the viewport camera continuously.
    void SetAutoOrbit(bool enabled) noexcept;
    // Opens the Preferences window (Edit > Preferences, Ctrl+,).
    void OpenPreferences() noexcept;
    [[nodiscard]] bool IsPreferencesOpen() const noexcept
    {
        return m_preferencesWindow != nullptr;
    }
    // Jumps to the end of the launch animation and drops the boot screen; the
    // viewport then starts the renderer itself (captures and tests).
    void SkipIntro() noexcept;
    // True while the boot screen is up (including its fade to the editor).
    [[nodiscard]] bool IsBooting() const noexcept
    {
        return m_boot != nullptr;
    }

    // The first area in the active workspace showing `type`, or nullptr.
    [[nodiscard]] EditorArea* FindArea(EditorType type) noexcept;

    // --- Projects (ADR 0021) ---

    // Opens the project at `path` (a project folder, a project file, a
    // project link, or any .cyber inside a project), as File > Open does,
    // asking to save unsaved changes first. Used for the command line and
    // double-clicked .cyber files.
    void OpenProjectAt(memory::StringView path) noexcept;
    // The window's close button, Ctrl+Q and File > Quit: asks to save
    // unsaved changes first, then asks the host to close.
    void RequestQuit() noexcept;
    [[nodiscard]] bool HasUnsavedChanges() const noexcept
    {
        return m_dirty;
    }
    [[nodiscard]] const Project& CurrentProject() const noexcept
    {
        return m_project;
    }
    [[nodiscard]] EditorLog& Log() noexcept
    {
        return m_log;
    }
    // "<Project> - Cyber Engine", with a '*' after the name while there are
    // unsaved changes. TitleSerial changes whenever the title does, so the
    // application sets the window title only then.
    [[nodiscard]] memory::StringView WindowTitle() const noexcept
    {
        return m_title.View();
    }
    [[nodiscard]] u32 TitleSerial() const noexcept
    {
        return m_titleSerial;
    }
    // Auto save (Preferences > Save): call every main-loop turn. Saves when
    // it is due; SecondsUntilAutoSave says how long the loop may sleep (-1:
    // nothing scheduled).
    void PollAutoSave() noexcept;
    [[nodiscard]] f64 SecondsUntilAutoSave() const noexcept;

    [[nodiscard]] widgets::Widget* HitTest(Vec2 point) noexcept override;
    void Paint(widgets::DrawList& list) noexcept override;
    bool OnEvent(const widgets::Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    void BuildTopBar() noexcept;
    void RebuildThemeMenu() noexcept;
    [[nodiscard]] widgets::Widget* BuildWorkspace(Workspace workspace) noexcept;
    void LoadLogos() noexcept;
    [[nodiscard]] widgets::Rect LayoutRect() const noexcept;
    void OnWorkspaceTab(usize index) noexcept;
    void Quit() noexcept;
    void About() noexcept;
    void UseEmberTheme() noexcept;
    void UseClassicTheme() noexcept;
    void ToggleTheme() noexcept;
    void ClosePreferences() noexcept;
    void DestroyPreferencesWindow() noexcept;
    void OnPreferencesChanged() noexcept;
    void SavePreferencesIfEnabled() noexcept;
    void PaintStatusBar(widgets::DrawList& list) noexcept;
    void TickBoot(f64 deltaSeconds) noexcept;
    void DestroyBoot() noexcept;
    // Hands the shared render view to the active workspace's 3D viewport.
    void ActivateWorkspaceViewport() noexcept;

    // Projects. A user action that would drop unsaved work first asks
    // through the Save Changes dialog; what it was going to do waits here.
    enum class PendingAction : u8
    {
        None = 0,
        NewProject,
        OpenProject,
        OpenPath,
        Quit,
    };
    // What the project name dialog is for.
    enum class NameMode : u8
    {
        NewProject = 0,
        SaveAs,
    };
    void OnSceneChanged(SceneChange change) noexcept;
    void SetDirty(bool dirty) noexcept;
    void UpdateTitle() noexcept;
    // Runs `action` now, or after the Save Changes dialog when there are
    // unsaved changes.
    void Guard(PendingAction action) noexcept;
    void RunPending() noexcept;
    void ShowDialog(ModalDialog* dialog) noexcept;
    // Tells viewports whether a modal card is up (EditorResources::modalOpen).
    void UpdateModal() noexcept;
    void CloseDialog() noexcept;
    void DestroyDialog() noexcept;
    void ShowNameDialog(NameMode mode) noexcept;
    void OnSaveChoice(SaveChoice choice) noexcept;
    void OnNameAccepted() noexcept;
    void OnNameCancelled() noexcept;
    void OnProjectChosen() noexcept;
    void OnBrowseProjects() noexcept;
    void OnOpenCancelled() noexcept;
    // Saves the open project (or asks for a name when there is none).
    // Returns true when saved.
    bool SaveNow() noexcept;
    void OpenPathNow(memory::StringView path) noexcept;
    // Moves to the workspace a just-opened project was saved in.
    void ApplyRestoredWorkspace() noexcept;
    [[nodiscard]] bool ProjectsDirectoryPath(memory::String& out) noexcept;
    [[nodiscard]] f64 Now() const noexcept;
    // File menu.
    void MenuNewProject() noexcept;
    void MenuOpenProject() noexcept;
    void MenuSave() noexcept;
    void MenuSaveAs() noexcept;
    void MenuExportLink() noexcept;
    void MenuRevealProject() noexcept;

    Scene& m_scene;
    EditorResources m_resources;
    EditorLog m_log;
    Project m_project;
    bool m_dirty = false;
    // Set while a project loads, so its changes do not count as edits.
    bool m_loading = false;
    // The host may close once the user has answered for unsaved changes.
    bool m_quitConfirmed = false;
    PendingAction m_pending = PendingAction::None;
    // After a Save As that the Save Changes dialog asked for, the pending
    // action continues.
    bool m_continueAfterSave = false;
    NameMode m_nameMode = NameMode::NewProject;
    memory::String m_pendingPath;
    ModalDialog* m_dialog = nullptr;
    // Closed dialogs, destroyed once the event that closed them is over.
    ModalDialog* m_closingDialogs[4]{};
    usize m_closingCount = 0;
    memory::String m_title;
    u32 m_titleSerial = 0;
    // When the project last went from saved to changed (auto save timing).
    f64 m_dirtySince = 0.0;
    u32 m_appliedViewSerial = 0;
    bool m_destroying = false;
    widgets::MenuBar* m_menus = nullptr;
    widgets::PopupMenu* m_windowMenu = nullptr;
    widgets::TabBar* m_tabs = nullptr;
    widgets::Button* m_themeButton = nullptr;
    widgets::Widget* m_workspaces[static_cast<usize>(Workspace::Count)]{};
    Workspace m_active = Workspace::Layout;
    Workspace m_previous = Workspace::Layout;
    widgets::Timeline m_switch;
    f32 m_switchDirection = 1.0f;
    widgets::Timeline m_intro;
    BootScreen* m_boot = nullptr;
    widgets::Timeline m_bootExit;
    bool m_bootExiting = false;
    widgets::Timeline m_statusFade;
    bool m_ember = true;
    memory::String m_status;
    memory::String m_hint;
    Preferences m_preferences;
    bool m_savePreferences = false;
    PreferencesWindow* m_preferencesWindow = nullptr;
    f32 m_uiFps = 0.0f;
    f32 m_uiFrameMilliseconds = 0.0f;
};

}  // namespace cyber::editor
