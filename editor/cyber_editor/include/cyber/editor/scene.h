#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>
#include <cyber/widgets/callback.h>

namespace cyber::editor
{

using cyber::core::f32;
using cyber::core::f64;
using cyber::core::i32;
using cyber::core::u32;
using cyber::core::u64;
using cyber::core::u8;
using cyber::core::usize;

enum class ObjectKind : u8
{
    Mesh = 0,
    Camera,
    Light,
};

// The primitive a mesh object is, until the editor imports authored meshes.
// Dimensions follow Blender's defaults: a 2 m cube, a 1 m radius sphere, and a
// cylinder of radius 1 m and depth 2 m, all scaled by the transform. A plane
// is an infinite ground at the object's local z = 0.
enum class MeshShape : u8
{
    Box = 0,
    Sphere,
    Cylinder,
    Plane,
    Count,
};

[[nodiscard]] const char* MeshShapeName(MeshShape shape) noexcept;

// Procedural surface detail, evaluated by the renderer.
enum class SurfacePattern : u8
{
    None = 0,
    Tiles,
    Plaster,
    Marble,
    Water,
    Wood,
    Brushed,
    Grid,
    Count,
};

[[nodiscard]] const char* SurfacePatternName(SurfacePattern pattern) noexcept;

// Principled metallic-roughness surface. Colours are linear RGB.
struct SurfaceMaterial
{
    f32 baseColor[3] = {0.8f, 0.8f, 0.8f};
    f32 roughness = 0.5f;
    f32 metallic = 0.0f;
    f32 specular = 1.0f;
    f32 transmission = 0.0f;
    f32 ior = 1.5f;
    f32 emissionColor[3] = {1.0f, 1.0f, 1.0f};
    f32 emissionStrength = 0.0f;
    SurfacePattern pattern = SurfacePattern::None;
    f32 patternScale = 1.0f;
    f32 patternColor[3] = {0.5f, 0.5f, 0.5f};
};

// A light object is a sun: parallel light shining down the object's local -Z
// axis, so its rotation alone aims it.
struct SunLight
{
    // Irradiance at the top of the atmosphere; 10 is a clear midday sun.
    f32 strength = 10.0f;
    // Angular diameter of the sun disc. Larger values soften shadows.
    f32 angleDegrees = 0.53f;
};

struct SceneObject
{
    // Stable identity, never 0: set when the object is added (random, unique
    // in the scene) and kept in its .cyber file, so renaming an object never
    // breaks what refers to it (ADR 0021).
    u64 id = 0;
    memory::String name;
    ObjectKind kind = ObjectKind::Mesh;
    MeshShape shape = MeshShape::Box;
    SurfaceMaterial material;
    SunLight sun;
    f32 location[3] = {0.0f, 0.0f, 0.0f};
    // Euler angles in degrees.
    f32 rotation[3] = {0.0f, 0.0f, 0.0f};
    f32 scale[3] = {1.0f, 1.0f, 1.0f};
    bool visibleInViewport = true;
    bool visibleInRender = true;
    bool selectable = true;
    // Meshes have a hitbox the player collides with, shaped like the mesh
    // (ADR 0018). Without one the player goes through the object.
    bool hasHitbox = true;
    bool selected = false;
    // The collection the object is linked to (Scene::Collection), or
    // kSceneCollection for the scene's root collection.
    u32 collection = 0xFFFFFFFFu;
    // The object's Flow (ADR 0022): the body of its flow.cyber, Python then
    // the node layout. Empty until the object is given a Flow.
    memory::String flow;

    explicit SceneObject(memory::Allocator& allocator) noexcept : name(allocator), flow(allocator) {}
};

// A free script: a Flow that belongs to no object (game rules, helpers),
// saved in the project's Scripts folder.
struct SceneScript
{
    memory::String name;
    // The flow file body, like SceneObject::flow.
    memory::String flow;

    explicit SceneScript(memory::Allocator& allocator) noexcept : name(allocator), flow(allocator) {}
};

// The scene's root collection, which every collection sits under (Blender's
// "Scene Collection"). Objects may be linked to it directly.
inline constexpr u32 kSceneCollection = 0xFFFFFFFFu;

// A named group of objects under the Scene Collection, as in Blender. Hiding a
// collection hides its objects in the viewport.
struct SceneCollection
{
    memory::String name;
    bool visibleInViewport = true;

    explicit SceneCollection(memory::Allocator& allocator) noexcept : name(allocator) {}
};

// What changed, so listeners redo only the work they need.
enum class SceneChange : u8
{
    Values = 1 << 0,
    Structure = 1 << 1,
    Selection = 1 << 2,
};

// Where the user was looking, saved with the level so a project reopens as
// it was left (as Blender keeps the view in the .blend): the 3D viewport's
// camera and the active workspace.
struct EditorView
{
    bool valid = false;
    f32 target[3] = {0.0f, 0.0f, 1.0f};
    f32 distance = 22.0f;
    f32 yawDegrees = -118.0f;
    f32 pitchDegrees = 28.0f;
    // An editor::Workspace value.
    u8 workspace = 0;
};

// The editor's working scene until the world engine exists: objects grouped
// in collections under the Scene Collection (Blender's model, one level deep
// for now), with selection and change notification.
// Object addresses are stable for the scene's lifetime, so editors may bind
// controls directly to object fields.
class Scene
{
public:
    explicit Scene(memory::Allocator& allocator) noexcept;
    ~Scene();

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    [[nodiscard]] memory::String& Name() noexcept
    {
        return m_name;
    }

    // Adds a collection under the Scene Collection and makes it the one new
    // objects are linked to. Returns its index, or kSceneCollection when out
    // of memory.
    u32 AddCollection(memory::StringView name) noexcept;
    [[nodiscard]] usize CollectionCount() const noexcept
    {
        return m_collections.Size();
    }

    [[nodiscard]] SceneCollection& Collection(usize index) noexcept
    {
        return *m_collections[index];
    }

    [[nodiscard]] const SceneCollection& Collection(usize index) const noexcept
    {
        return *m_collections[index];
    }

    // The collection new objects go to (kSceneCollection for the root).
    [[nodiscard]] u32 ActiveCollection() const noexcept
    {
        return m_activeCollection;
    }

    void SetActiveCollection(u32 index) noexcept
    {
        m_activeCollection = index < m_collections.Size() ? index : kSceneCollection;
    }

    // "Scene Collection" for the root, else the collection's name.
    [[nodiscard]] const char* CollectionNameOf(u32 index) const noexcept;
    // An object shows in the viewport when it and its collection do.
    [[nodiscard]] bool IsVisibleInViewport(const SceneObject& object) const noexcept;

    // The viewport draws the selected objects' hitboxes while this is set (the
    // Properties editor's Hitboxes tab is open). Not saved with the scene.
    [[nodiscard]] bool ShowHitboxes() const noexcept
    {
        return m_showHitboxes;
    }

    void SetShowHitboxes(bool show) noexcept
    {
        if (show != m_showHitboxes)
        {
            m_showHitboxes = show;
            NotifyChanged(SceneChange::Values);
        }
    }

    [[nodiscard]] f32& UnitScale() noexcept
    {
        return m_unitScale;
    }

    // The view to save. Viewports record their camera as it moves (this does
    // not count as a change to the scene).
    [[nodiscard]] const EditorView& View() const noexcept
    {
        return m_view;
    }

    void RecordView(const EditorView& view) noexcept
    {
        m_view = view;
        m_view.valid = true;
    }

    // Sets the view and bumps ViewSerial, so viewports and the shell move
    // to it (used when a project opens).
    void RestoreView(const EditorView& view) noexcept
    {
        m_view = view;
        ++m_viewSerial;
    }

    [[nodiscard]] u32 ViewSerial() const noexcept
    {
        return m_viewSerial;
    }

    // Adds an object with a new unique id, linked to the active collection.
    SceneObject* AddObject(memory::StringView name, ObjectKind kind) noexcept;
    // The object whose id is `id`, or nullptr.
    [[nodiscard]] SceneObject* FindObject(u64 id) noexcept;
    // A random id that no object in the scene has (never 0).
    [[nodiscard]] u64 NewObjectId() noexcept;

    // Removes the object at `index`; the objects after it move up one place.
    // Like Reset, the object is retired rather than freed.
    void RemoveObject(usize index) noexcept;

    // Empties the scene: no objects or collections, root collection active,
    // name "Scene", unit scale 1. Editors may still hold pointers into the
    // old objects until their deferred rebuild runs, so the old objects are
    // retired, not freed, until the next Reset or the scene's destruction.
    void Reset() noexcept;
    [[nodiscard]] usize ObjectCount() const noexcept
    {
        return m_objects.Size();
    }

    [[nodiscard]] SceneObject& Object(usize index) noexcept
    {
        return *m_objects[index];
    }

    [[nodiscard]] const SceneObject& Object(usize index) const noexcept
    {
        return *m_objects[index];
    }

    // The active object (last selected), or -1.
    [[nodiscard]] i32 ActiveIndex() const noexcept
    {
        return m_active;
    }

    [[nodiscard]] SceneObject* ActiveObject() noexcept;

    // Free scripts (Flows of no object), in the order they were added.
    SceneScript* AddScript(memory::StringView name) noexcept;
    // Removes a script; like objects, it is retired rather than freed.
    void RemoveScript(usize index) noexcept;
    [[nodiscard]] usize ScriptCount() const noexcept
    {
        return m_scripts.Size();
    }
    [[nodiscard]] SceneScript& Script(usize index) noexcept
    {
        return *m_scripts[index];
    }
    [[nodiscard]] const SceneScript& Script(usize index) const noexcept
    {
        return *m_scripts[index];
    }

    // Selects one object. With `extend`, toggles it while keeping the rest.
    void Select(usize index, bool extend) noexcept;
    void ClearSelection() noexcept;

    void NotifyChanged(SceneChange change) noexcept;

    // Listeners are identified by their context pointer, which must be unique.
    void AddListener(widgets::Callback<SceneChange> listener) noexcept;
    void RemoveListener(void* user) noexcept;

    // Fills the scene with the default startup level: a small sunlit walled
    // arena with a raised centre, a ramp and a few props, all in an "Arena"
    // collection (ADR 0014).
    void PopulateDefault() noexcept;

private:
    memory::Allocator* m_allocator;
    memory::String m_name;
    f32 m_unitScale = 1.0f;
    bool m_showHitboxes = false;
    memory::DynamicArray<SceneCollection*> m_collections;
    u32 m_activeCollection = kSceneCollection;
    memory::DynamicArray<SceneObject*> m_objects;
    memory::DynamicArray<widgets::Callback<SceneChange>> m_listeners;
    memory::DynamicArray<SceneScript*> m_scripts;
    memory::DynamicArray<SceneObject*> m_retiredObjects;
    memory::DynamicArray<SceneScript*> m_retiredScripts;
    memory::DynamicArray<SceneCollection*> m_retiredCollections;
    u64 m_idState = 0;
    EditorView m_view;
    u32 m_viewSerial = 0;
    i32 m_active = -1;
};

}  // namespace cyber::editor
