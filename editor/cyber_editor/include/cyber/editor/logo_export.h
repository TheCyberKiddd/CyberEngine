#pragma once

#include <cyber/memory/allocator.h>

namespace cyber::editor
{

// Writes the engine mark's 3D model, in the application icon's pose, as a
// Wavefront OBJ with a companion .mtl beside it (same stem), for inspection in
// a DCC tool. Returns false on I/O or allocation failure.
[[nodiscard]] bool ExportLogoModel(const char* objPath, memory::Allocator& allocator) noexcept;

}  // namespace cyber::editor
