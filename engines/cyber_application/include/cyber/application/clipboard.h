#pragma once

#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>

namespace cyber::application
{

// Replaces the system clipboard with UTF-8 text. Returns false on failure.
[[nodiscard]] bool SetClipboardText(memory::StringView utf8Text) noexcept;

// Appends the clipboard's text, as UTF-8, to `out`. Returns false when the
// clipboard holds no text or cannot be opened.
[[nodiscard]] bool GetClipboardText(memory::String& out) noexcept;

}  // namespace cyber::application
