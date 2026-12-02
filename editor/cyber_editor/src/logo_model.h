#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/widgets/image.h>

namespace cyber::editor
{

using cyber::core::f32;
using cyber::core::u32;
using cyber::core::usize;

// A triangle mesh in view space: x right, y up, z toward the viewer. Each
// vertex carries its own normal and base colour (0xRRGGBB), so hard edges are
// split vertices. Triangles index the vertex array, three indices each.
struct MeshVertex
{
    f32 position[3];
    f32 normal[3];
    u32 color;
};

struct Mesh
{
    memory::DynamicArray<MeshVertex> vertices;
    memory::DynamicArray<u32> indices;

    explicit Mesh(memory::Allocator& allocator) noexcept : vertices(allocator), indices(allocator) {}

    void Clear() noexcept
    {
        vertices.Clear();
        indices.Clear();
    }
};

// The engine mark as a 3D model: a charcoal cube wrapped by two orange bands,
// each a thick strap looped diagonally around the cube, offset either side of
// its centre so together they read as an "S". The pose places the parts; the
// default pose is the application icon.
struct LogoPose
{
    // Cube orientation (radians), applied yaw, then pitch, then roll.
    f32 cubeYaw = 0.0f;
    f32 cubePitch = 0.0f;
    f32 cubeRoll = 0.0f;
    // Each band's small extra turn (radians) about its own axis through the
    // cube's centre: the straps' follow-through when the mark moves; 0 is the icon.
    f32 bandOrbit[2] = {0.0f, 0.0f};
    // How far the bands sit out from their resting loop (1 = at rest).
    f32 bandReach = 1.0f;
    // Overall scale, and a squash along the view's vertical (1 = none) that
    // keeps volume by widening the other two axes.
    f32 scale = 1.0f;
    f32 squash = 1.0f;
    // The whole mark's orientation, a unit quaternion (w, x, y, z) applied
    // about its centre after the parts are placed; identity is the icon.
    f32 orientation[4] = {1.0f, 0.0f, 0.0f, 0.0f};
};

// The icon's pose.
[[nodiscard]] LogoPose IconPose() noexcept;

// Builds the model in `pose` into `mesh` (replacing its contents). Returns
// false when out of memory.
bool BuildLogoMesh(const LogoPose& pose, Mesh& mesh) noexcept;

// Renders `mesh` into `image` (resized to size x size, straight alpha,
// transparent background) with a depth buffer, smooth per-vertex lighting and
// 3x3 supersampling. `scratch` holds the sample buffers between calls.
struct MeshRasterScratch
{
    memory::DynamicArray<u32> color;
    memory::DynamicArray<f32> depth;
    memory::DynamicArray<f32> projected;  // x, y, z, r, g, b per vertex

    explicit MeshRasterScratch(memory::Allocator& allocator) noexcept
        : color(allocator), depth(allocator), projected(allocator)
    {
    }
};

bool RenderMesh(const Mesh& mesh, widgets::i32 size, widgets::Image& image, MeshRasterScratch& scratch) noexcept;

// Writes the mesh as Wavefront OBJ with a companion .mtl (materials by base
// colour), for checking the model in a DCC tool. Returns false on I/O error.
bool WriteMeshObj(const Mesh& mesh, const char* objPath) noexcept;

}  // namespace cyber::editor
