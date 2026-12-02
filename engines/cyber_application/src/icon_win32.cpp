#include <cyber/application/icon.h>

#include "win32_internal.h"

#if CE_PLATFORM_WINDOWS

namespace cyber::application
{

bool LoadApplicationIcon(i32 size, memory::DynamicArray<u32>& pixels) noexcept
{
    if (size <= 0 || size > 1024)
    {
        return false;
    }
    HICON icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kApplicationIconResource),
                                               IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
    if (icon == nullptr)
    {
        return false;
    }

    bool ok = false;
    ICONINFO info{};
    if (GetIconInfo(icon, &info) != FALSE && info.hbmColor != nullptr &&
        pixels.TryResize(static_cast<usize>(size) * static_cast<usize>(size)))
    {
        BITMAPINFO bitmap{};
        bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmap.bmiHeader.biWidth = size;
        bitmap.bmiHeader.biHeight = -size;
        bitmap.bmiHeader.biPlanes = 1;
        bitmap.bmiHeader.biBitCount = 32;
        bitmap.bmiHeader.biCompression = BI_RGB;
        HDC screen = GetDC(nullptr);
        ok = GetDIBits(screen, info.hbmColor, 0, static_cast<UINT>(size), pixels.Data(), &bitmap, DIB_RGB_COLORS) ==
             size;

        // Legacy icons without an alpha channel are treated as opaque.
        bool hasAlpha = false;
        for (usize i = 0; ok && i < pixels.Size(); ++i)
        {
            if ((pixels[i] >> 24) != 0)
            {
                hasAlpha = true;
                break;
            }
        }
        if (ok && !hasAlpha)
        {
            for (usize i = 0; i < pixels.Size(); ++i)
            {
                pixels[i] |= 0xFF000000u;
            }
        }
        ReleaseDC(nullptr, screen);
    }
    if (info.hbmColor != nullptr)
    {
        DeleteObject(info.hbmColor);
    }
    if (info.hbmMask != nullptr)
    {
        DeleteObject(info.hbmMask);
    }
    DestroyIcon(icon);
    return ok;
}

}  // namespace cyber::application

#else

namespace cyber::application
{

bool LoadApplicationIcon(i32, memory::DynamicArray<u32>&) noexcept
{
    return false;
}

}  // namespace cyber::application

#endif
