// EditorShell: projects, the File menu, the Save Changes / New Project /
// Open Project dialogs, the window title and auto save (ADR 0021).

#include "preferences_window.h"
#include "project_dialogs.h"

#include <cyber/application/file_system.h>
#include <cyber/editor/editor_shell.h>
#include <cyber/platform/filesystem.h>

#include <cstdio>

namespace cyber::editor
{

f64 EditorShell::Now() const noexcept
{
    return m_context.GetHost().NowSeconds();
}

bool EditorShell::ProjectsDirectoryPath(memory::String& out) noexcept
{
    if (!ProjectsDirectory(out))
    {
        m_log.Error("Could not find or create the projects folder in your user folder");
        SetStatusMessage("Could not create the projects folder: see the Log");
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Unsaved changes and the title

void EditorShell::OnSceneChanged(SceneChange change) noexcept
{
    (void)change;
    // Selection counts too: it is saved with the level, as in Blender.
    if (!m_loading)
    {
        SetDirty(true);
    }
}

void EditorShell::SetDirty(bool dirty) noexcept
{
    if (dirty && !m_dirty)
    {
        m_dirtySince = Now();
    }
    if (dirty != m_dirty)
    {
        m_dirty = dirty;
        UpdateTitle();
    }
}

void EditorShell::UpdateTitle() noexcept
{
    char title[256];
    const memory::StringView name = m_project.IsOpen() ? m_project.Name() : memory::StringView("Untitled");
    std::snprintf(title, sizeof(title), "%.*s%s - Cyber Engine", static_cast<int>(name.Size()), name.Data(),
                  m_dirty ? "*" : "");
    if (!m_title.View().Equals(title))
    {
        (void)m_title.TryAssign(title);
        ++m_titleSerial;
    }
}

// ---------------------------------------------------------------------------
// Dialogs

void EditorShell::ShowDialog(ModalDialog* dialog) noexcept
{
    if (dialog == nullptr)
    {
        return;
    }
    if (m_dialog != nullptr || !AddChild(dialog))
    {
        m_context.Destroy(dialog);
        return;
    }
    m_context.CloseAllPopups();
    m_dialog = dialog;
    UpdateModal();
    RequestRedraw();
}

void EditorShell::CloseDialog() noexcept
{
    // Usually called from the dialog's own button: it is destroyed once that
    // event has finished, and a new dialog may open meanwhile.
    if (m_dialog == nullptr)
    {
        return;
    }
    m_dialog->SetVisible(false);
    if (m_closingCount < sizeof(m_closingDialogs) / sizeof(m_closingDialogs[0]))
    {
        m_closingDialogs[m_closingCount++] = m_dialog;
        m_context.Defer(this, widgets::Callback<>::Bind<&EditorShell::DestroyDialog>(this));
    }
    m_dialog = nullptr;
    UpdateModal();
    RequestRedraw();
}

void EditorShell::UpdateModal() noexcept
{
    m_resources.modalOpen =
        m_dialog != nullptr || (m_preferencesWindow != nullptr && m_preferencesWindow->IsVisible());
    RequestRedraw();
}

void EditorShell::DestroyDialog() noexcept
{
    for (usize i = 0; i < m_closingCount; ++i)
    {
        DestroyChild(m_closingDialogs[i]);
        m_closingDialogs[i] = nullptr;
    }
    m_closingCount = 0;
    RequestRedraw();
}

void EditorShell::Guard(PendingAction action) noexcept
{
    if (m_dialog != nullptr || m_boot != nullptr)
    {
        return;
    }
    m_pending = action;
    if (!m_dirty)
    {
        RunPending();
        return;
    }
    const char* what = "continuing";
    switch (action)
    {
    case PendingAction::NewProject:
        what = "creating a new project";
        break;
    case PendingAction::OpenProject:
    case PendingAction::OpenPath:
        what = "opening another project";
        break;
    case PendingAction::Quit:
        what = "quitting";
        break;
    case PendingAction::None:
        break;
    }
    const memory::StringView name = m_project.IsOpen() ? m_project.Name() : memory::StringView("Untitled");
    ShowDialog(m_context.Create<SaveChangesDialog>(name, what,
                                                   widgets::Callback<SaveChoice>::Bind<&EditorShell::OnSaveChoice>(this)));
}

void EditorShell::RunPending() noexcept
{
    const PendingAction action = m_pending;
    m_pending = PendingAction::None;
    switch (action)
    {
    case PendingAction::None:
        break;
    case PendingAction::NewProject:
        ShowNameDialog(NameMode::NewProject);
        break;
    case PendingAction::OpenProject:
    {
        memory::String directory(m_context.Allocator());
        if (ProjectsDirectoryPath(directory))
        {
            ShowDialog(m_context.Create<OpenProjectDialog>(
                directory.View(), widgets::Callback<>::Bind<&EditorShell::OnProjectChosen>(this),
                widgets::Callback<>::Bind<&EditorShell::OnBrowseProjects>(this),
                widgets::Callback<>::Bind<&EditorShell::OnOpenCancelled>(this)));
        }
        break;
    }
    case PendingAction::OpenPath:
    {
        memory::String path(m_context.Allocator());
        (void)path.TryAssign(m_pendingPath.View());
        OpenPathNow(path.View());
        break;
    }
    case PendingAction::Quit:
        m_quitConfirmed = true;
        m_context.GetHost().RequestClose();
        break;
    }
}

void EditorShell::OnSaveChoice(SaveChoice choice) noexcept
{
    CloseDialog();
    switch (choice)
    {
    case SaveChoice::Save:
        if (!m_project.IsOpen())
        {
            // Untitled: ask for a name; the pending action continues once
            // the project is saved.
            m_continueAfterSave = true;
            ShowNameDialog(NameMode::SaveAs);
            return;
        }
        if (SaveNow())
        {
            RunPending();
        }
        else
        {
            // Saving failed: stay, so nothing is lost.
            m_pending = PendingAction::None;
        }
        return;
    case SaveChoice::DontSave:
        RunPending();
        return;
    case SaveChoice::Cancel:
        m_pending = PendingAction::None;
        return;
    }
}

void EditorShell::ShowNameDialog(NameMode mode) noexcept
{
    memory::String directory(m_context.Allocator());
    if (!ProjectsDirectoryPath(directory))
    {
        m_pending = PendingAction::None;
        m_continueAfterSave = false;
        return;
    }
    // Suggest a name that is free: "My Game", "My Game 2", ...
    char suggestion[96];
    const memory::StringView base =
        mode == NameMode::SaveAs && m_project.IsOpen() ? m_project.Name() : memory::StringView("My Game");
    std::snprintf(suggestion, sizeof(suggestion), "%.*s", static_cast<int>(base.Size()), base.Data());
    for (int n = 2; n < 1000; ++n)
    {
        memory::String folder(m_context.Allocator());
        if (!folder.TryAssign(directory.View()) || !folder.TryAppend('\\') || !folder.TryAppend(suggestion) ||
            !platform::Exists(folder.CStr()))
        {
            break;
        }
        std::snprintf(suggestion, sizeof(suggestion), "%.*s %d", static_cast<int>(base.Size()), base.Data(), n);
    }
    m_nameMode = mode;
    auto* dialog = m_context.Create<ProjectNameDialog>(
        mode == NameMode::NewProject ? "New Project" : "Save Project As",
        mode == NameMode::NewProject ? "Create" : "Save", directory.View(), suggestion,
        widgets::Callback<>::Bind<&EditorShell::OnNameAccepted>(this),
        widgets::Callback<>::Bind<&EditorShell::OnNameCancelled>(this));
    ShowDialog(dialog);
    if (dialog != nullptr && m_dialog == dialog)
    {
        dialog->FocusName();
    }
}

void EditorShell::OnNameAccepted() noexcept
{
    auto* dialog = static_cast<ProjectNameDialog*>(m_dialog);
    if (dialog == nullptr)
    {
        return;
    }
    memory::String name(m_context.Allocator());
    (void)name.TryAssign(dialog->Name());
    CloseDialog();
    memory::String directory(m_context.Allocator());
    if (!ProjectsDirectoryPath(directory))
    {
        m_pending = PendingAction::None;
        m_continueAfterSave = false;
        return;
    }

    bool ok = false;
    if (m_nameMode == NameMode::NewProject)
    {
        // A new project starts from the default level.
        m_loading = true;
        m_scene.Reset();
        m_scene.PopulateDefault();
        m_loading = false;
        ok = m_project.Create(directory.View(), name.View(), m_scene, m_log);
        if (!ok)
        {
            m_project.Close();
        }
        SetDirty(!ok);
    }
    else
    {
        ok = m_project.Create(directory.View(), name.View(), m_scene, m_log);
        if (ok)
        {
            SetDirty(false);
        }
    }
    UpdateTitle();
    char status[200];
    std::snprintf(status, sizeof(status), ok ? "Saved project \"%s\"" : "Could not save \"%s\": see the Log",
                  name.CStr());
    SetStatusMessage(status);

    if (m_continueAfterSave)
    {
        m_continueAfterSave = false;
        if (ok)
        {
            RunPending();
        }
        else
        {
            m_pending = PendingAction::None;
        }
    }
}

void EditorShell::OnNameCancelled() noexcept
{
    CloseDialog();
    m_continueAfterSave = false;
    m_pending = PendingAction::None;
}

void EditorShell::OnProjectChosen() noexcept
{
    auto* dialog = static_cast<OpenProjectDialog*>(m_dialog);
    if (dialog == nullptr)
    {
        return;
    }
    memory::String folder(m_context.Allocator());
    (void)folder.TryAssign(dialog->ChosenFolder());
    CloseDialog();
    OpenPathNow(folder.View());
}

void EditorShell::OnBrowseProjects() noexcept
{
    CloseDialog();
    memory::String directory(m_context.Allocator());
    (void)ProjectsDirectory(directory);
    application::FileDialogDesc desc;
    desc.title = "Open Project";
    desc.initialDirectory = directory.Empty() ? nullptr : directory.CStr();
    desc.filterName = "Cyber Engine files";
    desc.extension = "cyber";
    memory::String path(m_context.Allocator());
    if (application::ShowFileDialog(desc, path))
    {
        OpenPathNow(path.View());
    }
}

void EditorShell::OnOpenCancelled() noexcept
{
    CloseDialog();
}

// ---------------------------------------------------------------------------
// Actions

bool EditorShell::SaveNow() noexcept
{
    if (!m_project.IsOpen())
    {
        ShowNameDialog(NameMode::SaveAs);
        return false;
    }
    const bool ok = m_project.Save(m_scene, m_log);
    if (ok)
    {
        SetDirty(false);
        SetStatusMessage("Saved");
    }
    else
    {
        SetStatusMessage("Saving failed: see the Log");
    }
    return ok;
}

void EditorShell::OpenPathNow(memory::StringView path) noexcept
{
    m_loading = true;
    const bool ok = m_project.Open(path, m_scene, m_log);
    m_loading = false;
    if (!ok)
    {
        SetStatusMessage("Could not open the project: see the Log");
        return;
    }
    SetDirty(false);
    UpdateTitle();
    ApplyRestoredWorkspace();
    char status[200];
    std::snprintf(status, sizeof(status), "Opened \"%.*s\"", static_cast<int>(m_project.Name().Size()),
                  m_project.Name().Data());
    SetStatusMessage(status);
}

void EditorShell::ApplyRestoredWorkspace() noexcept
{
    // Behind the boot screen the workspaces must not switch yet; DestroyBoot
    // applies it.
    if (m_destroying || m_boot != nullptr || m_scene.ViewSerial() == m_appliedViewSerial)
    {
        return;
    }
    m_appliedViewSerial = m_scene.ViewSerial();
    const EditorView& view = m_scene.View();
    if (view.valid && view.workspace < static_cast<u8>(Workspace::Count))
    {
        SetWorkspace(static_cast<Workspace>(view.workspace));
    }
}

void EditorShell::OpenProjectAt(memory::StringView path) noexcept
{
    if (m_boot != nullptr || (!m_dirty && m_dialog == nullptr))
    {
        // At startup (also behind the boot screen) nothing can be lost: open
        // at once; the saved workspace is applied when the editor shows.
        OpenPathNow(path);
        return;
    }
    (void)m_pendingPath.TryAssign(path);
    Guard(PendingAction::OpenPath);
}

void EditorShell::RequestQuit() noexcept
{
    if (m_quitConfirmed || !m_dirty)
    {
        m_quitConfirmed = true;
        m_context.GetHost().RequestClose();
        return;
    }
    Guard(PendingAction::Quit);
}

void EditorShell::MenuNewProject() noexcept
{
    Guard(PendingAction::NewProject);
}

void EditorShell::MenuOpenProject() noexcept
{
    Guard(PendingAction::OpenProject);
}

void EditorShell::MenuSave() noexcept
{
    if (m_dialog != nullptr)
    {
        return;
    }
    (void)SaveNow();
}

void EditorShell::MenuSaveAs() noexcept
{
    if (m_dialog != nullptr)
    {
        return;
    }
    ShowNameDialog(NameMode::SaveAs);
}

void EditorShell::MenuExportLink() noexcept
{
    if (!m_project.IsOpen())
    {
        SetStatusMessage("Save the project first: File > Save As");
        return;
    }
    char name[160];
    std::snprintf(name, sizeof(name), "%.*s.cyber", static_cast<int>(m_project.Name().Size()),
                  m_project.Name().Data());
    application::FileDialogDesc desc;
    desc.save = true;
    desc.title = "Export Project Link";
    desc.defaultName = name;
    desc.filterName = "Cyber Engine project link";
    desc.extension = "cyber";
    memory::String path(m_context.Allocator());
    if (!application::ShowFileDialog(desc, path))
    {
        return;
    }
    SetStatusMessage(m_project.ExportLink(path.View(), m_log) ? "Project link saved"
                                                              : "Could not save the link: see the Log");
}

void EditorShell::MenuRevealProject() noexcept
{
    if (!m_project.IsOpen())
    {
        SetStatusMessage("Save the project first: File > Save As");
        return;
    }
    memory::String folder(m_context.Allocator());
    (void)folder.TryAssign(m_project.Folder());
    if (!application::RevealInExplorer(folder.CStr()))
    {
        SetStatusMessage("Could not open Explorer");
    }
}

// ---------------------------------------------------------------------------
// Auto save

f64 EditorShell::SecondsUntilAutoSave() const noexcept
{
    if (!m_preferences.autoSave || !m_dirty || !m_project.IsOpen() || m_dialog != nullptr || m_boot != nullptr)
    {
        return -1.0;
    }
    const f64 due = m_dirtySince + static_cast<f64>(m_preferences.autoSaveMinutes) * 60.0;
    const f64 left = due - Now();
    return left > 0.0 ? left : 0.0;
}

void EditorShell::PollAutoSave() noexcept
{
    const f64 left = SecondsUntilAutoSave();
    if (left < 0.0 || left > 0.0 || m_loading)
    {
        return;
    }
    if (m_project.Save(m_scene, m_log))
    {
        SetDirty(false);
        m_log.Info("Auto saved \"%.*s\"", static_cast<int>(m_project.Name().Size()), m_project.Name().Data());
        SetStatusMessage("Auto saved");
    }
    else
    {
        // Try again after another interval rather than every frame.
        m_dirtySince = Now();
        SetStatusMessage("Auto save failed: see the Log");
    }
}

}  // namespace cyber::editor
