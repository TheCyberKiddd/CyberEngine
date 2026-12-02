#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/string_view.h>

namespace cyber::scripting
{

using cyber::core::f32;
using cyber::core::f64;
using cyber::core::u32;
using cyber::core::u64;
using cyber::core::u8;
using cyber::core::usize;

enum class FlowLogLevel : u8
{
    Info = 0,
    Warning = 1,
    Error = 2,
};

// What a running Flow can ask of the game (ADR 0022). The game implements it
// (Phase 4: the player and the world); Flows reach the engine through nothing
// else. Objects are the level's object ids. Vectors are engine space: +X
// right, +Y forward, +Z up, metres; angles are degrees.
//
// Every function has a harmless default, so a host implements only what it
// supports.
class FlowHost
{
public:
    virtual ~FlowHost() = default;

    // print() output and errors in Flows (file:line: message).
    virtual void Log(FlowLogLevel level, memory::StringView text) noexcept
    {
        (void)level;
        (void)text;
    }

    virtual bool Position(u64 object, f32 out[3]) noexcept
    {
        (void)object;
        out[0] = out[1] = out[2] = 0.0f;
        return false;
    }
    virtual void SetPosition(u64 object, const f32 position[3]) noexcept
    {
        (void)object;
        (void)position;
    }
    virtual bool Rotation(u64 object, f32 outDegrees[3]) noexcept
    {
        (void)object;
        outDegrees[0] = outDegrees[1] = outDegrees[2] = 0.0f;
        return false;
    }
    virtual void SetRotation(u64 object, const f32 degrees[3]) noexcept
    {
        (void)object;
        (void)degrees;
    }
    // Moves at `velocity` (metres per second) for this frame, colliding:
    // the host applies the frame time.
    virtual void Move(u64 object, const f32 velocity[3]) noexcept
    {
        (void)object;
        (void)velocity;
    }
    virtual void Jump(u64 object, f32 height) noexcept
    {
        (void)object;
        (void)height;
    }
    [[nodiscard]] virtual bool OnGround(u64 object) noexcept
    {
        (void)object;
        return false;
    }
    // The object's heading flat on the ground, and its right (length 1).
    virtual void Forward(u64 object, f32 out[3]) noexcept
    {
        (void)object;
        out[0] = 0.0f;
        out[1] = 1.0f;
        out[2] = 0.0f;
    }
    virtual void Right(u64 object, f32 out[3]) noexcept
    {
        (void)object;
        out[0] = 1.0f;
        out[1] = 0.0f;
        out[2] = 0.0f;
    }
    // Turns the object's view by yaw (left/right) and pitch (up/down).
    virtual void Look(u64 object, f32 yawDegrees, f32 pitchDegrees) noexcept
    {
        (void)object;
        (void)yawDegrees;
        (void)pitchDegrees;
    }
    // Where the view points, up and down included (length 1).
    virtual void LookDirection(u64 object, f32 out[3]) noexcept
    {
        Forward(object, out);
    }

    // Keys by name, as Flows write them: "W", "Space", "Left Shift".
    [[nodiscard]] virtual bool KeyDown(memory::StringView key) noexcept
    {
        (void)key;
        return false;
    }
    virtual void MouseDelta(f32 out[2]) noexcept
    {
        out[0] = out[1] = 0.0f;
    }
    [[nodiscard]] virtual f64 DeltaTime() noexcept
    {
        return 0.0;
    }
    [[nodiscard]] virtual f64 Time() noexcept
    {
        return 0.0;
    }
};

}  // namespace cyber::scripting
