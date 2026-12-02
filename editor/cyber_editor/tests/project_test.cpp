#include <cyber/application/file_system.h>
#include <cyber/editor/log.h>
#include <cyber/editor/project.h>
#include <cyber/editor/scene.h>
#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/platform/filesystem.h>

#include <cstdio>
#include <cstring>
#include <string>

#if CE_PLATFORM_WINDOWS
#include <windows.h>
// <windows.h> maps this name to its own function.
#undef DeleteFile
#endif

using namespace cyber;
using namespace cyber::editor;

namespace
{

// Recursively deletes a folder (test cleanup only).
bool RemoveTree(const std::string& path);

struct TreeRemoval
{
    std::string parent;
    bool ok = true;
};

bool RemoveEntry(void* user, const application::DirectoryEntry& entry)
{
    auto* removal = static_cast<TreeRemoval*>(user);
    const std::string child = removal->parent + "\\" + std::string(entry.name.Data(), entry.name.Size());
    if (entry.isDirectory)
    {
        removal->ok = RemoveTree(child) && removal->ok;
    }
    else
    {
        removal->ok = platform::DeleteFile(child.c_str()).IsOk() && removal->ok;
    }
    return true;
}

bool RemoveTree(const std::string& path)
{
    TreeRemoval removal{path};
    if (!application::ListDirectory(path.c_str(), RemoveEntry, &removal))
    {
        return false;
    }
    return application::RemoveEmptyDirectory(path.c_str()) && removal.ok;
}

// A fresh folder under %TEMP%, deleted with everything in it.
struct TempFolder
{
    std::string path;

    explicit TempFolder(const char* tag)
    {
#if CE_PLATFORM_WINDOWS
        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        char base[MAX_PATH * 3];
        WideCharToMultiByte(CP_UTF8, 0, temp, -1, base, sizeof(base), nullptr, nullptr);
        char name[128];
        std::snprintf(name, sizeof(name), "cyber_project_%s_%lu", tag, GetCurrentProcessId());
        path = std::string(base) + name;
#endif
        if (platform::Exists(path.c_str()))
        {
            (void)RemoveTree(path);
        }
        (void)platform::CreateDirectories(path.c_str());
    }

    ~TempFolder()
    {
        (void)RemoveTree(path);
    }
};

bool Exists(const std::string& path)
{
    return platform::Exists(path.c_str());
}

std::string ReadAll(const std::string& path)
{
    memory::HeapAllocator heap;
    auto read = platform::ReadFile(path.c_str(), heap);
    if (read.IsError())
    {
        return {};
    }
    return std::string(reinterpret_cast<const char*>(read.Value().Data()), read.Value().Size());
}

void WriteAll(const std::string& path, const std::string& text)
{
    (void)platform::WriteFile(path.c_str(), memory::Span<const memory::Byte>(
                                                reinterpret_cast<const memory::Byte*>(text.data()), text.size()));
}

bool LogContains(const EditorLog& log, const char* text)
{
    for (usize i = 0; i < log.Count(); ++i)
    {
        if (std::strstr(log.At(i).text.CStr(), text) != nullptr)
        {
            return true;
        }
    }
    return false;
}

bool SameFloats(const f32* a, const f32* b, usize count)
{
    return std::memcmp(a, b, count * sizeof(f32)) == 0;
}

// Every saved property of every object, collections and selection.
void ExpectSameScene(Scene& a, Scene& b)
{
    CE_REQUIRE(a.ObjectCount() == b.ObjectCount());
    CE_REQUIRE(a.ScriptCount() == b.ScriptCount());
    for (usize s = 0; s < a.ScriptCount(); ++s)
    {
        // Scripts load in file-name order; compare by name.
        bool found = false;
        for (usize t = 0; t < b.ScriptCount() && !found; ++t)
        {
            if (std::string(a.Script(s).name.CStr()) == b.Script(t).name.CStr())
            {
                found = true;
                CE_EXPECT_EQ(std::string(a.Script(s).flow.CStr()), std::string(b.Script(t).flow.CStr()));
            }
        }
        CE_EXPECT_TRUE(found);
    }
    CE_EXPECT_EQ(std::string(a.Name().CStr()), std::string(b.Name().CStr()));
    CE_EXPECT_TRUE(a.UnitScale() == b.UnitScale());
    CE_REQUIRE(a.CollectionCount() == b.CollectionCount());
    for (usize c = 0; c < a.CollectionCount(); ++c)
    {
        CE_EXPECT_EQ(std::string(a.Collection(c).name.CStr()), std::string(b.Collection(c).name.CStr()));
        CE_EXPECT_EQ(a.Collection(c).visibleInViewport, b.Collection(c).visibleInViewport);
    }
    CE_EXPECT_EQ(a.ActiveCollection(), b.ActiveCollection());
    CE_EXPECT_EQ(a.ActiveIndex(), b.ActiveIndex());
    for (usize i = 0; i < a.ObjectCount(); ++i)
    {
        const SceneObject& x = a.Object(i);
        const SceneObject& y = b.Object(i);
        CE_EXPECT_EQ(x.id, y.id);
        CE_EXPECT_EQ(std::string(x.name.CStr()), std::string(y.name.CStr()));
        CE_EXPECT_TRUE(x.kind == y.kind);
        CE_EXPECT_TRUE(x.kind != ObjectKind::Mesh || x.shape == y.shape);
        CE_EXPECT_EQ(std::string(x.flow.CStr()), std::string(y.flow.CStr()));
        CE_EXPECT_EQ(x.collection, y.collection);
        CE_EXPECT_TRUE(SameFloats(x.location, y.location, 3));
        CE_EXPECT_TRUE(SameFloats(x.rotation, y.rotation, 3));
        CE_EXPECT_TRUE(SameFloats(x.scale, y.scale, 3));
        CE_EXPECT_EQ(x.visibleInViewport, y.visibleInViewport);
        CE_EXPECT_EQ(x.visibleInRender, y.visibleInRender);
        CE_EXPECT_EQ(x.selectable, y.selectable);
        CE_EXPECT_EQ(x.selected, y.selected);
        if (x.kind == ObjectKind::Mesh)
        {
            CE_EXPECT_EQ(x.hasHitbox, y.hasHitbox);
            const SurfaceMaterial& m = x.material;
            const SurfaceMaterial& n = y.material;
            CE_EXPECT_TRUE(SameFloats(m.baseColor, n.baseColor, 3));
            CE_EXPECT_TRUE(m.roughness == n.roughness && m.metallic == n.metallic && m.specular == n.specular);
            CE_EXPECT_TRUE(m.transmission == n.transmission && m.ior == n.ior);
            CE_EXPECT_TRUE(SameFloats(m.emissionColor, n.emissionColor, 3));
            CE_EXPECT_TRUE(m.emissionStrength == n.emissionStrength);
            CE_EXPECT_TRUE(m.pattern == n.pattern && m.patternScale == n.patternScale);
            CE_EXPECT_TRUE(SameFloats(m.patternColor, n.patternColor, 3));
        }
        if (x.kind == ObjectKind::Light)
        {
            CE_EXPECT_TRUE(x.sun.strength == y.sun.strength && x.sun.angleDegrees == y.sun.angleDegrees);
        }
    }
}

i32 IndexOf(Scene& scene, const char* name)
{
    for (usize i = 0; i < scene.ObjectCount(); ++i)
    {
        if (std::strcmp(scene.Object(i).name.CStr(), name) == 0)
        {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

// The id in an object folder's header.
std::string IdInFolder(const std::string& folder)
{
    const std::string text = ReadAll(folder + "\\object.cyber");
    const usize at = text.find("#id ");
    return at == std::string::npos ? std::string() : text.substr(at + 4, 16);
}

std::string Hex(u64 id)
{
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(id));
    return text;
}

}  // namespace

CE_TEST(NewObjectsGetUniqueIds)
{
    memory::HeapAllocator heap;
    Scene scene(heap);
    scene.PopulateDefault();
    // Objects added later get one too (works globally, not only the demo).
    SceneObject* added = scene.AddObject("Added", ObjectKind::Mesh);
    CE_REQUIRE(added != nullptr);
    for (usize i = 0; i < scene.ObjectCount(); ++i)
    {
        CE_EXPECT_TRUE(scene.Object(i).id != 0);
        for (usize j = i + 1; j < scene.ObjectCount(); ++j)
        {
            CE_EXPECT_TRUE(scene.Object(i).id != scene.Object(j).id);
        }
    }
    CE_EXPECT_TRUE(scene.FindObject(added->id) == added);
}

CE_TEST(NamesBecomeSafeFolders)
{
    memory::HeapAllocator heap;
    memory::String out(heap);
    SafeFolderName("Crate", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("Crate"));
    SafeFolderName("a<b>c:d\"e/f\\g|h?i*j", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("a_b_c_d_e_f_g_h_i_j"));
    SafeFolderName("  trailing. . ", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("trailing"));
    SafeFolderName("", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("Object"));
    SafeFolderName("...", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("Object"));
    SafeFolderName("CON", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("CON_"));
    SafeFolderName("com1.txt", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("com1.txt_"));
    SafeFolderName("Caf\xC3\xA9", out);
    CE_EXPECT_EQ(std::string(out.CStr()), std::string("Caf\xC3\xA9"));

    char reason[96];
    CE_EXPECT_TRUE(IsValidProjectName("My Game", reason, sizeof(reason)));
    CE_EXPECT_FALSE(IsValidProjectName("", reason, sizeof(reason)));
    CE_EXPECT_FALSE(IsValidProjectName("a/b", reason, sizeof(reason)));
    CE_EXPECT_FALSE(IsValidProjectName("ends.", reason, sizeof(reason)));
    CE_EXPECT_FALSE(IsValidProjectName(" lead", reason, sizeof(reason)));
    CE_EXPECT_FALSE(IsValidProjectName("nul", reason, sizeof(reason)));
    CE_EXPECT_TRUE(reason[0] != '\0');
}

CE_TEST(SaveAndOpenRoundTripsEverything)
{
    memory::HeapAllocator heap;
    TempFolder temp("roundtrip");
    EditorLog log(heap);
    Scene scene(heap);
    scene.PopulateDefault();
    // Values no default has, a non-ASCII name, a hidden collection, a
    // selection with an active object.
    scene.Object(1).location[0] = 0.1f;
    scene.Object(1).rotation[2] = -33.333f;
    scene.Object(1).material.roughness = 0.123456789f;
    scene.Object(1).material.pattern = SurfacePattern::Marble;
    scene.Object(1).hasHitbox = false;
    (void)scene.Object(2).name.TryAssign("Caf\xC3\xA9 \"quoted\" / slash");
    scene.Collection(0).visibleInViewport = false;
    scene.UnitScale() = 0.01f;
    scene.ClearSelection();
    scene.Select(3, true);
    scene.Select(1, true);
    (void)scene.AddCollection("Props");
    if (SceneObject* added = scene.AddObject("Later", ObjectKind::Mesh))
    {
        added->shape = MeshShape::Cylinder;
    }
    EditorView view;
    view.target[0] = 3.25f;
    view.target[2] = -0.7f;
    view.distance = 9.5f;
    view.yawDegrees = 12.345f;
    view.pitchDegrees = -40.0f;
    view.workspace = 1;
    scene.RecordView(view);

    Project project(heap);
    CE_REQUIRE(project.Create(temp.path.c_str(), "Round Trip", scene, log));
    const std::string folder = temp.path + "\\Round Trip";
    CE_EXPECT_TRUE(Exists(folder + "\\Round Trip.cyber"));
    CE_EXPECT_TRUE(Exists(folder + "\\Levels\\Main.cyber"));
    CE_EXPECT_TRUE(Exists(folder + "\\Scripts"));
    CE_EXPECT_TRUE(Exists(folder + "\\Objects\\Later\\object.cyber"));
    CE_EXPECT_TRUE(Exists(folder + "\\Objects\\Later\\material.cyber"));
    CE_EXPECT_TRUE(Exists(folder + "\\Objects\\Caf\xC3\xA9 _quoted_ _ slash\\object.cyber"));
    // No temporary files are left behind.
    CE_EXPECT_FALSE(Exists(folder + "\\Levels\\Main.cyber.tmp"));
    // Cameras and lights have no material file.
    CE_EXPECT_FALSE(Exists(folder + "\\Objects\\Camera\\material.cyber"));

    Scene reopened(heap);
    Project second(heap);
    CE_REQUIRE(second.Open(folder.c_str(), reopened, log));
    CE_EXPECT_EQ(std::string(second.Name().Data(), second.Name().Size()), std::string("Round Trip"));
    ExpectSameScene(scene, reopened);
    // The view comes back, and viewports are told to move to it.
    const EditorView& restored = reopened.View();
    CE_EXPECT_TRUE(restored.valid);
    CE_EXPECT_TRUE(SameFloats(restored.target, view.target, 3));
    CE_EXPECT_TRUE(restored.distance == view.distance && restored.yawDegrees == view.yawDegrees &&
                   restored.pitchDegrees == view.pitchDegrees);
    CE_EXPECT_EQ(restored.workspace, u8{1});
    CE_EXPECT_TRUE(reopened.ViewSerial() != 0);
    CE_EXPECT_EQ(log.CountOf(LogSeverity::Error), usize{0});
    CE_EXPECT_EQ(log.CountOf(LogSeverity::Warning), usize{0});

    // Saving again unchanged rewrites nothing.
    CE_REQUIRE(second.Save(reopened, log));
    CE_EXPECT_TRUE(LogContains(log, "0 files written"));
}

CE_TEST(RenamesSwapsAndDeletesMoveFolders)
{
    memory::HeapAllocator heap;
    TempFolder temp("rename");
    EditorLog log(heap);
    Scene scene(heap);
    SceneObject* a = scene.AddObject("Alpha", ObjectKind::Mesh);
    SceneObject* b = scene.AddObject("Beta", ObjectKind::Mesh);
    SceneObject* c = scene.AddObject("Gamma", ObjectKind::Mesh);
    CE_REQUIRE(a != nullptr && b != nullptr && c != nullptr);
    const u64 idA = a->id;
    const u64 idB = b->id;
    Project project(heap);
    CE_REQUIRE(project.Create(temp.path.c_str(), "Renames", scene, log));
    const std::string objects = temp.path + "\\Renames\\Objects";

    // Swap two names, change only the case of a third, and add a user file.
    (void)a->name.TryAssign("Beta");
    (void)b->name.TryAssign("Alpha");
    (void)c->name.TryAssign("GAMMA");
    WriteAll(objects + "\\Gamma\\notes.txt", "mine");
    CE_REQUIRE(project.Save(scene, log));
    CE_EXPECT_EQ(IdInFolder(objects + "\\Beta"), Hex(idA));
    CE_EXPECT_EQ(IdInFolder(objects + "\\Alpha"), Hex(idB));
    CE_EXPECT_TRUE(ReadAll(objects + "\\GAMMA\\notes.txt") == "mine");

    // Deleting an object removes its files; a folder holding user files
    // stays.
    scene.RemoveObject(2);
    CE_REQUIRE(project.Save(scene, log));
    CE_EXPECT_FALSE(Exists(objects + "\\GAMMA\\object.cyber"));
    CE_EXPECT_TRUE(Exists(objects + "\\GAMMA\\notes.txt"));
    scene.RemoveObject(1);
    CE_REQUIRE(project.Save(scene, log));
    CE_EXPECT_FALSE(Exists(objects + "\\Alpha"));

    // Two objects whose names differ only by case get separate folders, and
    // a new object never takes the kept user folder.
    SceneObject* d = scene.AddObject("beta", ObjectKind::Mesh);
    SceneObject* e = scene.AddObject("Gamma", ObjectKind::Light);
    CE_REQUIRE(d != nullptr && e != nullptr);
    CE_REQUIRE(project.Save(scene, log));
    CE_EXPECT_TRUE(Exists(objects + "\\beta (2)\\object.cyber"));
    CE_EXPECT_TRUE(Exists(objects + "\\Gamma (2)\\object.cyber"));

    Scene reopened(heap);
    Project second(heap);
    CE_REQUIRE(second.Open((temp.path + "\\Renames").c_str(), reopened, log));
    ExpectSameScene(scene, reopened);
}

CE_TEST(OpensFromLinksAndInnerFiles)
{
    memory::HeapAllocator heap;
    TempFolder temp("links");
    EditorLog log(heap);
    Scene scene(heap);
    scene.PopulateDefault();
    Project project(heap);
    CE_REQUIRE(project.Create(temp.path.c_str(), "Linked", scene, log));
    const std::string link = temp.path + "\\Linked shortcut.cyber";
    CE_REQUIRE(project.ExportLink(link.c_str(), log));
    CE_EXPECT_TRUE(ReadAll(link).rfind("#cyber 1 project-link\n", 0) == 0);

    const std::string paths[] = {
        link,
        temp.path + "\\Linked\\Linked.cyber",
        temp.path + "\\Linked\\Levels\\Main.cyber",
        temp.path + "\\Linked\\Objects\\Camera\\object.cyber",
        temp.path + "\\Linked\\",
    };
    for (const std::string& path : paths)
    {
        Scene opened(heap);
        Project other(heap);
        CE_EXPECT_TRUE(other.Open(path.c_str(), opened, log));
        CE_EXPECT_EQ(opened.ObjectCount(), scene.ObjectCount());
    }

    memory::DynamicArray<ProjectListing> listings(heap);
    CE_REQUIRE(ListProjects(temp.path.c_str(), heap, listings));
    CE_REQUIRE(listings.Size() == 1);
    CE_EXPECT_EQ(std::string(listings[0].name.CStr()), std::string("Linked"));

    // Creating over an existing folder is refused.
    Project duplicate(heap);
    CE_EXPECT_FALSE(duplicate.Create(temp.path.c_str(), "Linked", scene, log));
}

CE_TEST(FlowsAndFreeScriptsAreSaved)
{
    memory::HeapAllocator heap;
    TempFolder temp("flows");
    EditorLog log(heap);
    Scene scene(heap);
    scene.PopulateDefault();
    const char* walk = "from cyber import *\n\nspeed = 5.0\n\n\n@on_key_held('W')\ndef walk():\n"
                       "    move(forward() * speed)\n\n#@layout\n#@ walk 0 0\n#@ walk/0 300 0\n";
    CE_REQUIRE(scene.Object(1).flow.TryAssign(walk));
    SceneScript* rules = scene.AddScript("Game Rules");
    SceneScript* odd = scene.AddScript("odd/name: \xC3\xA9");
    CE_REQUIRE(rules != nullptr && odd != nullptr);
    CE_REQUIRE(rules->flow.TryAssign("from cyber import *\n\nscore = 0\n"));
    CE_REQUIRE(odd->flow.TryAssign("from cyber import *\n"));

    Project project(heap);
    CE_REQUIRE(project.Create(temp.path.c_str(), "Flows", scene, log));
    const std::string folder = temp.path + "\\Flows";
    const std::string objectFolder = folder + "\\Objects\\" + scene.Object(1).name.CStr();
    const std::string flowFile = objectFolder + "\\flow.cyber";
    const std::string text = ReadAll(flowFile);
    // Header, then the body exactly as the editor holds it: valid Python.
    CE_EXPECT_EQ(text.substr(0, 21), std::string("#cyber 1 flow\n#object"));
    CE_EXPECT_TRUE(text.find(Hex(scene.Object(1).id)) != std::string::npos);
    CE_EXPECT_TRUE(text.size() > std::strlen(walk) && text.substr(text.size() - std::strlen(walk)) == walk);
    // Objects without a Flow have no flow file.
    CE_EXPECT_FALSE(Exists(folder + "\\Objects\\Camera\\flow.cyber"));
    CE_EXPECT_TRUE(Exists(folder + "\\Scripts\\Game Rules.cyber"));
    CE_EXPECT_TRUE(Exists(folder + "\\Scripts\\odd_name_ \xC3\xA9.cyber"));

    Scene reopened(heap);
    Project second(heap);
    CE_REQUIRE(second.Open(folder.c_str(), reopened, log));
    ExpectSameScene(scene, reopened);
    CE_EXPECT_EQ(log.CountOf(LogSeverity::Error), usize{0});

    // Renaming a script moves its file; removing one deletes it; a Flow
    // taken off an object deletes its file. A file the user put there stays.
    WriteAll(folder + "\\Scripts\\notes.cyber", "#cyber 1 flow\n\nprint('mine')\n");
    for (usize i = 0; i < reopened.ScriptCount(); ++i)
    {
        if (std::string(reopened.Script(i).name.CStr()) == "Game Rules")
        {
            CE_REQUIRE(reopened.Script(i).name.TryAssign("Rules"));
        }
    }
    for (usize i = 0; i < reopened.ScriptCount(); ++i)
    {
        if (std::string(reopened.Script(i).name.CStr()) != "Rules")
        {
            reopened.RemoveScript(i);
            break;
        }
    }
    reopened.Object(1).flow.Clear();
    CE_REQUIRE(second.Save(reopened, log));
    CE_EXPECT_TRUE(Exists(folder + "\\Scripts\\Rules.cyber"));
    CE_EXPECT_FALSE(Exists(folder + "\\Scripts\\Game Rules.cyber"));
    CE_EXPECT_FALSE(Exists(folder + "\\Scripts\\odd_name_ \xC3\xA9.cyber"));
    CE_EXPECT_TRUE(Exists(folder + "\\Scripts\\notes.cyber"));
    CE_EXPECT_FALSE(Exists(flowFile));

    // The user's script loads too (named after its file), and a script named
    // like the user's file never overwrites it.
    Scene third(heap);
    Project another(heap);
    CE_REQUIRE(another.Open(folder.c_str(), third, log));
    CE_EXPECT_EQ(third.ScriptCount(), usize{2});
    SceneScript* clash = third.AddScript("NOTES");
    CE_REQUIRE(clash != nullptr);
    CE_REQUIRE(clash->flow.TryAssign("from cyber import *\n"));
    // "notes" was read by this project, so it is the project's own script
    // now; the new NOTES gets its own file.
    CE_REQUIRE(another.Save(third, log));
    CE_EXPECT_TRUE(ReadAll(folder + "\\Scripts\\notes.cyber").find("print('mine')") != std::string::npos);
    CE_EXPECT_TRUE(Exists(folder + "\\Scripts\\NOTES (2).cyber"));
}

CE_TEST(BrokenFilesAreReportedNotFatal)
{
    memory::HeapAllocator heap;
    TempFolder temp("broken");
    EditorLog log(heap);
    Scene scene(heap);
    scene.PopulateDefault();
    const usize count = scene.ObjectCount();
    Project project(heap);
    CE_REQUIRE(project.Create(temp.path.c_str(), "Broken", scene, log));
    const std::string folder = temp.path + "\\Broken";

    // A broken object file: the project opens without that object.
    const std::string cameraFile = folder + "\\Objects\\Camera\\object.cyber";
    const std::string camera = ReadAll(cameraFile);
    WriteAll(cameraFile, "#cyber 1 object\n#id 0000000000000001\n\nname = \"unterminated\n");
    Scene opened(heap);
    Project second(heap);
    log.Clear();
    CE_REQUIRE(second.Open(folder.c_str(), opened, log));
    CE_EXPECT_EQ(opened.ObjectCount(), count - 1);
    CE_EXPECT_TRUE(LogContains(log, "object.cyber:4:"));
    WriteAll(cameraFile, camera);

    // Unknown keys are ignored with a warning; wrong types keep defaults.
    const std::string materialFile = folder + "\\Objects\\Floor\\material.cyber";
    WriteAll(materialFile, "#cyber 1 material\n\nroughness = \"rough\"\nfuture_key = 1\n");
    log.Clear();
    Scene warned(heap);
    CE_REQUIRE(second.Open(folder.c_str(), warned, log));
    CE_EXPECT_TRUE(LogContains(log, "future_key"));
    CE_EXPECT_TRUE(LogContains(log, "roughness"));
    CE_EXPECT_EQ(warned.ObjectCount(), count);

    // A broken level: opening fails and the scene is left as it was.
    const std::string levelFile = folder + "\\Levels\\Main.cyber";
    WriteAll(levelFile, "#cyber 9 level\n");
    Scene untouched(heap);
    untouched.PopulateDefault();
    const u64 firstId = untouched.Object(0).id;
    log.Clear();
    CE_EXPECT_FALSE(second.Open(folder.c_str(), untouched, log));
    CE_EXPECT_EQ(untouched.Object(0).id, firstId);
    CE_EXPECT_TRUE(LogContains(log, "newer than this engine"));

    // Not a project at all.
    Scene other(heap);
    CE_EXPECT_FALSE(second.Open(temp.path.c_str(), other, log));
}
