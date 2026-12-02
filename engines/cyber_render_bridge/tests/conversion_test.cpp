#include <cyber/engine_test/test.h>
#include <cyber/render_bridge/conversion.h>

#include <cmath>

using namespace cyber::render_bridge;

namespace
{

// Applies a column-major matrix to a point.
void Apply(const f32 m[16], const f32 p[3], f32 out[3])
{
    for (int row = 0; row < 3; ++row)
    {
        out[row] = m[row] * p[0] + m[4 + row] * p[1] + m[8 + row] * p[2] + m[12 + row];
    }
}

}  // namespace

CE_TEST(EngineUpBecomesRendererUp)
{
    const f32 up[3] = {0.0f, 0.0f, 1.0f};
    f32 out[3];
    ToRendererVector(up, out);
    CE_EXPECT_NEAR(out[0], 0.0, 1e-6);
    CE_EXPECT_NEAR(out[1], 1.0, 1e-6);
    CE_EXPECT_NEAR(out[2], 0.0, 1e-6);
    // Engine +Y (forward in Blender's front view) is renderer -Z.
    const f32 forward[3] = {0.0f, 1.0f, 0.0f};
    ToRendererVector(forward, out);
    CE_EXPECT_NEAR(out[2], -1.0, 1e-6);
}

CE_TEST(InstanceMatrixPlacesAndScalesObjects)
{
    Transform transform;
    transform.location[0] = 2.0f;
    transform.location[1] = 3.0f;
    transform.location[2] = 4.0f;
    transform.scale[2] = 5.0f;  // tall along engine Z
    f32 m[16];
    InstanceMatrix(transform, m);
    const f32 origin[3] = {0.0f, 0.0f, 0.0f};
    f32 out[3];
    Apply(m, origin, out);
    CE_EXPECT_NEAR(out[0], 2.0, 1e-5);
    CE_EXPECT_NEAR(out[1], 4.0, 1e-5);
    CE_EXPECT_NEAR(out[2], -3.0, 1e-5);
    // A primitive's local up (renderer +Y) is stretched by the engine Z scale.
    const f32 localUp[3] = {0.0f, 1.0f, 0.0f};
    Apply(m, localUp, out);
    CE_EXPECT_NEAR(out[1] - 4.0f, 5.0, 1e-5);
}

CE_TEST(InstanceMatrixFollowsBlenderEulerOrder)
{
    // 90 degrees about engine Z turns engine +X into engine +Y,
    // which is renderer -Z.
    Transform transform;
    transform.rotationDegrees[2] = 90.0f;
    f32 m[16];
    InstanceMatrix(transform, m);
    const f32 localX[3] = {1.0f, 0.0f, 0.0f};
    f32 out[3];
    Apply(m, localX, out);
    CE_EXPECT_NEAR(out[0], 0.0, 1e-5);
    CE_EXPECT_NEAR(out[2], -1.0, 1e-5);

    // X then Z: (90, 0, 90) maps local +Z (engine up) to engine +X... via Rz*Rx:
    // Rx(90) sends +Z to -Y, then Rz(90) sends -Y to +X.
    Transform both;
    both.rotationDegrees[0] = 90.0f;
    both.rotationDegrees[2] = 90.0f;
    f32 up[3];
    LocalUpDirection(both, up);
    CE_EXPECT_NEAR(up[0], 1.0, 1e-5);
    CE_EXPECT_NEAR(up[1], 0.0, 1e-5);
    CE_EXPECT_NEAR(up[2], 0.0, 1e-5);
}

CE_TEST(ViewMatrixLooksDownTheCameraForward)
{
    Camera camera;
    camera.position[0] = 0.0f;
    camera.position[1] = -10.0f;
    camera.position[2] = 0.0f;
    camera.forward[0] = 0.0f;
    camera.forward[1] = 1.0f;
    camera.forward[2] = 0.0f;
    f32 view[16];
    ViewMatrix(camera, view);
    // The world origin is 10 m in front: camera space z = -10.
    const f32 origin[3] = {0.0f, 0.0f, 0.0f};
    f32 out[3];
    Apply(view, origin, out);
    CE_EXPECT_NEAR(out[0], 0.0, 1e-5);
    CE_EXPECT_NEAR(out[1], 0.0, 1e-5);
    CE_EXPECT_NEAR(out[2], -10.0, 1e-5);
    // Engine up projects to camera up.
    const f32 above[3] = {0.0f, 1.0f, 0.0f};  // renderer +Y = engine +Z
    Apply(view, above, out);
    CE_EXPECT_NEAR(out[1], 1.0, 1e-5);
}

CE_TEST(ProjectionEncodesFieldOfViewAndAspect)
{
    Camera camera;
    camera.verticalFovDegrees = 90.0f;
    f32 projection[16];
    ProjectionMatrix(camera, 2.0f, projection);
    CE_EXPECT_NEAR(projection[5], 1.0, 1e-5);
    CE_EXPECT_NEAR(projection[0], 0.5, 1e-5);
    CE_EXPECT_NEAR(projection[11], -1.0, 1e-6);
}

// ADR 0018: a box's 12 edges, each one unit-box edge long, in engine space.
CE_TEST(BoxLinesTraceTheTransformedBox)
{
    Transform t;
    t.location[0] = 5.0f;
    t.scale[0] = 2.0f;
    t.scale[1] = 1.0f;
    t.scale[2] = 0.5f;
    t.rotationDegrees[2] = 90.0f;  // local X becomes engine Y
    const f32 color[4] = {1.0f, 0.5f, 0.25f, 1.0f};
    DebugLine lines[12];
    BoxLines(t, color, lines);
    int alongY = 0;
    for (const DebugLine& line : lines)
    {
        const f32 dx = line.end[0] - line.start[0];
        const f32 dy = line.end[1] - line.start[1];
        const f32 dz = line.end[2] - line.start[2];
        const f32 length = std::sqrt(dx * dx + dy * dy + dz * dz);
        // Edges are 4 (local X), 2 (local Y) or 1 (local Z) long.
        CE_EXPECT_TRUE(std::fabs(length - 4.0f) < 1e-4f || std::fabs(length - 2.0f) < 1e-4f ||
                       std::fabs(length - 1.0f) < 1e-4f);
        alongY += std::fabs(dy) > 3.9f ? 1 : 0;
        CE_EXPECT_NEAR(line.color[1], 0.5, 0.0);
        // Every corner lies within the rotated box around x = 5.
        CE_EXPECT_TRUE(std::fabs(line.start[0] - 5.0f) <= 1.0001f && std::fabs(line.start[1]) <= 2.0001f &&
                       std::fabs(line.start[2]) <= 0.5001f);
    }
    CE_EXPECT_EQ(alongY, 4);
}
