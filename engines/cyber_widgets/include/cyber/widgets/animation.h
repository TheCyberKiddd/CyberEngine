#pragma once

#include <cyber/widgets/types.h>

#include <cmath>

namespace cyber::widgets
{

// Motion primitives shared by every animated control. All animation is
// frame-rate independent: values move toward targets as a function of elapsed
// time, never of frame count.

// Moves `current` toward `target` by exponential smoothing. `rate` is how
// quickly the gap closes (higher is snappier); about 4.6/rate seconds to
// cover 99% of the distance.
[[nodiscard]] inline f32 Approach(f32 current, f32 target, f64 deltaSeconds, f32 rate) noexcept
{
    const f32 k = 1.0f - std::exp(-rate * static_cast<f32>(deltaSeconds));
    const f32 next = current + (target - current) * k;
    return std::fabs(target - next) < 0.0005f ? target : next;
}

// Moves `current` toward `target` at a constant speed (units per second).
[[nodiscard]] inline f32 MoveToward(f32 current, f32 target, f64 deltaSeconds, f32 speed) noexcept
{
    const f32 step = speed * static_cast<f32>(deltaSeconds);
    if (current < target)
    {
        return current + step >= target ? target : current + step;
    }
    return current - step <= target ? target : current - step;
}

[[nodiscard]] inline f32 Saturate01(f32 t) noexcept
{
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

[[nodiscard]] inline f32 EaseOutCubic(f32 t) noexcept
{
    const f32 u = 1.0f - Saturate01(t);
    return 1.0f - u * u * u;
}

[[nodiscard]] inline f32 EaseInOutCubic(f32 t) noexcept
{
    t = Saturate01(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

// Overshoots slightly before settling: playful, used sparingly (checkmarks).
[[nodiscard]] inline f32 EaseOutBack(f32 t) noexcept
{
    t = Saturate01(t);
    constexpr f32 c1 = 1.70158f;
    constexpr f32 c3 = c1 + 1.0f;
    const f32 u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

[[nodiscard]] inline f32 Lerp(f32 a, f32 b, f32 t) noexcept
{
    return a + (b - a) * t;
}

// A value that eases toward a target. Tick returns true while it moves.
struct Smoothed
{
    f32 value = 0.0f;
    f32 target = 0.0f;

    void Snap(f32 v) noexcept
    {
        value = v;
        target = v;
    }

    [[nodiscard]] bool Moving() const noexcept
    {
        return value != target;
    }

    bool Tick(f64 deltaSeconds, f32 rate) noexcept
    {
        value = Approach(value, target, deltaSeconds, rate);
        return value != target;
    }
};

// A 0..1 progress value advanced over a fixed duration, read through an
// easing function. Tick returns true while it runs.
struct Timeline
{
    f32 progress = 1.0f;
    f32 duration = 0.25f;

    void Start(f32 seconds) noexcept
    {
        duration = seconds > 0.0f ? seconds : 0.001f;
        progress = 0.0f;
    }

    [[nodiscard]] bool Running() const noexcept
    {
        return progress < 1.0f;
    }

    bool Tick(f64 deltaSeconds) noexcept
    {
        progress = MoveToward(progress, 1.0f, deltaSeconds, 1.0f / duration);
        return progress < 1.0f;
    }
};

}  // namespace cyber::widgets
