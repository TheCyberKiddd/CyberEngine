#pragma once

#include <cyber/core/types.h>

namespace cyber::render_bridge
{

using cyber::core::f32;
using cyber::core::f64;
using cyber::core::i32;
using cyber::core::u32;
using cyber::core::u64;
using cyber::core::u8;
using cyber::core::usize;

// Engine conventions (Blender's): right-handed, +Z up, metres, rotations as
// XYZ Euler angles in degrees. The bridge converts to the renderer's +Y-up
// space; nothing above the bridge knows the renderer's conventions.

enum class Shape : u8
{
    Sphere = 0,    // radius 1, scaled by the transform
    Box = 1,       // [-1, 1]^3: scale is the half extent
    Plane = 2,     // local z = 0, infinite, normal +Z
    Cylinder = 3,  // radius 1 around local Z, z in [-1, 1], capped
};

// Procedural surface detail evaluated by renderers that support it.
enum class Pattern : u8
{
    None = 0,
    Tiles,
    Plaster,
    Marble,
    Water,
    Wood,
    Brushed,
    Grid,  // level-design grid: a line every patternScale metres, a strong one every fourth
};

// Metallic-roughness material. Colours are linear.
struct Material
{
    f32 baseColor[3] = {0.8f, 0.8f, 0.8f};
    f32 roughness = 0.5f;
    f32 metallic = 0.0f;
    f32 emissionColor[3] = {1.0f, 1.0f, 1.0f};
    f32 emissionStrength = 0.0f;
    f32 transmission = 0.0f;
    f32 ior = 1.5f;
    f32 specular = 1.0f;
    Pattern pattern = Pattern::None;
    f32 patternScale = 1.0f;
    f32 patternColor[3] = {0.5f, 0.5f, 0.5f};
};

struct Transform
{
    f32 location[3] = {0.0f, 0.0f, 0.0f};
    f32 rotationDegrees[3] = {0.0f, 0.0f, 0.0f};
    f32 scale[3] = {1.0f, 1.0f, 1.0f};
};

struct Sun
{
    // Unit vector from the scene towards the sun.
    f32 direction[3] = {0.35f, -0.55f, 0.76f};
    f32 intensity = 10.0f;
    f32 angularDiameterDegrees = 0.53f;
};

struct Camera
{
    f32 position[3] = {7.0f, -7.0f, 5.0f};
    // Unit view direction.
    f32 forward[3] = {-0.6f, 0.6f, -0.5f};
    f32 verticalFovDegrees = 40.0f;
};

enum class Quality : u8
{
    Low = 0,
    Medium,
    High,
    Epic,
    Cinematic,
    // The renderer chooses the tier for the GPU against the frame budget and
    // remembers it per adapter (Photon ADR 0036); FrameStats::tier says which.
    Auto,
};

// Editor selection of an object (engine ADR 0018): the renderer outlines it
// on screen; lighting never changes.
enum class SelectionState : u8
{
    None = 0,
    Selected = 1,
    Active = 2,  // selected, and the object the tools act on (the brighter outline)
};

// A world-space line drawn over the image (engine ADR 0018), depth-tested
// against the scene: physics hitboxes, bounds, guides. Engine space (+Z up).
// The colour is a display (sRGB) value with opacity.
struct DebugLine
{
    f32 start[3] = {0.0f, 0.0f, 0.0f};
    f32 end[3] = {0.0f, 0.0f, 0.0f};
    f32 color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};

// How selection outlines and debug lines look. Colours are display (sRGB).
struct OverlayStyle
{
    // Cyber's selection colours: electric cyan, the active object brighter.
    f32 selectedColor[3] = {0.0f, 0.60f, 1.0f};
    f32 activeColor[3] = {0.36f, 0.94f, 1.0f};
    f32 outlineWidthPixels = 2.0f;
    f32 hiddenLineOpacity = 0.3f;  // debug lines behind geometry
    f32 lineWidthPixels = 1.0f;    // 1 or 2
};

struct FrameStats
{
    u64 framesSubmitted = 0;
    u32 accumulatedFrames = 0;
    bool converged = false;
    u32 renderWidth = 0;
    u32 renderHeight = 0;
    f32 gpuMilliseconds = 0.0f;
    // The same frame by stage; zero when the renderer does not report it.
    f32 visibilityMilliseconds = 0.0f;
    f32 lightingMilliseconds = 0.0f;
    f32 denoiseMilliseconds = 0.0f;
    f32 postMilliseconds = 0.0f;
    // The tier the frame was rendered at (what Quality::Auto chose); Medium
    // when the renderer does not report it.
    Quality tier = Quality::Medium;
};

}  // namespace cyber::render_bridge
