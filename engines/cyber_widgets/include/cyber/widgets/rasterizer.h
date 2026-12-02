#pragma once

#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/surface.h>

namespace cyber::widgets
{

// The CPU draw-list backend. Rasterizes every command into the surface with
// analytic anti-aliasing: rectangle interiors are filled as solid spans and
// only curved or diagonal edges evaluate per-pixel coverage. Blending is
// source-over in sRGB, matching how the theme colors were authored.
void Rasterize(const DrawList& list, Surface& surface) noexcept;

// Rasterizes only the pixels inside `clip`; the rest of the surface keeps its
// previous contents (a partial redraw).
void Rasterize(const DrawList& list, Surface& surface, const Rect& clip) noexcept;

}  // namespace cyber::widgets
