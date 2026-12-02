#pragma once

#include <cyber/application/types.h>
#include <cyber/core/error.h>
#include <cyber/core/result.h>
#include <cyber/memory/allocator.h>

namespace cyber::application
{

class ApplicationImpl;

struct ApplicationDesc
{
    const char* name = "Cyber Engine";
};

// Process-wide application state: DPI awareness, the native window class, and
// the message pump. Exactly one Application may exist at a time; it must
// outlive every NativeWindow created from it. Move-only.
class Application
{
public:
    Application() noexcept = default;
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&& other) noexcept;
    Application& operator=(Application&& other) noexcept;

    // Fails with AlreadyExists when another Application is alive, and with
    // Unsupported on platforms without a window backend.
    [[nodiscard]] static core::Result<Application, core::Error>
    Create(const ApplicationDesc& desc, memory::Allocator& allocator) noexcept;

    // Dispatches every pending OS message without blocking.
    void PumpMessages() noexcept;

    // Blocks until an OS message arrives or `timeoutSeconds` elapses, then
    // dispatches all pending messages. A negative timeout waits indefinitely.
    void WaitMessages(f64 timeoutSeconds) noexcept;

    // Wakes a WaitMessages call from any thread.
    void Wake() noexcept;

    // User settings reported by the OS.
    [[nodiscard]] f64 DoubleClickSeconds() const noexcept;
    [[nodiscard]] f32 DoubleClickDistance() const noexcept;
    // Zero means the caret should not blink.
    [[nodiscard]] f64 CaretBlinkSeconds() const noexcept;
    [[nodiscard]] f64 DisplayRefreshHz() const noexcept;

    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_impl != nullptr;
    }

    [[nodiscard]] ApplicationImpl* Impl() const noexcept
    {
        return m_impl;
    }

private:
    explicit Application(ApplicationImpl* impl) noexcept : m_impl(impl) {}

    ApplicationImpl* m_impl = nullptr;
};

}  // namespace cyber::application
