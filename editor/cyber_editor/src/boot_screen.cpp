#include "boot_screen.h"

#include <cyber/widgets/animation.h>

#include <algorithm>
#include <cmath>

namespace cyber::editor
{
namespace
{

using widgets::Color;
using widgets::Rect;
using widgets::Vec2;

constexpr f32 kPi = 3.14159265358979f;
constexpr f32 kTau = 2.0f * kPi;
// The screen stays up at least this long, so a warm start does not flash it.
constexpr f64 kMinimumSeconds = 1.8;
// How long the settled mark stays before the editor takes over.
constexpr f64 kReadyHoldSeconds = 0.45;
constexpr f64 kFailureHoldSeconds = 1.6;
constexpr f32 kRingSeconds = 1.0f;
// Entrance: the mark pops in, its straps swing in from wide.
constexpr f32 kPopSeconds = 0.6f;
constexpr f32 kStrapInSeconds = 0.8f;
// The mark's on-screen size (UI-scaled logical pixels).
constexpr f32 kModelSize = 210.0f;

constexpr Color kFailureColor = Color::Hex(0xE0565B);

Color Scaled(Color color, f32 alpha) noexcept
{
    return color.WithAlpha(static_cast<widgets::u8>(std::clamp(alpha, 0.0f, 1.0f) * static_cast<f32>(color.a)));
}

// A filled ellipse as a convex polygon.
void FillEllipse(widgets::DrawList& list, Vec2 center, f32 rx, f32 ry, Color color) noexcept
{
    constexpr int kSegments = 32;
    Vec2 points[kSegments];
    for (int i = 0; i < kSegments; ++i)
    {
        const f32 angle = kTau * static_cast<f32>(i) / static_cast<f32>(kSegments);
        points[i] = Vec2{center.x + std::cos(angle) * rx, center.y + std::sin(angle) * ry};
    }
    list.FillConvex(points, kSegments, color);
}

// A small deterministic pseudo-random value in [0, 1).
f32 Hash01(u32 n) noexcept
{
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return static_cast<f32>(n & 0xFFFFu) / 65536.0f;
}

void NormalizeQuaternion(f32 (&q)[4]) noexcept
{
    const f32 length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (length < 1.0e-8f)
    {
        q[0] = 1.0f;
        q[1] = q[2] = q[3] = 0.0f;
        return;
    }
    for (f32& c : q)
    {
        c /= length;
    }
}

}  // namespace

BootScreen::BootScreen(widgets::Context& context) noexcept
    : m_context(context), m_mesh(context.Allocator()), m_scratch(context.Allocator()), m_model(context.Allocator())
{
    // Start already turning, a little off the icon's pose.
    m_spin[1] = 2.6f;
    m_orientation[0] = std::cos(-0.6f);
    m_orientation[2] = std::sin(-0.6f);
    UpdatePose();
}

bool BootScreen::IsTerminal() const noexcept
{
    return m_stage == RenderBootStage::Ready || m_stage == RenderBootStage::Failed ||
           m_stage == RenderBootStage::Disabled;
}

usize BootScreen::StepsDone() const noexcept
{
    switch (m_stage)
    {
    case RenderBootStage::LoadingPlugin:
        return 0;
    case RenderBootStage::CreatingDevice:
        return 1;
    case RenderBootStage::FirstFrame:
        return 2;
    case RenderBootStage::Ready:
        return 3;
    case RenderBootStage::Failed:
    case RenderBootStage::Disabled:
        break;
    }
    // A failure keeps the steps that finished before it.
    usize done = 0;
    while (done < kStepCount && m_doneAt[done] >= 0.0)
    {
        ++done;
    }
    return done;
}

f32 BootScreen::TargetProgress() const noexcept
{
    // Each stage owns a span of the bar; within a stage the bar eases toward
    // the span's end, so it keeps moving but never claims a stage is done
    // before the renderer says so. Device creation (pipeline compilation on a
    // cold start) is the long one.
    const auto ease = [&](f32 seconds) noexcept {
        return 1.0f - std::exp(-static_cast<f32>(m_time - m_stageSince) / seconds);
    };
    switch (m_stage)
    {
    case RenderBootStage::LoadingPlugin:
        return 0.03f + 0.09f * ease(0.6f);
    case RenderBootStage::CreatingDevice:
        return 0.14f + 0.66f * ease(3.5f);
    case RenderBootStage::FirstFrame:
        return 0.82f + 0.14f * ease(0.6f);
    case RenderBootStage::Ready:
    case RenderBootStage::Failed:
    case RenderBootStage::Disabled:
        break;
    }
    return 1.0f;
}

bool BootScreen::IsSettled() const noexcept
{
    return m_settledAt >= 0.0;
}

void BootScreen::Flick(f32 strength) noexcept
{
    // A fresh spin axis, mostly about the vertical so it reads as a whip
    // around, tipped forward or sideways for life.
    ++m_flicks;
    const f32 a = Hash01(m_flicks * 3u + 1u);
    const f32 b = Hash01(m_flicks * 7u + 2u);
    const f32 c = Hash01(m_flicks * 11u + 5u);
    f32 axis[3] = {(a - 0.5f) * 1.4f, (b < 0.5f ? -1.0f : 1.0f) * (0.7f + 0.6f * b), (c - 0.5f) * 1.2f};
    const f32 length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    for (int i = 0; i < 3; ++i)
    {
        m_spin[i] += axis[i] / length * 6.5f * strength;
    }
    // Squash on the snap, the straps lurch a beat behind.
    m_squash.velocity -= 3.2f * strength;
    m_straps[0].velocity += 4.5f * strength;
    m_straps[1].velocity -= 4.0f * strength;
}

void BootScreen::UpdatePose() noexcept
{
    const f32 t = static_cast<f32>(m_time);
    m_pose = IconPose();
    // Entrance pop, then breathing; calmer once it has settled.
    const f32 pop = 0.35f + 0.65f * widgets::EaseOutBack(widgets::Saturate01(t / kPopSeconds));
    const f32 breath = 1.0f + (IsSettled() ? 0.012f : 0.035f) * std::sin(t * 3.1f);
    m_pose.scale = pop * breath;
    m_pose.squash = std::clamp(1.0f + 0.2f * m_squash.value, 0.75f, 1.25f);
    m_pose.bandReach = 1.0f + 0.8f * (1.0f - widgets::EaseOutCubic(widgets::Saturate01(t / kStrapInSeconds)));
    m_pose.bandOrbit[0] = 0.32f * m_straps[0].value;
    m_pose.bandOrbit[1] = 0.32f * m_straps[1].value;
    for (int i = 0; i < 4; ++i)
    {
        m_pose.orientation[i] = m_orientation[i];
    }
    m_modelDirty = true;
}

void BootScreen::Tick(f64 deltaSeconds, RenderBootStage stage) noexcept
{
    const f32 dt = std::min(static_cast<f32>(deltaSeconds), 0.05f);
    m_time += deltaSeconds;
    if (stage != m_stage)
    {
        m_stage = stage;
        m_stageSince = m_time;
    }
    const usize done = StepsDone();
    for (usize i = 0; i < done; ++i)
    {
        if (m_doneAt[i] < 0.0)
        {
            m_doneAt[i] = m_time;
            if (m_settleAt < 0.0)
            {
                Flick(1.4f);  // each finished stage: a bigger whip
            }
        }
    }
    if (IsTerminal() && m_finishedAt < 0.0)
    {
        m_finishedAt = m_time;
    }
    const f32 t = static_cast<f32>(m_time);

    if (m_finishedAt >= 0.0 && m_settleAt < 0.0 && m_time >= 1.0)
    {
        m_settleAt = m_time;
    }
    if (m_settleAt < 0.0)
    {
        // Alive: a cruising spin whose axis drifts, with flicks now and then
        // that whip it round fast and fade back to the cruise.
        if (m_time >= m_nextFlick)
        {
            Flick(1.0f);
            m_nextFlick = m_time + 0.85 + 1.0 * static_cast<f64>(Hash01(m_flicks * 13u + 9u));
        }
        const f32 cruise[3] = {0.7f * std::sin(t * 0.7f), 2.4f + 0.9f * std::sin(t * 1.3f), 0.55f * std::cos(t * 0.9f)};
        const f32 follow = 1.0f - std::exp(-1.4f * dt);
        for (int i = 0; i < 3; ++i)
        {
            m_spin[i] += (cruise[i] - m_spin[i]) * follow;
        }
    }
    else
    {
        // Wind down and swing into the icon's pose (the identity), taking the
        // short way round.
        const f32 brake = std::exp(-5.0f * dt);
        for (f32& w : m_spin)
        {
            w *= brake;
        }
        const f32 sign = m_orientation[0] < 0.0f ? -1.0f : 1.0f;
        const f32 approach = 1.0f - std::exp(-4.2f * dt);
        const f32 identity[4] = {sign, 0.0f, 0.0f, 0.0f};
        for (int i = 0; i < 4; ++i)
        {
            m_orientation[i] += (identity[i] - m_orientation[i]) * approach;
        }
        NormalizeQuaternion(m_orientation);
    }

    // Integrate the spin: dq = 0.5 * (0, w) * q.
    const f32 w0 = m_orientation[0];
    const f32 x0 = m_orientation[1];
    const f32 y0 = m_orientation[2];
    const f32 z0 = m_orientation[3];
    const f32 wx = m_spin[0];
    const f32 wy = m_spin[1];
    const f32 wz = m_spin[2];
    m_orientation[0] += 0.5f * dt * (-wx * x0 - wy * y0 - wz * z0);
    m_orientation[1] += 0.5f * dt * (wx * w0 + wy * z0 - wz * y0);
    m_orientation[2] += 0.5f * dt * (wy * w0 + wz * x0 - wx * z0);
    m_orientation[3] += 0.5f * dt * (wz * w0 + wx * y0 - wy * x0);
    NormalizeQuaternion(m_orientation);

    m_squash.Step(dt, 150.0f, 9.0f);
    m_straps[0].Step(dt, 95.0f, 6.5f);
    m_straps[1].Step(dt, 80.0f, 6.0f);

    if (m_settleAt >= 0.0 && m_settledAt < 0.0)
    {
        const f32 angle = 2.0f * std::acos(std::min(1.0f, std::fabs(m_orientation[0])));
        const f32 spin = std::sqrt(m_spin[0] * m_spin[0] + m_spin[1] * m_spin[1] + m_spin[2] * m_spin[2]);
        const f32 springs = std::fabs(m_squash.value) + std::fabs(m_straps[0].value) + std::fabs(m_straps[1].value);
        if (angle < 0.004f && spin < 0.05f && springs < 0.02f)
        {
            m_settledAt = m_time;
            m_orientation[0] = 1.0f;
            m_orientation[1] = m_orientation[2] = m_orientation[3] = 0.0f;
        }
    }
    UpdatePose();

    const f32 target = TargetProgress();
    m_progress = std::max(m_progress, widgets::Approach(m_progress, target, deltaSeconds, 7.0f));
    if (IsTerminal() && target - m_progress < 0.004f)
    {
        m_progress = target;
    }
}

bool BootScreen::IsComplete() const noexcept
{
    if (m_finishedAt < 0.0 || m_time < kMinimumSeconds || m_progress < 1.0f || m_settledAt < 0.0)
    {
        return false;
    }
    const f64 hold = m_stage == RenderBootStage::Ready ? kReadyHoldSeconds : kFailureHoldSeconds;
    return m_time - m_settledAt >= hold;
}

void BootScreen::PaintSteps(widgets::DrawList& list, const Rect& column, const char* failure) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    widgets::Font& small = m_context.SmallFont();
    const f32 row = m_context.Px(22.0f);
    const f32 radius = m_context.Px(6.0f);
    const f32 stroke = std::max(1.0f, m_context.Px(1.5f));
    const usize done = StepsDone();
    const bool failed = m_stage == RenderBootStage::Failed || m_stage == RenderBootStage::Disabled;

    static const char* const kLabels[kStepCount] = {
        "Loading the Photon renderer plugin",
        "Creating the GPU device",
        "Rendering the first frame",
    };
    for (usize i = 0; i < kStepCount; ++i)
    {
        const Rect line{column.x, column.y + row * static_cast<f32>(i), column.w, row};
        const Vec2 icon{line.x + radius, line.y + line.h * 0.5f};
        const Rect label{line.x + radius * 2.0f + m_context.Px(10.0f), line.y, line.w - radius * 2.0f - m_context.Px(10.0f),
                         line.h};
        const char* text = kLabels[i];
        Color textColor = colors.textDisabled;
        if (i < done)
        {
            // Done: the dot pops in and a tick draws.
            const f32 age = static_cast<f32>(m_time - m_doneAt[i]);
            const f32 pop = widgets::EaseOutBack(widgets::Saturate01(age / 0.35f));
            list.FillCircle(icon, radius * pop, colors.accent);
            if (pop > 0.4f)
            {
                const f32 s = radius * std::min(pop, 1.0f);
                const Vec2 a{icon.x - s * 0.45f, icon.y + s * 0.02f};
                const Vec2 b{icon.x - s * 0.1f, icon.y + s * 0.38f};
                const Vec2 c{icon.x + s * 0.5f, icon.y - s * 0.36f};
                list.Line(a, b, stroke, colors.textOnAccent);
                list.Line(b, c, stroke, colors.textOnAccent);
            }
            textColor = colors.textDim;
        }
        else if (i == done && failed)
        {
            list.FillCircle(icon, radius, kFailureColor);
            const f32 s = radius * 0.4f;
            list.Line(Vec2{icon.x - s, icon.y - s}, Vec2{icon.x + s, icon.y + s}, stroke, Color::Hex(0xFFFFFF));
            list.Line(Vec2{icon.x - s, icon.y + s}, Vec2{icon.x + s, icon.y - s}, stroke, Color::Hex(0xFFFFFF));
            textColor = colors.text;
            if (failure != nullptr && failure[0] != '\0')
            {
                text = failure;
            }
        }
        else if (i == done)
        {
            // Active: a dot circles the ring.
            list.StrokeCircle(icon, radius, stroke, Scaled(colors.textDisabled, 0.7f));
            const f32 spin = static_cast<f32>(m_time) * 5.0f;
            list.FillCircle(Vec2{icon.x + std::cos(spin) * radius, icon.y + std::sin(spin) * radius}, stroke * 1.4f,
                            colors.accent);
            textColor = colors.text;
            // Pipeline compilation makes the first launch on a machine slow;
            // say so once it is clearly taking a while.
            if (m_stage == RenderBootStage::CreatingDevice && m_time - m_stageSince > 2.5)
            {
                text = "Creating the GPU device  \xC2\xB7  the first launch compiles shaders";
            }
        }
        else
        {
            list.StrokeCircle(icon, radius, stroke, Scaled(colors.textDisabled, 0.5f));
        }
        small.DrawTextInRect(list, label, text, textColor);
    }
}

void BootScreen::Paint(widgets::DrawList& list, const Rect& bounds, const char* footer, const char* failure,
                       f32 fade) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    const f32 t = static_cast<f32>(m_time);
    list.PushOpacity(fade);
    list.FillVerticalGradient(bounds, colors.topBar, colors.windowGap);

    // The mark sits a little above centre; on exit it zooms toward the viewer.
    const f32 zoom = 1.0f + (1.0f - fade) * 0.08f;
    const Vec2 center{bounds.x + bounds.w * 0.5f, bounds.y + bounds.h * 0.4f};

    // Soft glow behind the mark, breathing with it. Many faint layers with
    // radii falling off quadratically read as a smooth falloff, not bands.
    const f32 glow = m_context.Px(240.0f) * zoom * (0.85f + 0.15f * m_pose.scale);
    constexpr int kGlowLayers = 14;
    for (int i = 0; i < kGlowLayers; ++i)
    {
        const f32 k = static_cast<f32>(i) / static_cast<f32>(kGlowLayers);
        list.FillCircle(center, glow * (1.0f - k) * (1.0f - 0.35f * k), Scaled(colors.accent, 0.026f));
    }

    // The 3D mark, re-rendered when its pose changed, floating over its shadow.
    const auto size = static_cast<widgets::i32>(std::lround(m_context.Px(kModelSize)));
    if (size > 0 && (m_modelDirty || m_model.Width() != size))
    {
        if (BuildLogoMesh(m_pose, m_mesh) && RenderMesh(m_mesh, size, m_model, m_scratch))
        {
            m_modelDirty = false;
        }
    }
    const f32 bob = std::sin(t * 1.6f);
    const Vec2 modelCenter{center.x, center.y + m_context.Px(4.0f) * bob - m_context.Px(4.0f)};
    FillEllipse(list, Vec2{center.x, center.y + m_context.Px(112.0f) * zoom},
                m_context.Px(72.0f) * zoom * (1.0f + 0.08f * bob) * m_pose.scale, m_context.Px(9.0f) * zoom,
                Scaled(colors.shadow, 0.30f + 0.12f * bob));

    // A ring leaves the mark as each stage finishes.
    for (usize i = 0; i < kStepCount; ++i)
    {
        if (m_doneAt[i] < 0.0)
        {
            continue;
        }
        const f32 age = static_cast<f32>(m_time - m_doneAt[i]) / kRingSeconds;
        if (age < 1.0f)
        {
            const f32 radius = m_context.Px(80.0f) + m_context.Px(90.0f) * widgets::EaseOutCubic(age);
            const f32 fadeOut = (1.0f - age) * (1.0f - age);
            list.StrokeCircle(modelCenter, radius, std::max(1.0f, m_context.Px(1.5f) * (1.0f - age) + 0.5f),
                              Scaled(colors.accent, 0.5f * fadeOut));
        }
    }

    if (m_model.IsValid())
    {
        const f32 drawn = static_cast<f32>(m_model.Width()) * zoom;
        Rect rect{modelCenter.x - drawn * 0.5f, modelCenter.y - drawn * 0.5f, drawn, drawn};
        if (zoom == 1.0f)
        {
            rect.x = std::round(rect.x);
            rect.y = std::round(rect.y);
        }
        list.DrawImage(m_model, rect);
    }

    // Title, stage headline, progress bar, steps.
    const f32 columnWidth = m_context.Px(330.0f);
    const f32 columnX = std::round(center.x - columnWidth * 0.5f);
    f32 y = std::round(center.y + m_context.Px(132.0f));
    m_context.BoldFont().DrawTextInRect(list, Rect{bounds.x, y, bounds.w, m_context.Px(24.0f)}, "Cyber Engine", colors.text,
                                        widgets::TextAlign::Center);
    y += m_context.Px(26.0f);

    widgets::Font& ui = m_context.UiFont();
    const Rect headline{bounds.x, y, bounds.w, m_context.Px(20.0f)};
    if (m_stage == RenderBootStage::Ready)
    {
        ui.DrawTextInRect(list, headline, "Photon is ready", colors.accent, widgets::TextAlign::Center);
    }
    else if (m_stage == RenderBootStage::Failed)
    {
        ui.DrawTextInRect(list, headline, "Photon could not start", kFailureColor, widgets::TextAlign::Center);
    }
    else if (m_stage == RenderBootStage::Disabled)
    {
        ui.DrawTextInRect(list, headline, "Real-time rendering is off", colors.textDim, widgets::TextAlign::Center);
    }
    else
    {
        // Animated ellipsis, laid out from a fixed left edge so the words do not shift.
        static const char* const kDots[] = {"Initializing Photon", "Initializing Photon.", "Initializing Photon..",
                                            "Initializing Photon..."};
        const f32 width = ui.MeasureText(kDots[3]);
        const auto frame = static_cast<int>(t * 2.5f) % 4;
        ui.DrawTextInRect(list, Rect{std::round(center.x - width * 0.5f), y, width + m_context.Px(4.0f), headline.h},
                          kDots[frame], colors.textDim);
    }
    y += m_context.Px(32.0f);

    // Progress bar with a travelling sheen.
    const f32 barHeight = std::max(2.0f, std::round(m_context.Px(4.0f)));
    const Rect track{columnX, y, columnWidth, barHeight};
    const widgets::CornerRadii round = widgets::CornerRadii::All(barHeight * 0.5f);
    list.FillRoundRect(track, round, colors.fieldBackground);
    const Rect fill{track.x, track.y, std::max(barHeight, track.w * m_progress), track.h};
    const bool failed = m_stage == RenderBootStage::Failed;
    list.FillRoundRect(fill, round, failed ? kFailureColor : colors.accent);
    if (!IsTerminal())
    {
        const f32 sheen = m_context.Px(70.0f);
        const f32 travel = std::fmod(t / 1.4f, 1.0f);
        list.PushClip(fill);
        list.FillRect(Rect{fill.x - sheen + (fill.w + sheen) * travel, fill.y, sheen, fill.h},
                      Scaled(Color::Hex(0xFFFFFF), 0.35f));
        list.PopClip();
    }
    y += m_context.Px(24.0f);

    PaintSteps(list, Rect{columnX, y, columnWidth, m_context.Px(22.0f) * kStepCount}, failure);

    if (footer != nullptr)
    {
        m_context.SmallFont().DrawTextInRect(
            list, Rect{bounds.x, bounds.Bottom() - m_context.Px(40.0f), bounds.w, m_context.Px(20.0f)}, footer,
            colors.textDisabled, widgets::TextAlign::Center);
    }
    list.PopOpacity();
}

}  // namespace cyber::editor
