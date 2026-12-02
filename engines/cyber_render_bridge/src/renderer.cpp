#include <cyber/plugin_host/renderer_plugin.h>
#include <cyber/render_bridge/conversion.h>
#include <cyber/render_bridge/renderer.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <new>
#include <utility>

#include <cybergraphics/api.h>

namespace cyber::render_bridge
{
namespace
{

using core::Error;
using core::ErrorCode;

constexpr cg_uint64 kRequiredCapabilities =
    CG_CAPABILITY_SCENE_RENDERING | CG_CAPABILITY_SCREENSHOT | CG_CAPABILITY_RESIZE | CG_CAPABILITY_PBR_MATERIALS |
    CG_CAPABILITY_ANALYTIC_SHAPES | CG_CAPABILITY_ENVIRONMENT | CG_CAPABILITY_HEADLESS | CG_CAPABILITY_PROGRESSIVE;

constexpr f32 kDegreesToRadians = 0.017453292519943295f;

template <typename T>
T Initialized() noexcept
{
    T value{};
    value.size = static_cast<cg_uint32>(sizeof(T));
    value.version = CG_STRUCT_VERSION_1;
    return value;
}

core::Status<Error> Failure(ErrorCode code, const char* message) noexcept
{
    return core::Status<Error>::Err(Error{code, message});
}

cg_pbr_material_desc ToDesc(const Material& material) noexcept
{
    auto desc = Initialized<cg_pbr_material_desc>();
    for (int i = 0; i < 3; ++i)
    {
        desc.base_color[i] = material.baseColor[i];
        desc.emission[i] = material.emissionColor[i] * material.emissionStrength;
        desc.pattern_color[i] = material.patternColor[i];
    }
    desc.roughness = material.roughness;
    desc.metallic = material.metallic;
    desc.transmission = material.transmission;
    desc.ior = material.ior;
    desc.specular = material.specular;
    desc.pattern = static_cast<cg_uint32>(material.pattern);
    desc.pattern_scale = material.patternScale;
    return desc;
}

cg_uint32 InstanceFlags(SelectionState selection) noexcept
{
    switch (selection)
    {
    case SelectionState::Active:
        return CG_INSTANCE_FLAG_SELECTED | CG_INSTANCE_FLAG_ACTIVE;
    case SelectionState::Selected:
        return CG_INSTANCE_FLAG_SELECTED;
    case SelectionState::None:
        break;
    }
    return 0;
}

}  // namespace

// ---------------------------------------------------------------------------
// Renderer
// ---------------------------------------------------------------------------

class RendererImpl
{
public:
    memory::Allocator* allocator = nullptr;
    plugin_host::RendererPlugin plugin;
};

Renderer::~Renderer()
{
    if (m_impl != nullptr)
    {
        memory::Allocator* allocator = m_impl->allocator;
        m_impl->~RendererImpl();
        allocator->Deallocate(m_impl);
        m_impl = nullptr;
    }
}

Renderer::Renderer(Renderer&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

Renderer& Renderer::operator=(Renderer&& other) noexcept
{
    if (this != &other)
    {
        this->~Renderer();
        m_impl = other.m_impl;
        other.m_impl = nullptr;
    }
    return *this;
}

core::Result<Renderer, Error> Renderer::Load(const char* path, memory::Allocator& allocator) noexcept
{
    using ResultType = core::Result<Renderer, Error>;
    auto loaded = plugin_host::RendererPlugin::Load(path, kRequiredCapabilities);
    if (!loaded)
    {
        return ResultType::Err(loaded.Error());
    }
    // The host verified the original table; the appended entries are this
    // bridge's to check.
    const cg_plugin_api& api = loaded.Value().Api();
    constexpr usize kNeeded = offsetof(cg_plugin_api, get_frame_info) + sizeof(api.get_frame_info);
    if (api.size < kNeeded || api.capture_screenshot == nullptr || api.create_shape_mesh == nullptr ||
        api.create_pbr_material == nullptr || api.update_pbr_material == nullptr || api.set_environment == nullptr ||
        api.set_render_settings == nullptr || api.get_frame_info == nullptr)
    {
        return ResultType::Err(Error{ErrorCode::Unsupported, "renderer plugin lacks the path tracing entries"});
    }

    void* memory = allocator.Allocate(sizeof(RendererImpl), alignof(RendererImpl));
    if (memory == nullptr)
    {
        return ResultType::Err(Error{ErrorCode::Internal, "out of memory loading the renderer"});
    }
    auto* impl = new (memory) RendererImpl();
    impl->allocator = &allocator;
    impl->plugin = std::move(loaded.Value());
    return ResultType::Ok(Renderer(impl));
}

const char* Renderer::Name() const noexcept
{
    if (m_impl == nullptr || m_impl->plugin.Info().name == nullptr)
    {
        return "";
    }
    return m_impl->plugin.Info().name;
}

// ---------------------------------------------------------------------------
// Viewport
// ---------------------------------------------------------------------------

class ViewportImpl
{
public:
    struct Slot
    {
        cg_instance instance = nullptr;
        cg_material material = nullptr;
        Shape shape = Shape::Sphere;
        u32 generation = 0;
        bool alive = false;
    };

    explicit ViewportImpl(memory::Allocator& allocatorRef) noexcept
        : allocator(&allocatorRef), slots(allocatorRef), freeSlots(allocatorRef), lineScratch(allocatorRef)
    {
    }

    ~ViewportImpl()
    {
        if (api == nullptr || device == nullptr)
        {
            return;
        }
        if (view != nullptr)
        {
            (void)api->destroy_view(scene, view);
        }
        for (usize i = 0; i < slots.Size(); ++i)
        {
            DestroySlot(slots[i]);
        }
        for (cg_mesh& mesh : shapes)
        {
            if (mesh != nullptr)
            {
                (void)api->destroy_mesh(device, mesh);
                mesh = nullptr;
            }
        }
        if (scene != nullptr)
        {
            (void)api->destroy_scene(device, scene);
        }
        (void)api->destroy_device(device);
    }

    void DestroySlot(Slot& slot) noexcept
    {
        if (slot.instance != nullptr)
        {
            (void)api->destroy_instance(scene, slot.instance);
            slot.instance = nullptr;
        }
        if (slot.material != nullptr)
        {
            (void)api->destroy_material(device, slot.material);
            slot.material = nullptr;
        }
        slot.alive = false;
    }

    static void CG_CALL OnMessage(void* user, cg_result result, const char* message) noexcept
    {
        auto* self = static_cast<ViewportImpl*>(user);
        std::snprintf(self->message, sizeof(self->message), "%s (code %d)", message != nullptr ? message : "renderer error",
                      static_cast<int>(result));
    }

    cg_mesh ShapeMesh(Shape shape) noexcept
    {
        const auto index = static_cast<usize>(shape);
        if (index >= 4)
        {
            return nullptr;
        }
        if (shapes[index] == nullptr)
        {
            auto desc = Initialized<cg_shape_desc>();
            desc.shape = static_cast<cg_uint32>(shape);
            if (api->create_shape_mesh(device, &desc, &shapes[index]) != CG_SUCCESS)
            {
                shapes[index] = nullptr;
            }
        }
        return shapes[index];
    }

    Slot* Resolve(ObjectId id) noexcept
    {
        if (!id.IsValid() || id.index >= slots.Size())
        {
            return nullptr;
        }
        Slot& slot = slots[id.index];
        return slot.alive && slot.generation == id.generation ? &slot : nullptr;
    }

    core::Status<Error> ApplySettings() noexcept
    {
        static_assert(static_cast<cg_uint32>(Quality::Low) == CG_QUALITY_LOW &&
                          static_cast<cg_uint32>(Quality::Cinematic) == CG_QUALITY_CINEMATIC &&
                          static_cast<cg_uint32>(Quality::Auto) == CG_QUALITY_AUTO,
                      "Quality mirrors CG_QUALITY_*");
        auto settings = Initialized<cg_render_settings>();
        settings.quality = static_cast<cg_uint32>(quality);
        settings.max_bounces = 0;
        settings.exposure_ev = exposure;
        settings.time_seconds = 0.0f;
        settings.navigation_lighting_scale = 0.0f;
        settings.frame_budget_ms = frameBudget;
        if (overlays)
        {
            for (int i = 0; i < 3; ++i)
            {
                settings.selection_color[i] = overlayStyle.selectedColor[i];
                settings.active_color[i] = overlayStyle.activeColor[i];
            }
            settings.outline_width_px = overlayStyle.outlineWidthPixels;
            settings.hidden_line_opacity = overlayStyle.hiddenLineOpacity;
            settings.debug_line_width_px = overlayStyle.lineWidthPixels;
        }
        if (api->set_render_settings(device, &settings) == CG_SUCCESS)
        {
            return core::Status<Error>::Ok();
        }
        // A renderer without automatic quality: a fixed tier instead.
        if (quality == Quality::Auto)
        {
            settings.quality = static_cast<cg_uint32>(Quality::High);
            if (api->set_render_settings(device, &settings) == CG_SUCCESS)
            {
                return core::Status<Error>::Ok();
            }
        }
        return Failure(ErrorCode::Internal, "renderer refused the render settings");
    }

    void UpdateView() noexcept
    {
        auto desc = Initialized<cg_view_desc>();
        ViewMatrix(camera, desc.view);
        ProjectionMatrix(camera, static_cast<f32>(width) / static_cast<f32>(height), desc.projection);
        desc.viewport[2] = static_cast<f32>(width);
        desc.viewport[3] = static_cast<f32>(height);
        desc.clear_color[3] = 1.0f;
        if (view == nullptr)
        {
            (void)api->create_view(scene, &desc, &view);
        }
        else
        {
            (void)api->update_view(view, &desc);
        }
        cameraDirty = false;
    }

    memory::Allocator* allocator;
    const cg_plugin_api* api = nullptr;
    cg_device device = nullptr;
    cg_scene scene = nullptr;
    cg_view view = nullptr;
    cg_mesh shapes[4]{};
    memory::DynamicArray<Slot> slots;
    memory::DynamicArray<u32> freeSlots;
    Camera camera{};
    bool cameraDirty = true;
    bool pending = false;
    u64 submitted = 0;  // frames submitted to the device (its frame numbers)
    u32 width = 0;
    u32 height = 0;
    Quality quality = Quality::Medium;
    f32 exposure = 0.0f;
    f32 frameBudget = 0.0f;  // GPU milliseconds for dynamic resolution; 0 = fixed resolution
    const void* presentWindow = nullptr;  // attached present target, or nullptr (read-back)
    // Editor overlays (engine ADR 0018).
    bool overlays = false;  // the renderer draws selection outlines and debug lines
    OverlayStyle overlayStyle{};
    memory::DynamicArray<cg_debug_line> lineScratch;
    char message[256] = {};
};

Viewport::~Viewport()
{
    if (m_impl != nullptr)
    {
        memory::Allocator* allocator = m_impl->allocator;
        m_impl->~ViewportImpl();
        allocator->Deallocate(m_impl);
        m_impl = nullptr;
    }
}

Viewport::Viewport(Viewport&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

Viewport& Viewport::operator=(Viewport&& other) noexcept
{
    if (this != &other)
    {
        this->~Viewport();
        m_impl = other.m_impl;
        other.m_impl = nullptr;
    }
    return *this;
}

core::Result<Viewport, Error> Viewport::Create(Renderer& renderer, u32 width, u32 height,
                                               memory::Allocator& allocator) noexcept
{
    using ResultType = core::Result<Viewport, Error>;
    if (!renderer.IsValid() || width < 16 || height < 16)
    {
        return ResultType::Err(Error{ErrorCode::InvalidArgument, "viewport needs a renderer and a size of 16 or more"});
    }
    void* memory = allocator.Allocate(sizeof(ViewportImpl), alignof(ViewportImpl));
    if (memory == nullptr)
    {
        return ResultType::Err(Error{ErrorCode::Internal, "out of memory creating a viewport"});
    }
    auto* impl = new (memory) ViewportImpl(allocator);
    Viewport viewport(impl);
    impl->api = &renderer.Impl()->plugin.Api();
    constexpr cg_uint64 kOverlayCapabilities = CG_CAPABILITY_DEBUG_LINES | CG_CAPABILITY_SELECTION_OUTLINE;
    impl->overlays = (renderer.Impl()->plugin.Info().capabilities & kOverlayCapabilities) == kOverlayCapabilities &&
                     impl->api->draw_debug_lines != nullptr;
    impl->width = width;
    impl->height = height;

    auto deviceDesc = Initialized<cg_device_desc>();
    deviceDesc.width = width;
    deviceDesc.height = height;
    deviceDesc.error_callback = &ViewportImpl::OnMessage;
    deviceDesc.error_user_data = impl;
    deviceDesc.native_window = nullptr;
    const cg_result created = impl->api->create_device(&deviceDesc, &impl->device);
    if (created != CG_SUCCESS)
    {
        impl->device = nullptr;
        return ResultType::Err(Error{created == CG_ERROR_UNSUPPORTED ? ErrorCode::Unsupported : ErrorCode::Internal,
                                     created == CG_ERROR_UNSUPPORTED
                                         ? "no GPU device for the renderer (Direct3D 12 required)"
                                         : "the renderer could not create a device"});
    }
    auto sceneDesc = Initialized<cg_scene_desc>();
    if (impl->api->create_scene(impl->device, &sceneDesc, &impl->scene) != CG_SUCCESS)
    {
        return ResultType::Err(Error{ErrorCode::Internal, "the renderer could not create a scene"});
    }
    if (!impl->ApplySettings())
    {
        return ResultType::Err(Error{ErrorCode::Internal, "the renderer refused the render settings"});
    }
    if (!viewport.SetSun(Sun{}))
    {
        return ResultType::Err(Error{ErrorCode::Internal, "the renderer refused the environment"});
    }
    impl->UpdateView();
    if (impl->view == nullptr)
    {
        return ResultType::Err(Error{ErrorCode::Internal, "the renderer could not create a view"});
    }
    return ResultType::Ok(static_cast<Viewport&&>(viewport));
}

core::Status<Error> Viewport::Resize(u32 width, u32 height) noexcept
{
    if (m_impl == nullptr || width < 16 || height < 16)
    {
        return Failure(ErrorCode::InvalidArgument, "viewport size must be 16 or more");
    }
    if (width == m_impl->width && height == m_impl->height)
    {
        return core::Status<Error>::Ok();
    }
    if (m_impl->api->resize_device(m_impl->device, width, height) != CG_SUCCESS)
    {
        return Failure(ErrorCode::Internal, "the renderer could not resize");
    }
    m_impl->width = width;
    m_impl->height = height;
    m_impl->pending = false;
    m_impl->cameraDirty = true;
    return core::Status<Error>::Ok();
}

u32 Viewport::Width() const noexcept
{
    return m_impl != nullptr ? m_impl->width : 0;
}

u32 Viewport::Height() const noexcept
{
    return m_impl != nullptr ? m_impl->height : 0;
}

core::Result<ObjectId, Error> Viewport::AddObject(Shape shape, const Transform& transform, const Material& material,
                                                  SelectionState selection) noexcept
{
    using ResultType = core::Result<ObjectId, Error>;
    if (m_impl == nullptr)
    {
        return ResultType::Err(Error{ErrorCode::InvalidArgument, "viewport is empty"});
    }
    cg_mesh mesh = m_impl->ShapeMesh(shape);
    if (mesh == nullptr)
    {
        return ResultType::Err(Error{ErrorCode::Unsupported, "the renderer cannot draw this shape"});
    }
    const cg_pbr_material_desc materialDesc = ToDesc(material);
    cg_material handle = nullptr;
    if (m_impl->api->create_pbr_material(m_impl->device, &materialDesc, &handle) != CG_SUCCESS)
    {
        return ResultType::Err(Error{ErrorCode::InvalidArgument, "the renderer refused the material"});
    }
    auto instanceDesc = Initialized<cg_instance_desc>();
    instanceDesc.mesh = mesh;
    instanceDesc.material = handle;
    InstanceMatrix(transform, instanceDesc.transform);
    instanceDesc.flags = InstanceFlags(selection);
    cg_instance instance = nullptr;
    if (m_impl->api->create_instance(m_impl->scene, &instanceDesc, &instance) != CG_SUCCESS)
    {
        (void)m_impl->api->destroy_material(m_impl->device, handle);
        return ResultType::Err(Error{ErrorCode::InvalidArgument, "the renderer refused the object"});
    }

    u32 index = 0;
    if (!m_impl->freeSlots.Empty())
    {
        index = m_impl->freeSlots.Back();
        m_impl->freeSlots.PopBack();
    }
    else
    {
        if (!m_impl->slots.TryPushBack(ViewportImpl::Slot{}))
        {
            (void)m_impl->api->destroy_instance(m_impl->scene, instance);
            (void)m_impl->api->destroy_material(m_impl->device, handle);
            return ResultType::Err(Error{ErrorCode::Internal, "out of memory adding an object"});
        }
        index = static_cast<u32>(m_impl->slots.Size() - 1);
    }
    ViewportImpl::Slot& slot = m_impl->slots[index];
    slot.instance = instance;
    slot.material = handle;
    slot.shape = shape;
    slot.alive = true;
    slot.generation += 1;
    return ResultType::Ok(ObjectId{index, slot.generation});
}

core::Status<Error> Viewport::UpdateObject(ObjectId id, Shape shape, const Transform& transform,
                                           const Material& material, SelectionState selection) noexcept
{
    if (m_impl == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "viewport is empty");
    }
    ViewportImpl::Slot* slot = m_impl->Resolve(id);
    if (slot == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "stale object id");
    }
    const cg_pbr_material_desc materialDesc = ToDesc(material);
    if (m_impl->api->update_pbr_material(slot->material, &materialDesc) != CG_SUCCESS)
    {
        return Failure(ErrorCode::InvalidArgument, "the renderer refused the material");
    }
    cg_mesh mesh = m_impl->ShapeMesh(shape);
    if (mesh == nullptr)
    {
        return Failure(ErrorCode::Unsupported, "the renderer cannot draw this shape");
    }
    auto instanceDesc = Initialized<cg_instance_desc>();
    instanceDesc.mesh = mesh;
    instanceDesc.material = slot->material;
    InstanceMatrix(transform, instanceDesc.transform);
    instanceDesc.flags = InstanceFlags(selection);
    if (m_impl->api->update_instance(slot->instance, &instanceDesc) != CG_SUCCESS)
    {
        return Failure(ErrorCode::InvalidArgument, "the renderer refused the object");
    }
    slot->shape = shape;
    return core::Status<Error>::Ok();
}

core::Status<Error> Viewport::RemoveObject(ObjectId id) noexcept
{
    if (m_impl == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "viewport is empty");
    }
    ViewportImpl::Slot* slot = m_impl->Resolve(id);
    if (slot == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "stale object id");
    }
    m_impl->DestroySlot(*slot);
    (void)m_impl->freeSlots.TryPushBack(id.index);
    return core::Status<Error>::Ok();
}

void Viewport::RemoveAllObjects() noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    m_impl->freeSlots.Clear();
    for (usize i = 0; i < m_impl->slots.Size(); ++i)
    {
        ViewportImpl::Slot& slot = m_impl->slots[i];
        if (slot.alive)
        {
            m_impl->DestroySlot(slot);
        }
        (void)m_impl->freeSlots.TryPushBack(static_cast<u32>(i));
    }
}

bool Viewport::SupportsOverlays() const noexcept
{
    return m_impl != nullptr && m_impl->overlays;
}

void Viewport::SetOverlayStyle(const OverlayStyle& style) noexcept
{
    if (m_impl == nullptr || !m_impl->overlays)
    {
        return;
    }
    m_impl->overlayStyle = style;
    (void)m_impl->ApplySettings();
}

core::Status<Error> Viewport::SetDebugLines(const DebugLine* lines, usize count) noexcept
{
    if (m_impl == nullptr || (count > 0 && lines == nullptr))
    {
        return Failure(ErrorCode::InvalidArgument, "no viewport or no lines");
    }
    if (!m_impl->overlays)
    {
        return Failure(ErrorCode::Unsupported, "the renderer cannot draw debug lines");
    }
    if (count > 0xFFFFFFFFu || !m_impl->lineScratch.TryResize(count))
    {
        return Failure(ErrorCode::Internal, "out of memory for debug lines");
    }
    for (usize i = 0; i < count; ++i)
    {
        cg_debug_line& out = m_impl->lineScratch[i];
        out = Initialized<cg_debug_line>();
        // Points convert like directions: the axes swap, nothing moves.
        ToRendererVector(lines[i].start, out.start);
        ToRendererVector(lines[i].end, out.end);
        std::memcpy(out.color, lines[i].color, sizeof(out.color));
    }
    const cg_result drawn = m_impl->api->draw_debug_lines(m_impl->scene, m_impl->lineScratch.Data(),
                                                          static_cast<cg_uint32>(count));
    if (drawn == CG_ERROR_LIMIT_EXCEEDED)
    {
        return Failure(ErrorCode::InvalidArgument, "too many debug lines for the renderer");
    }
    if (drawn != CG_SUCCESS)
    {
        return Failure(ErrorCode::InvalidArgument, "the renderer refused the debug lines");
    }
    return core::Status<Error>::Ok();
}

core::Status<Error> Viewport::SetSun(const Sun& sun) noexcept
{
    if (m_impl == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "viewport is empty");
    }
    auto desc = Initialized<cg_environment_desc>();
    ToRendererVector(sun.direction, desc.sun_direction);
    desc.sun_intensity = sun.intensity;
    desc.sun_angular_radius_radians = 0.5f * sun.angularDiameterDegrees * kDegreesToRadians;
    if (m_impl->api->set_environment(m_impl->scene, &desc) != CG_SUCCESS)
    {
        return Failure(ErrorCode::InvalidArgument, "the renderer refused the sun");
    }
    return core::Status<Error>::Ok();
}

void Viewport::SetCamera(const Camera& camera) noexcept
{
    if (m_impl != nullptr)
    {
        m_impl->camera = camera;
        m_impl->cameraDirty = true;
    }
}

core::Status<Error> Viewport::SetQuality(Quality quality) noexcept
{
    if (m_impl == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "viewport is empty");
    }
    if (quality == m_impl->quality)
    {
        return core::Status<Error>::Ok();
    }
    m_impl->quality = quality;
    m_impl->pending = false;
    return m_impl->ApplySettings();
}

Quality Viewport::GetQuality() const noexcept
{
    return m_impl != nullptr ? m_impl->quality : Quality::Medium;
}

void Viewport::SetExposure(f32 ev) noexcept
{
    if (m_impl != nullptr && ev != m_impl->exposure)
    {
        m_impl->exposure = ev;
        (void)m_impl->ApplySettings();
    }
}

void Viewport::SetFrameBudget(f32 milliseconds) noexcept
{
    const f32 clamped = milliseconds > 0.0f ? (milliseconds < 1000.0f ? milliseconds : 1000.0f) : 0.0f;
    if (m_impl != nullptr && clamped != m_impl->frameBudget)
    {
        m_impl->frameBudget = clamped;
        (void)m_impl->ApplySettings();
    }
}

core::Status<Error> Viewport::Submit() noexcept
{
    if (m_impl == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "viewport is empty");
    }
    if (m_impl->cameraDirty)
    {
        m_impl->UpdateView();
    }
    if (m_impl->api->submit_frame(m_impl->device, m_impl->scene, m_impl->view) != CG_SUCCESS)
    {
        return Failure(ErrorCode::Internal, "the renderer failed to submit a frame");
    }
    m_impl->pending = true;
    ++m_impl->submitted;
    return core::Status<Error>::Ok();
}

core::Status<Error> Viewport::ReadLatest(u32* pixels, usize strideInPixels) noexcept
{
    if (m_impl == nullptr || pixels == nullptr || strideInPixels < m_impl->width)
    {
        return Failure(ErrorCode::InvalidArgument, "read-back needs a buffer as wide as the viewport");
    }
    auto image = Initialized<cg_image>();
    image.format = CG_PIXEL_FORMAT_BGRA8_SRGB;
    image.width = m_impl->width;
    image.height = m_impl->height;
    image.row_stride_bytes = static_cast<cg_uint64>(strideInPixels) * 4u;
    image.capacity_bytes = image.row_stride_bytes * m_impl->height;
    image.pixels = pixels;
    const cg_result read = m_impl->api->capture_screenshot(m_impl->device, &image);
    if (read != CG_SUCCESS)
    {
        return Failure(read == CG_ERROR_INVALID_STATE ? ErrorCode::NotFound : ErrorCode::Internal,
                       read == CG_ERROR_INVALID_STATE ? "no frame has been submitted" : "frame read-back failed");
    }
    m_impl->pending = false;
    return core::Status<Error>::Ok();
}

bool Viewport::HasPendingFrame() const noexcept
{
    return m_impl != nullptr && m_impl->pending;
}

bool Viewport::IsFrameReady() const noexcept
{
    if (m_impl == nullptr || !m_impl->pending)
    {
        return true;
    }
    const cg_plugin_api& api = *m_impl->api;
    constexpr usize kNeeded = offsetof(cg_plugin_api, query_frame_status) + sizeof(api.query_frame_status);
    if (api.size < kNeeded || api.query_frame_status == nullptr)
    {
        return true;
    }
    auto status = Initialized<cg_frame_status>();
    return api.query_frame_status(m_impl->device, &status) != CG_SUCCESS || status.latest_ready != 0;
}

bool Viewport::SupportsFrameCapture() const noexcept
{
    if (m_impl == nullptr)
    {
        return false;
    }
    const cg_plugin_api& api = *m_impl->api;
    constexpr usize kNeeded = offsetof(cg_plugin_api, capture_frame) + sizeof(api.capture_frame);
    return api.size >= kNeeded && api.capture_frame != nullptr;
}

u64 Viewport::SubmittedFrames() const noexcept
{
    return m_impl != nullptr ? m_impl->submitted : 0;
}

bool Viewport::IsFrameDone(u64 frame) const noexcept
{
    if (m_impl == nullptr)
    {
        return true;
    }
    const cg_plugin_api& api = *m_impl->api;
    constexpr usize kNeeded = offsetof(cg_plugin_api, query_frame_status) + sizeof(api.query_frame_status);
    if (api.size < kNeeded || api.query_frame_status == nullptr)
    {
        return true;
    }
    auto status = Initialized<cg_frame_status>();
    return api.query_frame_status(m_impl->device, &status) != CG_SUCCESS || status.frames_completed > frame;
}

core::Status<Error> Viewport::ReadFrame(u64 frame, u32* pixels, usize strideInPixels) noexcept
{
    if (!SupportsFrameCapture())
    {
        return Failure(ErrorCode::Unsupported, "the renderer cannot read back a specific frame");
    }
    if (pixels == nullptr || strideInPixels < m_impl->width)
    {
        return Failure(ErrorCode::InvalidArgument, "read-back needs a buffer as wide as the viewport");
    }
    auto image = Initialized<cg_image>();
    image.format = CG_PIXEL_FORMAT_BGRA8_SRGB;
    image.width = m_impl->width;
    image.height = m_impl->height;
    image.row_stride_bytes = static_cast<cg_uint64>(strideInPixels) * 4u;
    image.capacity_bytes = image.row_stride_bytes * m_impl->height;
    image.pixels = pixels;
    const cg_result read = m_impl->api->capture_frame(m_impl->device, frame, &image);
    if (read != CG_SUCCESS)
    {
        return Failure(read == CG_ERROR_INVALID_STATE ? ErrorCode::NotFound : ErrorCode::Internal,
                       read == CG_ERROR_INVALID_STATE ? "the frame is no longer resident" : "frame read-back failed");
    }
    if (frame + 1 == m_impl->submitted)
    {
        m_impl->pending = false;
    }
    return core::Status<Error>::Ok();
}

bool Viewport::SupportsPresentation() const noexcept
{
    if (m_impl == nullptr)
    {
        return false;
    }
    const cg_plugin_api& api = *m_impl->api;
    constexpr usize kNeeded = offsetof(cg_plugin_api, request_frame_capture) + sizeof(api.request_frame_capture);
    return api.size >= kNeeded && api.set_present_target != nullptr && api.wait_for_next_frame != nullptr;
}

core::Status<core::Error> Viewport::SetPresentTarget(const void* window) noexcept
{
    if (m_impl == nullptr)
    {
        return Failure(ErrorCode::InvalidArgument, "viewport is empty");
    }
    if (window == m_impl->presentWindow)
    {
        return core::Status<Error>::Ok();
    }
    if (!SupportsPresentation())
    {
        return Failure(ErrorCode::Unsupported, "the renderer cannot present to a window");
    }
    auto desc = Initialized<cg_present_target_desc>();
    desc.native_window = window;
    desc.width = m_impl->width;
    desc.height = m_impl->height;
    // One frame queued: the lowest latency, as an editor viewport wants.
    desc.max_frame_latency = 1;
    desc.pacing = CG_PRESENT_PACING_DISPLAY;
    if (m_impl->api->set_present_target(m_impl->device, &desc) != CG_SUCCESS)
    {
        // A failed attach leaves the device headless.
        m_impl->presentWindow = nullptr;
        return Failure(ErrorCode::Internal, "the renderer could not present to the window");
    }
    m_impl->presentWindow = window;
    m_impl->pending = false;
    m_impl->cameraDirty = true;
    return core::Status<Error>::Ok();
}

bool Viewport::IsPresenting() const noexcept
{
    return m_impl != nullptr && m_impl->presentWindow != nullptr;
}

void Viewport::WaitForNextFrame(u32 timeoutMilliseconds) noexcept
{
    if (m_impl != nullptr && m_impl->presentWindow != nullptr)
    {
        (void)m_impl->api->wait_for_next_frame(m_impl->device, timeoutMilliseconds);
    }
}

FrameStats Viewport::Stats() const noexcept
{
    FrameStats stats;
    if (m_impl == nullptr)
    {
        return stats;
    }
    auto info = Initialized<cg_frame_info>();
    if (m_impl->api->get_frame_info(m_impl->device, &info) == CG_SUCCESS)
    {
        stats.framesSubmitted = info.frames_submitted;
        stats.accumulatedFrames = info.accumulated_frames;
        stats.converged = info.converged != 0;
        stats.renderWidth = info.render_width;
        stats.renderHeight = info.render_height;
        stats.gpuMilliseconds = info.gpu_milliseconds;
        // Each appended part only when the renderer wrote it.
        if (info.size >= offsetof(cg_frame_info, quality_tier))
        {
            stats.visibilityMilliseconds = info.gpu_visibility_ms;
            stats.lightingMilliseconds = info.gpu_lighting_ms;
            stats.denoiseMilliseconds = info.gpu_denoise_ms;
            stats.postMilliseconds = info.gpu_post_ms;
        }
        if (info.size >= sizeof(cg_frame_info) && info.quality_tier <= CG_QUALITY_CINEMATIC)
        {
            stats.tier = static_cast<Quality>(info.quality_tier);
        }
    }
    return stats;
}

const char* Viewport::LastMessage() const noexcept
{
    return m_impl != nullptr ? m_impl->message : "";
}

}  // namespace cyber::render_bridge
