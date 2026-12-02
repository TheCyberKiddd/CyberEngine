#include <cyber/render_bridge/async_viewport.h>

#include <cyber/platform/thread.h>
#include <cyber/core/log.h>
#include <cyber/platform/time.h>

#include <cstring>
#include <new>
#include <utility>

namespace cyber::render_bridge
{
namespace
{

using core::Error;
using core::ErrorCode;

bool Same3(const f32 (&a)[3], const f32 (&b)[3]) noexcept
{
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

bool SameTransform(const Transform& a, const Transform& b) noexcept
{
    return Same3(a.location, b.location) && Same3(a.rotationDegrees, b.rotationDegrees) && Same3(a.scale, b.scale);
}

bool SameMaterial(const Material& a, const Material& b) noexcept
{
    return Same3(a.baseColor, b.baseColor) && a.roughness == b.roughness && a.metallic == b.metallic &&
           Same3(a.emissionColor, b.emissionColor) && a.emissionStrength == b.emissionStrength &&
           a.transmission == b.transmission && a.ior == b.ior && a.specular == b.specular &&
           a.pattern == b.pattern && a.patternScale == b.patternScale && Same3(a.patternColor, b.patternColor);
}

bool SameItem(const SceneItem& a, const SceneItem& b) noexcept
{
    return a.key == b.key && a.shape == b.shape && SameTransform(a.transform, b.transform) &&
           SameMaterial(a.material, b.material) && a.selection == b.selection;
}

bool SameSun(const Sun& a, const Sun& b) noexcept
{
    return Same3(a.direction, b.direction) && a.intensity == b.intensity &&
           a.angularDiameterDegrees == b.angularDiameterDegrees;
}

bool CopyItems(memory::DynamicArray<SceneItem>& out, const SceneItem* items, usize count) noexcept
{
    if (!out.TryResize(count))
    {
        return false;
    }
    for (usize i = 0; i < count; ++i)
    {
        out[i] = items[i];
    }
    return true;
}

bool CopyLines(memory::DynamicArray<DebugLine>& out, const DebugLine* lines, usize count) noexcept
{
    if (!out.TryResize(count))
    {
        return false;
    }
    for (usize i = 0; i < count; ++i)
    {
        out[i] = lines[i];
    }
    return true;
}

}  // namespace

class AsyncViewportImpl
{
public:
    explicit AsyncViewportImpl(memory::Allocator& allocatorRef) noexcept
        : allocator(&allocatorRef), pendingItems(allocatorRef), pendingLines(allocatorRef), frontPixels(allocatorRef),
          workItems(allocatorRef), workLines(allocatorRef), appliedItems(allocatorRef), appliedLines(allocatorRef),
          ids(allocatorRef), backPixels(allocatorRef)
    {
    }

    static void Entry(void* user) noexcept
    {
        static_cast<AsyncViewportImpl*>(user)->Run();
    }

    void Wake() noexcept
    {
        if (wake != nullptr)
        {
            wake(wakeUser);
        }
    }

    void Fail(const char* message) noexcept
    {
        {
            platform::MutexGuard guard(mutex);
            failure = message;
            state.store(AsyncViewportState::Failed);
            busy.store(false);
        }
        Wake();
    }

    // True when anything the owner described has not been taken yet.
    [[nodiscard]] bool HasPendingLocked() const noexcept
    {
        return sceneDirty || cameraDirty || qualityDirty || exposureDirty || sizeDirty || budgetDirty || presentDirty ||
               styleDirty;
    }

    void Run() noexcept
    {
        platform::Thread::SetCurrentThreadName("Viewport Render");
        u32 width = 0;
        u32 height = 0;
        Quality quality = Quality::Medium;
        {
            platform::MutexGuard guard(mutex);
            width = pendingWidth;
            height = pendingHeight;
            quality = pendingQuality;
            sizeDirty = false;
            qualityDirty = false;
        }
        const platform::Clock creation;
        auto created = Viewport::Create(*renderer, width, height, *allocator);
        CG_LOG(Info, Core, "viewport: renderer device %s in %.2f s", created.IsOk() ? "ready" : "failed",
               creation.Seconds());
        if (created.IsError())
        {
            Fail(created.Error().message);
            return;
        }
        viewport = std::move(created.Value());
        if (viewport.SetQuality(quality).IsError())
        {
            Fail("the renderer refused the quality preset");
            viewport = Viewport{};
            return;
        }
        state.store(AsyncViewportState::Running);
        Wake();

        // Frames in flight, oldest first. With a renderer that can read back a
        // specific frame, two are kept queued so the GPU never waits for the
        // host: while it renders frame n + 1, this thread reads frame n back
        // and records the next one (as Unreal's render thread runs a frame
        // ahead of the GPU). Otherwise one frame at a time.
        const bool pipelined = viewport.SupportsFrameCapture();
        const u32 depth = pipelined ? 2u : 1u;
        u64 queue[2] = {0, 0};
        u32 queued = 0;
        bool refine = true;
        for (;;)
        {
            if (viewport.IsPresenting())
            {
                if (!PresentStep(refine))
                {
                    break;
                }
                queued = 0;  // read-back frames, if any, went with the switch
                continue;
            }
            bool changed = false;
            if (!Gather(queued > 0, refine, changed))
            {
                break;
            }
            bool dropped = false;
            if (!Apply(changed, dropped))
            {
                break;
            }
            if (dropped)
            {
                queued = 0;  // a resize or quality change waited for the GPU and dropped them
            }
            if (changed)
            {
                refine = true;
            }

            // Keep the GPU fed.
            if (refine && queued < depth)
            {
                if (viewport.Submit().IsError())
                {
                    Fail("the renderer failed to submit a frame");
                    break;
                }
                queue[queued++] = viewport.SubmittedFrames() - 1;
                continue;
            }

            if (queued > 0)
            {
                // While the GPU is still on the oldest frame, take any
                // description that arrived meanwhile before committing to the
                // wait, so the next frame starts from the newest one.
                const bool done = pipelined ? viewport.IsFrameDone(queue[0]) : viewport.IsFrameReady();
                if (!done)
                {
                    platform::MutexGuard guard(mutex);
                    if (HasPendingLocked() && !stop)
                    {
                        continue;
                    }
                }
                const u64 frame = queue[0];
                queue[0] = queue[1];
                --queued;
                if (!Collect(frame, pipelined, changed, refine))
                {
                    break;
                }
            }
        }
        viewport = Viewport{};
    }

    // Waits for work, then moves the owner's latest description into the
    // render thread's copies. Returns false when asked to stop.
    bool Gather(bool inFlight, bool refine, bool& changed) noexcept
    {
        platform::MutexGuard guard(mutex);
        while (!stop && !inFlight && !refine && !HasPendingLocked())
        {
            busy.store(false);
            condition.Wait(mutex);
        }
        if (stop)
        {
            return false;
        }
        busy.store(true);
        if (sceneDirty)
        {
            std::swap(workItems, pendingItems);
            workHasSun = pendingHasSun;
            workSun = pendingSun;
            std::swap(workLines, pendingLines);
            sceneDirty = false;
            sceneTaken = true;
        }
        if (cameraDirty)
        {
            workCamera = pendingCamera;
            cameraDirty = false;
            cameraTaken = true;
        }
        if (qualityDirty)
        {
            workQuality = pendingQuality;
            qualityDirty = false;
            qualityTaken = true;
        }
        if (exposureDirty)
        {
            workExposure = pendingExposure;
            exposureDirty = false;
            exposureTaken = true;
        }
        if (styleDirty)
        {
            workStyle = pendingStyle;
            styleDirty = false;
            styleTaken = true;
        }
        if (budgetDirty)
        {
            workBudget = pendingBudget;
            budgetDirty = false;
            budgetTaken = true;
        }
        if (presentDirty)
        {
            workPresentWindow = pendingPresentWindow;
            presentDirty = false;
            presentTaken = true;
        }
        if (sizeDirty)
        {
            workWidth = pendingWidth;
            workHeight = pendingHeight;
            sizeDirty = false;
            sizeTaken = true;
        }
        changed = sceneTaken || cameraTaken || qualityTaken || exposureTaken || sizeTaken || budgetTaken ||
                  presentTaken;
        return true;
    }

    // Applies what Gather took to the device. A resize drops the frame in
    // flight. Returns false on a fatal renderer error.
    bool Apply(bool changed, bool& dropped) noexcept
    {
        if (!changed)
        {
            return true;
        }
        // Unchanged values (a new owner re-sending its state) cost nothing.
        if (sizeTaken && workWidth == viewport.Width() && workHeight == viewport.Height())
        {
            sizeTaken = false;
        }
        if (qualityTaken && workQuality == viewport.GetQuality())
        {
            qualityTaken = false;
        }
        if (sizeTaken)
        {
            sizeTaken = false;
            if (viewport.Resize(workWidth, workHeight).IsError())
            {
                Fail("the renderer could not resize");
                return false;
            }
            dropped = true;
        }
        if (qualityTaken)
        {
            qualityTaken = false;
            if (viewport.SetQuality(workQuality).IsError())
            {
                Fail("the renderer refused the quality preset");
                return false;
            }
            // A quality change waits for the GPU and resets the frame slots.
            dropped = true;
        }
        if (budgetTaken)
        {
            budgetTaken = false;
            viewport.SetFrameBudget(workBudget);
        }
        if (styleTaken)
        {
            styleTaken = false;
            viewport.SetOverlayStyle(workStyle);
        }
        if (exposureTaken)
        {
            exposureTaken = false;
            viewport.SetExposure(workExposure);
        }
        if (sceneTaken)
        {
            sceneTaken = false;
            SyncScene();
        }
        if (presentTaken)
        {
            presentTaken = false;
            if (viewport.SetPresentTarget(workPresentWindow).IsError())
            {
                CG_LOG(Warning, Core, "viewport: presenting to the window failed (%s); reading frames back instead",
                       viewport.LastMessage());
                (void)viewport.SetPresentTarget(nullptr);
            }
            presenting.store(viewport.IsPresenting());
            dropped = true;
        }
        if (cameraTaken)
        {
            cameraTaken = false;
            viewport.SetCamera(workCamera);
        }
        return true;
    }

    // One frame while presenting to a window: wait for the window to take a
    // frame, take the newest description (so the frame shows the freshest
    // camera), submit. Nothing is read back; the owner gets the statistics.
    // Returns false to stop the thread.
    bool PresentStep(bool& refine) noexcept
    {
        bool changed = false;
        if (!Gather(false, refine, changed))
        {
            return false;
        }
        bool dropped = false;
        if (!Apply(changed, dropped))
        {
            return false;
        }
        if (changed)
        {
            refine = true;
        }
        if (!viewport.IsPresenting() || !refine)
        {
            return true;
        }
        viewport.WaitForNextFrame(100);
        bool late = false;
        if (!Gather(true, true, late) || !Apply(late, dropped))
        {
            return false;
        }
        changed = changed || late;
        if (!viewport.IsPresenting())
        {
            return true;
        }
        if (viewport.Submit().IsError())
        {
            Fail("the renderer failed to submit a frame");
            return false;
        }
        const FrameStats stats = viewport.Stats();
        {
            platform::MutexGuard guard(mutex);
            frontStats = stats;
            ++presentedSerial;
        }
        Wake();
        if (!changed && stats.converged)
        {
            refine = false;
        }
        else if (!changed)
        {
            Rest(stats.gpuMilliseconds);
        }
        return true;
    }

    void SyncScene() noexcept
    {
        bool sameKeys = appliedItems.Size() == workItems.Size() && ids.Size() == workItems.Size();
        for (usize i = 0; sameKeys && i < workItems.Size(); ++i)
        {
            sameKeys = appliedItems[i].key == workItems[i].key;
        }
        if (!sameKeys)
        {
            viewport.RemoveAllObjects();
            ids.Clear();
            appliedItems.Clear();
            if (ids.TryResize(workItems.Size()) && CopyItems(appliedItems, workItems.Data(), workItems.Size()))
            {
                for (usize i = 0; i < workItems.Size(); ++i)
                {
                    const SceneItem& item = workItems[i];
                    auto added = viewport.AddObject(item.shape, item.transform, item.material, item.selection);
                    ids[i] = added.IsOk() ? added.Value() : ObjectId{};
                }
            }
        }
        else
        {
            // Only objects whose values changed are sent: an update restarts
            // refinement, so an unchanged scene keeps converging.
            for (usize i = 0; i < workItems.Size(); ++i)
            {
                const SceneItem& item = workItems[i];
                if (!SameItem(appliedItems[i], item))
                {
                    if (ids[i].IsValid())
                    {
                        (void)viewport.UpdateObject(ids[i], item.shape, item.transform, item.material, item.selection);
                    }
                    appliedItems[i] = item;
                }
            }
        }
        // Debug lines: sent only when they differ from what the viewport has.
        bool sameLines = appliedLines.Size() == workLines.Size();
        if (sameLines && workLines.Size() > 0)
        {
            sameLines = std::memcmp(appliedLines.Data(), workLines.Data(), sizeof(DebugLine) * workLines.Size()) == 0;
        }
        if (!sameLines && viewport.SupportsOverlays())
        {
            if (viewport.SetDebugLines(workLines.Data(), workLines.Size()).IsError())
            {
                CG_LOG(Warning, Core, "viewport: the renderer refused %llu debug lines",
                       static_cast<unsigned long long>(workLines.Size()));
            }
            if (!CopyLines(appliedLines, workLines.Data(), workLines.Size()))
            {
                appliedLines.Clear();
            }
        }
        Sun sun = workSun;
        if (!workHasSun)
        {
            sun.intensity = 0.0f;
        }
        if (!sunApplied || !SameSun(sun, appliedSun))
        {
            (void)viewport.SetSun(sun);
            appliedSun = sun;
            sunApplied = true;
        }
    }

    // Between refinement frames: leave the GPU idle long enough that this
    // viewport uses only its share of it. Any new description or a stop ends
    // the rest at once.
    void Rest(f32 gpuMilliseconds) noexcept
    {
        f32 share = 1.0f;
        {
            platform::MutexGuard guard(mutex);
            share = gpuShare;
        }
        if (share >= 0.999f || !(gpuMilliseconds > 0.0f))
        {
            return;
        }
        const f64 seconds = static_cast<f64>(gpuMilliseconds) * 0.001 * (1.0 / static_cast<f64>(share) - 1.0);
        const f64 until = platform::Clock::NowSeconds() + (seconds < 0.5 ? seconds : 0.5);
        for (;;)
        {
            {
                platform::MutexGuard guard(mutex);
                if (stop || HasPendingLocked())
                {
                    return;
                }
            }
            const f64 now = platform::Clock::NowSeconds();
            if (now >= until)
            {
                return;
            }
            platform::SleepUntilSeconds(now + 0.004 < until ? now + 0.004 : until);
        }
    }

    // Reads frame `frame` back (pipelined) or the latest frame, and hands it
    // to the owner.
    bool Collect(u64 frame, bool pipelined, bool changed, bool& refine) noexcept
    {
        if (!pipelined && !viewport.HasPendingFrame())
        {
            return true;
        }
        const u32 width = viewport.Width();
        const u32 height = viewport.Height();
        const usize texels = static_cast<usize>(width) * static_cast<usize>(height);
        if (backPixels.Size() != texels && !backPixels.TryResize(texels))
        {
            Fail("out of memory reading a frame back");
            return false;
        }
        const bool read = pipelined ? viewport.ReadFrame(frame, backPixels.Data(), width).IsOk()
                                    : viewport.ReadLatest(backPixels.Data(), width).IsOk();
        if (!read)
        {
            Fail("frame read-back failed");
            return false;
        }
        const FrameStats stats = viewport.Stats();
        {
            platform::MutexGuard guard(mutex);
            std::swap(frontPixels, backPixels);
            frontWidth = width;
            frontHeight = height;
            frontStats = stats;
            ++frontSerial;
        }
        Wake();
        // Converged and nothing new to draw: sleep until the owner changes
        // something.
        if (!changed && stats.converged)
        {
            refine = false;
        }
        else if (!changed)
        {
            Rest(stats.gpuMilliseconds);
        }
        return true;
    }

    memory::Allocator* allocator;
    Renderer* renderer = nullptr;
    AsyncViewport::WakeFunction wake = nullptr;
    void* wakeUser = nullptr;
    platform::Thread thread;
    mutable platform::Mutex mutex;
    platform::ConditionVariable condition;
    platform::Atomic<AsyncViewportState> state{AsyncViewportState::Starting};
    platform::Atomic<bool> busy{true};

    // Owner -> render thread, under the mutex.
    bool stop = false;
    memory::DynamicArray<SceneItem> pendingItems;
    bool pendingHasSun = false;
    Sun pendingSun{};
    bool sceneDirty = false;
    memory::DynamicArray<DebugLine> pendingLines;
    OverlayStyle pendingStyle{};
    bool styleDirty = false;
    Camera pendingCamera{};
    bool cameraDirty = false;
    Quality pendingQuality = Quality::Medium;
    bool qualityDirty = false;
    f32 pendingExposure = 0.0f;
    bool exposureDirty = false;
    f32 pendingBudget = 0.0f;
    bool budgetDirty = false;
    const void* pendingPresentWindow = nullptr;
    bool presentDirty = false;
    f32 gpuShare = 1.0f;  // read by the render thread under the mutex
    u32 pendingWidth = 0;
    u32 pendingHeight = 0;
    bool sizeDirty = false;
    const char* failure = "";

    // Render thread -> owner, under the mutex.
    memory::DynamicArray<u32> frontPixels;
    u32 frontWidth = 0;
    u32 frontHeight = 0;
    FrameStats frontStats{};
    u64 frontSerial = 0;
    u64 takenSerial = 0;
    u64 presentedSerial = 0;  // frames presented to the window
    u64 takenPresented = 0;
    platform::Atomic<bool> presenting{false};

    // Render thread only.
    Viewport viewport;
    memory::DynamicArray<SceneItem> workItems;
    bool workHasSun = false;
    Sun workSun{};
    memory::DynamicArray<DebugLine> workLines;
    OverlayStyle workStyle{};
    bool styleTaken = false;
    Camera workCamera{};
    Quality workQuality = Quality::Medium;
    f32 workExposure = 0.0f;
    u32 workWidth = 0;
    u32 workHeight = 0;
    bool sceneTaken = false;
    bool cameraTaken = false;
    bool qualityTaken = false;
    bool exposureTaken = false;
    bool budgetTaken = false;
    f32 workBudget = 0.0f;
    bool sizeTaken = false;
    const void* workPresentWindow = nullptr;
    bool presentTaken = false;
    memory::DynamicArray<SceneItem> appliedItems;
    memory::DynamicArray<DebugLine> appliedLines;  // the lines the viewport has
    memory::DynamicArray<ObjectId> ids;
    Sun appliedSun{};
    bool sunApplied = false;
    memory::DynamicArray<u32> backPixels;
};

AsyncViewport::AsyncViewport(memory::Allocator& allocator) noexcept : m_allocator(&allocator) {}

AsyncViewport::~AsyncViewport()
{
    Stop();
}

core::Status<Error> AsyncViewport::Start(Renderer& renderer, u32 width, u32 height, Quality quality,
                                         WakeFunction wake, void* user) noexcept
{
    using StatusType = core::Status<Error>;
    if (m_impl != nullptr)
    {
        return StatusType::Err(Error{ErrorCode::InvalidArgument, "the viewport is already started"});
    }
    if (!renderer.IsValid() || width < 16 || height < 16)
    {
        return StatusType::Err(Error{ErrorCode::InvalidArgument, "viewport needs a renderer and a size of 16 or more"});
    }
    void* memory = m_allocator->Allocate(sizeof(AsyncViewportImpl), alignof(AsyncViewportImpl));
    if (memory == nullptr)
    {
        return StatusType::Err(Error{ErrorCode::Internal, "out of memory creating a viewport"});
    }
    auto* impl = new (memory) AsyncViewportImpl(*m_allocator);
    impl->renderer = &renderer;
    impl->wake = wake;
    impl->wakeUser = user;
    impl->pendingWidth = width;
    impl->pendingHeight = height;
    impl->pendingQuality = quality;
    if (impl->thread.Start(*m_allocator, "Viewport Render", &AsyncViewportImpl::Entry, impl).IsError())
    {
        impl->~AsyncViewportImpl();
        m_allocator->Deallocate(impl);
        return StatusType::Err(Error{ErrorCode::Internal, "the viewport render thread could not start"});
    }
    m_impl = impl;
    return StatusType::Ok();
}

void AsyncViewport::Stop() noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        m_impl->stop = true;
    }
    m_impl->condition.NotifyAll();
    m_impl->thread.Join();
    m_impl->~AsyncViewportImpl();
    m_allocator->Deallocate(m_impl);
    m_impl = nullptr;
}

bool AsyncViewport::IsStarted() const noexcept
{
    return m_impl != nullptr;
}

void AsyncViewport::SetScene(const SceneDesc& scene) noexcept
{
    if (m_impl == nullptr || (scene.count > 0 && scene.items == nullptr) ||
        (scene.lineCount > 0 && scene.lines == nullptr))
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        if (!CopyItems(m_impl->pendingItems, scene.items, scene.count) ||
            !CopyLines(m_impl->pendingLines, scene.lines, scene.lineCount))
        {
            return;
        }
        m_impl->pendingHasSun = scene.hasSun;
        m_impl->pendingSun = scene.sun;
        m_impl->sceneDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

void AsyncViewport::SetCamera(const Camera& camera) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        m_impl->pendingCamera = camera;
        m_impl->cameraDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

void AsyncViewport::SetQuality(Quality quality) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        m_impl->pendingQuality = quality;
        m_impl->qualityDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

void AsyncViewport::SetOverlayStyle(const OverlayStyle& style) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        m_impl->pendingStyle = style;
        m_impl->styleDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

void AsyncViewport::SetExposure(f32 ev) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        m_impl->pendingExposure = ev;
        m_impl->exposureDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

void AsyncViewport::SetFrameBudget(f32 milliseconds) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        m_impl->pendingBudget = milliseconds;
        m_impl->budgetDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

void AsyncViewport::SetGpuShare(f32 share) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    platform::MutexGuard guard(m_impl->mutex);
    m_impl->gpuShare = share < 0.2f ? 0.2f : (share > 1.0f ? 1.0f : share);
}

void AsyncViewport::Resize(u32 width, u32 height) noexcept
{
    if (m_impl == nullptr || width < 16 || height < 16)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        m_impl->pendingWidth = width;
        m_impl->pendingHeight = height;
        m_impl->sizeDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

bool AsyncViewport::TakeFrame(memory::DynamicArray<u32>& pixels, u32& width, u32& height,
                              FrameStats& stats) noexcept
{
    if (m_impl == nullptr)
    {
        return false;
    }
    platform::MutexGuard guard(m_impl->mutex);
    if (m_impl->frontSerial == m_impl->takenSerial)
    {
        return false;
    }
    std::swap(pixels, m_impl->frontPixels);
    width = m_impl->frontWidth;
    height = m_impl->frontHeight;
    stats = m_impl->frontStats;
    m_impl->takenSerial = m_impl->frontSerial;
    return true;
}

void AsyncViewport::SetPresentTarget(const void* window) noexcept
{
    if (m_impl == nullptr)
    {
        return;
    }
    {
        platform::MutexGuard guard(m_impl->mutex);
        if (m_impl->pendingPresentWindow == window)
        {
            return;  // already asked for
        }
        m_impl->pendingPresentWindow = window;
        m_impl->presentDirty = true;
        m_impl->busy.store(true);
    }
    m_impl->condition.NotifyOne();
}

bool AsyncViewport::IsPresenting() const noexcept
{
    return m_impl != nullptr && m_impl->presenting.load();
}

u32 AsyncViewport::TakePresentedFrames(FrameStats& stats) noexcept
{
    if (m_impl == nullptr)
    {
        return 0;
    }
    platform::MutexGuard guard(m_impl->mutex);
    const u64 count = m_impl->presentedSerial - m_impl->takenPresented;
    m_impl->takenPresented = m_impl->presentedSerial;
    if (count > 0)
    {
        stats = m_impl->frontStats;
    }
    return static_cast<u32>(count);
}

AsyncViewportState AsyncViewport::State() const noexcept
{
    return m_impl != nullptr ? m_impl->state.load() : AsyncViewportState::Starting;
}

const char* AsyncViewport::FailureMessage() const noexcept
{
    if (m_impl == nullptr)
    {
        return "";
    }
    platform::MutexGuard guard(m_impl->mutex);
    return m_impl->failure;
}

bool AsyncViewport::IsBusy() const noexcept
{
    return m_impl != nullptr && m_impl->busy.load();
}

}  // namespace cyber::render_bridge
