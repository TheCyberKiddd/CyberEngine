#include "logo_model.h"

#include <cyber/editor/logo_export.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/rasterizer.h>
#include <cyber/widgets/surface.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cyber::editor
{
namespace
{

constexpr f32 kPi = 3.14159265358979f;
constexpr f32 kDegrees = kPi / 180.0f;

// Materials (base colours, lit per vertex).
constexpr u32 kCubeColor = 0x4B4F58;
constexpr u32 kBandOuter = 0xF56C1C;
constexpr u32 kBandInner = 0xB63E0E;
constexpr u32 kBandEdge = 0xDB5717;

// Band shape, in cube half-sizes (the cube spans -1..1). Each band is a loop
// in a plane through the cube's centre, offset along the plane's normal; the
// loop is a superellipse (a rounded rectangle) so its ends curl tightly like
// the icon's.
constexpr f32 kLoopLength = 1.95f;    // half extent along the band's long axis
constexpr f32 kLoopDepth = 1.32f;     // half extent along the depth axis
constexpr f32 kLoopExponent = 6.0f;   // 2 = ellipse; larger = squarer (hugs the cube)
constexpr f32 kBandOffset = 0.66f;    // each band's distance from the centre
constexpr f32 kBandHalfWidth = 0.46f;
constexpr f32 kBandThickness = 0.085f;
constexpr int kBandSegments = 192;

// Camera.
constexpr f32 kCameraDistance = 9.0f;
constexpr f32 kViewExtent = 2.35f;  // half the view, in model units at the centre plane

struct Vec3
{
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
};

Vec3 operator+(Vec3 a, Vec3 b) noexcept
{
    return Vec3{a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec3 operator-(Vec3 a, Vec3 b) noexcept
{
    return Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3 operator*(Vec3 a, f32 s) noexcept
{
    return Vec3{a.x * s, a.y * s, a.z * s};
}

f32 Dot(Vec3 a, Vec3 b) noexcept
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 Cross(Vec3 a, Vec3 b) noexcept
{
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vec3 Normalize(Vec3 v) noexcept
{
    const f32 length = std::sqrt(Dot(v, v));
    return length > 1.0e-8f ? v * (1.0f / length) : Vec3{0.0f, 0.0f, 1.0f};
}

// Rotation of `v` about unit `axis` by `angle` (Rodrigues).
Vec3 Rotate(Vec3 v, Vec3 axis, f32 angle) noexcept
{
    const f32 c = std::cos(angle);
    const f32 s = std::sin(angle);
    return v * c + Cross(axis, v) * s + axis * (Dot(axis, v) * (1.0f - c));
}

struct Basis
{
    Vec3 x{1.0f, 0.0f, 0.0f};
    Vec3 y{0.0f, 1.0f, 0.0f};
    Vec3 z{0.0f, 0.0f, 1.0f};

    [[nodiscard]] Vec3 Apply(Vec3 v) const noexcept
    {
        return x * v.x + y * v.y + z * v.z;
    }
};

// Yaw about y, then pitch about x, then roll about z (view axes).
Basis CubeBasis(const LogoPose& pose) noexcept
{
    Basis basis;
    const Vec3 axisY{0.0f, 1.0f, 0.0f};
    const Vec3 axisX{1.0f, 0.0f, 0.0f};
    const Vec3 axisZ{0.0f, 0.0f, 1.0f};
    for (Vec3* v : {&basis.x, &basis.y, &basis.z})
    {
        *v = Rotate(*v, axisY, pose.cubeYaw);
        *v = Rotate(*v, axisX, pose.cubePitch);
        *v = Rotate(*v, axisZ, pose.cubeRoll);
    }
    return basis;
}

bool PushVertex(Mesh& mesh, Vec3 position, Vec3 normal, u32 color) noexcept
{
    MeshVertex vertex{};
    vertex.position[0] = position.x;
    vertex.position[1] = position.y;
    vertex.position[2] = position.z;
    vertex.normal[0] = normal.x;
    vertex.normal[1] = normal.y;
    vertex.normal[2] = normal.z;
    vertex.color = color;
    return mesh.vertices.TryPushBack(vertex);
}

// A quad a-b-c-d with per-corner normals, as two triangles.
bool PushQuad(Mesh& mesh, const Vec3 (&p)[4], const Vec3 (&n)[4], u32 color) noexcept
{
    const auto base = static_cast<u32>(mesh.vertices.Size());
    for (int i = 0; i < 4; ++i)
    {
        if (!PushVertex(mesh, p[i], n[i], color))
        {
            return false;
        }
    }
    const u32 order[6] = {0, 1, 2, 0, 2, 3};
    for (u32 index : order)
    {
        if (!mesh.indices.TryPushBack(base + index))
        {
            return false;
        }
    }
    return true;
}

bool BuildCube(const LogoPose& pose, Mesh& mesh) noexcept
{
    const Basis basis = CubeBasis(pose);
    const f32 s = pose.scale;
    // Each face: its normal and two in-face axes.
    const Vec3 faces[6][3] = {
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},
        {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}},
    };
    for (const auto& face : faces)
    {
        const Vec3 normal = basis.Apply(face[0]);
        const Vec3 u = face[1];
        const Vec3 v = face[2];
        const Vec3 corners[4] = {face[0] - u - v, face[0] + u - v, face[0] + u + v, face[0] - u + v};
        Vec3 p[4];
        Vec3 n[4];
        for (int i = 0; i < 4; ++i)
        {
            p[i] = basis.Apply(corners[i]) * s;
            n[i] = normal;
        }
        if (!PushQuad(mesh, p, n, kCubeColor))
        {
            return false;
        }
    }
    return true;
}

// A point of the band's loop in its plane: (along the long axis, along depth).
void LoopPoint(f32 u, f32 length, f32 depth, f32& x, f32& y) noexcept
{
    const f32 c = std::cos(u);
    const f32 s = std::sin(u);
    const f32 power = 2.0f / kLoopExponent;
    x = length * (c < 0.0f ? -1.0f : 1.0f) * std::pow(std::fabs(c), power);
    y = depth * (s < 0.0f ? -1.0f : 1.0f) * std::pow(std::fabs(s), power);
}

bool BuildBand(const LogoPose& pose, int band, Mesh& mesh) noexcept
{
    // The icon's band frame in view space: the long axis runs from the upper
    // left to the lower right, the width (and the offset between the two bands)
    // from the lower left to the upper right, and depth completes the frame.
    Vec3 along = Normalize(Vec3{1.0f, -1.08f, 0.22f});
    Vec3 width = Normalize(Vec3{1.0f, 0.93f, -0.18f});
    width = Normalize(width - along * Dot(width, along));
    Vec3 depth = Cross(along, width);

    // Orbit: each band turns about its own axis through the cube's centre.
    const Vec3 axis = band == 0 ? Normalize(Vec3{0.30f, 1.0f, 0.35f}) : Normalize(Vec3{-0.40f, 1.0f, -0.25f});
    along = Rotate(along, axis, pose.bandOrbit[band]);
    width = Rotate(width, axis, pose.bandOrbit[band]);
    depth = Rotate(depth, axis, pose.bandOrbit[band]);

    const f32 s = pose.scale;
    const f32 reach = pose.bandReach;
    const Vec3 center = width * ((band == 0 ? 1.0f : -1.0f) * kBandOffset * s);
    const f32 length = kLoopLength * reach * s;
    const f32 deep = kLoopDepth * reach * s;
    const f32 halfWidth = kBandHalfWidth * s;
    const f32 halfThickness = kBandThickness * 0.5f * s;

    struct Ring
    {
        Vec3 outerA, outerB, innerA, innerB;  // A: -width side, B: +width side
        Vec3 outward;
    };
    const auto ring = [&](int i) noexcept {
        const f32 u = 2.0f * kPi * static_cast<f32>(i) / static_cast<f32>(kBandSegments);
        f32 x = 0.0f;
        f32 y = 0.0f;
        LoopPoint(u, length, deep, x, y);
        // Outward direction in the loop's plane from the tangent.
        constexpr f32 kStep = 1.0e-3f;
        f32 x0 = 0.0f;
        f32 y0 = 0.0f;
        f32 x1 = 0.0f;
        f32 y1 = 0.0f;
        LoopPoint(u - kStep, length, deep, x0, y0);
        LoopPoint(u + kStep, length, deep, x1, y1);
        f32 ox = y1 - y0;
        f32 oy = -(x1 - x0);
        if (ox * x + oy * y < 0.0f)
        {
            ox = -ox;
            oy = -oy;
        }
        const f32 norm = std::sqrt(ox * ox + oy * oy);
        ox /= norm > 0.0f ? norm : 1.0f;
        oy /= norm > 0.0f ? norm : 1.0f;
        Ring r;
        r.outward = Normalize(along * ox + depth * oy);
        const Vec3 c = center + along * x + depth * y;
        r.outerA = c + r.outward * halfThickness - width * halfWidth;
        r.outerB = c + r.outward * halfThickness + width * halfWidth;
        r.innerA = c - r.outward * halfThickness - width * halfWidth;
        r.innerB = c - r.outward * halfThickness + width * halfWidth;
        return r;
    };

    Ring previous = ring(0);
    for (int i = 1; i <= kBandSegments; ++i)
    {
        const Ring next = ring(i);
        const Vec3 out[4] = {previous.outward, previous.outward, next.outward, next.outward};
        const Vec3 in[4] = {previous.outward * -1.0f, previous.outward * -1.0f, next.outward * -1.0f,
                            next.outward * -1.0f};
        const Vec3 plus[4] = {width, width, width, width};
        const Vec3 minus[4] = {width * -1.0f, width * -1.0f, width * -1.0f, width * -1.0f};
        const Vec3 outer[4] = {previous.outerA, previous.outerB, next.outerB, next.outerA};
        const Vec3 inner[4] = {previous.innerB, previous.innerA, next.innerA, next.innerB};
        const Vec3 edgeB[4] = {previous.innerB, previous.outerB, next.outerB, next.innerB};
        const Vec3 edgeA[4] = {previous.outerA, previous.innerA, next.innerA, next.outerA};
        if (!PushQuad(mesh, outer, out, kBandOuter) || !PushQuad(mesh, inner, in, kBandInner) ||
            !PushQuad(mesh, edgeB, plus, kBandEdge) || !PushQuad(mesh, edgeA, minus, kBandEdge))
        {
            return false;
        }
        previous = next;
    }
    return true;
}

f32 Channel(u32 color, int shift) noexcept
{
    return static_cast<f32>((color >> shift) & 0xFFu);
}

}  // namespace

LogoPose IconPose() noexcept
{
    LogoPose pose;
    pose.cubeYaw = 42.0f * kDegrees;
    pose.cubePitch = 24.0f * kDegrees;
    pose.cubeRoll = -9.0f * kDegrees;
    return pose;
}

bool BuildLogoMesh(const LogoPose& pose, Mesh& mesh) noexcept
{
    mesh.Clear();
    if (!mesh.vertices.TryReserve(24 + 2 * 16 * kBandSegments) || !mesh.indices.TryReserve(36 + 2 * 24 * kBandSegments) ||
        !BuildCube(pose, mesh) || !BuildBand(pose, 0, mesh) || !BuildBand(pose, 1, mesh))
    {
        return false;
    }

    // The whole mark turns as one: rotate by the orientation quaternion, then
    // squash along the vertical keeping volume (normals take the inverse scale).
    const f32 w = pose.orientation[0];
    const Vec3 q{pose.orientation[1], pose.orientation[2], pose.orientation[3]};
    const bool turned = std::fabs(w - 1.0f) > 1.0e-7f;
    const f32 squash = pose.squash > 0.05f ? pose.squash : 0.05f;
    const f32 widen = 1.0f / std::sqrt(squash);
    const bool squashed = std::fabs(squash - 1.0f) > 1.0e-5f;
    const auto rotate = [&](Vec3 v) noexcept {
        // v' = v + 2w(q x v) + 2 q x (q x v)
        const Vec3 t = Cross(q, v) * 2.0f;
        return v + t * w + Cross(q, t);
    };
    for (usize i = 0; i < mesh.vertices.Size(); ++i)
    {
        MeshVertex& vertex = mesh.vertices[i];
        Vec3 p{vertex.position[0], vertex.position[1], vertex.position[2]};
        Vec3 n{vertex.normal[0], vertex.normal[1], vertex.normal[2]};
        if (turned)
        {
            p = rotate(p);
            n = rotate(n);
        }
        if (squashed)
        {
            p = Vec3{p.x * widen, p.y * squash, p.z * widen};
            n = Normalize(Vec3{n.x / widen, n.y / squash, n.z / widen});
        }
        vertex.position[0] = p.x;
        vertex.position[1] = p.y;
        vertex.position[2] = p.z;
        vertex.normal[0] = n.x;
        vertex.normal[1] = n.y;
        vertex.normal[2] = n.z;
    }
    return true;
}

bool RenderMesh(const Mesh& mesh, widgets::i32 size, widgets::Image& image, MeshRasterScratch& scratch) noexcept
{
    constexpr int kSupersample = 3;
    if (size <= 0)
    {
        return false;
    }
    const widgets::i32 n = size * kSupersample;
    const auto samples = static_cast<usize>(n) * static_cast<usize>(n);
    const usize vertexCount = mesh.vertices.Size();
    if (!scratch.color.TryResize(samples) || !scratch.depth.TryResize(samples) ||
        !scratch.projected.TryResize(vertexCount * 6) || !image.Resize(size, size))
    {
        return false;
    }
    u32* color = scratch.color.Data();
    f32* depth = scratch.depth.Data();
    std::fill(color, color + samples, 0u);
    std::fill(depth, depth + samples, -1.0e30f);

    // Project and light every vertex: a key light from the upper left, a soft
    // fill from the lower right, and a highlight.
    const Vec3 key = Normalize(Vec3{-0.55f, 0.78f, 0.55f});
    const Vec3 fill = Normalize(Vec3{0.65f, -0.35f, 0.55f});
    const Vec3 half = Normalize(key + Vec3{0.0f, 0.0f, 1.0f});
    const f32 center = static_cast<f32>(n) * 0.5f;
    const f32 focal = kCameraDistance * center / kViewExtent;
    f32* projected = scratch.projected.Data();
    for (usize i = 0; i < vertexCount; ++i)
    {
        const MeshVertex& v = mesh.vertices[i];
        const f32 w = focal / (kCameraDistance - v.position[2]);
        f32* out = projected + i * 6;
        out[0] = center + v.position[0] * w;
        out[1] = center - v.position[1] * w;
        out[2] = v.position[2];
        const Vec3 normal = Normalize(Vec3{v.normal[0], v.normal[1], v.normal[2]});
        const f32 diffuse = std::max(0.0f, Dot(normal, key));
        const f32 soft = std::max(0.0f, Dot(normal, fill));
        const f32 highlight = std::pow(std::max(0.0f, Dot(normal, half)), 30.0f);
        const f32 light = 0.38f + 0.68f * diffuse + 0.16f * soft;
        out[3] = std::min(255.0f, Channel(v.color, 16) * light + 70.0f * highlight);
        out[4] = std::min(255.0f, Channel(v.color, 8) * light + 70.0f * highlight);
        out[5] = std::min(255.0f, Channel(v.color, 0) * light + 70.0f * highlight);
    }

    // Rasterize with a depth buffer (larger z is nearer).
    const usize triangles = mesh.indices.Size() / 3;
    for (usize t = 0; t < triangles; ++t)
    {
        const f32* a = projected + static_cast<usize>(mesh.indices[t * 3 + 0]) * 6;
        const f32* b = projected + static_cast<usize>(mesh.indices[t * 3 + 1]) * 6;
        const f32* c = projected + static_cast<usize>(mesh.indices[t * 3 + 2]) * 6;
        const f32 area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
        if (std::fabs(area) < 1.0e-6f)
        {
            continue;
        }
        const f32 inverseArea = 1.0f / area;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({a[0], b[0], c[0]}))));
        const int x1 = std::min(n - 1, static_cast<int>(std::ceil(std::max({a[0], b[0], c[0]}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({a[1], b[1], c[1]}))));
        const int y1 = std::min(n - 1, static_cast<int>(std::ceil(std::max({a[1], b[1], c[1]}))));
        if (x0 > x1 || y0 > y1)
        {
            continue;
        }
        // Barycentric weights as edge functions, stepped across the box.
        const f32 w0dx = -(c[1] - b[1]) * inverseArea;
        const f32 w1dx = -(a[1] - c[1]) * inverseArea;
        const f32 w2dx = -(b[1] - a[1]) * inverseArea;
        const f32 w0dy = (c[0] - b[0]) * inverseArea;
        const f32 w1dy = (a[0] - c[0]) * inverseArea;
        const f32 w2dy = (b[0] - a[0]) * inverseArea;
        const f32 px = static_cast<f32>(x0) + 0.5f;
        const f32 py = static_cast<f32>(y0) + 0.5f;
        f32 row0 = ((c[0] - b[0]) * (py - b[1]) - (c[1] - b[1]) * (px - b[0])) * inverseArea;
        f32 row1 = ((a[0] - c[0]) * (py - c[1]) - (a[1] - c[1]) * (px - c[0])) * inverseArea;
        f32 row2 = ((b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])) * inverseArea;
        for (int y = y0; y <= y1; ++y)
        {
            f32 w0 = row0;
            f32 w1 = row1;
            f32 w2 = row2;
            const usize line = static_cast<usize>(y) * static_cast<usize>(n);
            for (int x = x0; x <= x1; ++x)
            {
                if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f)
                {
                    const f32 z = w0 * a[2] + w1 * b[2] + w2 * c[2];
                    const usize index = line + static_cast<usize>(x);
                    if (z > depth[index])
                    {
                        depth[index] = z;
                        const auto r = static_cast<u32>(w0 * a[3] + w1 * b[3] + w2 * c[3] + 0.5f);
                        const auto g = static_cast<u32>(w0 * a[4] + w1 * b[4] + w2 * c[4] + 0.5f);
                        const auto bl = static_cast<u32>(w0 * a[5] + w1 * b[5] + w2 * c[5] + 0.5f);
                        color[index] = 0xFF000000u | (std::min(r, 255u) << 16) | (std::min(g, 255u) << 8) |
                                       std::min(bl, 255u);
                    }
                }
                w0 += w0dx;
                w1 += w1dx;
                w2 += w2dx;
            }
            row0 += w0dy;
            row1 += w1dy;
            row2 += w2dy;
        }
    }

    // Resolve: average each pixel's samples into straight alpha.
    u32* pixels = image.Storage().Data();
    for (widgets::i32 y = 0; y < size; ++y)
    {
        for (widgets::i32 x = 0; x < size; ++x)
        {
            u32 covered = 0;
            u32 r = 0;
            u32 g = 0;
            u32 b = 0;
            for (int sy = 0; sy < kSupersample; ++sy)
            {
                const u32* sample = color + static_cast<usize>(y * kSupersample + sy) * static_cast<usize>(n) +
                                    static_cast<usize>(x * kSupersample);
                for (int sx = 0; sx < kSupersample; ++sx)
                {
                    const u32 value = sample[sx];
                    if (value != 0)
                    {
                        ++covered;
                        r += (value >> 16) & 0xFFu;
                        g += (value >> 8) & 0xFFu;
                        b += value & 0xFFu;
                    }
                }
            }
            u32 out = 0;
            if (covered > 0)
            {
                constexpr u32 kCount = kSupersample * kSupersample;
                out = (((covered * 255u + kCount / 2) / kCount) << 24) | ((r / covered) << 16) | ((g / covered) << 8) |
                      (b / covered);
            }
            pixels[static_cast<usize>(y) * static_cast<usize>(size) + static_cast<usize>(x)] = out;
        }
    }
    return true;
}

bool WriteMeshObj(const Mesh& mesh, const char* objPath) noexcept
{
    if (objPath == nullptr)
    {
        return false;
    }
    // The material library sits beside the OBJ with the same stem.
    char mtlPath[1024];
    const usize length = std::strlen(objPath);
    if (length < 4 || length + 1 > sizeof(mtlPath))
    {
        return false;
    }
    std::memcpy(mtlPath, objPath, length + 1);
    std::memcpy(mtlPath + length - 4, ".mtl", 4);
    const char* mtlName = mtlPath;
    for (const char* p = mtlPath; *p != '\0'; ++p)
    {
        if (*p == '/' || *p == '\\')
        {
            mtlName = p + 1;
        }
    }

    std::FILE* mtl = nullptr;
    if (fopen_s(&mtl, mtlPath, "w") != 0 || mtl == nullptr)
    {
        return false;
    }
    const u32 materials[] = {kCubeColor, kBandOuter, kBandInner, kBandEdge};
    for (u32 material : materials)
    {
        std::fprintf(mtl, "newmtl m_%06X\nKd %.4f %.4f %.4f\nKs 0.2 0.2 0.2\nNs 40\n\n", material,
                     static_cast<double>(Channel(material, 16) / 255.0f),
                     static_cast<double>(Channel(material, 8) / 255.0f),
                     static_cast<double>(Channel(material, 0) / 255.0f));
    }
    const bool mtlOk = std::fclose(mtl) == 0;

    std::FILE* obj = nullptr;
    if (!mtlOk || fopen_s(&obj, objPath, "w") != 0 || obj == nullptr)
    {
        return false;
    }
    std::fprintf(obj, "# Cyber Engine mark\nmtllib %s\no CyberEngineLogo\n", mtlName);
    for (usize i = 0; i < mesh.vertices.Size(); ++i)
    {
        const MeshVertex& v = mesh.vertices[i];
        std::fprintf(obj, "v %.5f %.5f %.5f\n", static_cast<double>(v.position[0]),
                     static_cast<double>(v.position[1]), static_cast<double>(v.position[2]));
    }
    for (usize i = 0; i < mesh.vertices.Size(); ++i)
    {
        const MeshVertex& v = mesh.vertices[i];
        std::fprintf(obj, "vn %.5f %.5f %.5f\n", static_cast<double>(v.normal[0]), static_cast<double>(v.normal[1]),
                     static_cast<double>(v.normal[2]));
    }
    u32 current = 0xFFFFFFFFu;
    for (usize t = 0; t + 2 < mesh.indices.Size(); t += 3)
    {
        const u32 material = mesh.vertices[mesh.indices[t]].color;
        if (material != current)
        {
            current = material;
            std::fprintf(obj, "usemtl m_%06X\n", material);
        }
        const u32 a = mesh.indices[t] + 1;
        const u32 b = mesh.indices[t + 1] + 1;
        const u32 c = mesh.indices[t + 2] + 1;
        std::fprintf(obj, "f %u//%u %u//%u %u//%u\n", a, a, b, b, c, c);
    }
    return std::fclose(obj) == 0;
}

}  // namespace cyber::editor

namespace cyber::editor
{

bool ExportLogoModel(const char* objPath, memory::Allocator& allocator) noexcept
{
    Mesh mesh(allocator);
    if (!BuildLogoMesh(IconPose(), mesh) || !WriteMeshObj(mesh, objPath))
    {
        return false;
    }
    // A 512 x 512 preview beside it (same stem, .bmp) on the icon's backdrop,
    // to compare with the application icon.
    char previewPath[1024];
    const usize length = std::strlen(objPath);
    if (length < 4 || length + 1 > sizeof(previewPath))
    {
        return false;
    }
    std::memcpy(previewPath, objPath, length + 1);
    std::memcpy(previewPath + length - 4, ".bmp", 4);
    constexpr widgets::i32 kPreview = 512;
    widgets::Image image(allocator);
    MeshRasterScratch scratch(allocator);
    widgets::Surface surface(allocator);
    widgets::DrawList list(allocator);
    if (!RenderMesh(mesh, kPreview, image, scratch) || !surface.Resize(kPreview, kPreview))
    {
        return false;
    }
    surface.Clear(widgets::Color::Hex(0x28282E));
    list.DrawImage(image, widgets::Rect{0.0f, 0.0f, static_cast<f32>(kPreview), static_cast<f32>(kPreview)});
    widgets::Rasterize(list, surface);
    return surface.SaveBmp(previewPath).IsOk();
}

}  // namespace cyber::editor
