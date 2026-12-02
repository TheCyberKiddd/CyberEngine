#include <cyber/render_bridge/conversion.h>

#include <cmath>

namespace cyber::render_bridge
{
namespace
{

constexpr f32 kDegreesToRadians = 0.017453292519943295f;

struct M3
{
    // Row-major 3x3.
    f32 m[3][3];
};

M3 Multiply(const M3& a, const M3& b) noexcept
{
    M3 r{};
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
        {
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        }
    }
    return r;
}

// Blender's XYZ Euler: R = Rz(z) * Ry(y) * Rx(x).
M3 RotationXYZ(const f32 degrees[3]) noexcept
{
    const f32 x = degrees[0] * kDegreesToRadians;
    const f32 y = degrees[1] * kDegreesToRadians;
    const f32 z = degrees[2] * kDegreesToRadians;
    const f32 cx = std::cos(x), sx = std::sin(x);
    const f32 cy = std::cos(y), sy = std::sin(y);
    const f32 cz = std::cos(z), sz = std::sin(z);
    const M3 rx{{{1.0f, 0.0f, 0.0f}, {0.0f, cx, -sx}, {0.0f, sx, cx}}};
    const M3 ry{{{cy, 0.0f, sy}, {0.0f, 1.0f, 0.0f}, {-sy, 0.0f, cy}}};
    const M3 rz{{{cz, -sz, 0.0f}, {sz, cz, 0.0f}, {0.0f, 0.0f, 1.0f}}};
    return Multiply(rz, Multiply(ry, rx));
}

// Engine (+Z up) to renderer (+Y up): (x, y, z) -> (x, z, -y).
constexpr M3 kAxis{{{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, -1.0f, 0.0f}}};
constexpr M3 kAxisInverse{{{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}}};

void Normalize(f32 v[3]) noexcept
{
    const f32 length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length > 1e-8f)
    {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}

void Cross(const f32 a[3], const f32 b[3], f32 out[3]) noexcept
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

f32 Dot(const f32 a[3], const f32 b[3]) noexcept
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

}  // namespace

void ToRendererVector(const f32 engine[3], f32 out[3]) noexcept
{
    const f32 x = engine[0];
    const f32 y = engine[1];
    const f32 z = engine[2];
    out[0] = x;
    out[1] = z;
    out[2] = -y;
}

void InstanceMatrix(const Transform& transform, f32 out[16]) noexcept
{
    M3 rs = RotationXYZ(transform.rotationDegrees);
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
        {
            rs.m[i][j] *= transform.scale[j];
        }
    }
    const M3 converted = Multiply(kAxis, Multiply(rs, kAxisInverse));
    f32 translation[3];
    ToRendererVector(transform.location, translation);
    for (int column = 0; column < 3; ++column)
    {
        for (int row = 0; row < 3; ++row)
        {
            out[column * 4 + row] = converted.m[row][column];
        }
        out[column * 4 + 3] = 0.0f;
    }
    out[12] = translation[0];
    out[13] = translation[1];
    out[14] = translation[2];
    out[15] = 1.0f;
}

void ViewMatrix(const Camera& camera, f32 out[16]) noexcept
{
    f32 position[3];
    f32 forward[3];
    ToRendererVector(camera.position, position);
    ToRendererVector(camera.forward, forward);
    Normalize(forward);
    f32 up[3] = {0.0f, 1.0f, 0.0f};
    if (std::fabs(Dot(forward, up)) > 0.999f)
    {
        // Looking straight up or down: pick a stable horizontal reference.
        up[0] = 0.0f;
        up[1] = 0.0f;
        up[2] = forward[1] > 0.0f ? 1.0f : -1.0f;
    }
    f32 right[3];
    Cross(forward, up, right);
    Normalize(right);
    f32 trueUp[3];
    Cross(right, forward, trueUp);

    out[0] = right[0];
    out[4] = right[1];
    out[8] = right[2];
    out[12] = -Dot(right, position);
    out[1] = trueUp[0];
    out[5] = trueUp[1];
    out[9] = trueUp[2];
    out[13] = -Dot(trueUp, position);
    out[2] = -forward[0];
    out[6] = -forward[1];
    out[10] = -forward[2];
    out[14] = Dot(forward, position);
    out[3] = 0.0f;
    out[7] = 0.0f;
    out[11] = 0.0f;
    out[15] = 1.0f;
}

void ProjectionMatrix(const Camera& camera, f32 aspect, f32 out[16]) noexcept
{
    const f32 fov = camera.verticalFovDegrees > 1.0f ? camera.verticalFovDegrees : 40.0f;
    const f32 focal = 1.0f / std::tan(0.5f * fov * kDegreesToRadians);
    const f32 nearPlane = 0.05f;
    const f32 farPlane = 1000.0f;
    for (int i = 0; i < 16; ++i)
    {
        out[i] = 0.0f;
    }
    out[0] = focal / (aspect > 0.0f ? aspect : 1.0f);
    out[5] = focal;
    out[10] = farPlane / (nearPlane - farPlane);
    out[11] = -1.0f;
    out[14] = nearPlane * farPlane / (nearPlane - farPlane);
}

void LocalUpDirection(const Transform& transform, f32 out[3]) noexcept
{
    const M3 r = RotationXYZ(transform.rotationDegrees);
    out[0] = r.m[0][2];
    out[1] = r.m[1][2];
    out[2] = r.m[2][2];
    Normalize(out);
}

void LocalToWorldPoint(const Transform& transform, const f32 local[3], f32 out[3]) noexcept
{
    const M3 r = RotationXYZ(transform.rotationDegrees);
    const f32 scaled[3] = {local[0] * transform.scale[0], local[1] * transform.scale[1],
                           local[2] * transform.scale[2]};
    for (int i = 0; i < 3; ++i)
    {
        out[i] = r.m[i][0] * scaled[0] + r.m[i][1] * scaled[1] + r.m[i][2] * scaled[2] + transform.location[i];
    }
}

void BoxLines(const Transform& transform, const f32 color[4], DebugLine out[12]) noexcept
{
    // Corner k has local coordinates (+-1, +-1, +-1) from its bits (x, y, z).
    f32 corners[8][3];
    for (int k = 0; k < 8; ++k)
    {
        const f32 local[3] = {(k & 1) != 0 ? 1.0f : -1.0f, (k & 2) != 0 ? 1.0f : -1.0f,
                              (k & 4) != 0 ? 1.0f : -1.0f};
        LocalToWorldPoint(transform, local, corners[k]);
    }
    // Each edge joins corners differing in one bit.
    int edge = 0;
    for (int k = 0; k < 8; ++k)
    {
        for (int bit = 1; bit < 8; bit <<= 1)
        {
            if ((k & bit) != 0)
            {
                continue;
            }
            DebugLine& line = out[edge++];
            for (int i = 0; i < 3; ++i)
            {
                line.start[i] = corners[k][i];
                line.end[i] = corners[k | bit][i];
            }
            for (int i = 0; i < 4; ++i)
            {
                line.color[i] = color[i];
            }
        }
    }
}

}  // namespace cyber::render_bridge
