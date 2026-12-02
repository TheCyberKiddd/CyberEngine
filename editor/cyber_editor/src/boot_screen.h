#pragma once

#include "logo_model.h"
#include "render_service.h"

#include <cyber/widgets/context.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/image.h>

namespace cyber::editor
{

// The launch screen the editor window shows while the shared renderer starts
// (ADR 0012). It reports the renderer's real start-up stages, never invented
// ones: loading the plugin, creating the device (where a cold start compiles
// the GPU pipelines), and rendering the first frame. The editor appears only
// once the viewport has an image, so it never opens on a placeholder.
//
// The centrepiece is the engine mark in 3D (logo_model.h), rendered live on
// the CPU because Photon is what is starting. Cube and straps move as one
// living thing: it spins fast with momentum, flicks into new spins now and
// then, breathes, squashes and stretches on each flick, and its straps follow
// through a beat behind. Each finished stage gives it a bigger flick and sends
// a ring out; when the renderer is ready it winds down and swings into the
// icon's pose.
class BootScreen
{
public:
    static constexpr usize kStepCount = 3;

    explicit BootScreen(widgets::Context& context) noexcept;

    // Advances the animation and records the renderer's stage.
    void Tick(f64 deltaSeconds, RenderBootStage stage) noexcept;

    // True once the renderer has started (or cannot start), the mark has
    // settled into the icon's pose, and the outcome has been shown.
    [[nodiscard]] bool IsComplete() const noexcept;

    // Paints the screen over `bounds`. `fade` runs from 1 (shown) to 0 as the
    // editor takes over; the mark zooms gently as it fades. `failure` is the
    // renderer's message when it could not start.
    void Paint(widgets::DrawList& list, const widgets::Rect& bounds, const char* footer, const char* failure,
               f32 fade) noexcept;

    // The model's current pose (for tests).
    [[nodiscard]] const LogoPose& Pose() const noexcept
    {
        return m_pose;
    }
    [[nodiscard]] bool IsSettled() const noexcept;

private:
    // A damped spring around 0, for squash and the straps' follow-through.
    struct Spring
    {
        f32 value = 0.0f;
        f32 velocity = 0.0f;

        void Step(f32 dt, f32 stiffness, f32 damping) noexcept
        {
            velocity += (-stiffness * value - damping * velocity) * dt;
            value += velocity * dt;
        }
    };

    [[nodiscard]] bool IsTerminal() const noexcept;
    // A sudden spin about a fresh axis, with a squash and strap kick.
    void Flick(f32 strength) noexcept;
    [[nodiscard]] usize StepsDone() const noexcept;
    [[nodiscard]] f32 TargetProgress() const noexcept;
    void UpdatePose() noexcept;
    void PaintSteps(widgets::DrawList& list, const widgets::Rect& column, const char* failure) noexcept;

    widgets::Context& m_context;
    f64 m_time = 0.0;
    RenderBootStage m_stage = RenderBootStage::LoadingPlugin;
    f64 m_stageSince = 0.0;
    f64 m_doneAt[kStepCount] = {-1.0, -1.0, -1.0};
    f64 m_finishedAt = -1.0;
    f32 m_progress = 0.0f;

    // The 3D mark's motion: orientation and angular velocity (radians per
    // second, view axes), the next flick, and the springs.
    f32 m_orientation[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    f32 m_spin[3] = {0.0f, 0.0f, 0.0f};
    f64 m_nextFlick = 0.25;
    u32 m_flicks = 0;
    Spring m_squash;
    Spring m_straps[2];
    f64 m_settleAt = -1.0;
    f64 m_settledAt = -1.0;
    LogoPose m_pose;
    Mesh m_mesh;
    MeshRasterScratch m_scratch;
    widgets::Image m_model;
    bool m_modelDirty = true;
};

}  // namespace cyber::editor
