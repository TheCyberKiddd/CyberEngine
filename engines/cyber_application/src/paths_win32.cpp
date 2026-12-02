#include <cyber/application/paths.h>

#include "win32_internal.h"

#if CE_PLATFORM_WINDOWS
#include <shlobj.h>
#include <cwchar>
#endif

#if CE_PLATFORM_WINDOWS

namespace cyber::application
{

bool ExecutableDirectory(char* out, usize capacity) noexcept
{
    if (out == nullptr || capacity == 0)
    {
        return false;
    }
    out[0] = '\0';
    wchar_t wide[1024];
    const DWORD length = GetModuleFileNameW(nullptr, wide, 1024);
    if (length == 0 || length >= 1024)
    {
        return false;
    }
    DWORD end = length;
    while (end > 0 && wide[end - 1] != L'\\' && wide[end - 1] != L'/')
    {
        --end;
    }
    if (end == 0)
    {
        return false;
    }
    wide[end - 1] = L'\0';
    const int written = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, static_cast<int>(capacity), nullptr, nullptr);
    if (written <= 0)
    {
        out[0] = '\0';
        return false;
    }
    return true;
}


bool UserSettingsDirectory(char* out, usize capacity) noexcept
{
    if (out == nullptr || capacity == 0)
    {
        return false;
    }
    out[0] = '\0';
    PWSTR roaming = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr, &roaming)) ||
        roaming == nullptr)
    {
        return false;
    }
    wchar_t wide[1024];
    const int printed = _snwprintf_s(wide, 1024, _TRUNCATE, L"%ls\\Cyber Labs", roaming);
    CoTaskMemFree(roaming);
    if (printed < 0)
    {
        return false;
    }
    // Two levels: the company folder, then the product folder.
    if (!CreateDirectoryW(wide, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
    {
        return false;
    }
    if (wcscat_s(wide, 1024, L"\\Cyber Engine") != 0 ||
        (!CreateDirectoryW(wide, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS))
    {
        return false;
    }
    const int written = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, static_cast<int>(capacity), nullptr, nullptr);
    if (written <= 0)
    {
        out[0] = '\0';
        return false;
    }
    return true;
}
}  // namespace cyber::application

#else

namespace cyber::application
{

bool ExecutableDirectory(char* out, usize capacity) noexcept
{
    if (out != nullptr && capacity > 0)
    {
        out[0] = '\0';
    }
    return false;
}


bool UserSettingsDirectory(char* out, usize capacity) noexcept
{
    if (out != nullptr && capacity > 0)
    {
        out[0] = '\0';
    }
    return false;
}
}  // namespace cyber::application

#endif
