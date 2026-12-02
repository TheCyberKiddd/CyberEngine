#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>

// Projects on disk (ADR 0021, Flow design Phase 1).
//
//   <projects>/<Project Name>/
//     <Project Name>.cyber          kind project
//     Levels/Main.cyber             kind level
//     Objects/<Object Name>/        one folder per object
//       object.cyber                kind object
//       material.cyber              kind material (meshes)
//       flow.cyber                  kind flow: the object's Flow (ADR 0022)
//     Scripts/<Name>.cyber          kind flow: free scripts
//
// <projects> is %USERPROFILE%\cyber\cyberengine\cyberengine projects.

namespace cyber::editor
{

using cyber::core::u64;
using cyber::core::usize;

class EditorLog;
class Scene;

// File names inside a project.
inline constexpr const char* kProjectExtension = ".cyber";
inline constexpr const char* kLevelsFolder = "Levels";
inline constexpr const char* kObjectsFolder = "Objects";
inline constexpr const char* kScriptsFolder = "Scripts";
inline constexpr const char* kMainLevelFile = "Main.cyber";
inline constexpr const char* kObjectFile = "object.cyber";
inline constexpr const char* kMaterialFile = "material.cyber";
inline constexpr const char* kFlowFile = "flow.cyber";

// %USERPROFILE%\cyber\cyberengine\cyberengine projects, created if missing.
[[nodiscard]] bool ProjectsDirectory(memory::String& out) noexcept;

// Whether `name` can name a project (it becomes a folder and a file name).
// On failure `reason` says why, for the user.
[[nodiscard]] bool IsValidProjectName(memory::StringView name, char* reason, usize capacity) noexcept;

// Turns any object name into a usable folder name: characters Windows forbids
// become '_', trailing dots and spaces go, reserved device names (CON, NUL,
// COM1...) get a trailing '_', and an empty result becomes "Object".
void SafeFolderName(memory::StringView name, memory::String& out) noexcept;

// A project found in the projects folder.
struct ProjectListing
{
    memory::String name;
    // Absolute folder.
    memory::String folder;
    // When the project file was last saved (FILETIME units).
    u64 lastSaved = 0;

    explicit ProjectListing(memory::Allocator& allocator) noexcept : name(allocator), folder(allocator) {}
};

// Every project directly under `projectsDirectory` (folders holding
// "<folder name>.cyber"), newest first.
[[nodiscard]] bool ListProjects(memory::StringView projectsDirectory, memory::Allocator& allocator,
                                memory::DynamicArray<ProjectListing>& out) noexcept;

// The project the editor has open: where it lives and which folder each
// object was saved to, so renamed and deleted objects move and go with it.
class Project
{
public:
    explicit Project(memory::Allocator& allocator) noexcept;

    Project(const Project&) = delete;
    Project& operator=(const Project&) = delete;

    [[nodiscard]] bool IsOpen() const noexcept
    {
        return !m_folder.Empty();
    }

    [[nodiscard]] memory::StringView Name() const noexcept
    {
        return m_name.View();
    }

    // Absolute project folder, empty when no project is open.
    [[nodiscard]] memory::StringView Folder() const noexcept
    {
        return m_folder.View();
    }

    // <Folder>/<Name>.cyber.
    [[nodiscard]] bool ProjectFilePath(memory::String& out) const noexcept;

    // Forgets the open project (the scene is left alone).
    void Close() noexcept;

    // Creates <parentDirectory>/<name>/ and saves `scene` into it as the new
    // open project. Fails, changing nothing, when the folder already exists.
    [[nodiscard]] bool Create(memory::StringView parentDirectory, memory::StringView name, Scene& scene,
                              EditorLog& log) noexcept;

    // Saves `scene` into the open project. Every file is replaced in one step
    // (write a .tmp, then replace), unchanged files are not rewritten, and
    // only files this editor writes are ever deleted.
    [[nodiscard]] bool Save(Scene& scene, EditorLog& log) noexcept;

    // Opens the project at `path`: a project folder, a project file, a
    // project link, or any .cyber inside a project. The scene is replaced
    // only when the project and level files read correctly; a broken object
    // file is reported and skipped.
    [[nodiscard]] bool Open(memory::StringView path, Scene& scene, EditorLog& log) noexcept;

    // Writes a project link (kind project-link) at `linkPath`.
    [[nodiscard]] bool ExportLink(memory::StringView linkPath, EditorLog& log) const noexcept;

private:
    struct ObjectFolder
    {
        u64 id = 0;
        memory::String folder;

        explicit ObjectFolder(memory::Allocator& allocator) noexcept : folder(allocator) {}
    };

    [[nodiscard]] bool OpenFolder(memory::StringView folder, Scene& scene, EditorLog& log) noexcept;
    [[nodiscard]] const ObjectFolder* FolderOf(u64 id) const noexcept;
    [[nodiscard]] bool SaveScripts(Scene& scene, EditorLog& log, usize& written) noexcept;
    void LoadScripts(Scene& scene, EditorLog& log) noexcept;

    memory::Allocator* m_allocator;
    memory::String m_name;
    memory::String m_folder;
    memory::DynamicArray<ObjectFolder> m_objectFolders;
    // The script files (in Scripts/) the last save or load wrote or read.
    memory::DynamicArray<memory::String> m_scriptFiles;
};

}  // namespace cyber::editor
