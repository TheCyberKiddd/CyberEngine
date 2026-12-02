#pragma once

#include <cyber/render_bridge/types.h>

namespace cyber::render_bridge
{

// Conversions from engine space (+Z up) to renderer space (+Y up). Matrices
// are column-major 4x4, matching the cybergraphics ABI. The axis change maps
// engine (x, y, z) to renderer (x, z, -y), and instance matrices are
// conjugated by it, so a primitive's local up axis stays its up axis.

// Local-to-world matrix of an object in renderer space: C * (T * Rz * Ry * Rx * S) * C^-1.
void InstanceMatrix(const Transform& transform, f32 out[16]) noexcept;

// Engine vector to renderer vector.
void ToRendererVector(const f32 engine[3], f32 out[3]) noexcept;

// World-to-camera matrix (camera looks down its -Z) in renderer space.
void ViewMatrix(const Camera& camera, f32 out[16]) noexcept;

// Right-handed perspective projection, depth 0..1.
void ProjectionMatrix(const Camera& camera, f32 aspect, f32 out[16]) noexcept;

// Direction an engine object faces with its local +Z (Blender's sun and
// spot lights emit along local -Z, so this is the direction towards the light).
void LocalUpDirection(const Transform& transform, f32 out[3]) noexcept;

// Engine-space position of a point given in an object's local space
// (T * Rz * Ry * Rx * S, as InstanceMatrix but without the axis change).
void LocalToWorldPoint(const Transform& transform, const f32 local[3], f32 out[3]) noexcept;

// The 12 edges of the box [-1, 1]^3 placed by `transform` (a Box object's
// shape, or the bounds of any unit primitive), for debug drawing (ADR 0018).
void BoxLines(const Transform& transform, const f32 color[4], DebugLine out[12]) noexcept;

}  // namespace cyber::render_bridge
