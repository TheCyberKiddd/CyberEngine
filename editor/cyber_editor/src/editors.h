#pragma once

#include <cyber/editor/editor_shell.h>
#include <cyber/editor/scene.h>
#include <cyber/render_bridge/async_viewport.h>
#include <cyber/render_bridge/renderer.h>
#include <cyber/widgets/animation.h>
#include <cyber/widgets/containers.h>
#include <cyber/widgets/controls.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/fields.h>
#include <cyber/widgets/surface.h>

namespace cyber::editor
{

// 3D Viewport: the scene path traced by Photon through the render bridge,
// rendered in real time (every frame final, dynamic resolution against the
// frame-rate target; a still view settles, then stops). Navigation follows
// Unreal Editor's perspective viewport:
//
//   RMB + mouse           look around          RMB + W A S D   fly
//   RMB + Q / E           down / up            RMB + Shift     fly faster
//   RMB + wheel           fly speed            LMB drag        move and turn
//   MMB or LMB+RMB drag   pan                  wheel           move forward / back
//   Alt + LMB             orbit the point under the view centre
//   Alt + RMB / Alt + MMB dolly / pan around that point
//
// Without a renderer it shows a placeholder that says why.
class ViewportEditor final : public EditorContent
{
public:
    ViewportEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept;
    ~ViewportEditor() override;

    void BuildHeader(widgets::Row& header) noexcept override;
    void Paint(widgets::DrawList& list) noexcept override;
    bool OnEvent(const widgets::Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

    // Starts the shared render view if needed and makes this viewport drive
    // it. Safe outside paint; the boot screen calls it before the UI shows.
    void Activate() noexcept;

    // True while this viewport owns the shared view and the render thread is
    // still refining or has a change to draw.
    [[nodiscard]] bool IsRendering() const noexcept
    {
        const render_bridge::AsyncViewport* view = OwnedView();
        return view != nullptr && view->IsBusy();
    }

private:

    // Movement keys held while flying.
    enum MoveKey : u8
    {
        kMoveForward = 1 << 0,
        kMoveBack = 1 << 1,
        kMoveLeft = 1 << 2,
        kMoveRight = 1 << 3,
        kMoveDown = 1 << 4,
        kMoveUp = 1 << 5,
        kMoveFast = 1 << 6,
    };

    // The viewport's own "User Perspective" camera: an eye with a heading and
    // pitch, and a pivot `distance` ahead of it that orbiting turns around.
    // `target` is that pivot; the eye is target + toEye(yaw, pitch) * distance.
    struct OrbitCamera
    {
        f32 target[3] = {0.0f, 0.0f, 1.0f};
        f32 distance = 22.0f;
        f32 yawDegrees = -118.0f;
        f32 pitchDegrees = 28.0f;
        f32 fovDegrees = 60.0f;  // vertical; about Unreal's 90 degrees horizontal on a wide view
        f32 speed = 6.0f;        // fly speed, metres per second
        f32 velocity[3] = {0.0f, 0.0f, 0.0f};
    };

    struct CameraBasis
    {
        f32 position[3];
        f32 forward[3];
        f32 right[3];
        f32 up[3];
    };

    // The shared view when this viewport owns it, else nullptr.
    [[nodiscard]] render_bridge::AsyncViewport* OwnedView() const noexcept;
    // Why the viewport cannot render, or nullptr.
    [[nodiscard]] const char* FailureText() const noexcept;
    void OnSceneChanged(SceneChange change) noexcept;
    void Wake() noexcept;
    void PushScene() noexcept;
    void PushCamera() noexcept;
    void ApplyViewportPreferences() noexcept;
    void ApplyQuality(render_bridge::Quality quality) noexcept;
    void SetQualityAuto() noexcept;
    void SetQualityLow() noexcept;
    void SetQualityMedium() noexcept;
    void SetQualityHigh() noexcept;
    void SetQualityEpic() noexcept;
    void SetQualityCinematic() noexcept;
    [[nodiscard]] CameraBasis Basis() const noexcept;
    void PaintPlaceholder(widgets::DrawList& list, const char* message) noexcept;
    // The readout (text) and the axis gizmo for a viewport occupying `frame`.
    void PaintOverlay(widgets::DrawList& list, const widgets::Rect& frame, bool text, bool gizmo) noexcept;
    // Direct presentation (ADR 0016): attaches or detaches the renderer's
    // window, places it over the viewport, and keeps the overlay layers
    // current. Returns true while the window shows the frames.
    bool UpdatePresentation() noexcept;
    void HidePresentation() noexcept;
    void RefreshOverlays(bool force) noexcept;
    // Renders the overlay part (`gizmo` or the text) covering `area` into
    // overlay layer `layer` with per-pixel alpha.
    void RenderOverlayLayer(u32 layer, const widgets::Rect& area, bool gizmo) noexcept;
    [[nodiscard]] widgets::Rect TextOverlayArea() const noexcept;
    [[nodiscard]] bool GizmoArea(widgets::Rect& area) const noexcept;
    [[nodiscard]] u64 OverlaySignature() const noexcept;
    void PaintGizmo(widgets::DrawList& list, widgets::Vec2 center, f32 radius) noexcept;
    void EndDrag() noexcept;
    [[nodiscard]] bool ButtonHeld(widgets::MouseButton button) const noexcept;
    // Turns the view about the eye (the pivot moves with it).
    void Look(f32 yawDegrees, f32 pitchDegrees) noexcept;
    // Moves the eye and the pivot together.
    void Translate(const f32 offset[3]) noexcept;
    // Re-aims the orbit pivot at the surface under the view centre, if any.
    void PickPivot() noexcept;
    // Selects the object under a point of the viewport (ADR 0018); with
    // `extend` toggles it, and an empty spot clears the selection.
    void SelectAt(widgets::Vec2 position, bool extend) noexcept;
    // Applies one mouse motion to the camera for the buttons held.
    void Navigate(f32 dx, f32 dy, bool alt) noexcept;
    // Integrates the fly keys; true while the camera is still moving.
    bool Fly(f32 deltaSeconds) noexcept;

    memory::DynamicArray<render_bridge::SceneItem> m_items;
    memory::DynamicArray<render_bridge::DebugLine> m_hitboxLines;  // selected hitboxes (ADR 0018)
    i32 m_hitboxCell[2] = {0, 0};  // the 10 m cell the ground hitbox window was drawn around
    memory::DynamicArray<u32> m_incoming;  // storage traded with the render thread
    render_bridge::FrameStats m_stats{};
    widgets::Image m_frame;
    OrbitCamera m_camera;
    // The scene view serial last applied (a project open restores the view).
    u32 m_viewSerial = 0;
    // Path tracing at full quality by default.
    render_bridge::Quality m_quality = render_bridge::Quality::Auto;
    widgets::Button* m_qualityButton = nullptr;
    bool m_creationQueued = false;
    bool m_sceneDirty = true;
    bool m_cameraDirty = true;
    // Direct presentation state (UI thread).
    bool m_presenting = false;  // the renderer's window shows this viewport
    widgets::Rect m_presentRect{};
    u64 m_textSignature = 0;
    f32 m_gizmoYaw = 1.0e9f;
    f32 m_gizmoPitch = 1.0e9f;
    widgets::DrawList m_overlayList;
    widgets::Surface m_overlayBlack;
    widgets::Surface m_overlayWhite;
    memory::DynamicArray<u32> m_overlayPixels;
    u8 m_buttons = 0;        // mouse buttons held in a navigation drag (a bit per widgets::MouseButton)
    u8 m_moveKeys = 0;       // MoveKey bits held while flying
    bool m_altDrag = false;  // the drag started with Alt: orbit / dolly / pan the pivot
    bool m_pivotPicked = false;
    // Click to select (ADR 0018): a left press that has not moved far yet.
    // Released in place, it selects what is under it; moved further, it
    // becomes a navigation drag.
    bool m_clickPending = false;
    bool m_clickExtend = false;   // Shift was held: toggle instead of replace
    widgets::Vec2 m_clickPosition{};
    f32 m_clickTravel = 0.0f;     // pixels moved since the press
    // Pending size: a resize is sent once the area stops changing.
    i32 m_targetWidth = 0;
    i32 m_targetHeight = 0;
    i32 m_sentWidth = 0;
    i32 m_sentHeight = 0;
    f64 m_resizeHold = 0.0;
    // The preference values last sent to the render thread (-1: none yet).
    f32 m_appliedFrameBudget = -1.0f;
    f32 m_appliedGpuShare = -1.0f;
    f32 m_appliedOutlineWidth = -1.0f;  // selection outline width last sent (ADR 0018)
    // Delivered frames per second, counted over one-second windows.
    u32 m_framesThisSecond = 0;
    f64 m_fpsWindow = 0.0;
    widgets::Timeline m_reveal;
};

// Outliner: the scene hierarchy with selection and a live name filter.
class OutlinerEditor final : public EditorContent
{
public:
    OutlinerEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept;
    ~OutlinerEditor() override;

    void BuildHeader(widgets::Row& header) noexcept override;
    void Paint(widgets::DrawList& list) noexcept override;

private:
    void OnSceneChanged(SceneChange change) noexcept;
    void OnFilterEdited() noexcept;
    void OnSelect(u64 id, widgets::Modifiers modifiers) noexcept;
    void Rebuild() noexcept;
    [[nodiscard]] bool MatchesFilter(memory::StringView name) const noexcept;

    widgets::ScrollView* m_scroll = nullptr;
    widgets::TreeView* m_tree = nullptr;
    memory::String m_filter;
};

// Properties: context tabs on the left, panels on the right. Switching tabs
// slides the new content in; changing the active object cross-fades it.
class PropertiesEditor final : public EditorContent
{
public:
    PropertiesEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept;
    ~PropertiesEditor() override;

    [[nodiscard]] usize ActiveTab() const noexcept;

    void Paint(widgets::DrawList& list) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    void OnSceneChanged(SceneChange change) noexcept;
    void OnTabChanged(usize index) noexcept;
    void OnStructureEdited() noexcept;
    void OnValueEdited(f32 value) noexcept;
    void OnFlagEdited(bool value) noexcept;
    void Rebuild() noexcept;
    void RebuildForTab() noexcept;
    void BuildObjectTab(widgets::Stack& column) noexcept;
    void BuildSceneTab(widgets::Stack& column) noexcept;
    // Hitboxes (ADR 0018): the active object's hitbox and a button to remove
    // or restore it.
    void BuildHitboxTab(widgets::Stack& column) noexcept;
    void OnToggleHitbox() noexcept;
    void BuildSurfacePanel(widgets::Stack& column, SceneObject& object) noexcept;
    void BuildSunPanel(widgets::Stack& column, SceneObject& object) noexcept;
    widgets::PropertyRow* VectorRow(const char* label, f32* values, const widgets::NumberFieldDesc& base,
                                    const char* const* components = nullptr) noexcept;
    widgets::PropertyRow* ScalarRow(const char* label, f32* value, const widgets::NumberFieldDesc& desc) noexcept;
    void RememberPanelStates() noexcept;

    widgets::VerticalTabs* m_tabs = nullptr;
    widgets::ScrollView* m_scroll = nullptr;
    widgets::Panel* m_transformPanel = nullptr;
    widgets::Panel* m_visibilityPanel = nullptr;
    widgets::Panel* m_shadingPanel = nullptr;
    bool m_transformOpen = true;
    bool m_visibilityOpen = false;
    bool m_shadingOpen = true;
    widgets::Timeline m_transition;
    f32 m_slideDirection = 0.0f;
    usize m_lastTab = 0;
};

}  // namespace cyber::editor
