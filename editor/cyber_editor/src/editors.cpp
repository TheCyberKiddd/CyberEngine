#include "editors.h"
#include "render_service.h"

#include <cyber/editor/render_scene.h>

#include <cyber/core/log.h>
#include <cyber/render_bridge/conversion.h>
#include <cyber/widgets/context.h>
#include <cyber/widgets/icons.h>
#include <cyber/widgets/menu.h>
#include <cyber/widgets/rasterizer.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace cyber::editor
{
namespace
{

// Outliner row ids: the Scene Collection, then collections, then objects.
constexpr u64 kSceneCollectionId = 1;
constexpr u64 kFirstCollectionId = 2;
constexpr u64 kFirstObjectId = u64{1} << 32;

widgets::Icon ObjectIcon(ObjectKind kind) noexcept
{
    switch (kind)
    {
    case ObjectKind::Camera:
        return widgets::Icon::ObjectCamera;
    case ObjectKind::Light:
        return widgets::Icon::ObjectLight;
    case ObjectKind::Mesh:
    default:
        return widgets::Icon::ObjectMesh;
    }
}

widgets::Color ObjectIconColor(const widgets::ThemeColors& colors, ObjectKind kind) noexcept
{
    switch (kind)
    {
    case ObjectKind::Camera:
        return colors.iconCamera;
    case ObjectKind::Light:
        return colors.iconLight;
    case ObjectKind::Mesh:
    default:
        return colors.iconObject;
    }
}

widgets::Color Faded(widgets::Color color, f32 amount) noexcept
{
    return color.WithAlpha(static_cast<u8>(static_cast<f32>(color.a) * amount));
}

}  // namespace

// ---------------------------------------------------------------------------
// ViewportEditor
// ---------------------------------------------------------------------------

namespace
{

constexpr f32 kDegreesToRadians = 0.017453292519943295f;

// The editor and the bridge order their enumerations identically.
static_assert(static_cast<u8>(SurfacePattern::Grid) == static_cast<u8>(render_bridge::Pattern::Grid));

render_bridge::Shape ToBridgeShape(MeshShape shape) noexcept
{
    switch (shape)
    {
    case MeshShape::Sphere:
        return render_bridge::Shape::Sphere;
    case MeshShape::Cylinder:
        return render_bridge::Shape::Cylinder;
    case MeshShape::Plane:
        return render_bridge::Shape::Plane;
    case MeshShape::Box:
    case MeshShape::Count:
        break;
    }
    return render_bridge::Shape::Box;
}

void Copy3(const f32 in[3], f32 out[3]) noexcept
{
    out[0] = in[0];
    out[1] = in[1];
    out[2] = in[2];
}

render_bridge::Material ToBridgeMaterial(const SurfaceMaterial& surface) noexcept
{
    render_bridge::Material material;
    Copy3(surface.baseColor, material.baseColor);
    material.roughness = surface.roughness;
    material.metallic = surface.metallic;
    material.specular = surface.specular;
    material.transmission = surface.transmission;
    material.ior = surface.ior;
    Copy3(surface.emissionColor, material.emissionColor);
    material.emissionStrength = surface.emissionStrength;
    material.pattern = surface.pattern < SurfacePattern::Count
                           ? static_cast<render_bridge::Pattern>(static_cast<u8>(surface.pattern))
                           : render_bridge::Pattern::None;
    material.patternScale = surface.patternScale;
    Copy3(surface.patternColor, material.patternColor);
    return material;
}

render_bridge::Transform ToBridgeTransform(const SceneObject& object) noexcept
{
    render_bridge::Transform transform;
    Copy3(object.location, transform.location);
    Copy3(object.rotation, transform.rotationDegrees);
    Copy3(object.scale, transform.scale);
    return transform;
}

const char* QualityName(render_bridge::Quality quality) noexcept
{
    switch (quality)
    {
    case render_bridge::Quality::Low:
        return "Low";
    case render_bridge::Quality::Medium:
        return "Medium";
    case render_bridge::Quality::High:
        return "High";
    case render_bridge::Quality::Epic:
        return "Epic";
    case render_bridge::Quality::Cinematic:
        return "Cinematic";
    case render_bridge::Quality::Auto:
        return "Auto";
    }
    return "Custom";
}

void Normalize3(f32 v[3]) noexcept
{
    const f32 length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length > 1e-8f)
    {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}

f32 Dot3(const f32 a[3], const f32 b[3]) noexcept
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// Overlay text stays legible over bright sky and dark floor alike.
void DrawOverlayText(widgets::Font& font, widgets::DrawList& list, const widgets::Rect& rect, const char* text,
                     widgets::Color color, f32 offset) noexcept
{
    font.DrawTextInRect(list, widgets::Rect{rect.x + offset, rect.y + offset, rect.w, rect.h}, text,
                        widgets::Color{0, 0, 0, static_cast<u8>(color.a * 0.55f)});
    font.DrawTextInRect(list, rect, text, color);
}

// Appends the segments of a local-space circle (radius 1 in the plane of
// local axes `a` and `b`, at `height` along the third) to `lines`.
bool AppendCircle(const render_bridge::Transform& transform, int a, int b, f32 height, const f32 color[4],
                  memory::DynamicArray<render_bridge::DebugLine>& lines) noexcept
{
    constexpr int kSegments = 32;
    const int c = 3 - a - b;
    f32 previous[3];
    for (int i = 0; i <= kSegments; ++i)
    {
        const f32 angle = static_cast<f32>(i) * (6.2831853f / static_cast<f32>(kSegments));
        f32 local[3];
        local[a] = std::cos(angle);
        local[b] = std::sin(angle);
        local[c] = height;
        f32 world[3];
        render_bridge::LocalToWorldPoint(transform, local, world);
        if (i > 0)
        {
            render_bridge::DebugLine line;
            Copy3(previous, line.start);
            Copy3(world, line.end);
            std::memcpy(line.color, color, sizeof(line.color));
            if (!lines.TryPushBack(line))
            {
                return false;
            }
        }
        Copy3(world, previous);
    }
    return true;
}

}  // namespace

// Hitboxes are drawn in a collision green, apart from the cyan selection.
static constexpr f32 kHitboxColor[4] = {0.25f, 1.0f, 0.45f, 1.0f};

bool AppendHitboxLines(const SceneObject& object, memory::DynamicArray<render_bridge::DebugLine>& lines,
                       const f32* anchor) noexcept
{
    if (object.kind != ObjectKind::Mesh || !object.hasHitbox)
    {
        return true;
    }
    const render_bridge::Transform transform = ToBridgeTransform(object);
    switch (object.shape)
    {
    case MeshShape::Box:
    {
        if (!lines.TryResize(lines.Size() + 12))
        {
            return false;
        }
        render_bridge::BoxLines(transform, kHitboxColor, lines.Data() + lines.Size() - 12);
        return true;
    }
    case MeshShape::Sphere:
        // Three great circles (an ellipsoid when scaled unevenly).
        return AppendCircle(transform, 0, 1, 0.0f, kHitboxColor, lines) &&
               AppendCircle(transform, 0, 2, 0.0f, kHitboxColor, lines) &&
               AppendCircle(transform, 1, 2, 0.0f, kHitboxColor, lines);
    case MeshShape::Cylinder:
    {
        if (!AppendCircle(transform, 0, 1, 1.0f, kHitboxColor, lines) ||
            !AppendCircle(transform, 0, 1, -1.0f, kHitboxColor, lines))
        {
            return false;
        }
        const f32 sides[4][2] = {{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}};
        for (const auto& side : sides)
        {
            const f32 bottom[3] = {side[0], side[1], -1.0f};
            const f32 top[3] = {side[0], side[1], 1.0f};
            render_bridge::DebugLine line;
            render_bridge::LocalToWorldPoint(transform, bottom, line.start);
            render_bridge::LocalToWorldPoint(transform, top, line.end);
            std::memcpy(line.color, kHitboxColor, sizeof(line.color));
            if (!lines.TryPushBack(line))
            {
                return false;
            }
        }
        return true;
    }
    case MeshShape::Plane:
    {
        // The ground plane is infinite. As Unreal draws infinite planes, a
        // window around an anchor (the camera) stands for it: 60 m across,
        // snapped to a world-aligned 10 m grid so it stays put while the
        // camera moves within a cell, with a grid line every 10 m.
        constexpr f32 kCell = 10.0f;
        constexpr int kHalfCells = 3;
        const f32 zero[3] = {0.0f, 0.0f, 0.0f};
        const f32 unitU[3] = {1.0f, 0.0f, 0.0f};
        const f32 unitV[3] = {0.0f, 1.0f, 0.0f};
        f32 origin[3];
        f32 u[3];
        f32 v[3];
        render_bridge::LocalToWorldPoint(transform, zero, origin);
        render_bridge::LocalToWorldPoint(transform, unitU, u);
        render_bridge::LocalToWorldPoint(transform, unitV, v);
        for (int i = 0; i < 3; ++i)
        {
            u[i] -= origin[i];
            v[i] -= origin[i];
        }
        Normalize3(u);
        Normalize3(v);
        f32 centerU = 0.0f;
        f32 centerV = 0.0f;
        if (anchor != nullptr)
        {
            const f32 rel[3] = {anchor[0] - origin[0], anchor[1] - origin[1], anchor[2] - origin[2]};
            centerU = std::round((rel[0] * u[0] + rel[1] * u[1] + rel[2] * u[2]) / kCell) * kCell;
            centerV = std::round((rel[0] * v[0] + rel[1] * v[1] + rel[2] * v[2]) / kCell) * kCell;
        }
        auto point = [&](f32 a, f32 b, f32 out[3]) noexcept {
            for (int i = 0; i < 3; ++i)
            {
                out[i] = origin[i] + u[i] * (centerU + a) + v[i] * (centerV + b);
            }
        };
        const f32 extent = kCell * static_cast<f32>(kHalfCells);
        for (int k = -kHalfCells; k <= kHalfCells; ++k)
        {
            const f32 offset = kCell * static_cast<f32>(k);
            render_bridge::DebugLine along;  // constant v
            point(-extent, offset, along.start);
            point(extent, offset, along.end);
            std::memcpy(along.color, kHitboxColor, sizeof(along.color));
            render_bridge::DebugLine across;  // constant u
            point(offset, -extent, across.start);
            point(offset, extent, across.end);
            std::memcpy(across.color, kHitboxColor, sizeof(across.color));
            if (!lines.TryPushBack(along) || !lines.TryPushBack(across))
            {
                return false;
            }
        }
        return true;
    }
    case MeshShape::Count:
        break;
    }
    return true;
}

bool DescribeScene(const Scene& scene, memory::DynamicArray<render_bridge::SceneItem>& items,
                   render_bridge::SceneDesc& desc) noexcept
{
    items.Clear();
    desc = render_bridge::SceneDesc{};
    const usize count = scene.ObjectCount();
    for (usize i = 0; i < count; ++i)
    {
        const SceneObject& object = scene.Object(i);
        if (!scene.IsVisibleInViewport(object))
        {
            continue;
        }
        if (object.kind == ObjectKind::Mesh)
        {
            render_bridge::SceneItem item;
            item.key = static_cast<u64>(i);
            item.shape = ToBridgeShape(object.shape);
            item.transform = ToBridgeTransform(object);
            item.material = ToBridgeMaterial(object.material);
            // The selection outline (ADR 0018), as Blender draws it.
            if (object.selected)
            {
                item.selection = static_cast<i32>(i) == scene.ActiveIndex() ? render_bridge::SelectionState::Active
                                                                            : render_bridge::SelectionState::Selected;
            }
            if (!items.TryPushBack(item))
            {
                return false;
            }
        }
        else if (object.kind == ObjectKind::Light && !desc.hasSun)
        {
            render_bridge::LocalUpDirection(ToBridgeTransform(object), desc.sun.direction);
            desc.sun.intensity = std::max(object.sun.strength, 0.0f);
            desc.sun.angularDiameterDegrees = std::max(object.sun.angleDegrees, 0.0f);
            desc.hasSun = true;
        }
    }
    desc.items = items.Data();
    desc.count = items.Size();
    return true;
}

ViewportEditor::ViewportEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept
    : EditorContent(context, scene, resources), m_items(context.Allocator()), m_hitboxLines(context.Allocator()),
      m_incoming(context.Allocator()), m_frame(context.Allocator()), m_overlayList(context.Allocator()),
      m_overlayBlack(context.Allocator()), m_overlayWhite(context.Allocator()), m_overlayPixels(context.Allocator())
{
    if (resources.preferences != nullptr)
    {
        m_quality = resources.preferences->viewportQuality;
    }
    m_scene.AddListener(widgets::Callback<SceneChange>::Bind<&ViewportEditor::OnSceneChanged>(this));
}

ViewportEditor::~ViewportEditor()
{
    HidePresentation();
    // The shared view outlives every viewport; hand it to the next one.
    if (m_resources.renderer != nullptr)
    {
        m_resources.renderer->Release(this);
    }
    m_scene.RemoveListener(this);
    if (m_buttons != 0)
    {
        m_context.EndRelativeMouse();
    }
}

void ViewportEditor::BuildHeader(widgets::Row& header) noexcept
{
    m_qualityButton = m_context.Create<widgets::Button>(QualityName(m_quality), widgets::Icon::None,
                                                        widgets::ButtonStyle::Flat);
    auto* menu = m_context.Create<widgets::PopupMenu>();
    if (m_qualityButton == nullptr || menu == nullptr)
    {
        m_context.Destroy(m_qualityButton);
        m_context.Destroy(menu);
        m_qualityButton = nullptr;
        return;
    }
    menu->AddItem("Auto", widgets::Callback<>::Bind<&ViewportEditor::SetQualityAuto>(this));
    menu->AddItem("Low", widgets::Callback<>::Bind<&ViewportEditor::SetQualityLow>(this));
    menu->AddItem("Medium", widgets::Callback<>::Bind<&ViewportEditor::SetQualityMedium>(this));
    menu->AddItem("High", widgets::Callback<>::Bind<&ViewportEditor::SetQualityHigh>(this));
    menu->AddItem("Epic", widgets::Callback<>::Bind<&ViewportEditor::SetQualityEpic>(this));
    menu->AddItem("Cinematic", widgets::Callback<>::Bind<&ViewportEditor::SetQualityCinematic>(this));
    m_qualityButton->SetMenu(menu);
    m_qualityButton->SetShowChevron(true);
    m_qualityButton->SetTooltip("Render quality: Auto picks the best tier your GPU holds at the target frame rate");
    header.AddChild(m_qualityButton);
}

void ViewportEditor::ApplyQuality(render_bridge::Quality quality) noexcept
{
    m_quality = quality;
    if (m_qualityButton != nullptr)
    {
        m_qualityButton->SetText(QualityName(quality));
    }
    if (render_bridge::AsyncViewport* view = OwnedView())
    {
        view->SetQuality(quality);
    }
    Wake();
}

void ViewportEditor::SetQualityAuto() noexcept
{
    ApplyQuality(render_bridge::Quality::Auto);
}

void ViewportEditor::SetQualityLow() noexcept
{
    ApplyQuality(render_bridge::Quality::Low);
}

void ViewportEditor::SetQualityMedium() noexcept
{
    ApplyQuality(render_bridge::Quality::Medium);
}

void ViewportEditor::SetQualityHigh() noexcept
{
    ApplyQuality(render_bridge::Quality::High);
}

void ViewportEditor::SetQualityEpic() noexcept
{
    ApplyQuality(render_bridge::Quality::Epic);
}

void ViewportEditor::SetQualityCinematic() noexcept
{
    ApplyQuality(render_bridge::Quality::Cinematic);
}

render_bridge::AsyncViewport* ViewportEditor::OwnedView() const noexcept
{
    RenderService* service = m_resources.renderer;
    if (service == nullptr || service->Owner() != this)
    {
        return nullptr;
    }
    return service->View();
}

const char* ViewportEditor::FailureText() const noexcept
{
    const RenderService* service = m_resources.renderer;
    if (service == nullptr)
    {
        return "No renderer is available";
    }
    const RenderBootStage stage = service->BootStage();
    return stage == RenderBootStage::Failed || stage == RenderBootStage::Disabled ? service->Message() : nullptr;
}

void ViewportEditor::Activate() noexcept
{
    m_creationQueued = false;
    RenderService* service = m_resources.renderer;
    if (service == nullptr || FailureText() != nullptr)
    {
        RequestRedraw();
        return;
    }
    const auto width = static_cast<i32>(std::max(16.0f, std::round(m_bounds.w)));
    const auto height = static_cast<i32>(std::max(16.0f, std::round(m_bounds.h)));
    if (!service->StartView(static_cast<u32>(width), static_cast<u32>(height), m_quality))
    {
        RequestRedraw();
        return;
    }
    if (!service->Claim(this))
    {
        return;
    }
    // This viewport now drives the shared view: send its whole state. Values
    // the view already has (size, quality, scene) are free on the render thread.
    render_bridge::AsyncViewport* view = service->View();
    view->Resize(static_cast<u32>(width), static_cast<u32>(height));
    view->SetQuality(m_quality);
    m_targetWidth = width;
    m_targetHeight = height;
    m_sentWidth = width;
    m_sentHeight = height;
    m_resizeHold = 0.0;
    m_appliedFrameBudget = -1.0f;
    m_appliedGpuShare = -1.0f;
    m_appliedOutlineWidth = -1.0f;
    ApplyViewportPreferences();
    m_framesThisSecond = 0;
    m_fpsWindow = 0.0;
    m_sceneDirty = true;
    m_cameraDirty = true;
    Wake();
    RequestRedraw();
}

void ViewportEditor::OnSceneChanged(SceneChange change) noexcept
{
    if (change == SceneChange::Selection)
    {
        // The renderer draws the selection outline (ADR 0018): the scene is
        // re-sent, which changes only the outline, never the lighting.
        RequestRedraw();
    }
    m_sceneDirty = true;
    Wake();
}

void ViewportEditor::Wake() noexcept
{
    // A camera move alone changes only the axis gizmo until the next image
    // arrives; anything else redraws the viewport. A presenting viewport's
    // image and overlays are not part of the UI: nothing to redraw.
    if (m_presenting)
    {
    }
    else if (m_cameraDirty && !m_sceneDirty && m_frame.IsValid())
    {
        const f32 gizmo = m_context.Px(34.0f);
        const widgets::Vec2 center{m_bounds.Right() - gizmo - m_context.Px(26.0f), m_bounds.y + gizmo + m_context.Px(26.0f)};
        const f32 reach = gizmo * 1.22f + m_context.Px(10.0f);
        RequestRedrawRect(widgets::Rect{center.x - reach, center.y - reach, reach * 2.0f, reach * 2.0f});
    }
    else
    {
        RequestRedrawRect(m_bounds);
    }
    if (OwnedView() == nullptr)
    {
        return;  // sent when this viewport next claims the shared view
    }
    if (m_sceneDirty)
    {
        PushScene();
    }
    if (m_cameraDirty)
    {
        PushCamera();
    }
    m_context.StartAnimation(this);
}

ViewportEditor::CameraBasis ViewportEditor::Basis() const noexcept
{
    CameraBasis basis{};
    const f32 yaw = m_camera.yawDegrees * kDegreesToRadians;
    const f32 pitch = m_camera.pitchDegrees * kDegreesToRadians;
    const f32 toEye[3] = {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
    for (int i = 0; i < 3; ++i)
    {
        basis.position[i] = m_camera.target[i] + toEye[i] * m_camera.distance;
        basis.forward[i] = -toEye[i];
    }
    // Right = forward x up(+Z); the pitch clamp keeps it well defined.
    basis.right[0] = basis.forward[1];
    basis.right[1] = -basis.forward[0];
    basis.right[2] = 0.0f;
    Normalize3(basis.right);
    basis.up[0] = basis.right[1] * basis.forward[2] - basis.right[2] * basis.forward[1];
    basis.up[1] = basis.right[2] * basis.forward[0] - basis.right[0] * basis.forward[2];
    basis.up[2] = basis.right[0] * basis.forward[1] - basis.right[1] * basis.forward[0];
    return basis;
}

void ViewportEditor::PushScene() noexcept
{
    render_bridge::AsyncViewport* view = OwnedView();
    if (view == nullptr)
    {
        return;
    }
    m_sceneDirty = false;
    render_bridge::SceneDesc desc;
    if (!DescribeScene(m_scene, m_items, desc))
    {
        CG_LOG(Warning, Core, "viewport: out of memory describing %zu objects", m_scene.ObjectCount());
        return;
    }
    // The Hitboxes tab shows the selected objects' hitboxes (ADR 0018).
    m_hitboxLines.Clear();
    if (m_scene.ShowHitboxes())
    {
        for (usize i = 0; i < m_scene.ObjectCount(); ++i)
        {
            const SceneObject& object = m_scene.Object(i);
            if (object.selected && m_scene.IsVisibleInViewport(object) &&
                !AppendHitboxLines(object, m_hitboxLines, m_camera.target))
            {
                break;
            }
        }
    }
    desc.lines = m_hitboxLines.Data();
    desc.lineCount = m_hitboxLines.Size();
    view->SetScene(desc);
}

void ViewportEditor::ApplyViewportPreferences() noexcept
{
    const Preferences* preferences = m_resources.preferences;
    render_bridge::AsyncViewport* view = OwnedView();
    if (view == nullptr || preferences == nullptr)
    {
        return;
    }
    // Dynamic resolution: the frame-rate target as a GPU frame budget, less a
    // share the rest of the frame needs from the same GPU: the desktop
    // compositor drawing the editor window and the copy of each frame back to
    // the CPU. A viewport given the whole frame time keeps the GPU saturated,
    // and the window then queues behind it (measured on an Intel HD 530: the
    // editor delivered 36-40 fps against a 60 fps budget).
    constexpr f32 kViewportGpuShare = 0.85f;
    const u32 rate = preferences->viewportFrameRate;
    const f32 budget = rate > 0 ? kViewportGpuShare * 1000.0f / static_cast<f32>(rate) : 0.0f;
    if (budget != m_appliedFrameBudget)
    {
        m_appliedFrameBudget = budget;
        view->SetFrameBudget(budget);
    }
    if (preferences->refineGpuShare != m_appliedGpuShare)
    {
        m_appliedGpuShare = preferences->refineGpuShare;
        view->SetGpuShare(preferences->refineGpuShare);
    }
    // Selection outline and debug lines (ADR 0018): Cyber's cyan, as wide as
    // the interface scale makes two pixels.
    const f32 outline = std::max(1.0f, std::round(m_context.Px(2.0f)));
    if (outline != m_appliedOutlineWidth)
    {
        m_appliedOutlineWidth = outline;
        render_bridge::OverlayStyle style;
        style.outlineWidthPixels = outline;
        style.lineWidthPixels = outline >= 3.0f ? 2.0f : 1.0f;
        view->SetOverlayStyle(style);
    }
}

void ViewportEditor::PushCamera() noexcept
{
    render_bridge::AsyncViewport* view = OwnedView();
    if (view == nullptr)
    {
        return;
    }
    m_cameraDirty = false;
    const CameraBasis basis = Basis();
    render_bridge::Camera camera;
    Copy3(basis.position, camera.position);
    Copy3(basis.forward, camera.forward);
    camera.verticalFovDegrees = m_camera.fovDegrees;
    view->SetCamera(camera);
    // Remember the view, so the project reopens where it was left.
    EditorView saved = m_scene.View();
    Copy3(m_camera.target, saved.target);
    saved.distance = m_camera.distance;
    saved.yawDegrees = m_camera.yawDegrees;
    saved.pitchDegrees = m_camera.pitchDegrees;
    m_scene.RecordView(saved);
    // The ground's hitbox window follows the camera's target, cell by cell.
    const i32 cell[2] = {static_cast<i32>(std::lround(m_camera.target[0] / 10.0f)),
                         static_cast<i32>(std::lround(m_camera.target[1] / 10.0f))};
    if (cell[0] != m_hitboxCell[0] || cell[1] != m_hitboxCell[1])
    {
        m_hitboxCell[0] = cell[0];
        m_hitboxCell[1] = cell[1];
        if (m_scene.ShowHitboxes())
        {
            m_sceneDirty = true;
        }
    }
}

bool ViewportEditor::Tick(f64 deltaSeconds) noexcept
{
    const bool revealing = m_reveal.Tick(deltaSeconds);
    if (revealing)
    {
        RequestRedraw();
    }
    // A project opened: move to the view it was saved with.
    if (m_scene.ViewSerial() != m_viewSerial)
    {
        m_viewSerial = m_scene.ViewSerial();
        const EditorView& saved = m_scene.View();
        if (saved.valid)
        {
            Copy3(saved.target, m_camera.target);
            m_camera.distance = saved.distance;
            m_camera.yawDegrees = saved.yawDegrees;
            m_camera.pitchDegrees = saved.pitchDegrees;
            m_camera.velocity[0] = m_camera.velocity[1] = m_camera.velocity[2] = 0.0f;
            m_cameraDirty = true;
            Wake();
        }
    }
    render_bridge::AsyncViewport* view = OwnedView();
    if (view == nullptr)
    {
        return revealing;
    }

    // Delivered frame rate, over one-second windows.
    m_fpsWindow += deltaSeconds;
    if (m_fpsWindow >= 1.0)
    {
        m_resources.viewportFps = static_cast<f32>(static_cast<f64>(m_framesThisSecond) / m_fpsWindow);
        m_framesThisSecond = 0;
        m_fpsWindow = 0.0;
    }

    // Fly keys (right button held) and the glide after them.
    const bool flying = Fly(static_cast<f32>(std::min(deltaSeconds, 0.1)));

    // Demo and measurement mode: the camera turns 20 degrees a second.
    if (m_resources.autoOrbit && m_buttons == 0)
    {
        m_camera.yawDegrees -= static_cast<f32>(deltaSeconds) * 20.0f;
        m_cameraDirty = true;
        Wake();
    }
    // Read "busy" before collecting: the render thread publishes its last
    // frame (or failure) before it reports idle.
    const bool busy = view->IsBusy();

    u32 width = 0;
    u32 height = 0;
    render_bridge::FrameStats stats;
    if (const u32 presented = view->TakePresentedFrames(stats); presented > 0)
    {
        m_stats = stats;
        m_resources.renderer->NoteFrameDelivered();
        m_framesThisSecond += presented;
        m_resources.viewportGpuMilliseconds = stats.gpuMilliseconds;
    }
    if (view->TakeFrame(m_incoming, width, height, stats))
    {
        const bool firstFrame = !m_frame.IsValid();
        m_frame.SwapStorage(m_incoming, static_cast<i32>(width), static_cast<i32>(height));
        m_stats = stats;
        m_resources.renderer->NoteFrameDelivered();
        ++m_framesThisSecond;
        m_resources.viewportGpuMilliseconds = stats.gpuMilliseconds;
        if (firstFrame)
        {
            m_reveal.Start(0.5f);
        }
        // A new image changes only the viewport.
        RequestRedrawRect(m_bounds);
    }

    if (view->State() == render_bridge::AsyncViewportState::Failed)
    {
        // Stops the shared view; every viewport then shows the reason.
        m_resources.renderer->NoteViewFailed();
        (void)m_frame.Resize(0, 0);
        RequestRedraw();
        return revealing;
    }

    // Send a new size once the area has settled, so dragging a splitter does
    // not rebuild render targets every frame.
    bool resizePending = false;
    if (m_targetWidth >= 16 && m_targetHeight >= 16 &&
        (m_targetWidth != m_sentWidth || m_targetHeight != m_sentHeight))
    {
        m_resizeHold -= deltaSeconds;
        resizePending = true;
        if (m_resizeHold <= 0.0)
        {
            view->Resize(static_cast<u32>(m_targetWidth), static_cast<u32>(m_targetHeight));
            m_sentWidth = m_targetWidth;
            m_sentHeight = m_targetHeight;
            resizePending = false;
        }
    }
    if (m_presenting || view->IsPresenting())
    {
        // Popups opening or closing, the window taking effect, the readout and
        // the gizmo: kept current here, not by repainting the viewport.
        if (UpdatePresentation())
        {
            RefreshOverlays(false);
        }
    }
    else if (!busy)
    {
        // Idle: the overlay switches from "Path tracing" to "Path traced".
        RequestRedrawRect(m_bounds);
    }
    if (!busy && !m_resources.autoOrbit)
    {
        m_resources.viewportFps = 0.0f;
    }
    return busy || resizePending || revealing || flying || m_buttons != 0 || m_resources.autoOrbit;
}

namespace
{

u8 ButtonBit(widgets::MouseButton button) noexcept
{
    return static_cast<u8>(1u << static_cast<u32>(button));
}

constexpr u8 kLeftBit = 1u << static_cast<u32>(widgets::MouseButton::Left);
constexpr u8 kRightBit = 1u << static_cast<u32>(widgets::MouseButton::Right);
constexpr u8 kMiddleBit = 1u << static_cast<u32>(widgets::MouseButton::Middle);

// Degrees of turn per (unscaled) pixel of mouse motion, as in Unreal.
constexpr f32 kLookDegreesPerPixel = 0.2f;
constexpr f32 kMinPivotDistance = 0.25f;
constexpr f32 kMaxPivotDistance = 2000.0f;

struct Ray
{
    f32 origin[3];
    f32 dir[3];
};

// Blender's XYZ Euler, R = Rz * Ry * Rx, row-major.
void RotationXYZ(const f32 degrees[3], f32 m[3][3]) noexcept
{
    const f32 x = degrees[0] * kDegreesToRadians;
    const f32 y = degrees[1] * kDegreesToRadians;
    const f32 z = degrees[2] * kDegreesToRadians;
    const f32 cx = std::cos(x), sx = std::sin(x);
    const f32 cy = std::cos(y), sy = std::sin(y);
    const f32 cz = std::cos(z), sz = std::sin(z);
    m[0][0] = cz * cy;
    m[0][1] = cz * sy * sx - sz * cx;
    m[0][2] = cz * sy * cx + sz * sx;
    m[1][0] = sz * cy;
    m[1][1] = sz * sy * sx + cz * cx;
    m[1][2] = sz * sy * cx - cz * sx;
    m[2][0] = -sy;
    m[2][1] = cy * sx;
    m[2][2] = cy * cx;
}

// Nearest hit of a ray with an object's shape (Blender dimensions: unit box,
// sphere and cylinder scaled by the transform; the plane is local z = 0), as a
// distance along the world ray, or a negative value.
f32 IntersectObject(const SceneObject& object, const Ray& ray) noexcept
{
    f32 r[3][3];
    RotationXYZ(object.rotation, r);
    f32 o[3];
    f32 d[3];
    const f32 rel[3] = {ray.origin[0] - object.location[0], ray.origin[1] - object.location[1],
                        ray.origin[2] - object.location[2]};
    for (int i = 0; i < 3; ++i)
    {
        // Local = R^T * world / scale: the ray parameter stays the world one.
        const f32 s = std::fabs(object.scale[i]) > 1e-6f ? object.scale[i] : 1e-6f;
        o[i] = (r[0][i] * rel[0] + r[1][i] * rel[1] + r[2][i] * rel[2]) / s;
        d[i] = (r[0][i] * ray.dir[0] + r[1][i] * ray.dir[1] + r[2][i] * ray.dir[2]) / s;
    }
    auto slab = [&](int axis, f32& lo, f32& hi) noexcept {
        if (std::fabs(d[axis]) < 1e-9f)
        {
            if (o[axis] < -1.0f || o[axis] > 1.0f)
            {
                lo = 1.0f;
                hi = -1.0f;
            }
            return;
        }
        f32 a = (-1.0f - o[axis]) / d[axis];
        f32 b = (1.0f - o[axis]) / d[axis];
        if (a > b)
        {
            std::swap(a, b);
        }
        lo = std::max(lo, a);
        hi = std::min(hi, b);
    };
    switch (object.shape)
    {
    case MeshShape::Plane:
    {
        if (std::fabs(d[2]) < 1e-9f)
        {
            return -1.0f;
        }
        return -o[2] / d[2];
    }
    case MeshShape::Sphere:
    {
        const f32 a = Dot3(d, d);
        const f32 b = Dot3(o, d);
        const f32 c = Dot3(o, o) - 1.0f;
        const f32 disc = b * b - a * c;
        if (disc < 0.0f || a <= 0.0f)
        {
            return -1.0f;
        }
        const f32 root = std::sqrt(disc);
        const f32 t0 = (-b - root) / a;
        return t0 > 0.0f ? t0 : (-b + root) / a;
    }
    case MeshShape::Cylinder:
    {
        f32 lo = -3.0e38f;
        f32 hi = 3.0e38f;
        slab(2, lo, hi);
        const f32 a = d[0] * d[0] + d[1] * d[1];
        const f32 b = o[0] * d[0] + o[1] * d[1];
        const f32 c = o[0] * o[0] + o[1] * o[1] - 1.0f;
        if (a < 1e-12f)
        {
            if (c > 0.0f)
            {
                return -1.0f;
            }
        }
        else
        {
            const f32 disc = b * b - a * c;
            if (disc < 0.0f)
            {
                return -1.0f;
            }
            const f32 root = std::sqrt(disc);
            lo = std::max(lo, (-b - root) / a);
            hi = std::min(hi, (-b + root) / a);
        }
        if (lo > hi)
        {
            return -1.0f;
        }
        return lo > 0.0f ? lo : hi;
    }
    case MeshShape::Box:
    case MeshShape::Count:
        break;
    }
    f32 lo = -3.0e38f;
    f32 hi = 3.0e38f;
    slab(0, lo, hi);
    slab(1, lo, hi);
    slab(2, lo, hi);
    if (lo > hi)
    {
        return -1.0f;
    }
    return lo > 0.0f ? lo : hi;
}

// The nearest visible surface along `ray`, or a negative value.
f32 RayCastScene(const Scene& scene, const Ray& ray) noexcept
{
    f32 best = -1.0f;
    for (usize i = 0; i < scene.ObjectCount(); ++i)
    {
        const SceneObject& object = scene.Object(i);
        if (object.kind != ObjectKind::Mesh || !object.visibleInViewport)
        {
            continue;
        }
        const f32 t = IntersectObject(object, ray);
        if (t > 1e-3f && (best < 0.0f || t < best))
        {
            best = t;
        }
    }
    return best;
}

// The visible mesh a ray meets first (the one the renderer shows there), or
// -1 (ADR 0018).
i32 PickObject(const Scene& scene, const Ray& ray) noexcept
{
    f32 best = -1.0f;
    i32 picked = -1;
    for (usize i = 0; i < scene.ObjectCount(); ++i)
    {
        const SceneObject& object = scene.Object(i);
        if (object.kind != ObjectKind::Mesh || !object.selectable || !scene.IsVisibleInViewport(object))
        {
            continue;
        }
        const f32 t = IntersectObject(object, ray);
        if (t > 1e-3f && (best < 0.0f || t < best))
        {
            best = t;
            picked = static_cast<i32>(i);
        }
    }
    return picked;
}

}  // namespace

i32 PickSceneObject(const Scene& scene, const f32 origin[3], const f32 direction[3]) noexcept
{
    Ray ray{};
    Copy3(origin, ray.origin);
    Copy3(direction, ray.dir);
    Normalize3(ray.dir);
    return PickObject(scene, ray);
}

void ViewportEditor::SelectAt(widgets::Vec2 position, bool extend) noexcept
{
    if (m_bounds.w < 1.0f || m_bounds.h < 1.0f)
    {
        return;
    }
    // The renderer's camera: vertical field of view over the viewport's
    // aspect, +Z up (render_bridge::ProjectionMatrix).
    const CameraBasis basis = Basis();
    const f32 tanY = std::tan(0.5f * m_camera.fovDegrees * kDegreesToRadians);
    const f32 tanX = tanY * (m_bounds.w / m_bounds.h);
    const f32 ndcX = 2.0f * (position.x - m_bounds.x) / m_bounds.w - 1.0f;
    const f32 ndcY = 1.0f - 2.0f * (position.y - m_bounds.y) / m_bounds.h;
    Ray ray{};
    Copy3(basis.position, ray.origin);
    for (int i = 0; i < 3; ++i)
    {
        ray.dir[i] = basis.forward[i] + basis.right[i] * (ndcX * tanX) + basis.up[i] * (ndcY * tanY);
    }
    Normalize3(ray.dir);
    const i32 picked = PickObject(m_scene, ray);
    if (picked >= 0)
    {
        m_scene.Select(static_cast<usize>(picked), extend);
    }
    else if (!extend)
    {
        m_scene.ClearSelection();
    }
}

bool ViewportEditor::ButtonHeld(widgets::MouseButton button) const noexcept
{
    return (m_buttons & ButtonBit(button)) != 0;
}

void ViewportEditor::Look(f32 yawDegrees, f32 pitchDegrees) noexcept
{
    const CameraBasis before = Basis();
    m_camera.yawDegrees = std::remainder(m_camera.yawDegrees + yawDegrees, 360.0f);
    m_camera.pitchDegrees = std::clamp(m_camera.pitchDegrees + pitchDegrees, -89.0f, 89.0f);
    // Keep the eye where it was: the pivot swings around it.
    const CameraBasis after = Basis();
    for (int i = 0; i < 3; ++i)
    {
        m_camera.target[i] += before.position[i] - after.position[i];
    }
}

void ViewportEditor::Translate(const f32 offset[3]) noexcept
{
    for (int i = 0; i < 3; ++i)
    {
        m_camera.target[i] += offset[i];
    }
}

void ViewportEditor::PickPivot() noexcept
{
    const CameraBasis basis = Basis();
    Ray ray{};
    Copy3(basis.position, ray.origin);
    Copy3(basis.forward, ray.dir);
    const f32 t = RayCastScene(m_scene, ray);
    if (t <= 0.0f)
    {
        return;  // nothing under the centre: keep the current pivot distance
    }
    const f32 distance = std::clamp(t, kMinPivotDistance, kMaxPivotDistance);
    for (int i = 0; i < 3; ++i)
    {
        m_camera.target[i] = basis.position[i] + basis.forward[i] * distance;
    }
    m_camera.distance = distance;
}

void ViewportEditor::Navigate(f32 dx, f32 dy, bool alt) noexcept
{
    const bool lmb = (m_buttons & kLeftBit) != 0;
    const bool rmb = (m_buttons & kRightBit) != 0;
    const bool mmb = (m_buttons & kMiddleBit) != 0;
    // Drag movement scales with the fly speed so it suits every scene size.
    const f32 dragScale = 0.0035f * m_camera.speed;
    const CameraBasis basis = Basis();
    if (alt)
    {
        if (!m_pivotPicked)
        {
            PickPivot();
            m_pivotPicked = true;
        }
        if (lmb && !rmb)
        {
            // Orbit: the eye circles the pivot.
            m_camera.yawDegrees = std::remainder(m_camera.yawDegrees - dx * kLookDegreesPerPixel, 360.0f);
            m_camera.pitchDegrees = std::clamp(m_camera.pitchDegrees + dy * kLookDegreesPerPixel, -89.0f, 89.0f);
        }
        else if (rmb)
        {
            m_camera.distance =
                std::clamp(m_camera.distance * std::exp((dx + dy) * 0.004f), kMinPivotDistance, kMaxPivotDistance);
        }
        else if (mmb)
        {
            const f32 pan = 0.0015f * m_camera.distance;
            const f32 offset[3] = {(-basis.right[0] * dx + basis.up[0] * dy) * pan,
                                   (-basis.right[1] * dx + basis.up[1] * dy) * pan,
                                   (-basis.right[2] * dx + basis.up[2] * dy) * pan};
            Translate(offset);
        }
        return;
    }
    if (rmb && !lmb)
    {
        // Fly mode: mouse look; the keys move (Fly).
        Look(-dx * kLookDegreesPerPixel, dy * kLookDegreesPerPixel);
    }
    else if (lmb && rmb)
    {
        // Truck sideways and pedestal straight up or down.
        const f32 offset[3] = {basis.right[0] * dx * dragScale, basis.right[1] * dx * dragScale, -dy * dragScale};
        Translate(offset);
    }
    else if (mmb)
    {
        const f32 offset[3] = {(basis.right[0] * dx - basis.up[0] * dy) * dragScale,
                               (basis.right[1] * dx - basis.up[1] * dy) * dragScale,
                               (basis.right[2] * dx - basis.up[2] * dy) * dragScale};
        Translate(offset);
    }
    else if (lmb)
    {
        // Turn, and move along the ground in the view's heading.
        Look(-dx * kLookDegreesPerPixel, 0.0f);
        f32 flat[3] = {basis.forward[0], basis.forward[1], 0.0f};
        Normalize3(flat);
        const f32 step = -dy * dragScale * 2.0f;
        const f32 offset[3] = {flat[0] * step, flat[1] * step, 0.0f};
        Translate(offset);
    }
}

bool ViewportEditor::Fly(f32 deltaSeconds) noexcept
{
    const CameraBasis basis = Basis();
    f32 wish[3] = {0.0f, 0.0f, 0.0f};
    auto add = [&wish](const f32 v[3], f32 sign) noexcept {
        for (int i = 0; i < 3; ++i)
        {
            wish[i] += v[i] * sign;
        }
    };
    const f32 worldUp[3] = {0.0f, 0.0f, 1.0f};
    // Unreal moves only while the right button is held.
    const u8 keys = (m_buttons & kRightBit) != 0 ? m_moveKeys : 0;
    if ((keys & kMoveForward) != 0)
        add(basis.forward, 1.0f);
    if ((keys & kMoveBack) != 0)
        add(basis.forward, -1.0f);
    if ((keys & kMoveRight) != 0)
        add(basis.right, 1.0f);
    if ((keys & kMoveLeft) != 0)
        add(basis.right, -1.0f);
    if ((keys & kMoveUp) != 0)
        add(worldUp, 1.0f);
    if ((keys & kMoveDown) != 0)
        add(worldUp, -1.0f);
    const f32 length = std::sqrt(Dot3(wish, wish));
    const f32 boost = (keys & kMoveFast) != 0 ? 3.0f : 1.0f;
    f32 target[3] = {0.0f, 0.0f, 0.0f};
    if (length > 1e-6f)
    {
        for (int i = 0; i < 3; ++i)
        {
            target[i] = wish[i] / length * m_camera.speed * boost;
        }
    }
    // A short ease in and out takes the jolt out of key presses.
    const f32 k = 1.0f - std::exp(-deltaSeconds * 14.0f);
    f32 offset[3];
    f32 speed2 = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        m_camera.velocity[i] += (target[i] - m_camera.velocity[i]) * k;
        speed2 += m_camera.velocity[i] * m_camera.velocity[i];
    }
    if (length <= 1e-6f && speed2 < 1e-6f)
    {
        m_camera.velocity[0] = m_camera.velocity[1] = m_camera.velocity[2] = 0.0f;
        return false;
    }
    for (int i = 0; i < 3; ++i)
    {
        offset[i] = m_camera.velocity[i] * deltaSeconds;
    }
    Translate(offset);
    m_cameraDirty = true;
    Wake();
    return true;
}

bool ViewportEditor::OnEvent(const widgets::Event& event) noexcept
{
    using widgets::EventType;
    using widgets::Key;
    using widgets::MouseButton;
    // Clicking or scrolling in a viewport that is not live makes it the one
    // the shared view renders.
    if ((event.type == EventType::MouseDown || event.type == EventType::MouseWheel) && OwnedView() == nullptr)
    {
        Activate();
    }
    switch (event.type)
    {
    case EventType::MouseDown:
    {
        const u8 bit = ButtonBit(event.button);
        if ((bit & (kLeftBit | kRightBit | kMiddleBit)) == 0)
        {
            return m_buttons != 0;
        }
        if (m_buttons == 0)
        {
            m_altDrag = event.Alt();
            m_pivotPicked = false;
            m_context.BeginRelativeMouse(this);
            // A plain left press may be a click that selects (ADR 0018).
            m_clickPending = bit == kLeftBit && !event.Alt();
            m_clickExtend = event.Shift();
            m_clickPosition = event.position;
            m_clickTravel = 0.0f;
        }
        else
        {
            m_clickPending = false;  // a second button: navigation
        }
        m_buttons = static_cast<u8>(m_buttons | bit);
        return true;
    }
    case EventType::MouseMove:
    {
        if (m_buttons == 0)
        {
            return false;
        }
        if (m_clickPending)
        {
            // Small jitter of a click does not move the camera; beyond a few
            // pixels the press becomes a navigation drag.
            m_clickTravel += std::fabs(event.delta.x) + std::fabs(event.delta.y);
            if (m_clickTravel < m_context.Px(4.0f))
            {
                return true;
            }
            m_clickPending = false;
        }
        const f32 scale = std::max(m_context.Scale(), 0.25f);
        Navigate(event.delta.x / scale, event.delta.y / scale, m_altDrag);
        m_cameraDirty = true;
        Wake();
        return true;
    }
    case EventType::MouseUp:
    {
        if (m_buttons == 0)
        {
            return false;
        }
        m_buttons = static_cast<u8>(m_buttons & ~ButtonBit(event.button));
        if ((m_buttons & kRightBit) == 0)
        {
            m_moveKeys = 0;
        }
        const bool click = m_clickPending && event.button == MouseButton::Left && m_buttons == 0;
        m_clickPending = false;
        if (m_buttons == 0)
        {
            EndDrag();
        }
        if (click)
        {
            SelectAt(m_clickPosition, m_clickExtend);
        }
        return true;
    }
    case EventType::KeyDown:
    case EventType::KeyUp:
    {
        if ((m_buttons & kRightBit) == 0)
        {
            return false;
        }
        u8 bit = 0;
        switch (event.key)
        {
        case Key::W:
        case Key::Up:
            bit = kMoveForward;
            break;
        case Key::S:
        case Key::Down:
            bit = kMoveBack;
            break;
        case Key::A:
        case Key::Left:
            bit = kMoveLeft;
            break;
        case Key::D:
        case Key::Right:
            bit = kMoveRight;
            break;
        case Key::Q:
            bit = kMoveDown;
            break;
        case Key::E:
            bit = kMoveUp;
            break;
        case Key::Shift:
            bit = kMoveFast;
            break;
        default:
            return false;
        }
        m_moveKeys = event.type == EventType::KeyDown ? static_cast<u8>(m_moveKeys | bit)
                                                      : static_cast<u8>(m_moveKeys & ~bit);
        m_context.StartAnimation(this);
        return true;
    }
    case EventType::MouseWheel:
    {
        if ((m_buttons & kRightBit) != 0)
        {
            // Flying: the wheel sets the speed.
            m_camera.speed = std::clamp(m_camera.speed * std::pow(1.25f, event.wheelY), 0.25f, 200.0f);
            return true;
        }
        if (m_buttons != 0)
        {
            return true;
        }
        const CameraBasis basis = Basis();
        const f32 step = event.wheelY * 0.12f * m_camera.speed;
        const f32 offset[3] = {basis.forward[0] * step, basis.forward[1] * step, basis.forward[2] * step};
        Translate(offset);
        m_cameraDirty = true;
        Wake();
        return true;
    }
    default:
        return false;
    }
}

void ViewportEditor::EndDrag() noexcept
{
    m_buttons = 0;
    m_moveKeys = 0;
    m_altDrag = false;
    m_clickPending = false;
    m_context.EndRelativeMouse();
    RequestRedraw();
}

// ---------------------------------------------------------------------------
// Direct presentation (ADR 0016)
// ---------------------------------------------------------------------------

bool ViewportEditor::UpdatePresentation() noexcept
{
    ViewportSurfaces* surfaces = m_resources.surfaces;
    render_bridge::AsyncViewport* view = OwnedView();
    const void* window = surfaces != nullptr ? surfaces->PresentWindow() : nullptr;
    // Popups (menus) and modal cards (dialogs, Preferences) are drawn by the
    // UI, which the renderer's window would cover: while one is open the
    // viewport goes back to reading frames back and drawing them itself.
    const bool want = window != nullptr && view != nullptr && view->State() == render_bridge::AsyncViewportState::Running &&
                      !m_context.HasPopups() && !m_resources.modalOpen && m_bounds.w >= 16.0f && m_bounds.h >= 16.0f && IsVisible();
    if (view != nullptr)
    {
        view->SetPresentTarget(want ? window : nullptr);
    }
    if (want && view->IsPresenting())
    {
        const widgets::Rect rect{std::round(m_bounds.x), std::round(m_bounds.y), std::round(m_bounds.w),
                                 std::round(m_bounds.h)};
        const bool moved = !m_presenting || rect.x != m_presentRect.x || rect.y != m_presentRect.y ||
                           rect.w != m_presentRect.w || rect.h != m_presentRect.h;
        if (moved)
        {
            surfaces->PlacePresentWindow(static_cast<i32>(rect.x), static_cast<i32>(rect.y), static_cast<i32>(rect.w),
                                         static_cast<i32>(rect.h), true);
            m_presentRect = rect;
            if (!m_presenting)
            {
                m_presenting = true;
                RefreshOverlays(true);
            }
            else
            {
                RefreshOverlays(true);
            }
        }
        return true;
    }
    if (m_presenting)
    {
        HidePresentation();
        // The UI draws the viewport again (the latest read-back frame).
        RequestRedrawRect(m_bounds);
    }
    return false;
}

void ViewportEditor::HidePresentation() noexcept
{
    if (!m_presenting)
    {
        return;
    }
    m_presenting = false;
    if (m_resources.surfaces != nullptr)
    {
        m_resources.surfaces->HideAll();
    }
    m_textSignature = 0;
    m_gizmoYaw = 1.0e9f;
    m_gizmoPitch = 1.0e9f;
}

widgets::Rect ViewportEditor::TextOverlayArea() const noexcept
{
    const f32 margin = m_context.Px(14.0f);
    const f32 line = m_context.Px(19.0f);
    const f32 width = std::min(std::round(m_bounds.w * 0.6f + margin * 2.0f), std::round(m_bounds.w));
    return widgets::Rect{std::round(m_bounds.x), std::round(m_bounds.y), width,
                         std::round(m_context.Px(10.0f) + line * 3.0f + m_context.Px(8.0f))};
}

bool ViewportEditor::GizmoArea(widgets::Rect& area) const noexcept
{
    const f32 gizmo = m_context.Px(34.0f);
    if (!(m_bounds.w > gizmo * 6.0f && m_bounds.h > gizmo * 4.0f))
    {
        return false;
    }
    const widgets::Vec2 center{m_bounds.Right() - gizmo - m_context.Px(26.0f), m_bounds.y + gizmo + m_context.Px(26.0f)};
    const f32 reach = std::ceil(gizmo * 1.22f + m_context.Px(10.0f));
    area = widgets::Rect{std::floor(center.x - reach), std::floor(center.y - reach), reach * 2.0f, reach * 2.0f};
    return true;
}

u64 ViewportEditor::OverlaySignature() const noexcept
{
    // Everything the readout shows, as it is printed (rounded).
    u64 h = 1469598103934665603ull;
    auto mix = [&h](u64 value) noexcept {
        h ^= value;
        h *= 1099511628211ull;
    };
    mix(static_cast<u64>(m_quality));
    mix(static_cast<u64>(m_stats.tier));
    mix(static_cast<u64>(std::lround(m_resources.viewportFps)));
    mix(static_cast<u64>(std::lround(m_stats.gpuMilliseconds * 10.0f)));
    mix(static_cast<u64>(m_stats.renderWidth));
    mix(static_cast<u64>(std::lround(m_bounds.w)));
    mix(static_cast<u64>(m_scene.ActiveIndex() + 1));
    mix(static_cast<u64>(m_scene.ActiveCollection()));
    const render_bridge::AsyncViewport* view = OwnedView();
    mix(view != nullptr && view->IsBusy() ? 1u : 0u);
    if (const SceneObject* active = const_cast<Scene&>(m_scene).ActiveObject())
    {
        for (const char* c = active->name.CStr(); *c != '\0'; ++c)
        {
            mix(static_cast<u8>(*c));
        }
    }
    return h;
}

void ViewportEditor::RefreshOverlays(bool force) noexcept
{
    if (!m_presenting || m_resources.surfaces == nullptr)
    {
        return;
    }
    const u64 signature = OverlaySignature();
    if (force || signature != m_textSignature)
    {
        m_textSignature = signature;
        RenderOverlayLayer(0, TextOverlayArea(), false);
    }
    widgets::Rect gizmo{};
    if (GizmoArea(gizmo) && (force || m_camera.yawDegrees != m_gizmoYaw || m_camera.pitchDegrees != m_gizmoPitch))
    {
        m_gizmoYaw = m_camera.yawDegrees;
        m_gizmoPitch = m_camera.pitchDegrees;
        RenderOverlayLayer(1, gizmo, true);
    }
}

void ViewportEditor::RenderOverlayLayer(u32 layer, const widgets::Rect& area, bool gizmo) noexcept
{
    const auto width = static_cast<i32>(area.w);
    const auto height = static_cast<i32>(area.h);
    if (width < 1 || height < 1 || !m_overlayBlack.Resize(width, height) || !m_overlayWhite.Resize(width, height))
    {
        return;
    }
    // The UI rasterizer draws opaque pixels; drawing the layer over black and
    // over white recovers each pixel's coverage (the difference) and its
    // premultiplied colour (the result over black).
    const widgets::Rect frame{m_bounds.x - area.x, m_bounds.y - area.y, m_bounds.w, m_bounds.h};
    m_overlayList.Clear();
    PaintOverlay(m_overlayList, frame, !gizmo, gizmo);
    m_overlayBlack.Clear(widgets::Color{0, 0, 0, 255});
    m_overlayWhite.Clear(widgets::Color{255, 255, 255, 255});
    widgets::Rasterize(m_overlayList, m_overlayBlack);
    widgets::Rasterize(m_overlayList, m_overlayWhite);
    const usize count = static_cast<usize>(width) * static_cast<usize>(height);
    if (m_overlayPixels.Size() != count && !m_overlayPixels.TryResize(count))
    {
        return;
    }
    const application::SurfaceView black = m_overlayBlack.View();
    const application::SurfaceView white = m_overlayWhite.View();
    for (i32 y = 0; y < height; ++y)
    {
        const u32* b = black.pixels + static_cast<usize>(y) * static_cast<usize>(black.strideInPixels);
        const u32* w = white.pixels + static_cast<usize>(y) * static_cast<usize>(white.strideInPixels);
        u32* out = m_overlayPixels.Data() + static_cast<usize>(y) * static_cast<usize>(width);
        for (i32 x = 0; x < width; ++x)
        {
            const u32 bp = b[x];
            const u32 wp = w[x];
            // Coverage from the largest channel difference (white - black =
            // 255 * (1 - alpha) in every channel, up to rounding).
            const i32 dr = static_cast<i32>((wp >> 16) & 0xFFu) - static_cast<i32>((bp >> 16) & 0xFFu);
            const i32 dg = static_cast<i32>((wp >> 8) & 0xFFu) - static_cast<i32>((bp >> 8) & 0xFFu);
            const i32 db = static_cast<i32>(wp & 0xFFu) - static_cast<i32>(bp & 0xFFu);
            const i32 transparency = std::clamp(std::max(dr, std::max(dg, db)), 0, 255);
            const u32 alpha = static_cast<u32>(255 - transparency);
            u32 r = (bp >> 16) & 0xFFu;
            u32 g = (bp >> 8) & 0xFFu;
            u32 bl = bp & 0xFFu;
            r = r < alpha ? r : alpha;
            g = g < alpha ? g : alpha;
            bl = bl < alpha ? bl : alpha;
            out[x] = (alpha << 24) | (r << 16) | (g << 8) | bl;
        }
    }
    m_resources.surfaces->ShowOverlay(layer, m_overlayPixels.Data(), width, height, static_cast<i32>(area.x),
                                      static_cast<i32>(area.y));
}
void ViewportEditor::PaintGizmo(widgets::DrawList& list, widgets::Vec2 center, f32 radius) noexcept
{
    // The world axes as the viewport camera sees them, far ones drawn first.
    struct Axis
    {
        f32 x;
        f32 y;
        f32 depth;
        widgets::Color color;
        const char* label;
        bool positive;
    };
    const CameraBasis basis = Basis();
    const widgets::Color colors[3] = {widgets::Color::Hex(0xF0505A), widgets::Color::Hex(0x7DC24B),
                                      widgets::Color::Hex(0x4D8FF2)};
    static constexpr const char* kLabels[3] = {"X", "Y", "Z"};
    Axis axes[6];
    for (int i = 0; i < 3; ++i)
    {
        f32 direction[3] = {0.0f, 0.0f, 0.0f};
        direction[i] = 1.0f;
        const f32 x = Dot3(direction, basis.right);
        const f32 y = -Dot3(direction, basis.up);
        const f32 depth = Dot3(direction, basis.forward);
        axes[i * 2] = Axis{x, y, depth, colors[i], kLabels[i], true};
        axes[i * 2 + 1] = Axis{-x, -y, -depth, colors[i], nullptr, false};
    }
    for (int i = 1; i < 6; ++i)
    {
        for (int j = i; j > 0 && axes[j].depth > axes[j - 1].depth; --j)
        {
            const Axis swap = axes[j];
            axes[j] = axes[j - 1];
            axes[j - 1] = swap;
        }
    }

    list.FillCircle(center, radius * 1.22f, widgets::Color{12, 12, 16, 54});
    const f32 stroke = std::max(1.2f, m_context.Px(1.6f));
    const f32 dot = m_context.Px(7.5f);
    widgets::Font& font = m_context.SmallFont();
    for (const Axis& axis : axes)
    {
        const widgets::Vec2 tip{center.x + axis.x * radius, center.y + axis.y * radius};
        if (axis.positive)
        {
            list.Line(center, tip, stroke, Faded(axis.color, 0.85f));
            list.FillCircle(tip, dot, axis.color);
            font.DrawTextInRect(list, widgets::Rect{tip.x - dot, tip.y - dot, dot * 2.0f, dot * 2.0f}, axis.label,
                                widgets::Color{20, 20, 24, 255}, widgets::TextAlign::Center);
        }
        else
        {
            list.FillCircle(tip, dot * 0.72f, Faded(axis.color, 0.4f));
        }
    }
}

void ViewportEditor::Paint(widgets::DrawList& list) noexcept
{
    // A shown viewport takes the shared view when nobody drives it (the first
    // paint after a workspace switch). Claimed on the next update, outside paint.
    const char* failure = FailureText();
    const RenderService* service = m_resources.renderer;
    if (failure == nullptr && service != nullptr && service->Owner() == nullptr && !m_creationQueued &&
        m_bounds.w >= 16.0f && m_bounds.h >= 16.0f)
    {
        m_creationQueued = true;
        m_context.Defer(this, widgets::Callback<>::Bind<&ViewportEditor::Activate>(this));
    }
    ApplyViewportPreferences();
    const bool owner = OwnedView() != nullptr;
    if (owner)
    {
        const auto width = static_cast<i32>(std::round(m_bounds.w));
        const auto height = static_cast<i32>(std::round(m_bounds.h));
        if (width != m_targetWidth || height != m_targetHeight)
        {
            m_targetWidth = width;
            m_targetHeight = height;
            m_resizeHold = 0.12;
            m_context.StartAnimation(this);
        }
    }
    if (failure != nullptr || !m_frame.IsValid())
    {
        const widgets::ThemeColors& colors = m_context.Colors();
        const RenderBootStage stage = service != nullptr ? service->BootStage() : RenderBootStage::Failed;
        if (failure != nullptr)
        {
            PaintPlaceholder(list, failure);
        }
        else if (!owner && service != nullptr && service->Owner() != nullptr)
        {
            // Another viewport is live; this one renders once clicked.
            PaintPlaceholder(list, "Click to render this view in real time");
        }
        else if (stage == RenderBootStage::LoadingPlugin || stage == RenderBootStage::CreatingDevice)
        {
            // Only reached when the boot screen was skipped (captures, tests).
            PaintPlaceholder(list, "Starting Photon Renderer\xE2\x80\xA6");
        }
        else
        {
            // The device runs and this view's first image is a frame away; it
            // fades in over the empty viewport.
            list.FillVerticalGradient(m_bounds, colors.viewportTop, colors.viewportBottom);
        }
        PaintOverlay(list, m_bounds, true, true);
        return;
    }

    if (UpdatePresentation())
    {
        // The renderer's window shows the frame and the overlay layers the
        // readout: nothing of the viewport is drawn by the UI.
        RefreshOverlays(false);
        return;
    }
    const widgets::ThemeColors& colors = m_context.Colors();
    const f32 reveal = widgets::EaseOutCubic(m_reveal.progress);
    if (reveal < 1.0f)
    {
        list.FillVerticalGradient(m_bounds, colors.viewportTop, colors.viewportBottom);
    }
    // A frame rendered at the previous size stretches until the new size
    // arrives.
    // A frame at the area's size is drawn on whole pixels, so the rasterizer
    // copies it instead of filtering every pixel (the frame redraws often).
    widgets::Rect target = m_bounds;
    const f32 frameWidth = static_cast<f32>(m_frame.Width());
    const f32 frameHeight = static_cast<f32>(m_frame.Height());
    if (std::fabs(frameWidth - m_bounds.w) <= 1.0f && std::fabs(frameHeight - m_bounds.h) <= 1.0f)
    {
        target = widgets::Rect{std::round(m_bounds.x), std::round(m_bounds.y), frameWidth, frameHeight};
    }
    list.PushClip(m_bounds);
    list.DrawImage(m_frame, target, widgets::Color{255, 255, 255, static_cast<u8>(255.0f * reveal)});
    list.PopClip();
    PaintOverlay(list, m_bounds, true, true);
}

void ViewportEditor::PaintPlaceholder(widgets::DrawList& list, const char* message) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    list.FillVerticalGradient(m_bounds, colors.viewportTop, colors.viewportBottom);

    const widgets::Vec2 center = m_bounds.Center();
    const widgets::Image& logo = m_resources.logoLarge;
    widgets::Font& small = m_context.SmallFont();
    if (logo.IsValid())
    {
        const f32 size = static_cast<f32>(logo.Width());
        list.DrawImage(logo, widgets::Rect{std::round(center.x - size * 0.5f), std::round(center.y - size * 0.62f), size, size},
                       widgets::Color{255, 255, 255, 34});
    }
    const widgets::Rect caption{m_bounds.x, center.y + m_context.Px(56.0f), m_bounds.w, m_context.Px(18.0f)};
    m_context.BoldFont().DrawTextInRect(list, caption, "Viewport", Faded(colors.textDim, 0.75f),
                                        widgets::TextAlign::Center);
    small.DrawTextInRect(list, widgets::Rect{caption.x, caption.Bottom(), caption.w, caption.h}, message,
                         Faded(colors.textDisabled, 0.9f), widgets::TextAlign::Center);
}

void ViewportEditor::PaintOverlay(widgets::DrawList& list, const widgets::Rect& frame, bool text, bool gizmoPart) noexcept
{
    // Readout, top-left: view, collection and active object, render progress.
    const widgets::ThemeColors& colors = m_context.Colors();
    const f32 gizmo = m_context.Px(34.0f);
    if (gizmoPart && frame.w > gizmo * 6.0f && frame.h > gizmo * 4.0f)
    {
        PaintGizmo(list, widgets::Vec2{frame.Right() - gizmo - m_context.Px(26.0f), frame.y + gizmo + m_context.Px(26.0f)},
                   gizmo);
    }
    if (!text)
    {
        return;
    }
    widgets::Font& font = m_context.UiFont();
    const f32 margin = m_context.Px(14.0f);
    const f32 line = m_context.Px(19.0f);
    const f32 shadow = std::max(1.0f, std::round(m_context.Px(1.0f)));
    const widgets::Rect first{frame.x + margin, frame.y + m_context.Px(10.0f), frame.w * 0.6f, line};
    DrawOverlayText(m_context.BoldFont(), list, first, "User Perspective", Faded(colors.text, 0.92f), shadow);
    char readout[160];
    SceneObject* active = m_scene.ActiveObject();
    std::snprintf(readout, sizeof(readout), "(1) %s%s%s",
                  m_scene.CollectionNameOf(active != nullptr ? active->collection : m_scene.ActiveCollection()),
                  active ? "  \xC2\xB7  " : "",
                  active ? active->name.CStr() : "");
    const widgets::Rect second{first.x, first.Bottom(), first.w, line};
    DrawOverlayText(font, list, second, readout, colors.textDim, shadow);
    const render_bridge::AsyncViewport* view = OwnedView();
    if (view == nullptr && m_frame.IsValid() && FailureText() == nullptr)
    {
        // Not live: the last image stays until this viewport is clicked.
        DrawOverlayText(m_context.SmallFont(), list, widgets::Rect{first.x, second.Bottom(), first.w, line},
                        "Paused  \xC2\xB7  click to render in real time", Faded(colors.textDim, 0.85f), shadow);
    }
    if (view != nullptr && (m_frame.IsValid() || m_presenting))
    {
        // Real-time stats in the manner of Unreal's viewport: frame rate, the
        // screen percentage dynamic resolution chose, and GPU time. Every
        // frame is final; a still view settles and the viewport stops.
        char progress[160];
        const i32 frameWidth = m_presenting ? static_cast<i32>(std::round(frame.w)) : m_frame.Width();
        // Auto shows the tier it chose for this GPU: "Auto (High)".
        char quality[32];
        if (m_quality == render_bridge::Quality::Auto)
        {
            std::snprintf(quality, sizeof(quality), "Auto (%s)", QualityName(m_stats.tier));
        }
        else
        {
            std::snprintf(quality, sizeof(quality), "%s", QualityName(m_quality));
        }
        const f64 screen = frameWidth > 0 && m_stats.renderWidth > 0
                               ? 100.0 * static_cast<f64>(m_stats.renderWidth) / static_cast<f64>(frameWidth)
                               : 100.0;
        if (view->IsBusy())
        {
            std::snprintf(progress, sizeof(progress),
                          "Real time  \xC2\xB7  %s  \xC2\xB7  %.0f fps  \xC2\xB7  %.0f%% resolution  \xC2\xB7  %.1f ms GPU",
                          quality, static_cast<double>(m_resources.viewportFps), screen,
                          static_cast<double>(m_stats.gpuMilliseconds));
        }
        else
        {
            std::snprintf(progress, sizeof(progress), "Real time  \xC2\xB7  %s  \xC2\xB7  idle  \xC2\xB7  %.0f%% resolution",
                          quality, screen);
        }
        DrawOverlayText(m_context.SmallFont(), list, widgets::Rect{first.x, second.Bottom(), first.w, line}, progress,
                        Faded(colors.textDim, 0.85f), shadow);
    }
}

// ---------------------------------------------------------------------------
// OutlinerEditor
// ---------------------------------------------------------------------------

OutlinerEditor::OutlinerEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept
    : EditorContent(context, scene, resources), m_filter(context.Allocator())
{
    m_scroll = context.Create<widgets::ScrollView>();
    m_tree = context.Create<widgets::TreeView>();
    if (m_scroll != nullptr && m_tree != nullptr)
    {
        m_scroll->SetBackground(context.Colors().outlinerBackground);
        m_tree->SetOnSelect(widgets::Callback<u64, widgets::Modifiers>::Bind<&OutlinerEditor::OnSelect>(this));
        m_scroll->SetContent(m_tree);
        AddChild(m_scroll);
    }
    m_scene.AddListener(widgets::Callback<SceneChange>::Bind<&OutlinerEditor::OnSceneChanged>(this));
    Rebuild();
}

OutlinerEditor::~OutlinerEditor()
{
    m_scene.RemoveListener(this);
}

void OutlinerEditor::BuildHeader(widgets::Row& header) noexcept
{
    auto* search = m_context.Create<widgets::TextField>(&m_filter, "Filter", widgets::Icon::Search);
    if (search != nullptr)
    {
        search->SetLive(true);
        search->SetOnEdited(widgets::Callback<>::Bind<&OutlinerEditor::OnFilterEdited>(this));
        search->SetTooltip("Filter the outliner by name");
        header.AddChild(search);
    }
}

void OutlinerEditor::Paint(widgets::DrawList& list) noexcept
{
    // Follow theme cross-fades live.
    if (m_scroll != nullptr)
    {
        m_scroll->SetBackground(m_context.Colors().outlinerBackground);
    }
    PaintChildren(list);
}

void OutlinerEditor::OnSceneChanged(SceneChange change) noexcept
{
    if (change == SceneChange::Values)
    {
        return;
    }
    m_context.Defer(this, widgets::Callback<>::Bind<&OutlinerEditor::Rebuild>(this));
}

void OutlinerEditor::OnFilterEdited() noexcept
{
    m_context.Defer(this, widgets::Callback<>::Bind<&OutlinerEditor::Rebuild>(this));
}

void OutlinerEditor::OnSelect(u64 id, widgets::Modifiers modifiers) noexcept
{
    if (id >= kFirstObjectId && id - kFirstObjectId < m_scene.ObjectCount())
    {
        m_scene.Select(static_cast<usize>(id - kFirstObjectId),
                       application::HasModifiers(modifiers, widgets::Modifiers::Control));
    }
    else if (id == kSceneCollectionId)
    {
        // New objects go where the user last clicked, as in Blender.
        m_scene.SetActiveCollection(kSceneCollection);
    }
    else if (id >= kFirstCollectionId && id - kFirstCollectionId < m_scene.CollectionCount())
    {
        m_scene.SetActiveCollection(static_cast<u32>(id - kFirstCollectionId));
    }
    else if (id == 0)
    {
        m_scene.ClearSelection();
    }
}

bool OutlinerEditor::MatchesFilter(memory::StringView name) const noexcept
{
    const memory::StringView filter = m_filter.View();
    if (filter.Empty())
    {
        return true;
    }
    if (filter.Size() > name.Size())
    {
        return false;
    }
    for (usize start = 0; start + filter.Size() <= name.Size(); ++start)
    {
        bool match = true;
        for (usize i = 0; i < filter.Size(); ++i)
        {
            if (std::tolower(static_cast<unsigned char>(name[start + i])) !=
                std::tolower(static_cast<unsigned char>(filter[i])))
            {
                match = false;
                break;
            }
        }
        if (match)
        {
            return true;
        }
    }
    return false;
}

void OutlinerEditor::Rebuild() noexcept
{
    if (m_tree == nullptr)
    {
        return;
    }
    const widgets::ThemeColors& colors = m_context.Colors();
    m_scroll->SetBackground(colors.outlinerBackground);
    m_tree->ClearNodes();
    // Blender's View Layer tree: the Scene Collection, the objects linked to
    // it directly, then each collection with its objects.
    m_tree->AddNode("Scene Collection", widgets::Icon::Scene, colors.iconScene, 0, kSceneCollectionId, false, false);
    auto addObjects = [&](u32 collection, i32 depth) noexcept {
        for (usize i = 0; i < m_scene.ObjectCount(); ++i)
        {
            SceneObject& object = m_scene.Object(i);
            if (object.collection != collection && !(collection == kSceneCollection &&
                                                     object.collection >= m_scene.CollectionCount()))
            {
                continue;
            }
            if (!MatchesFilter(object.name.View()))
            {
                continue;
            }
            m_tree->AddNode(object.name.View(), ObjectIcon(object.kind), ObjectIconColor(colors, object.kind), depth,
                            kFirstObjectId + i, object.selected, static_cast<i32>(i) == m_scene.ActiveIndex());
        }
    };
    addObjects(kSceneCollection, 1);
    for (usize c = 0; c < m_scene.CollectionCount(); ++c)
    {
        m_tree->AddNode(m_scene.Collection(c).name.View(), widgets::Icon::Collection, colors.iconCollection, 1,
                        kFirstCollectionId + c, false, false);
        addObjects(static_cast<u32>(c), 2);
    }
}

// ---------------------------------------------------------------------------
// PropertiesEditor
// ---------------------------------------------------------------------------

PropertiesEditor::PropertiesEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept
    : EditorContent(context, scene, resources)
{
    const widgets::ThemeColors& colors = context.Colors();
    m_tabs = context.Create<widgets::VerticalTabs>();
    m_scroll = context.Create<widgets::ScrollView>();
    if (m_tabs != nullptr)
    {
        m_tabs->AddTab(widgets::Icon::PropertiesObject, colors.iconObject, "Object");
        m_tabs->AddTab(widgets::Icon::PropertiesScene, colors.iconScene, "Scene");
        m_tabs->AddTab(widgets::Icon::PropertiesHitbox, colors.iconHitbox, "Hitboxes");
        m_tabs->SetOnChanged(widgets::Callback<usize>::Bind<&PropertiesEditor::OnTabChanged>(this));
        AddChild(m_tabs);
    }
    if (m_scroll != nullptr)
    {
        m_scroll->SetBackground(colors.propertiesBackground);
        AddChild(m_scroll);
    }
    m_scene.AddListener(widgets::Callback<SceneChange>::Bind<&PropertiesEditor::OnSceneChanged>(this));
    Rebuild();
    m_transition.progress = 1.0f;
}

PropertiesEditor::~PropertiesEditor()
{
    m_scene.RemoveListener(this);
}

usize PropertiesEditor::ActiveTab() const noexcept
{
    return m_tabs != nullptr ? m_tabs->Active() : 0;
}

void PropertiesEditor::OnArrange() noexcept
{
    const f32 tabWidth = m_context.Px(m_context.Metrics().propertiesTabWidth);
    if (m_tabs != nullptr)
    {
        m_tabs->Arrange(widgets::Rect{m_bounds.x, m_bounds.y, tabWidth, m_bounds.h});
    }
    if (m_scroll != nullptr)
    {
        // Slide the content in from the direction of the newly chosen tab.
        const f32 eased = widgets::EaseOutCubic(m_transition.progress);
        const f32 offset = std::round((1.0f - eased) * m_slideDirection * m_context.Px(28.0f));
        m_scroll->Arrange(widgets::Rect{m_bounds.x + tabWidth, m_bounds.y + offset, m_bounds.w - tabWidth, m_bounds.h});
    }
}

void PropertiesEditor::Paint(widgets::DrawList& list) noexcept
{
    const f32 tabWidth = m_context.Px(m_context.Metrics().propertiesTabWidth);
    const widgets::Rect content{m_bounds.x + tabWidth, m_bounds.y, m_bounds.w - tabWidth, m_bounds.h};
    list.FillRect(content, m_context.Colors().propertiesBackground);
    if (m_scroll != nullptr)
    {
        m_scroll->SetBackground(m_context.Colors().propertiesBackground);
        list.PushClip(content);
        list.PushOpacity(widgets::EaseOutCubic(m_transition.progress));
        m_scroll->Paint(list);
        list.PopOpacity();
        list.PopClip();
    }
    if (m_tabs != nullptr)
    {
        m_tabs->Paint(list);
    }
}

bool PropertiesEditor::Tick(f64 deltaSeconds) noexcept
{
    const bool running = m_transition.Tick(deltaSeconds);
    RequestRedraw();
    return running;
}

void PropertiesEditor::OnSceneChanged(SceneChange change) noexcept
{
    if (change == SceneChange::Values)
    {
        return;
    }
    m_context.Defer(this, widgets::Callback<>::Bind<&PropertiesEditor::Rebuild>(this));
}

void PropertiesEditor::OnTabChanged(usize index) noexcept
{
    m_slideDirection = index > m_lastTab ? 1.0f : -1.0f;
    m_lastTab = index;
    m_context.Defer(this, widgets::Callback<>::Bind<&PropertiesEditor::RebuildForTab>(this));
}

void PropertiesEditor::RebuildForTab() noexcept
{
    const f32 direction = m_slideDirection;
    Rebuild();
    m_slideDirection = direction;
    m_transition.Start(0.32f);
    m_context.StartAnimation(this);
}

void PropertiesEditor::OnStructureEdited() noexcept
{
    m_scene.NotifyChanged(SceneChange::Structure);
}

void PropertiesEditor::OnValueEdited(f32 value) noexcept
{
    (void)value;
    m_scene.NotifyChanged(SceneChange::Values);
}

void PropertiesEditor::OnFlagEdited(bool value) noexcept
{
    (void)value;
    m_scene.NotifyChanged(SceneChange::Values);
}

void PropertiesEditor::RememberPanelStates() noexcept
{
    if (m_transformPanel != nullptr)
    {
        m_transformOpen = m_transformPanel->IsOpen();
    }
    if (m_visibilityPanel != nullptr)
    {
        m_visibilityOpen = m_visibilityPanel->IsOpen();
    }
    if (m_shadingPanel != nullptr)
    {
        m_shadingOpen = m_shadingPanel->IsOpen();
    }
    m_transformPanel = nullptr;
    m_visibilityPanel = nullptr;
    m_shadingPanel = nullptr;
}

widgets::PropertyRow* PropertiesEditor::ScalarRow(const char* label, f32* value,
                                                  const widgets::NumberFieldDesc& desc) noexcept
{
    auto* row = m_context.Create<widgets::PropertyRow>(label);
    auto* field = m_context.Create<widgets::NumberField>(desc, value);
    if (row == nullptr || field == nullptr)
    {
        m_context.Destroy(row);
        m_context.Destroy(field);
        return nullptr;
    }
    field->SetOnChanged(widgets::Callback<f32>::Bind<&PropertiesEditor::OnValueEdited>(this));
    row->AddField(field);
    return row;
}

void PropertiesEditor::BuildSurfacePanel(widgets::Stack& column, SceneObject& object) noexcept
{
    char title[64];
    std::snprintf(title, sizeof(title), "Surface  \xC2\xB7  %s", MeshShapeName(object.shape));
    m_shadingPanel = m_context.Create<widgets::Panel>(title, m_shadingOpen);
    if (m_shadingPanel == nullptr)
    {
        return;
    }
    widgets::Stack& content = m_shadingPanel->Content();
    SurfaceMaterial& material = object.material;

    widgets::NumberFieldDesc unit;
    unit.minimum = 0.0;
    unit.maximum = 1.0;
    unit.dragStep = 0.002;
    unit.clickStep = 0.05;
    unit.snapStep = 0.1;
    unit.decimals = 3;

    static constexpr const char* kRgb[3] = {"R", "G", "B"};
    content.AddChild(VectorRow("Base Color", material.baseColor, unit, kRgb));
    content.AddChild(ScalarRow("Metallic", &material.metallic, unit));
    content.AddChild(ScalarRow("Roughness", &material.roughness, unit));

    widgets::NumberFieldDesc specular = unit;
    specular.maximum = 2.0;
    content.AddChild(ScalarRow("Specular", &material.specular, specular));
    content.AddChild(ScalarRow("Transmission", &material.transmission, unit));

    widgets::NumberFieldDesc ior = unit;
    ior.minimum = 1.0;
    ior.maximum = 3.0;
    content.AddChild(ScalarRow("IOR", &material.ior, ior));

    widgets::NumberFieldDesc strength;
    strength.minimum = 0.0;
    strength.maximum = 1000.0;
    strength.dragStep = 0.05;
    strength.clickStep = 1.0;
    strength.snapStep = 1.0;
    strength.decimals = 2;
    strength.trimZeros = true;
    content.AddChild(VectorRow("Emission", material.emissionColor, unit, kRgb));
    content.AddChild(ScalarRow("Strength", &material.emissionStrength, strength));

    if (material.pattern != SurfacePattern::None)
    {
        char patternLabel[48];
        std::snprintf(patternLabel, sizeof(patternLabel), "%s Scale", SurfacePatternName(material.pattern));
        widgets::NumberFieldDesc scale = strength;
        scale.minimum = 0.01;
        scale.maximum = 100.0;
        scale.dragStep = 0.01;
        scale.clickStep = 0.1;
        scale.snapStep = 0.25;
        content.AddChild(ScalarRow(patternLabel, &material.patternScale, scale));
        content.AddChild(VectorRow("Detail Color", material.patternColor, unit, kRgb));
    }
    column.AddChild(m_shadingPanel);
}

void PropertiesEditor::BuildSunPanel(widgets::Stack& column, SceneObject& object) noexcept
{
    m_shadingPanel = m_context.Create<widgets::Panel>("Sun", m_shadingOpen);
    if (m_shadingPanel == nullptr)
    {
        return;
    }
    widgets::Stack& content = m_shadingPanel->Content();

    widgets::NumberFieldDesc strength;
    strength.minimum = 0.0;
    strength.maximum = 1000.0;
    strength.dragStep = 0.02;
    strength.clickStep = 0.5;
    strength.snapStep = 1.0;
    strength.decimals = 2;
    strength.trimZeros = true;
    content.AddChild(ScalarRow("Strength", &object.sun.strength, strength));

    widgets::NumberFieldDesc angle;
    angle.unit = "\xC2\xB0";
    angle.minimum = 0.0;
    angle.maximum = 20.0;
    angle.dragStep = 0.01;
    angle.clickStep = 0.1;
    angle.snapStep = 0.5;
    angle.decimals = 2;
    angle.trimZeros = true;
    content.AddChild(ScalarRow("Angle", &object.sun.angleDegrees, angle));

    auto* hint = m_context.Create<widgets::Label>("Rotate the light to aim it", widgets::TextAlign::Left,
                                                  widgets::LabelStyle::Dim);
    if (hint != nullptr)
    {
        content.AddChild(hint);
    }
    column.AddChild(m_shadingPanel);
}

widgets::PropertyRow* PropertiesEditor::VectorRow(const char* label, f32* values, const widgets::NumberFieldDesc& base,
                                                  const char* const* components) noexcept
{
    static constexpr const char* kAxes[3] = {"X", "Y", "Z"};
    const char* const* names = components != nullptr ? components : kAxes;
    auto* row = m_context.Create<widgets::PropertyRow>(label);
    if (row == nullptr)
    {
        return nullptr;
    }
    for (usize axis = 0; axis < 3; ++axis)
    {
        widgets::NumberFieldDesc desc = base;
        desc.label = names[axis];
        auto* field = m_context.Create<widgets::NumberField>(desc, &values[axis]);
        if (field != nullptr)
        {
            field->SetOnChanged(widgets::Callback<f32>::Bind<&PropertiesEditor::OnValueEdited>(this));
            row->AddField(field);
        }
    }
    return row;
}

void PropertiesEditor::BuildObjectTab(widgets::Stack& column) noexcept
{
    SceneObject* object = m_scene.ActiveObject();
    if (object == nullptr)
    {
        column.AddChild(m_context.Create<widgets::Label>("Nothing selected", widgets::TextAlign::Center,
                                                         widgets::LabelStyle::Dim));
        return;
    }

    auto* nameRow = m_context.Create<widgets::Row>(6.0f, 2.0f);
    if (nameRow != nullptr)
    {
        auto* icon = m_context.Create<widgets::Label>("", widgets::TextAlign::Left);
        if (icon != nullptr)
        {
            icon->SetIcon(ObjectIcon(object->kind), ObjectIconColor(m_context.Colors(), object->kind));
            nameRow->AddChild(icon);
        }
        auto* name = m_context.Create<widgets::TextField>(&object->name, "Name");
        if (name != nullptr)
        {
            name->SetOnCommit(widgets::Callback<>::Bind<&PropertiesEditor::OnStructureEdited>(this));
            name->SetTooltip("Object name");
            nameRow->AddChild(name);
        }
        column.AddChild(nameRow);
    }

    m_transformPanel = m_context.Create<widgets::Panel>("Transform", m_transformOpen);
    if (m_transformPanel != nullptr)
    {
        widgets::NumberFieldDesc location;
        location.unit = " m";
        location.dragStep = 0.01;
        location.clickStep = 0.1;
        location.snapStep = 1.0;
        location.decimals = 4;
        location.trimZeros = true;

        widgets::NumberFieldDesc rotation;
        rotation.unit = "\xC2\xB0";
        rotation.dragStep = 0.5;
        rotation.clickStep = 1.0;
        rotation.snapStep = 5.0;
        rotation.decimals = 2;
        rotation.trimZeros = true;

        widgets::NumberFieldDesc scale;
        scale.dragStep = 0.005;
        scale.clickStep = 0.1;
        scale.snapStep = 0.1;
        scale.decimals = 3;

        widgets::Stack& content = m_transformPanel->Content();
        content.AddChild(VectorRow("Location", object->location, location));
        content.AddChild(VectorRow("Rotation", object->rotation, rotation));
        content.AddChild(VectorRow("Scale", object->scale, scale));
        column.AddChild(m_transformPanel);
    }

    if (object->kind == ObjectKind::Mesh)
    {
        BuildSurfacePanel(column, *object);
    }
    else if (object->kind == ObjectKind::Light)
    {
        BuildSunPanel(column, *object);
    }

    m_visibilityPanel = m_context.Create<widgets::Panel>("Visibility", m_visibilityOpen);
    if (m_visibilityPanel != nullptr)
    {
        widgets::Stack& content = m_visibilityPanel->Content();
        auto addFlag = [&](const char* label, const char* text, bool* value) noexcept {
            auto* row = m_context.Create<widgets::PropertyRow>(label);
            auto* checkbox = m_context.Create<widgets::Checkbox>(text, value);
            if (row != nullptr && checkbox != nullptr)
            {
                checkbox->SetOnChanged(widgets::Callback<bool>::Bind<&PropertiesEditor::OnFlagEdited>(this));
                row->AddField(checkbox);
                content.AddChild(row);
            }
        };
        addFlag("Selectable", "", &object->selectable);
        addFlag("Show In", "Viewports", &object->visibleInViewport);
        addFlag("", "Renders", &object->visibleInRender);
        column.AddChild(m_visibilityPanel);
    }
}

void PropertiesEditor::BuildSceneTab(widgets::Stack& column) noexcept
{
    auto* panel = m_context.Create<widgets::Panel>("Scene", true);
    if (panel == nullptr)
    {
        return;
    }
    widgets::Stack& content = panel->Content();

    auto* nameRow = m_context.Create<widgets::PropertyRow>("Name");
    auto* name = m_context.Create<widgets::TextField>(&m_scene.Name(), "Scene");
    if (nameRow != nullptr && name != nullptr)
    {
        name->SetOnCommit(widgets::Callback<>::Bind<&PropertiesEditor::OnStructureEdited>(this));
        nameRow->AddField(name);
        content.AddChild(nameRow);
    }

    widgets::NumberFieldDesc unit;
    unit.minimum = 0.00001;
    unit.maximum = 100000.0;
    unit.dragStep = 0.001;
    unit.clickStep = 0.1;
    unit.snapStep = 0.1;
    unit.decimals = 6;
    unit.trimZeros = true;
    auto* unitRow = m_context.Create<widgets::PropertyRow>("Unit Scale");
    auto* unitField = m_context.Create<widgets::NumberField>(unit, &m_scene.UnitScale());
    if (unitRow != nullptr && unitField != nullptr)
    {
        unitField->SetOnChanged(widgets::Callback<f32>::Bind<&PropertiesEditor::OnValueEdited>(this));
        unitRow->AddField(unitField);
        content.AddChild(unitRow);
    }
    column.AddChild(panel);
}

void PropertiesEditor::BuildHitboxTab(widgets::Stack& column) noexcept
{
    auto* panel = m_context.Create<widgets::Panel>("Hitbox", true);
    if (panel == nullptr)
    {
        return;
    }
    widgets::Stack& content = panel->Content();
    const SceneObject* object = m_scene.ActiveObject();
    if (object == nullptr || object->kind != ObjectKind::Mesh)
    {
        content.AddChild(m_context.Create<widgets::Label>("Select an object to see its hitbox.",
                                                         widgets::TextAlign::Left, widgets::LabelStyle::Dim));
        column.AddChild(panel);
        return;
    }
    char text[160];
    if (object->hasHitbox)
    {
        std::snprintf(text, sizeof(text), "%s: %s hitbox. The player collides with it.", object->name.CStr(),
                      MeshShapeName(object->shape));
    }
    else
    {
        std::snprintf(text, sizeof(text), "%s: no hitbox. The player goes through it.", object->name.CStr());
    }
    content.AddChild(m_context.Create<widgets::Label>(text, widgets::TextAlign::Left, widgets::LabelStyle::Dim));
    auto* row = m_context.Create<widgets::PropertyRow>("Hitbox");
    auto* button = m_context.Create<widgets::Button>(object->hasHitbox ? "Remove Hitbox" : "Add Hitbox");
    if (row != nullptr && button != nullptr)
    {
        button->SetOnClick(widgets::Callback<>::Bind<&PropertiesEditor::OnToggleHitbox>(this));
        button->SetTooltip(object->hasHitbox ? "Remove the hitbox: the player will go through this object"
                                             : "Give this object a hitbox shaped like it");
        row->AddField(button);
        content.AddChild(row);
    }
    else
    {
        m_context.Destroy(row);
        m_context.Destroy(button);
    }
    column.AddChild(panel);
}

void PropertiesEditor::OnToggleHitbox() noexcept
{
    SceneObject* object = m_scene.ActiveObject();
    if (object == nullptr || object->kind != ObjectKind::Mesh)
    {
        return;
    }
    object->hasHitbox = !object->hasHitbox;
    m_scene.NotifyChanged(SceneChange::Structure);
}

void PropertiesEditor::Rebuild() noexcept
{
    if (m_scroll == nullptr)
    {
        return;
    }
    // The viewport draws the selected hitboxes while this tab is open.
    m_scene.SetShowHitboxes(ActiveTab() == 2);
    RememberPanelStates();
    const widgets::ThemeMetrics& metrics = m_context.Metrics();
    auto* column = m_context.Create<widgets::Stack>(metrics.panelSpacing, 8.0f);
    if (column == nullptr)
    {
        return;
    }
    column->SetPadding(8.0f, 8.0f, 10.0f, 16.0f);
    if (ActiveTab() == 0)
    {
        BuildObjectTab(*column);
    }
    else if (ActiveTab() == 1)
    {
        BuildSceneTab(*column);
    }
    else
    {
        BuildHitboxTab(*column);
    }
    m_scroll->SetContent(column);

    // A new selection cross-fades without sliding.
    m_slideDirection = 0.0f;
    m_transition.Start(0.22f);
    m_context.StartAnimation(this);
}

}  // namespace cyber::editor
