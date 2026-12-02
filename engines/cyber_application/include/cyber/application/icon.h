#pragma once

#include <cyber/application/types.h>
#include <cyber/memory/dynamic_array.h>

namespace cyber::application
{

// Resource id of the application icon in the executable. A program embeds its
// icon under this id (see programs/*/resources/*.rc); the window class uses it
// for the title bar and taskbar.
inline constexpr i32 kApplicationIconResource = 1;

// Loads the executable's application icon rendered by the OS at size x size
// pixels into `pixels` (0xAARRGGBB, straight alpha, top-down). The OS picks
// the best image in the icon for that size. Returns false when the executable
// has no icon resource.
[[nodiscard]] bool LoadApplicationIcon(i32 size, memory::DynamicArray<u32>& pixels) noexcept;

}  // namespace cyber::application
