#pragma once

#include <cyber/application/types.h>

namespace cyber::application
{

// Writes the directory that contains the running executable (UTF-8, no
// trailing separator) into `out`. Returns false when the path does not fit or
// cannot be determined.
[[nodiscard]] bool ExecutableDirectory(char* out, usize capacity) noexcept;

// Writes the per-user settings directory, %APPDATA%/Cyber Labs/Cyber Engine on
// Windows (UTF-8, no trailing separator), creating it when missing. Returns
// false when it cannot be determined or created.
[[nodiscard]] bool UserSettingsDirectory(char* out, usize capacity) noexcept;

}  // namespace cyber::application
