#include <cyber/application/file_system.h>

#include "win32_internal.h"

#if CE_PLATFORM_WINDOWS
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cwchar>
#endif

namespace cyber::application
{

#if CE_PLATFORM_WINDOWS

namespace
{

// Paths longer than this are refused rather than truncated.
constexpr i32 kMaxWidePath = 4096;

// A UTF-8 path as UTF-16 with backslashes. `ok` is false when it does not
// fit or is not valid UTF-8.
struct WidePath
{
    wchar_t text[kMaxWidePath];
    bool ok = false;

    explicit WidePath(const char* utf8) noexcept
    {
        text[0] = L'\0';
        if (utf8 == nullptr || utf8[0] == '\0')
        {
            return;
        }
        const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, nullptr, 0);
        if (needed <= 0 || needed > kMaxWidePath)
        {
            return;
        }
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, text, kMaxWidePath) <= 0)
        {
            return;
        }
        for (wchar_t* c = text; *c != L'\0'; ++c)
        {
            if (*c == L'/')
            {
                *c = L'\\';
            }
        }
        ok = true;
    }
};

bool AppendWide(memory::String& out, const wchar_t* wide, int length = -1) noexcept
{
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide, length, nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
    {
        return length == 0;
    }
    char stack[1024];
    char* buffer = stack;
    char* heap = nullptr;
    if (needed > static_cast<int>(sizeof(stack)))
    {
        heap = static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, static_cast<SIZE_T>(needed)));
        if (heap == nullptr)
        {
            return false;
        }
        buffer = heap;
    }
    const int written = WideCharToMultiByte(CP_UTF8, 0, wide, length, buffer, needed, nullptr, nullptr);
    // With length -1 the terminator is counted; leave it out.
    const usize size = written > 0 ? static_cast<usize>(length < 0 ? written - 1 : written) : 0;
    const bool appended = written > 0 && out.TryAppend(memory::StringView(buffer, size));
    if (heap != nullptr)
    {
        HeapFree(GetProcessHeap(), 0, heap);
    }
    return appended;
}

u64 ToU64(FILETIME time) noexcept
{
    return (static_cast<u64>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

}  // namespace

bool UserHomeDirectory(memory::String& out) noexcept
{
    out.Clear();
    PWSTR profile = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &profile)) || profile == nullptr)
    {
        return false;
    }
    const bool ok = AppendWide(out, profile);
    CoTaskMemFree(profile);
    return ok;
}

bool ListDirectory(const char* path, DirectoryVisitor visit, void* user) noexcept
{
    if (visit == nullptr)
    {
        return false;
    }
    WidePath wide(path);
    if (!wide.ok)
    {
        return false;
    }
    const usize length = wcslen(wide.text);
    if (length + 3 >= static_cast<usize>(kMaxWidePath))
    {
        return false;
    }
    if (length > 0 && wide.text[length - 1] != L'\\')
    {
        wcscat_s(wide.text, kMaxWidePath, L"\\");
    }
    wcscat_s(wide.text, kMaxWidePath, L"*");

    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileExW(wide.text, FindExInfoBasic, &data, FindExSearchNameMatch, nullptr,
                                   FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE)
    {
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    }
    char nameBuffer[1024];
    do
    {
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
        {
            continue;
        }
        const int written = WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, nameBuffer,
                                                static_cast<int>(sizeof(nameBuffer)), nullptr, nullptr);
        if (written <= 0)
        {
            continue;
        }
        DirectoryEntry entry;
        entry.name = memory::StringView(nameBuffer, static_cast<usize>(written - 1));
        entry.isDirectory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        entry.size = (static_cast<u64>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        entry.lastWriteTime = ToU64(data.ftLastWriteTime);
        if (!visit(user, entry))
        {
            break;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return true;
}

bool AtomicReplace(const char* source, const char* destination) noexcept
{
    WidePath from(source);
    WidePath to(destination);
    if (!from.ok || !to.ok)
    {
        return false;
    }
    return MoveFileExW(from.text, to.text, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool MovePath(const char* from, const char* to) noexcept
{
    WidePath source(from);
    WidePath target(to);
    if (!source.ok || !target.ok)
    {
        return false;
    }
    return MoveFileExW(source.text, target.text, MOVEFILE_WRITE_THROUGH) != 0;
}

bool RemoveEmptyDirectory(const char* path) noexcept
{
    WidePath wide(path);
    return wide.ok && RemoveDirectoryW(wide.text) != 0;
}

bool PathLastWriteTime(const char* path, u64& out) noexcept
{
    WidePath wide(path);
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!wide.ok || !GetFileAttributesExW(wide.text, GetFileExInfoStandard, &data))
    {
        return false;
    }
    out = ToU64(data.ftLastWriteTime);
    return true;
}

bool RevealInExplorer(const char* path) noexcept
{
    WidePath wide(path);
    if (!wide.ok)
    {
        return false;
    }
    const DWORD attributes = GetFileAttributesW(wide.text);
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        return false;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", wide.text, nullptr, nullptr, SW_SHOWNORMAL)) >
               32;
    }
    // Show the file selected in its folder.
    PIDLIST_ABSOLUTE item = ILCreateFromPathW(wide.text);
    if (item == nullptr)
    {
        return false;
    }
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const HRESULT result = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
    if (SUCCEEDED(initialized))
    {
        CoUninitialize();
    }
    ILFree(item);
    return SUCCEEDED(result);
}

bool ShowFileDialog(const FileDialogDesc& desc, memory::String& out) noexcept
{
    out.Clear();
    wchar_t file[kMaxWidePath] = {};
    if (desc.defaultName != nullptr)
    {
        WidePath name(desc.defaultName);
        if (name.ok)
        {
            wcscpy_s(file, kMaxWidePath, name.text);
        }
    }
    // Filter: "<name> (*.ext)\0*.ext\0\0".
    wchar_t filter[512] = {};
    wchar_t extension[32] = {};
    if (desc.extension != nullptr)
    {
        WidePath ext(desc.extension);
        if (ext.ok && wcslen(ext.text) < 30)
        {
            wcscpy_s(extension, 32, ext.text);
        }
    }
    if (extension[0] != L'\0')
    {
        WidePath name(desc.filterName != nullptr ? desc.filterName : desc.extension);
        const int written = _snwprintf_s(filter, 512, _TRUNCATE, L"%ls (*.%ls)%lc*.%ls%lc", name.ok ? name.text : L"",
                                         extension, L'\0', extension, L'\0');
        if (written < 0)
        {
            filter[0] = L'\0';
        }
    }
    WidePath title(desc.title);
    WidePath initial(desc.initialDirectory);

    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    // Without an owner the dialog belongs to the active window, so it stays
    // in front of the editor and is modal to it.
    dialog.hwndOwner = desc.owner != nullptr ? static_cast<HWND>(desc.owner) : GetActiveWindow();
    dialog.lpstrFilter = filter[0] != L'\0' ? filter : nullptr;
    dialog.lpstrFile = file;
    dialog.nMaxFile = kMaxWidePath;
    dialog.lpstrTitle = title.ok ? title.text : nullptr;
    dialog.lpstrInitialDir = initial.ok ? initial.text : nullptr;
    dialog.lpstrDefExt = extension[0] != L'\0' ? extension : nullptr;
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    BOOL chosen = FALSE;
    if (desc.save)
    {
        dialog.Flags |= OFN_OVERWRITEPROMPT;
        chosen = GetSaveFileNameW(&dialog);
    }
    else
    {
        dialog.Flags |= OFN_FILEMUSTEXIST;
        chosen = GetOpenFileNameW(&dialog);
    }
    return chosen && AppendWide(out, file);
}

bool CommandLineArguments(memory::Allocator& allocator, memory::DynamicArray<memory::String>& out) noexcept
{
    out.Clear();
    int count = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (arguments == nullptr)
    {
        return false;
    }
    bool ok = true;
    for (int i = 0; i < count && ok; ++i)
    {
        memory::String* argument = out.TryEmplaceBack(allocator);
        ok = argument != nullptr && AppendWide(*argument, arguments[i]);
    }
    LocalFree(arguments);
    return ok;
}

#else

bool UserHomeDirectory(memory::String& out) noexcept
{
    out.Clear();
    return false;
}

bool ListDirectory(const char*, DirectoryVisitor, void*) noexcept
{
    return false;
}

bool AtomicReplace(const char*, const char*) noexcept
{
    return false;
}

bool MovePath(const char*, const char*) noexcept
{
    return false;
}

bool RemoveEmptyDirectory(const char*) noexcept
{
    return false;
}

bool PathLastWriteTime(const char*, u64&) noexcept
{
    return false;
}

bool RevealInExplorer(const char*) noexcept
{
    return false;
}

bool ShowFileDialog(const FileDialogDesc&, memory::String& out) noexcept
{
    out.Clear();
    return false;
}

bool CommandLineArguments(memory::Allocator&, memory::DynamicArray<memory::String>& out) noexcept
{
    out.Clear();
    return false;
}

#endif

}  // namespace cyber::application
