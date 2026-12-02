#include <cyber/editor/scene.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <new>

namespace cyber::editor
{
namespace
{

// SplitMix64: a fast, well-mixed 64-bit sequence (Steele et al. 2014).
u64 SplitMix64(u64& state) noexcept
{
    u64 z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

template <typename T>
void Free(memory::Allocator& allocator, T* item) noexcept
{
    item->~T();
    allocator.Deallocate(item);
}

template <typename T>
void FreeAll(memory::Allocator& allocator, memory::DynamicArray<T*>& items) noexcept
{
    for (usize i = 0; i < items.Size(); ++i)
    {
        Free(allocator, items[i]);
    }
    items.Clear();
}

// Moves every item to `retired` (freed at the next Reset): editors may still
// point at them until their deferred rebuild. Should `retired` fail to grow,
// the item is freed now; editors rebuild before their next paint.
template <typename T>
void RetireAll(memory::Allocator& allocator, memory::DynamicArray<T*>& items,
               memory::DynamicArray<T*>& retired) noexcept
{
    for (usize i = 0; i < items.Size(); ++i)
    {
        if (!retired.TryPushBack(items[i]))
        {
            Free(allocator, items[i]);
        }
    }
    items.Clear();
}

// Removes items[index], keeping the order, and retires it.
template <typename T>
void RetireAt(memory::Allocator& allocator, memory::DynamicArray<T*>& items, usize index,
              memory::DynamicArray<T*>& retired) noexcept
{
    T* item = items[index];
    for (usize i = index + 1; i < items.Size(); ++i)
    {
        items[i - 1] = items[i];
    }
    items.PopBack();
    if (!retired.TryPushBack(item))
    {
        Free(allocator, item);
    }
}

}  // namespace

Scene::Scene(memory::Allocator& allocator) noexcept
    : m_allocator(&allocator), m_name(allocator, "Scene"), m_collections(allocator), m_objects(allocator),
      m_listeners(allocator), m_scripts(allocator), m_retiredObjects(allocator), m_retiredScripts(allocator),
      m_retiredCollections(allocator)
{
    // Seeded from the clock and this scene's address, so two editors (or two
    // sessions) never hand out the same sequence of ids.
    m_idState = static_cast<u64>(std::chrono::high_resolution_clock::now().time_since_epoch().count()) ^
                (static_cast<u64>(reinterpret_cast<std::uintptr_t>(this)) << 16);
}

Scene::~Scene()
{
    FreeAll(*m_allocator, m_objects);
    FreeAll(*m_allocator, m_retiredObjects);
    FreeAll(*m_allocator, m_scripts);
    FreeAll(*m_allocator, m_retiredScripts);
    FreeAll(*m_allocator, m_collections);
    FreeAll(*m_allocator, m_retiredCollections);
}

void Scene::Reset() noexcept
{
    FreeAll(*m_allocator, m_retiredObjects);
    FreeAll(*m_allocator, m_retiredScripts);
    FreeAll(*m_allocator, m_retiredCollections);
    RetireAll(*m_allocator, m_objects, m_retiredObjects);
    RetireAll(*m_allocator, m_scripts, m_retiredScripts);
    RetireAll(*m_allocator, m_collections, m_retiredCollections);
    m_activeCollection = kSceneCollection;
    m_active = -1;
    m_unitScale = 1.0f;
    m_view = EditorView{};
    (void)m_name.TryAssign("Scene");
    NotifyChanged(SceneChange::Structure);
}

void Scene::RemoveObject(usize index) noexcept
{
    if (index >= m_objects.Size())
    {
        return;
    }
    RetireAt(*m_allocator, m_objects, index, m_retiredObjects);
    if (m_active == static_cast<i32>(index))
    {
        m_active = -1;
    }
    else if (m_active > static_cast<i32>(index))
    {
        --m_active;
    }
    NotifyChanged(SceneChange::Structure);
}

SceneScript* Scene::AddScript(memory::StringView name) noexcept
{
    void* memory = m_allocator->Allocate(sizeof(SceneScript), alignof(SceneScript));
    if (memory == nullptr)
    {
        return nullptr;
    }
    auto* script = new (memory) SceneScript(*m_allocator);
    if (!script->name.TryAssign(name) || !m_scripts.TryPushBack(script))
    {
        Free(*m_allocator, script);
        return nullptr;
    }
    NotifyChanged(SceneChange::Structure);
    return script;
}

void Scene::RemoveScript(usize index) noexcept
{
    if (index >= m_scripts.Size())
    {
        return;
    }
    RetireAt(*m_allocator, m_scripts, index, m_retiredScripts);
    NotifyChanged(SceneChange::Structure);
}

SceneObject* Scene::FindObject(u64 id) noexcept
{
    for (usize i = 0; i < m_objects.Size(); ++i)
    {
        if (m_objects[i]->id == id)
        {
            return m_objects[i];
        }
    }
    return nullptr;
}

u64 Scene::NewObjectId() noexcept
{
    for (;;)
    {
        const u64 id = SplitMix64(m_idState);
        if (id != 0 && FindObject(id) == nullptr)
        {
            return id;
        }
    }
}

u32 Scene::AddCollection(memory::StringView name) noexcept
{
    void* memory = m_allocator->Allocate(sizeof(SceneCollection), alignof(SceneCollection));
    if (memory == nullptr)
    {
        return kSceneCollection;
    }
    auto* collection = new (memory) SceneCollection(*m_allocator);
    (void)collection->name.TryAssign(name);
    if (!m_collections.TryPushBack(collection))
    {
        collection->~SceneCollection();
        m_allocator->Deallocate(collection);
        return kSceneCollection;
    }
    m_activeCollection = static_cast<u32>(m_collections.Size() - 1);
    NotifyChanged(SceneChange::Structure);
    return m_activeCollection;
}

const char* Scene::CollectionNameOf(u32 index) const noexcept
{
    return index < m_collections.Size() ? m_collections[index]->name.CStr() : "Scene Collection";
}

bool Scene::IsVisibleInViewport(const SceneObject& object) const noexcept
{
    if (!object.visibleInViewport)
    {
        return false;
    }
    return object.collection >= m_collections.Size() || m_collections[object.collection]->visibleInViewport;
}

SceneObject* Scene::AddObject(memory::StringView name, ObjectKind kind) noexcept
{
    void* memory = m_allocator->Allocate(sizeof(SceneObject), alignof(SceneObject));
    if (memory == nullptr)
    {
        return nullptr;
    }
    auto* object = new (memory) SceneObject(*m_allocator);
    object->id = NewObjectId();
    (void)object->name.TryAssign(name);
    object->kind = kind;
    object->collection = m_activeCollection;
    if (!m_objects.TryPushBack(object))
    {
        object->~SceneObject();
        m_allocator->Deallocate(object);
        return nullptr;
    }
    NotifyChanged(SceneChange::Structure);
    return object;
}

SceneObject* Scene::ActiveObject() noexcept
{
    return m_active >= 0 && static_cast<usize>(m_active) < m_objects.Size() ? m_objects[static_cast<usize>(m_active)]
                                                                             : nullptr;
}

void Scene::Select(usize index, bool extend) noexcept
{
    if (index >= m_objects.Size())
    {
        return;
    }
    if (!extend)
    {
        for (usize i = 0; i < m_objects.Size(); ++i)
        {
            m_objects[i]->selected = false;
        }
        m_objects[index]->selected = true;
        m_active = static_cast<i32>(index);
    }
    else
    {
        SceneObject& object = *m_objects[index];
        object.selected = !object.selected;
        if (object.selected)
        {
            m_active = static_cast<i32>(index);
        }
        else if (m_active == static_cast<i32>(index))
        {
            m_active = -1;
        }
    }
    NotifyChanged(SceneChange::Selection);
}

void Scene::ClearSelection() noexcept
{
    for (usize i = 0; i < m_objects.Size(); ++i)
    {
        m_objects[i]->selected = false;
    }
    m_active = -1;
    NotifyChanged(SceneChange::Selection);
}

void Scene::NotifyChanged(SceneChange change) noexcept
{
    // Iterate a snapshot by index: listeners may remove themselves.
    for (usize i = 0; i < m_listeners.Size(); ++i)
    {
        const widgets::Callback<SceneChange> listener = m_listeners[i];
        listener(change);
    }
}

void Scene::AddListener(widgets::Callback<SceneChange> listener) noexcept
{
    (void)m_listeners.TryPushBack(listener);
}

void Scene::RemoveListener(void* user) noexcept
{
    for (usize i = 0; i < m_listeners.Size(); ++i)
    {
        if (m_listeners[i].User() == user)
        {
            for (usize j = i + 1; j < m_listeners.Size(); ++j)
            {
                m_listeners[j - 1] = m_listeners[j];
            }
            m_listeners.PopBack();
            return;
        }
    }
}

const char* MeshShapeName(MeshShape shape) noexcept
{
    switch (shape)
    {
    case MeshShape::Box:
        return "Cube";
    case MeshShape::Sphere:
        return "Sphere";
    case MeshShape::Cylinder:
        return "Cylinder";
    case MeshShape::Plane:
        return "Ground Plane";
    case MeshShape::Count:
        break;
    }
    return "Unknown";
}

const char* SurfacePatternName(SurfacePattern pattern) noexcept
{
    switch (pattern)
    {
    case SurfacePattern::None:
        return "None";
    case SurfacePattern::Tiles:
        return "Tiles";
    case SurfacePattern::Plaster:
        return "Plaster";
    case SurfacePattern::Marble:
        return "Marble";
    case SurfacePattern::Water:
        return "Water";
    case SurfacePattern::Wood:
        return "Wood";
    case SurfacePattern::Brushed:
        return "Brushed Metal";
    case SurfacePattern::Grid:
        return "Grid";
    case SurfacePattern::Count:
        break;
    }
    return "Unknown";
}

namespace
{

void SetColor(f32 out[3], f32 r, f32 g, f32 b) noexcept
{
    out[0] = r;
    out[1] = g;
    out[2] = b;
}

void Place(SceneObject& object, f32 x, f32 y, f32 z, f32 sx, f32 sy, f32 sz) noexcept
{
    object.location[0] = x;
    object.location[1] = y;
    object.location[2] = z;
    object.scale[0] = sx;
    object.scale[1] = sy;
    object.scale[2] = sz;
}

// The default level's surfaces: the neutral blockout look of a level-design
// template, so the lighting (sun, sky, bounce light, fog) is what reads, with
// two accent colours.
struct DefaultMaterials
{
    SurfaceMaterial floor;
    SurfaceMaterial block;
    SurfaceMaterial wall;
    SurfaceMaterial orange;
    SurfaceMaterial blue;
    SurfaceMaterial plastic;

    DefaultMaterials() noexcept
    {
        SetColor(floor.baseColor, 0.30f, 0.30f, 0.31f);
        SetColor(floor.patternColor, 0.15f, 0.15f, 0.16f);
        floor.roughness = 0.7f;
        floor.pattern = SurfacePattern::Grid;
        floor.patternScale = 1.0f;

        SetColor(block.baseColor, 0.70f, 0.70f, 0.71f);
        SetColor(block.patternColor, 0.46f, 0.46f, 0.48f);
        block.roughness = 0.62f;
        block.pattern = SurfacePattern::Grid;
        block.patternScale = 1.0f;

        SetColor(wall.baseColor, 0.36f, 0.40f, 0.48f);
        SetColor(wall.patternColor, 0.24f, 0.27f, 0.33f);
        wall.roughness = 0.75f;
        wall.pattern = SurfacePattern::Grid;
        wall.patternScale = 1.0f;

        SetColor(orange.baseColor, 0.85f, 0.33f, 0.06f);
        orange.roughness = 0.42f;

        SetColor(blue.baseColor, 0.06f, 0.30f, 0.80f);
        blue.roughness = 0.42f;

        SetColor(plastic.baseColor, 0.86f, 0.86f, 0.87f);
        plastic.roughness = 0.35f;
    }
};

constexpr f32 kRadiansToDegrees = 57.29577951308232f;

}  // namespace

void Scene::PopulateDefault() noexcept
{
    const DefaultMaterials materials;
    auto mesh = [&](const char* objectName, MeshShape shape, const SurfaceMaterial& material) noexcept -> SceneObject* {
        SceneObject* object = AddObject(objectName, ObjectKind::Mesh);
        if (object != nullptr)
        {
            object->shape = shape;
            object->material = material;
        }
        return object;
    };
    auto block = [&](const char* objectName, f32 x, f32 y, f32 z, f32 hx, f32 hy, f32 hz,
                     const SurfaceMaterial& material) noexcept -> SceneObject* {
        SceneObject* object = mesh(objectName, MeshShape::Box, material);
        if (object != nullptr)
        {
            Place(*object, x, y, z, hx, hy, hz);
        }
        return object;
    };

    // Everything the level starts with lives in one collection, as Blender's
    // startup file keeps its objects in "Collection".
    (void)AddCollection("Arena");

    if (SceneObject* camera = AddObject("Camera", ObjectKind::Camera))
    {
        camera->location[0] = -9.0f;
        camera->location[1] = -17.0f;
        camera->location[2] = 11.0f;
        camera->rotation[0] = 62.0f;
        camera->rotation[2] = -28.0f;
    }
    // Index 1: the hero piece on the centre dais, selected at startup as in
    // every DCC tool.
    if (SceneObject* sphere = mesh("Sphere", MeshShape::Sphere, materials.plastic))
    {
        Place(*sphere, 0.0f, 0.0f, 1.8f, 1.0f, 1.0f, 1.0f);
    }
    // A clear mid-afternoon sun 44 degrees up, from the front right: lit
    // faces towards the camera, shadows falling back and to the left.
    if (SceneObject* light = AddObject("Sun", ObjectKind::Light))
    {
        light->location[0] = 6.0f;
        light->location[1] = -8.0f;
        light->location[2] = 10.0f;
        light->rotation[0] = 45.6f;
        light->rotation[2] = 39.0f;
        light->sun.strength = 10.0f;
        light->sun.angleDegrees = 0.53f;
    }
    (void)mesh("Floor", MeshShape::Plane, materials.floor);

    // A 40 m square court walled on all four sides.
    (void)block("Wall North", 0.0f, 20.25f, 1.5f, 20.5f, 0.25f, 1.5f, materials.wall);
    (void)block("Wall South", 0.0f, -20.25f, 1.5f, 20.5f, 0.25f, 1.5f, materials.wall);
    (void)block("Wall West", -20.25f, 0.0f, 1.5f, 0.25f, 20.0f, 1.5f, materials.wall);
    (void)block("Wall East", 20.25f, 0.0f, 1.5f, 0.25f, 20.0f, 1.5f, materials.wall);

    // The round centre: a two-step dais ringed by four columns.
    auto disc = [&](const char* objectName, f32 x, f32 y, f32 z, f32 radius, f32 halfHeight,
                    const SurfaceMaterial& material) noexcept {
        if (SceneObject* object = mesh(objectName, MeshShape::Cylinder, material))
        {
            Place(*object, x, y, z, radius, radius, halfHeight);
        }
    };
    disc("Dais", 0.0f, 0.0f, 0.25f, 6.0f, 0.25f, materials.block);
    disc("Dais Top", 0.0f, 0.0f, 0.65f, 3.5f, 0.15f, materials.block);
    const f32 column = 5.2f * 0.70710678f;
    disc("Column NE", column, column, 2.25f, 0.45f, 1.75f, materials.block);
    disc("Column NW", -column, column, 2.25f, 0.45f, 1.75f, materials.block);
    disc("Column SW", -column, -column, 2.25f, 0.45f, 1.75f, materials.block);
    disc("Column SE", column, -column, 2.25f, 0.45f, 1.75f, materials.block);

    // High ground north and south, 2 m up, each reached by a ramp: a slab
    // tilted 20 degrees whose top face rises from the floor to the platform's
    // edge at `edgeY`; its low end and underside sink into the floor and the
    // platform, so only the slope and the sides show. `rise` is +1 for a ramp
    // climbing towards +y.
    const f32 height = 2.0f;
    auto ramp = [&](const char* objectName, f32 x, f32 edgeY, f32 rise) noexcept {
        const f32 degrees = 20.0f;
        const f32 angle = degrees / kRadiansToDegrees;
        const f32 run = height / std::tan(angle);
        const f32 halfThickness = 0.5f;
        if (SceneObject* object = mesh(objectName, MeshShape::Box, materials.block))
        {
            Place(*object, x, edgeY - rise * (0.5f * run - std::sin(angle) * halfThickness),
                  0.5f * height - std::cos(angle) * halfThickness, 1.5f, 0.5f * run / std::cos(angle), halfThickness);
            object->rotation[0] = rise * degrees;
        }
    };
    (void)block("Platform North", 0.0f, 14.5f, 0.5f * height, 8.0f, 3.5f, 0.5f * height, materials.block);
    ramp("Ramp North", -5.0f, 11.0f, 1.0f);
    (void)block("Platform South", 0.0f, -14.5f, 0.5f * height, 8.0f, 3.5f, 0.5f * height, materials.block);
    ramp("Ramp South", 5.0f, -11.0f, -1.0f);

    // Cover and colour.
    if (SceneObject* cube = block("Cube Orange", 4.5f, 14.5f, height + 1.0f, 1.0f, 1.0f, 1.0f, materials.orange))
    {
        cube->rotation[2] = 20.0f;
    }
    if (SceneObject* cube = block("Cube Blue", -12.0f, -3.0f, 0.75f, 0.75f, 0.75f, 0.75f, materials.blue))
    {
        cube->rotation[2] = -15.0f;
    }
    (void)block("Low Wall West", -12.0f, 5.0f, 0.6f, 0.3f, 2.5f, 0.6f, materials.block);
    (void)block("Low Wall East", 12.0f, -5.0f, 0.6f, 0.3f, 2.5f, 0.6f, materials.block);
    Select(1, false);
}

}  // namespace cyber::editor