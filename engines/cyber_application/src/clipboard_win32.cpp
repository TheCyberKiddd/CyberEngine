#include <cyber/application/clipboard.h>
#include <cyber/application/utf8.h>

#include "win32_internal.h"

#include <cstring>

#if CE_PLATFORM_WINDOWS

namespace cyber::application
{

bool SetClipboardText(memory::StringView utf8Text) noexcept
{
    const int sourceLength = static_cast<int>(utf8Text.Size());
    const int wideLength =
        sourceLength == 0 ? 0 : MultiByteToWideChar(CP_UTF8, 0, utf8Text.Data(), sourceLength, nullptr, 0);
    if (sourceLength != 0 && wideLength <= 0)
    {
        return false;
    }

    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (static_cast<SIZE_T>(wideLength) + 1) * sizeof(wchar_t));
    if (memory == nullptr)
    {
        return false;
    }
    auto* wide = static_cast<wchar_t*>(GlobalLock(memory));
    if (wide == nullptr)
    {
        GlobalFree(memory);
        return false;
    }
    if (wideLength > 0)
    {
        MultiByteToWideChar(CP_UTF8, 0, utf8Text.Data(), sourceLength, wide, wideLength);
    }
    wide[wideLength] = L'\0';
    GlobalUnlock(memory);

    if (OpenClipboard(nullptr) == FALSE)
    {
        GlobalFree(memory);
        return false;
    }
    EmptyClipboard();
    const bool stored = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
    CloseClipboard();
    if (!stored)
    {
        GlobalFree(memory);
    }
    return stored;
}

bool GetClipboardText(memory::String& out) noexcept
{
    if (OpenClipboard(nullptr) == FALSE)
    {
        return false;
    }
    bool ok = false;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data != nullptr)
    {
        const auto* wide = static_cast<const wchar_t*>(GlobalLock(data));
        if (wide != nullptr)
        {
            ok = true;
            for (usize i = 0; wide[i] != L'\0'; ++i)
            {
                u32 codepoint = static_cast<u32>(wide[i]);
                if (codepoint >= 0xD800u && codepoint <= 0xDBFFu && wide[i + 1] >= 0xDC00 &&
                    wide[i + 1] <= 0xDFFF)
                {
                    codepoint = 0x10000u + ((codepoint - 0xD800u) << 10) +
                                (static_cast<u32>(wide[i + 1]) - 0xDC00u);
                    ++i;
                }
                if (codepoint == '\r')
                {
                    continue;
                }
                char encoded[4];
                const usize length = EncodeUtf8(codepoint, encoded);
                if (!out.TryAppend(memory::StringView(encoded, length)))
                {
                    ok = false;
                    break;
                }
            }
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return ok;
}

}  // namespace cyber::application

#else

namespace cyber::application
{

bool SetClipboardText(memory::StringView) noexcept
{
    return false;
}

bool GetClipboardText(memory::String&) noexcept
{
    return false;
}

}  // namespace cyber::application

#endif
