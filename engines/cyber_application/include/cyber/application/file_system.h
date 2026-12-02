#pragma once

#include <cyber/application/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>

// File-system operations the editor needs beyond reading and writing files
// (Photon's cyber/platform/filesystem.h covers those): listing folders,
// atomic replacement, renames, the user's home folder, Explorer, and the
// system file dialogs. Paths are UTF-8; '/' and '\' are both accepted.

namespace cyber::application
{

// The user's profile folder (%USERPROFILE% on Windows), no trailing
// separator.
[[nodiscard]] bool UserHomeDirectory(memory::String& out) noexcept;

struct DirectoryEntry
{
    // The entry's name only (no folder), UTF-8. Valid during the visit.
    memory::StringView name;
    bool isDirectory = false;
    u64 size = 0;
    // 100 ns intervals since 1601-01-01 UTC (FILETIME).
    u64 lastWriteTime = 0;
};

// Called once per entry ("." and ".." excluded). Return false to stop.
using DirectoryVisitor = bool (*)(void* user, const DirectoryEntry& entry);

// Visits the entries of `path`. Returns false when the folder cannot be read.
[[nodiscard]] bool ListDirectory(const char* path, DirectoryVisitor visit, void* user) noexcept;

// Moves `source` over `destination` in one step, replacing it, and flushes
// the move to disk. Used for crash-safe saves: write `<file>.tmp`, then
// replace `<file>` with it.
[[nodiscard]] bool AtomicReplace(const char* source, const char* destination) noexcept;

// Renames or moves a file or folder. Fails when `to` exists, except for a
// change of letter case only.
[[nodiscard]] bool MovePath(const char* from, const char* to) noexcept;

// Removes a folder only when it is empty.
[[nodiscard]] bool RemoveEmptyDirectory(const char* path) noexcept;

// Last write time (FILETIME units, see DirectoryEntry).
[[nodiscard]] bool PathLastWriteTime(const char* path, u64& out) noexcept;

// Opens Explorer: a folder is opened, a file is shown selected in its folder.
[[nodiscard]] bool RevealInExplorer(const char* path) noexcept;

struct FileDialogDesc
{
    // The owning window's native handle (HWND), or nullptr.
    void* owner = nullptr;
    // A Save dialog (asks before overwriting); otherwise an Open dialog for
    // an existing file.
    bool save = false;
    const char* title = nullptr;
    // Suggested file name (Save) and the folder to start in, or nullptr.
    const char* defaultName = nullptr;
    const char* initialDirectory = nullptr;
    // One filter, for example "Cyber Engine files" and "cyber" (no dot).
    const char* filterName = nullptr;
    const char* extension = nullptr;
};

// Shows the system file dialog. Returns false when the user cancels.
[[nodiscard]] bool ShowFileDialog(const FileDialogDesc& desc, memory::String& out) noexcept;

// The process's command-line arguments in UTF-8, argv[0] included. Use it
// instead of main's argv, which is in the ANSI code page on Windows.
[[nodiscard]] bool CommandLineArguments(memory::Allocator& allocator,
                                        memory::DynamicArray<memory::String>& out) noexcept;

}  // namespace cyber::application
