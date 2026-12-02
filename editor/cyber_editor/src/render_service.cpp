#include "render_service.h"

#include <cyber/application/paths.h>
#include <cyber/core/log.h>

#include <cstdio>
#include <utility>

#ifndef CYBER_EDITOR_RENDERER_PLUGIN
#define CYBER_EDITOR_RENDERER_PLUGIN ""
#endif

namespace cyber::editor
{

RenderService::RenderService(memory::Allocator& allocator, bool enabled) noexcept
    : m_allocator(&allocator), m_view(allocator), m_enabled(enabled)
{
    if (!m_enabled)
    {
        m_message = "Real-time rendering is turned off";
    }
}

RenderService::~RenderService()
{
    // Join the render thread while the renderer it calls is still loaded.
    m_view.Stop();
}

render_bridge::Renderer* RenderService::Acquire() noexcept
{
    if (m_renderer.IsValid())
    {
        return &m_renderer;
    }
    if (!m_enabled || m_attempted)
    {
        return nullptr;
    }
    m_attempted = true;

    constexpr const char* kPluginName = CYBER_EDITOR_RENDERER_PLUGIN;
    if (kPluginName[0] == '\0')
    {
        m_message = "This build has no renderer plugin";
        return nullptr;
    }
    char directory[1024];
    char path[1200];
    if (!application::ExecutableDirectory(directory, sizeof(directory)) ||
        std::snprintf(path, sizeof(path), "%s/%s", directory, kPluginName) >= static_cast<int>(sizeof(path)))
    {
        m_message = "The renderer plugin path is too long";
        return nullptr;
    }
    auto loaded = render_bridge::Renderer::Load(path, *m_allocator);
    if (loaded.IsError())
    {
        m_message = loaded.Error().message;
        CG_LOG(Warning, Core, "renderer: %s (%s)", m_message, path);
        return nullptr;
    }
    m_renderer = std::move(loaded.Value());
    CG_LOG(Info, Core, "renderer: %s loaded", m_renderer.Name());
    return &m_renderer;
}

bool RenderService::StartView(u32 width, u32 height, render_bridge::Quality quality) noexcept
{
    if (m_view.IsStarted())
    {
        return true;
    }
    if (m_viewFailed)
    {
        return false;
    }
    render_bridge::Renderer* renderer = Acquire();
    if (renderer == nullptr)
    {
        return false;
    }
    // The render thread creates the device; a cold start compiles the GPU
    // pipelines there while the editor stays responsive.
    const auto started = m_view.Start(*renderer, width < 16 ? 16 : width, height < 16 ? 16 : height, quality,
                                      nullptr, nullptr);
    if (started.IsError())
    {
        m_message = started.Error().message;
        m_viewFailed = true;
        CG_LOG(Warning, Core, "viewport: %s", m_message);
        return false;
    }
    return true;
}

bool RenderService::Claim(const void* owner) noexcept
{
    if (owner == m_owner)
    {
        return false;
    }
    m_owner = owner;
    return true;
}

void RenderService::Release(const void* owner) noexcept
{
    if (owner == nullptr || owner == m_owner)
    {
        m_owner = nullptr;
    }
}

void RenderService::NoteViewFailed() noexcept
{
    if (m_viewFailed)
    {
        return;
    }
    m_viewFailed = true;
    m_message = m_view.FailureMessage();
    CG_LOG(Warning, Core, "viewport: %s", m_message);
    m_view.Stop();
}

RenderBootStage RenderService::BootStage() const noexcept
{
    if (!m_enabled)
    {
        return RenderBootStage::Disabled;
    }
    if (m_viewFailed || (m_attempted && !m_renderer.IsValid()))
    {
        return RenderBootStage::Failed;
    }
    if (!m_view.IsStarted())
    {
        return RenderBootStage::LoadingPlugin;
    }
    switch (m_view.State())
    {
    case render_bridge::AsyncViewportState::Starting:
        return RenderBootStage::CreatingDevice;
    case render_bridge::AsyncViewportState::Failed:
        return RenderBootStage::Failed;
    case render_bridge::AsyncViewportState::Running:
        break;
    }
    return m_frameDelivered ? RenderBootStage::Ready : RenderBootStage::FirstFrame;
}

const char* RenderService::StatusText() const noexcept
{
    switch (BootStage())
    {
    case RenderBootStage::LoadingPlugin:
    case RenderBootStage::CreatingDevice:
    case RenderBootStage::FirstFrame:
        return "Renderer starting";
    case RenderBootStage::Ready:
        return "Photon path tracer";
    case RenderBootStage::Failed:
    case RenderBootStage::Disabled:
        break;
    }
    return "Renderer unavailable";
}

}  // namespace cyber::editor
