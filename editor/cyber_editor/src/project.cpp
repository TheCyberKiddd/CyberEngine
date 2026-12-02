#include <cyber/application/file_system.h>
#include <cyber/editor/editor_shell.h>
#include <cyber/editor/log.h>
#include <cyber/editor/project.h>
#include <cyber/editor/scene.h>
#include <cyber/engine/version_generated.h>
#include <cyber/platform/filesystem.h>
#include <cyber/serialization/cyber_text.h>

#include <cstdio>
#include <cstring>
#include <utility>

// <windows.h> may be included through other headers in unity builds.
#ifdef DeleteFile
#undef DeleteFile
#endif

namespace cyber::editor
{
namespace
{

using memory::String;
using memory::StringView;
using serialization::kNoSection;
using serialization::TextDocument;
using serialization::TextError;
using serialization::TextValue;
using serialization::TextValueType;
using serialization::TextWriter;

constexpr char kSeparator = '\\';
constexpr usize kMaxProjectName = 64;
constexpr const char* kStartLevel = "Levels/Main.cyber";

// ---------------------------------------------------------------------------
// Names and paths

char LowerAscii(char c) noexcept
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool EqualsIgnoreCase(StringView a, StringView b) noexcept
{
    if (a.Size() != b.Size())
    {
        return false;
    }
    for (usize i = 0; i < a.Size(); ++i)
    {
        if (LowerAscii(a[i]) != LowerAscii(b[i]))
        {
            return false;
        }
    }
    return true;
}

bool IsForbiddenNameChar(char c) noexcept
{
    const auto byte = static_cast<unsigned char>(c);
    return byte < 0x20 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' ||
           c == '?' || c == '*';
}

// CON, PRN, AUX, NUL, COM1-9 and LPT1-9 name devices on Windows, also with
// an extension ("nul.txt").
bool IsReservedDeviceName(StringView name) noexcept
{
    usize stem = name.Find('.');
    if (stem == memory::kInvalidIndex)
    {
        stem = name.Size();
    }
    const StringView base = name.Substr(0, stem);
    const char* plain[] = {"con", "prn", "aux", "nul"};
    for (const char* reserved : plain)
    {
        if (EqualsIgnoreCase(base, reserved))
        {
            return true;
        }
    }
    if (base.Size() == 4 && (EqualsIgnoreCase(base.Substr(0, 3), "com") || EqualsIgnoreCase(base.Substr(0, 3), "lpt")) &&
        base[3] >= '1' && base[3] <= '9')
    {
        return true;
    }
    return false;
}

// `out` = `base` + separator + `name`.
bool JoinPath(String& out, StringView base, StringView name) noexcept
{
    out.Clear();
    if (!out.TryAppend(base))
    {
        return false;
    }
    if (!base.Empty() && base[base.Size() - 1] != '\\' && base[base.Size() - 1] != '/' && !out.TryAppend(kSeparator))
    {
        return false;
    }
    return out.TryAppend(name);
}

// The folder that holds `path` (no trailing separator).
StringView ParentOf(StringView path) noexcept
{
    usize end = path.Size();
    while (end > 0 && (path[end - 1] == '\\' || path[end - 1] == '/'))
    {
        --end;
    }
    while (end > 0 && path[end - 1] != '\\' && path[end - 1] != '/')
    {
        --end;
    }
    while (end > 1 && (path[end - 1] == '\\' || path[end - 1] == '/'))
    {
        --end;
    }
    return path.Substr(0, end);
}

// The last path component.
StringView LeafOf(StringView path) noexcept
{
    usize end = path.Size();
    while (end > 0 && (path[end - 1] == '\\' || path[end - 1] == '/'))
    {
        --end;
    }
    usize start = end;
    while (start > 0 && path[start - 1] != '\\' && path[start - 1] != '/')
    {
        --start;
    }
    return path.Substr(start, end - start);
}

// Copies `path` with every '/' turned into '\' and no trailing separator.
bool NormalizePath(String& out, StringView path) noexcept
{
    out.Clear();
    // Keep "C:\" whole; drop any other trailing separator.
    usize end = path.Size();
    while (end > 3 && (path[end - 1] == '\\' || path[end - 1] == '/'))
    {
        --end;
    }
    for (usize i = 0; i < end; ++i)
    {
        if (!out.TryAppend(path[i] == '/' ? kSeparator : path[i]))
        {
            return false;
        }
    }
    return true;
}

void FormatId(u64 id, char (&out)[17]) noexcept
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 15; i >= 0; --i)
    {
        out[i] = digits[id & 0xF];
        id >>= 4;
    }
    out[16] = '\0';
}

bool ParseId(StringView text, u64& out) noexcept
{
    if (text.Size() != 16)
    {
        return false;
    }
    u64 value = 0;
    for (usize i = 0; i < 16; ++i)
    {
        const char c = text[i];
        u64 digit = 0;
        if (c >= '0' && c <= '9')
        {
            digit = static_cast<u64>(c - '0');
        }
        else if (c >= 'a' && c <= 'f')
        {
            digit = static_cast<u64>(c - 'a' + 10);
        }
        else if (c >= 'A' && c <= 'F')
        {
            digit = static_cast<u64>(c - 'A' + 10);
        }
        else
        {
            return false;
        }
        value = (value << 4) | digit;
    }
    if (value == 0)
    {
        return false;
    }
    out = value;
    return true;
}

// ---------------------------------------------------------------------------
// Enumerations as text

const char* const kObjectTypes[] = {"mesh", "camera", "light"};
const char* const kShapes[] = {"box", "sphere", "cylinder", "plane"};
const char* const kPatterns[] = {"none", "tiles", "plaster", "marble", "water", "wood", "brushed", "grid"};
// In editor::Workspace order.
const char* const kWorkspaces[] = {"layout", "modeling", "overview"};
constexpr usize kWorkspaceCount = sizeof(kWorkspaces) / sizeof(kWorkspaces[0]);

static_assert(kWorkspaceCount == static_cast<usize>(Workspace::Count));

static_assert(sizeof(kShapes) / sizeof(kShapes[0]) == static_cast<usize>(MeshShape::Count));
static_assert(sizeof(kPatterns) / sizeof(kPatterns[0]) == static_cast<usize>(SurfacePattern::Count));

template <usize N>
bool LookUp(const char* const (&names)[N], StringView text, usize& out) noexcept
{
    for (usize i = 0; i < N; ++i)
    {
        if (text.Equals(names[i]))
        {
            out = i;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Files

bool ReadText(const String& path, memory::Allocator& allocator, memory::DynamicArray<memory::Byte>& out) noexcept
{
    auto read = platform::ReadFile(path.CStr(), allocator);
    if (read.IsError())
    {
        return false;
    }
    out = std::move(read.Value());
    return true;
}

StringView AsText(const memory::DynamicArray<memory::Byte>& bytes) noexcept
{
    return StringView(reinterpret_cast<const char*>(bytes.Data()), bytes.Size());
}

// Writes `text` to `path` unless the file already holds exactly that text.
// The new contents go to "<path>.tmp" first and then replace the file in one
// step, so a crash never leaves a half-written file.
enum class WriteOutcome
{
    Unchanged,
    Written,
    Failed,
};

WriteOutcome WriteFileAtomically(const String& path, StringView text, memory::Allocator& allocator) noexcept
{
    memory::DynamicArray<memory::Byte> existing(allocator);
    if (ReadText(path, allocator, existing) && AsText(existing).Equals(text))
    {
        return WriteOutcome::Unchanged;
    }
    String temporary(allocator);
    if (!temporary.TryAssign(path.View()) || !temporary.TryAppend(".tmp"))
    {
        return WriteOutcome::Failed;
    }
    const auto* bytes = reinterpret_cast<const memory::Byte*>(text.Data());
    if (platform::WriteFile(temporary.CStr(), memory::Span<const memory::Byte>(bytes, text.Size())).IsError())
    {
        return WriteOutcome::Failed;
    }
    if (!application::AtomicReplace(temporary.CStr(), path.CStr()))
    {
        (void)platform::DeleteFile(temporary.CStr());
        return WriteOutcome::Failed;
    }
    return WriteOutcome::Written;
}

// Reads and parses a .cyber file of `kind`. Problems go to the log with the
// file, line and column.
bool ReadDocument(const String& path, StringView kind, TextDocument& document, memory::Allocator& allocator,
                  EditorLog& log) noexcept
{
    memory::DynamicArray<memory::Byte> bytes(allocator);
    if (!ReadText(path, allocator, bytes))
    {
        log.Error("Could not read %s", path.CStr());
        return false;
    }
    TextError error;
    if (!document.Parse(AsText(bytes), error))
    {
        if (error.line != 0)
        {
            log.Error("%s:%u:%u: %s", path.CStr(), error.line, error.column, error.message);
        }
        else
        {
            log.Error("%s: %s", path.CStr(), error.message);
        }
        return false;
    }
    if (!document.Kind().Equals(kind))
    {
        log.Error("%s is a \"%.*s\" file, expected \"%.*s\"", path.CStr(), static_cast<int>(document.Kind().Size()),
                  document.Kind().Data(), static_cast<int>(kind.Size()), kind.Data());
        return false;
    }
    return true;
}

// Reports keys this engine does not know. `known` lists "key" for root keys
// and "section.key" for keys inside sections; unknown keys are ignored
// (a newer engine may have written them) but never silently.
template <usize N>
void ReportUnknownKeys(const TextDocument& document, const String& path, const char* const (&known)[N],
                       EditorLog& log) noexcept
{
    for (usize e = 0; e < document.EntryCount(); ++e)
    {
        const StringView section = document.SectionName(document.EntrySection(e));
        const StringView key = document.EntryKey(e);
        bool found = false;
        for (usize k = 0; k < N && !found; ++k)
        {
            const StringView entry = known[k];
            const usize dot = entry.Find('.');
            if (dot == memory::kInvalidIndex)
            {
                found = section.Empty() && entry.Equals(key);
            }
            else
            {
                found = entry.Substr(0, dot).Equals(section) && entry.Substr(dot + 1, entry.Size() - dot - 1).Equals(key);
            }
        }
        if (!found)
        {
            log.Warning("%s:%u: unknown key \"%.*s\" ignored", path.CStr(), document.EntryLine(e),
                        static_cast<int>(key.Size()), key.Data());
        }
    }
}

// Typed reads that keep the default when a key is missing and warn when a
// key holds the wrong type.
struct Reader
{
    const TextDocument& document;
    const String& path;
    EditorLog& log;

    void WrongType(u32 section, StringView key, const char* expected) const noexcept
    {
        (void)section;
        log.Warning("%s: \"%.*s\" should be %s; default kept", path.CStr(), static_cast<int>(key.Size()), key.Data(),
                    expected);
    }

    void Float(u32 section, StringView key, f32& out) const noexcept
    {
        if (document.Find(section, key) != nullptr && !document.GetFloat(section, key, out))
        {
            WrongType(section, key, "a number");
        }
    }

    void Floats(u32 section, StringView key, f32* out, usize count) const noexcept
    {
        if (document.Find(section, key) != nullptr && !document.GetFloats(section, key, out, count))
        {
            WrongType(section, key, count == 3 ? "a list of 3 numbers" : "a list of numbers");
        }
    }

    void Bool(u32 section, StringView key, bool& out) const noexcept
    {
        if (document.Find(section, key) != nullptr && !document.GetBool(section, key, out))
        {
            WrongType(section, key, "true or false");
        }
    }

    bool Text(u32 section, StringView key, StringView& out) const noexcept
    {
        if (document.Find(section, key) == nullptr)
        {
            return false;
        }
        if (!document.GetString(section, key, out))
        {
            WrongType(section, key, "text in quotes");
            return false;
        }
        return true;
    }

    template <usize N>
    void Enum(u32 section, StringView key, const char* const (&names)[N], usize& out) const noexcept
    {
        StringView text;
        if (!Text(section, key, text))
        {
            return;
        }
        if (!LookUp(names, text, out))
        {
            log.Warning("%s: unknown %.*s \"%.*s\"; default kept", path.CStr(), static_cast<int>(key.Size()),
                        key.Data(), static_cast<int>(text.Size()), text.Data());
        }
    }
};

// ---------------------------------------------------------------------------
// Writing

void WriteObject(const Scene& scene, const SceneObject& object, String& out) noexcept
{
    char id[17];
    FormatId(object.id, id);
    TextWriter writer(out);
    writer.Begin("object");
    writer.HeaderField("id", id);
    writer.HeaderField("engine", CE_VERSION_STRING);
    writer.String("name", object.name.View());
    writer.String("type", kObjectTypes[static_cast<usize>(object.kind)]);
    if (object.kind == ObjectKind::Mesh)
    {
        writer.String("shape", kShapes[static_cast<usize>(object.shape)]);
    }
    writer.String("collection",
                  object.collection == kSceneCollection ? StringView() : StringView(scene.CollectionNameOf(object.collection)));
    writer.Floats("location", object.location, 3);
    writer.Floats("rotation", object.rotation, 3);
    writer.Floats("scale", object.scale, 3);
    writer.Bool("visible_in_viewport", object.visibleInViewport);
    writer.Bool("visible_in_render", object.visibleInRender);
    writer.Bool("selectable", object.selectable);
    if (object.kind == ObjectKind::Mesh)
    {
        writer.Bool("hitbox", object.hasHitbox);
    }
    if (object.kind == ObjectKind::Light)
    {
        writer.Section("sun");
        writer.Float("strength", object.sun.strength);
        writer.Float("angle", object.sun.angleDegrees);
    }
}

void WriteMaterial(const SceneObject& object, String& out) noexcept
{
    const SurfaceMaterial& m = object.material;
    TextWriter writer(out);
    writer.Begin("material");
    writer.HeaderField("engine", CE_VERSION_STRING);
    writer.Floats("base_color", m.baseColor, 3);
    writer.Float("roughness", m.roughness);
    writer.Float("metallic", m.metallic);
    writer.Float("specular", m.specular);
    writer.Float("transmission", m.transmission);
    writer.Float("ior", m.ior);
    writer.Floats("emission_color", m.emissionColor, 3);
    writer.Float("emission_strength", m.emissionStrength);
    writer.String("pattern", kPatterns[static_cast<usize>(m.pattern)]);
    writer.Float("pattern_scale", m.patternScale);
    writer.Floats("pattern_color", m.patternColor, 3);
}

bool WriteLevel(Scene& scene, String& out, memory::Allocator& allocator) noexcept
{
    TextWriter writer(out);
    writer.Begin("level");
    writer.HeaderField("engine", CE_VERSION_STRING);
    writer.String("name", scene.Name().View());
    writer.Float("unit_scale", scene.UnitScale());
    writer.String("active_collection", scene.ActiveCollection() == kSceneCollection
                                           ? StringView()
                                           : StringView(scene.CollectionNameOf(scene.ActiveCollection())));

    // Ids as text: objects in outliner order, then the selection.
    const usize count = scene.ObjectCount();
    memory::DynamicArray<char> idText(allocator);
    memory::DynamicArray<StringView> ids(allocator);
    memory::DynamicArray<StringView> selected(allocator);
    if (!idText.TryResize(count * 17) || !ids.TryReserve(count) || !selected.TryReserve(count))
    {
        return false;
    }
    StringView active;
    for (usize i = 0; i < count; ++i)
    {
        const SceneObject& object = scene.Object(i);
        char id[17];
        FormatId(object.id, id);
        std::memcpy(idText.Data() + i * 17, id, 17);
        const StringView view(idText.Data() + i * 17, 16);
        (void)ids.TryPushBack(view);
        if (object.selected)
        {
            (void)selected.TryPushBack(view);
        }
        if (scene.ActiveIndex() == static_cast<i32>(i))
        {
            active = view;
        }
    }
    writer.Strings("objects", ids.Data(), ids.Size());
    writer.Strings("selected", selected.Data(), selected.Size());
    writer.String("active", active);
    for (usize c = 0; c < scene.CollectionCount(); ++c)
    {
        writer.ArraySection("collection");
        writer.String("name", scene.Collection(c).name.View());
        writer.Bool("visible_in_viewport", scene.Collection(c).visibleInViewport);
    }
    const EditorView& view = scene.View();
    if (view.valid)
    {
        writer.Section("editor_view");
        writer.String("workspace", kWorkspaces[view.workspace < kWorkspaceCount ? view.workspace : 0]);
        writer.Floats("target", view.target, 3);
        writer.Float("distance", view.distance);
        writer.Float("yaw", view.yawDegrees);
        writer.Float("pitch", view.pitchDegrees);
    }
    return writer.Ok();
}

bool WriteProjectFile(StringView name, String& out) noexcept
{
    TextWriter writer(out);
    writer.Begin("project");
    writer.HeaderField("engine", CE_VERSION_STRING);
    writer.String("name", name);
    writer.String("start_level", kStartLevel);
    return writer.Ok();
}

// ---------------------------------------------------------------------------
// Reading

struct FolderList
{
    memory::DynamicArray<String>* names;
    memory::Allocator* allocator;
    bool ok = true;
};

bool CollectFolder(void* user, const application::DirectoryEntry& entry) noexcept
{
    auto* list = static_cast<FolderList*>(user);
    // Hidden folders are skipped, except a ".renaming-" folder that a save
    // interrupted between its two rename steps: its object is still loaded
    // and the next save gives it its proper name.
    if (!entry.isDirectory || (entry.name.StartsWith(".") && !entry.name.StartsWith(".renaming-")))
    {
        return true;
    }
    String* name = list->names->TryEmplaceBack(*list->allocator);
    if (name == nullptr || !name->TryAssign(entry.name))
    {
        list->ok = false;
        return false;
    }
    return true;
}

bool ListFolders(const String& path, memory::DynamicArray<String>& out, memory::Allocator& allocator) noexcept
{
    out.Clear();
    FolderList list{&out, &allocator};
    if (!platform::IsDirectory(path.CStr()))
    {
        return true;
    }
    return application::ListDirectory(path.CStr(), CollectFolder, &list) && list.ok;
}

bool CollectCyberFile(void* user, const application::DirectoryEntry& entry) noexcept
{
    auto* list = static_cast<FolderList*>(user);
    if (entry.isDirectory || !entry.name.EndsWith(kProjectExtension) || entry.name.StartsWith("."))
    {
        return true;
    }
    String* name = list->names->TryEmplaceBack(*list->allocator);
    if (name == nullptr || !name->TryAssign(entry.name))
    {
        list->ok = false;
        return false;
    }
    return true;
}

// The .cyber files directly in `path` (names only), sorted by name so loads
// are deterministic.
bool ListCyberFiles(const String& path, memory::DynamicArray<String>& out, memory::Allocator& allocator) noexcept
{
    out.Clear();
    FolderList list{&out, &allocator};
    if (!platform::IsDirectory(path.CStr()))
    {
        return true;
    }
    if (!application::ListDirectory(path.CStr(), CollectCyberFile, &list) || !list.ok)
    {
        return false;
    }
    for (usize i = 1; i < out.Size(); ++i)
    {
        for (usize j = i; j > 0 && out[j].View().ToStd() < out[j - 1].View().ToStd(); --j)
        {
            std::swap(out[j - 1], out[j]);
        }
    }
    return true;
}

// A flow file (ADR 0022): the #cyber header with one identifying field
// (`#object <id>` or `#name <script>`), then the body: Python and the node
// layout, exactly as the Flow editor holds it.
bool WriteFlowFile(String& out, StringView key, StringView value, StringView body) noexcept
{
    out.Clear();
    bool ok = out.TryAppend("#cyber 1 flow\n#") && out.TryAppend(key) && out.TryAppend(' ');
    // Header values are one line.
    for (usize i = 0; ok && i < value.Size(); ++i)
    {
        ok = out.TryAppend(value[i] == '\n' || value[i] == '\r' ? ' ' : value[i]);
    }
    ok = ok && out.TryAppend("\n#engine ") && out.TryAppend(CE_VERSION_STRING) && out.TryAppend("\n\n") &&
         out.TryAppend(body);
    if (ok && !body.Empty() && body[body.Size() - 1] != '\n')
    {
        ok = out.TryAppend('\n');
    }
    return ok;
}

// Reads a flow file into `body` and the header field `field` (left empty
// when absent). False, with the reason logged, when it is not a flow file.
bool ReadFlowFile(const String& path, memory::Allocator& allocator, StringView field, String& fieldValue,
                  String& body, EditorLog& log) noexcept
{
    body.Clear();
    fieldValue.Clear();
    memory::DynamicArray<memory::Byte> bytes(allocator);
    if (!ReadText(path, allocator, bytes))
    {
        log.Error("Could not read %s", path.CStr());
        return false;
    }
    const StringView text = AsText(bytes);
    serialization::CyberHeader header;
    TextError error;
    if (!serialization::ParseCyberHeader(text, header, error))
    {
        log.Error("%s:%u:%u: %s", path.CStr(), error.line, error.column, error.message);
        return false;
    }
    if (!header.kind.Equals("flow"))
    {
        log.Error("%s is a \"%.*s\" file, expected \"flow\"", path.CStr(), static_cast<int>(header.kind.Size()),
                  header.kind.Data());
        return false;
    }
    // Header fields: "#key value" lines right after line 1, then one blank
    // line. Everything after is the body, untouched.
    usize at = header.bodyOffset;
    while (at < text.Size() && text[at] == '#' && at + 1 < text.Size() && text[at + 1] != ' ' &&
           text[at + 1] != '\n' && text[at + 1] != '\r' && text[at + 1] != '@')
    {
        usize end = at;
        while (end < text.Size() && text[end] != '\n')
        {
            ++end;
        }
        StringView line = text.Substr(at + 1, end - at - 1);
        if (!line.Empty() && line[line.Size() - 1] == '\r')
        {
            line = line.Substr(0, line.Size() - 1);
        }
        const usize space = line.Find(' ');
        if (space != memory::kInvalidIndex && line.Substr(0, space).Equals(field))
        {
            (void)fieldValue.TryAssign(line.Substr(space + 1, line.Size() - space - 1));
        }
        at = end < text.Size() ? end + 1 : end;
    }
    if (at < text.Size() && text[at] == '\n')
    {
        ++at;
    }
    else if (at + 1 < text.Size() && text[at] == '\r' && text[at + 1] == '\n')
    {
        at += 2;
    }
    return body.TryAssign(text.Substr(at, text.Size() - at));
}

const char* const kObjectKeys[] = {"name",
                                   "type",
                                   "shape",
                                   "collection",
                                   "location",
                                   "rotation",
                                   "scale",
                                   "visible_in_viewport",
                                   "visible_in_render",
                                   "selectable",
                                   "hitbox",
                                   "sun.strength",
                                   "sun.angle"};

const char* const kMaterialKeys[] = {"base_color", "roughness",         "metallic", "specular",
                                     "transmission", "ior",            "emission_color",
                                     "emission_strength", "pattern",   "pattern_scale",
                                     "pattern_color"};

const char* const kLevelKeys[] = {"name",
                                  "unit_scale",
                                  "active_collection",
                                  "objects",
                                  "selected",
                                  "active",
                                  "collection.name",
                                  "collection.visible_in_viewport",
                                  "editor_view.workspace",
                                  "editor_view.target",
                                  "editor_view.distance",
                                  "editor_view.yaw",
                                  "editor_view.pitch"};

const char* const kProjectKeys[] = {"name", "start_level"};

u32 FindCollection(Scene& scene, StringView name) noexcept
{
    if (name.Empty())
    {
        return kSceneCollection;
    }
    for (usize c = 0; c < scene.CollectionCount(); ++c)
    {
        if (scene.Collection(c).name.View().Equals(name))
        {
            return static_cast<u32>(c);
        }
    }
    return kSceneCollection;
}

// Reads one object folder into the scene. Returns the new object or nullptr.
SceneObject* LoadObject(const String& folder, u64 id, Scene& scene, memory::Allocator& allocator,
                        EditorLog& log) noexcept
{
    String path(allocator);
    TextDocument document(allocator);
    if (!JoinPath(path, folder.View(), kObjectFile) || !ReadDocument(path, "object", document, allocator, log))
    {
        return nullptr;
    }
    ReportUnknownKeys(document, path, kObjectKeys, log);
    const Reader read{document, path, log};

    usize type = 0;
    read.Enum(0, "type", kObjectTypes, type);
    StringView name = LeafOf(folder.View());
    (void)read.Text(0, "name", name);
    StringView collectionName;
    (void)read.Text(0, "collection", collectionName);

    // AddObject links to the active collection; link to the saved one.
    const u32 previousActive = scene.ActiveCollection();
    scene.SetActiveCollection(FindCollection(scene, collectionName));
    SceneObject* object = scene.AddObject(name, static_cast<ObjectKind>(type));
    scene.SetActiveCollection(previousActive);
    if (object == nullptr)
    {
        log.Error("Out of memory while loading %s", path.CStr());
        return nullptr;
    }
    if (!collectionName.Empty() && object->collection == kSceneCollection)
    {
        log.Warning("%s: collection \"%.*s\" not found; object linked to the Scene Collection", path.CStr(),
                    static_cast<int>(collectionName.Size()), collectionName.Data());
    }
    object->id = id;
    usize shape = static_cast<usize>(object->shape);
    read.Enum(0, "shape", kShapes, shape);
    object->shape = static_cast<MeshShape>(shape);
    read.Floats(0, "location", object->location, 3);
    read.Floats(0, "rotation", object->rotation, 3);
    read.Floats(0, "scale", object->scale, 3);
    read.Bool(0, "visible_in_viewport", object->visibleInViewport);
    read.Bool(0, "visible_in_render", object->visibleInRender);
    read.Bool(0, "selectable", object->selectable);
    read.Bool(0, "hitbox", object->hasHitbox);
    const u32 sun = document.FindSection("sun");
    if (sun != kNoSection)
    {
        read.Float(sun, "strength", object->sun.strength);
        read.Float(sun, "angle", object->sun.angleDegrees);
    }

    // The object's Flow, if it has one.
    if (JoinPath(path, folder.View(), kFlowFile) && platform::Exists(path.CStr()))
    {
        String owner(allocator);
        if (ReadFlowFile(path, allocator, "object", owner, object->flow, log))
        {
            u64 ownerId = 0;
            if (!owner.Empty() && (!ParseId(owner.View(), ownerId) || ownerId != id))
            {
                log.Warning("%s names another object; it is kept as this object's Flow", path.CStr());
            }
        }
    }

    if (object->kind == ObjectKind::Mesh)
    {
        TextDocument material(allocator);
        if (!JoinPath(path, folder.View(), kMaterialFile))
        {
            return object;
        }
        if (!platform::Exists(path.CStr()))
        {
            log.Warning("%s is missing; default material used", path.CStr());
            return object;
        }
        if (!ReadDocument(path, "material", material, allocator, log))
        {
            return object;
        }
        ReportUnknownKeys(material, path, kMaterialKeys, log);
        const Reader m{material, path, log};
        SurfaceMaterial& s = object->material;
        m.Floats(0, "base_color", s.baseColor, 3);
        m.Float(0, "roughness", s.roughness);
        m.Float(0, "metallic", s.metallic);
        m.Float(0, "specular", s.specular);
        m.Float(0, "transmission", s.transmission);
        m.Float(0, "ior", s.ior);
        m.Floats(0, "emission_color", s.emissionColor, 3);
        m.Float(0, "emission_strength", s.emissionStrength);
        usize pattern = static_cast<usize>(s.pattern);
        m.Enum(0, "pattern", kPatterns, pattern);
        s.pattern = static_cast<SurfacePattern>(pattern);
        m.Float(0, "pattern_scale", s.patternScale);
        m.Floats(0, "pattern_color", s.patternColor, 3);
    }
    return object;
}

// Reads the id from an object folder's object.cyber header (0 when absent
// or unreadable).
u64 ReadObjectId(const String& folder, memory::Allocator& allocator, EditorLog& log) noexcept
{
    String path(allocator);
    if (!JoinPath(path, folder.View(), kObjectFile) || !platform::Exists(path.CStr()))
    {
        return 0;
    }
    TextDocument document(allocator);
    if (!ReadDocument(path, "object", document, allocator, log))
    {
        return 0;
    }
    StringView text;
    u64 id = 0;
    if (!document.HeaderField("id", text) || !ParseId(text, id))
    {
        log.Warning("%s has no valid \"#id\"; a new id is given on the next save", path.CStr());
        return ~0ull;
    }
    return id;
}

// Finds the project file of `folder`: "<folder name>.cyber", or else the
// only kind-project .cyber in it.
bool FindProjectFile(StringView folder, String& out, memory::Allocator& allocator) noexcept
{
    String leaf(allocator);
    if (!leaf.TryAssign(LeafOf(folder)) || !leaf.TryAppend(kProjectExtension) || !JoinPath(out, folder, leaf.View()))
    {
        return false;
    }
    return platform::Exists(out.CStr()) && !platform::IsDirectory(out.CStr());
}

// Reads a file's first line to learn its kind.
bool PeekKind(const String& path, memory::Allocator& allocator, String& kind) noexcept
{
    memory::DynamicArray<memory::Byte> bytes(allocator);
    if (!ReadText(path, allocator, bytes))
    {
        return false;
    }
    serialization::CyberHeader header;
    TextError error;
    if (!serialization::ParseCyberHeader(AsText(bytes), header, error))
    {
        return false;
    }
    return kind.TryAssign(header.kind);
}

struct ProjectFind
{
    memory::DynamicArray<ProjectListing>* out;
    memory::Allocator* allocator;
    StringView parent;
};

bool CollectProject(void* user, const application::DirectoryEntry& entry) noexcept
{
    auto* find = static_cast<ProjectFind*>(user);
    if (!entry.isDirectory || entry.name.StartsWith("."))
    {
        return true;
    }
    memory::Allocator& allocator = *find->allocator;
    String folder(allocator);
    String file(allocator);
    if (!JoinPath(folder, find->parent, entry.name) || !FindProjectFile(folder.View(), file, allocator))
    {
        return true;
    }
    TextDocument document(allocator);
    memory::DynamicArray<memory::Byte> bytes(allocator);
    TextError error;
    if (!ReadText(file, allocator, bytes) || !document.Parse(AsText(bytes), error) || !document.Kind().Equals("project"))
    {
        return true;
    }
    ProjectListing* listing = find->out->TryEmplaceBack(allocator);
    if (listing == nullptr)
    {
        return false;
    }
    StringView name = entry.name;
    (void)document.GetString(0, "name", name);
    (void)listing->name.TryAssign(name);
    (void)listing->folder.TryAssign(folder.View());
    (void)application::PathLastWriteTime(file.CStr(), listing->lastSaved);
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Free functions

bool ProjectsDirectory(memory::String& out) noexcept
{
    if (!application::UserHomeDirectory(out))
    {
        return false;
    }
    if (!out.TryAppend("\\cyber\\cyberengine\\cyberengine projects"))
    {
        return false;
    }
    return platform::CreateDirectories(out.CStr()).IsOk();
}

bool IsValidProjectName(StringView name, char* reason, usize capacity) noexcept
{
    auto fail = [&](const char* text) noexcept {
        if (reason != nullptr && capacity > 0)
        {
            std::snprintf(reason, capacity, "%s", text);
        }
        return false;
    };
    if (name.Empty())
    {
        return fail("Enter a name");
    }
    if (name.Size() > kMaxProjectName)
    {
        return fail("Use at most 64 characters");
    }
    for (usize i = 0; i < name.Size(); ++i)
    {
        if (IsForbiddenNameChar(name[i]))
        {
            return fail("Names cannot contain < > : \" / \\ | ? *");
        }
    }
    if (name[0] == ' ' || name[name.Size() - 1] == ' ' || name[name.Size() - 1] == '.')
    {
        return fail("Names cannot start with a space or end with a space or dot");
    }
    if (IsReservedDeviceName(name))
    {
        return fail("Windows reserves that name");
    }
    return true;
}

void SafeFolderName(StringView name, memory::String& out) noexcept
{
    out.Clear();
    for (usize i = 0; i < name.Size(); ++i)
    {
        (void)out.TryAppend(IsForbiddenNameChar(name[i]) ? '_' : name[i]);
    }
    // No leading spaces, no trailing spaces or dots.
    usize start = 0;
    while (start < out.Size() && out[start] == ' ')
    {
        ++start;
    }
    usize end = out.Size();
    while (end > start && (out[end - 1] == ' ' || out[end - 1] == '.'))
    {
        --end;
    }
    char buffer[256];
    usize length = end - start;
    if (length > sizeof(buffer) - 2)
    {
        length = sizeof(buffer) - 2;
        // Never cut a UTF-8 sequence in half.
        while (length > 0 && (static_cast<unsigned char>(out[start + length]) & 0xC0) == 0x80)
        {
            --length;
        }
    }
    std::memcpy(buffer, out.Data() + start, length);
    out.Clear();
    if (length == 0)
    {
        (void)out.TryAssign("Object");
        return;
    }
    (void)out.TryAssign(StringView(buffer, length));
    if (IsReservedDeviceName(out.View()))
    {
        (void)out.TryAppend('_');
    }
}

bool ListProjects(StringView projectsDirectory, memory::Allocator& allocator,
                  memory::DynamicArray<ProjectListing>& out) noexcept
{
    out.Clear();
    String directory(allocator);
    if (!NormalizePath(directory, projectsDirectory))
    {
        return false;
    }
    ProjectFind find{&out, &allocator, directory.View()};
    if (!platform::IsDirectory(directory.CStr()))
    {
        return true;
    }
    if (!application::ListDirectory(directory.CStr(), CollectProject, &find))
    {
        return false;
    }
    // Newest first (insertion sort: a handful of projects).
    for (usize i = 1; i < out.Size(); ++i)
    {
        for (usize j = i; j > 0 && out[j - 1].lastSaved < out[j].lastSaved; --j)
        {
            std::swap(out[j - 1], out[j]);
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Project

Project::Project(memory::Allocator& allocator) noexcept
    : m_allocator(&allocator), m_name(allocator), m_folder(allocator), m_objectFolders(allocator),
      m_scriptFiles(allocator)
{
}

bool Project::ProjectFilePath(memory::String& out) const noexcept
{
    if (!IsOpen())
    {
        return false;
    }
    String leaf(*m_allocator);
    return leaf.TryAssign(LeafOf(m_folder.View())) && leaf.TryAppend(kProjectExtension) &&
           JoinPath(out, m_folder.View(), leaf.View());
}

void Project::Close() noexcept
{
    m_name.Clear();
    m_folder.Clear();
    m_objectFolders.Clear();
    m_scriptFiles.Clear();
}

bool Project::SaveScripts(Scene& scene, EditorLog& log, usize& written) noexcept
{
    memory::Allocator& allocator = *m_allocator;
    String scriptsPath(allocator);
    String path(allocator);
    String text(allocator);
    (void)JoinPath(scriptsPath, m_folder.View(), kScriptsFolder);
    bool ok = true;

    // File names: each script's name made safe, unique ignoring case, never
    // a .cyber file there that this editor did not write.
    memory::DynamicArray<String> onDisk(allocator);
    (void)ListCyberFiles(scriptsPath, onDisk, allocator);
    memory::DynamicArray<String> files(allocator);
    for (usize i = 0; i < scene.ScriptCount(); ++i)
    {
        String base(allocator);
        SafeFolderName(scene.Script(i).name.View(), base);
        String* file = files.TryEmplaceBack(allocator);
        if (file == nullptr)
        {
            return false;
        }
        for (u64 n = 1;; ++n)
        {
            char suffix[32] = {};
            if (n > 1)
            {
                std::snprintf(suffix, sizeof(suffix), " (%llu)", static_cast<unsigned long long>(n));
            }
            if (!file->TryAssign(base.View()) || !file->TryAppend(suffix) || !file->TryAppend(kProjectExtension))
            {
                return false;
            }
            bool clash = false;
            for (usize d = 0; d < i && !clash; ++d)
            {
                clash = EqualsIgnoreCase(files[d].View(), file->View());
            }
            for (usize d = 0; d < onDisk.Size() && !clash; ++d)
            {
                bool ours = false;
                for (usize k = 0; k < m_scriptFiles.Size() && !ours; ++k)
                {
                    ours = m_scriptFiles[k].View().Equals(onDisk[d].View());
                }
                clash = !ours && EqualsIgnoreCase(onDisk[d].View(), file->View());
            }
            if (!clash)
            {
                break;
            }
        }
        (void)JoinPath(path, scriptsPath.View(), file->View());
        if (!WriteFlowFile(text, "name", scene.Script(i).name.View(), scene.Script(i).flow.View()))
        {
            return false;
        }
        const WriteOutcome outcome = WriteFileAtomically(path, text.View(), allocator);
        if (outcome == WriteOutcome::Failed)
        {
            log.Error("Could not write %s", path.CStr());
            ok = false;
        }
        written += outcome == WriteOutcome::Written ? 1 : 0;
    }

    // Script files this editor wrote before whose script is gone (deleted or
    // renamed).
    for (usize k = 0; k < m_scriptFiles.Size(); ++k)
    {
        bool kept = false;
        for (usize i = 0; i < files.Size() && !kept; ++i)
        {
            kept = files[i].View().Equals(m_scriptFiles[k].View());
        }
        if (!kept && JoinPath(path, scriptsPath.View(), m_scriptFiles[k].View()) && platform::Exists(path.CStr()) &&
            platform::DeleteFile(path.CStr()).IsError())
        {
            log.Error("Could not delete %s", path.CStr());
            ok = false;
        }
    }
    m_scriptFiles = std::move(files);
    return ok;
}

void Project::LoadScripts(Scene& scene, EditorLog& log) noexcept
{
    memory::Allocator& allocator = *m_allocator;
    String scriptsPath(allocator);
    String path(allocator);
    (void)JoinPath(scriptsPath, m_folder.View(), kScriptsFolder);
    memory::DynamicArray<String> files(allocator);
    if (!ListCyberFiles(scriptsPath, files, allocator))
    {
        log.Error("Could not read %s", scriptsPath.CStr());
        return;
    }
    m_scriptFiles.Clear();
    for (usize i = 0; i < files.Size(); ++i)
    {
        (void)JoinPath(path, scriptsPath.View(), files[i].View());
        String name(allocator);
        String body(allocator);
        if (!ReadFlowFile(path, allocator, "name", name, body, log))
        {
            continue;
        }
        if (name.Empty())
        {
            // No #name: the file name without .cyber.
            const StringView file = files[i].View();
            (void)name.TryAssign(file.Substr(0, file.Size() - StringView(kProjectExtension).Size()));
        }
        SceneScript* script = scene.AddScript(name.View());
        if (script == nullptr)
        {
            log.Error("Out of memory while loading %s", path.CStr());
            return;
        }
        script->flow = std::move(body);
        String* tracked = m_scriptFiles.TryEmplaceBack(allocator);
        if (tracked != nullptr)
        {
            (void)tracked->TryAssign(files[i].View());
        }
    }
}

const Project::ObjectFolder* Project::FolderOf(u64 id) const noexcept
{
    for (usize i = 0; i < m_objectFolders.Size(); ++i)
    {
        if (m_objectFolders[i].id == id)
        {
            return &m_objectFolders[i];
        }
    }
    return nullptr;
}

bool Project::Create(StringView parentDirectory, StringView name, Scene& scene, EditorLog& log) noexcept
{
    char reason[96];
    if (!IsValidProjectName(name, reason, sizeof(reason)))
    {
        log.Error("Cannot create project \"%.*s\": %s", static_cast<int>(name.Size()), name.Data(), reason);
        return false;
    }
    String folder(*m_allocator);
    if (!JoinPath(folder, parentDirectory, name))
    {
        return false;
    }
    if (platform::Exists(folder.CStr()))
    {
        log.Error("Cannot create project \"%.*s\": %s already exists", static_cast<int>(name.Size()), name.Data(),
                  folder.CStr());
        return false;
    }
    if (platform::CreateDirectories(folder.CStr()).IsError())
    {
        log.Error("Could not create %s", folder.CStr());
        return false;
    }
    Close();
    (void)m_name.TryAssign(name);
    (void)m_folder.TryAssign(folder.View());
    if (!Save(scene, log))
    {
        Close();
        return false;
    }
    log.Info("Created project \"%s\" in %s", m_name.CStr(), m_folder.CStr());
    return true;
}

bool Project::Save(Scene& scene, EditorLog& log) noexcept
{
    if (!IsOpen())
    {
        log.Error("No project is open; use Save As to create one");
        return false;
    }
    memory::Allocator& allocator = *m_allocator;
    String objectsPath(allocator);
    String path(allocator);
    String text(allocator);
    bool ok = true;
    usize written = 0;

    const char* folders[] = {kLevelsFolder, kObjectsFolder, kScriptsFolder};
    for (const char* sub : folders)
    {
        if (!JoinPath(path, m_folder.View(), sub) || platform::CreateDirectories(path.CStr()).IsError())
        {
            log.Error("Could not create %s", path.CStr());
            return false;
        }
    }
    (void)JoinPath(objectsPath, m_folder.View(), kObjectsFolder);

    // 1. Objects that were saved before but are gone: remove the files this
    //    editor wrote, then the folder if nothing else is in it.
    for (usize i = 0; i < m_objectFolders.Size(); ++i)
    {
        const ObjectFolder& saved = m_objectFolders[i];
        if (scene.FindObject(saved.id) != nullptr)
        {
            continue;
        }
        String folder(allocator);
        (void)JoinPath(folder, objectsPath.View(), saved.folder.View());
        const char* owned[] = {kObjectFile, kMaterialFile, kFlowFile};
        for (const char* file : owned)
        {
            if (JoinPath(path, folder.View(), file) && platform::Exists(path.CStr()) &&
                platform::DeleteFile(path.CStr()).IsError())
            {
                log.Error("Could not delete %s", path.CStr());
                ok = false;
            }
        }
        if (platform::Exists(folder.CStr()) && !application::RemoveEmptyDirectory(folder.CStr()))
        {
            log.Info("Kept %s: it holds other files", folder.CStr());
        }
    }

    // 2. Folder names: each object's name made safe, unique (ignoring case)
    //    among the objects and any folder on disk this editor does not own.
    memory::DynamicArray<String> onDisk(allocator);
    if (!ListFolders(objectsPath, onDisk, allocator))
    {
        log.Error("Could not read %s", objectsPath.CStr());
        return false;
    }
    memory::DynamicArray<String> taken(allocator);
    for (usize d = 0; d < onDisk.Size(); ++d)
    {
        bool owned = false;
        for (usize i = 0; i < m_objectFolders.Size() && !owned; ++i)
        {
            owned = scene.FindObject(m_objectFolders[i].id) != nullptr &&
                    m_objectFolders[i].folder.View().Equals(onDisk[d].View());
        }
        if (!owned)
        {
            String* name = taken.TryEmplaceBack(allocator);
            if (name == nullptr || !name->TryAssign(onDisk[d].View()))
            {
                return false;
            }
        }
    }
    const usize count = scene.ObjectCount();
    memory::DynamicArray<String> desired(allocator);
    if (!desired.TryReserve(count))
    {
        return false;
    }
    for (usize i = 0; i < count; ++i)
    {
        String base(allocator);
        SafeFolderName(scene.Object(i).name.View(), base);
        String* candidate = desired.TryEmplaceBack(allocator);
        if (candidate == nullptr || !candidate->TryAssign(base.View()))
        {
            return false;
        }
        for (u64 n = 2;; ++n)
        {
            bool clash = false;
            for (usize t = 0; t < taken.Size() && !clash; ++t)
            {
                clash = EqualsIgnoreCase(taken[t].View(), candidate->View());
            }
            for (usize d = 0; d < i && !clash; ++d)
            {
                clash = EqualsIgnoreCase(desired[d].View(), candidate->View());
            }
            if (!clash)
            {
                break;
            }
            char suffix[32];
            std::snprintf(suffix, sizeof(suffix), " (%llu)", static_cast<unsigned long long>(n));
            (void)candidate->TryAssign(base.View());
            (void)candidate->TryAppend(suffix);
        }
    }

    // 3. Renames, in two steps through temporary names, so swaps and case
    //    changes work.
    memory::DynamicArray<usize> moving(allocator);
    for (usize i = 0; i < count; ++i)
    {
        const ObjectFolder* saved = FolderOf(scene.Object(i).id);
        if (saved == nullptr || saved->folder.View().Equals(desired[i].View()))
        {
            continue;
        }
        String from(allocator);
        String to(allocator);
        char id[17];
        FormatId(scene.Object(i).id, id);
        char temporaryName[40];
        std::snprintf(temporaryName, sizeof(temporaryName), ".renaming-%s", id);
        (void)JoinPath(from, objectsPath.View(), saved->folder.View());
        (void)JoinPath(to, objectsPath.View(), temporaryName);
        if (!platform::Exists(from.CStr()))
        {
            continue;
        }
        if (!application::MovePath(from.CStr(), to.CStr()))
        {
            log.Error("Could not rename %s", from.CStr());
            ok = false;
            continue;
        }
        (void)moving.TryPushBack(i);
    }
    for (usize m = 0; m < moving.Size(); ++m)
    {
        const usize i = moving[m];
        String from(allocator);
        String to(allocator);
        char id[17];
        FormatId(scene.Object(i).id, id);
        char temporaryName[40];
        std::snprintf(temporaryName, sizeof(temporaryName), ".renaming-%s", id);
        (void)JoinPath(from, objectsPath.View(), temporaryName);
        (void)JoinPath(to, objectsPath.View(), desired[i].View());
        if (!application::MovePath(from.CStr(), to.CStr()))
        {
            log.Error("Could not rename %s to %s", from.CStr(), to.CStr());
            ok = false;
        }
    }

    // 4. Object files.
    for (usize i = 0; i < count; ++i)
    {
        const SceneObject& object = scene.Object(i);
        String folder(allocator);
        (void)JoinPath(folder, objectsPath.View(), desired[i].View());
        if (platform::CreateDirectories(folder.CStr()).IsError())
        {
            log.Error("Could not create %s", folder.CStr());
            ok = false;
            continue;
        }
        text.Clear();
        WriteObject(scene, object, text);
        (void)JoinPath(path, folder.View(), kObjectFile);
        WriteOutcome outcome = WriteFileAtomically(path, text.View(), allocator);
        if (outcome == WriteOutcome::Failed)
        {
            log.Error("Could not write %s", path.CStr());
            ok = false;
        }
        written += outcome == WriteOutcome::Written ? 1 : 0;

        (void)JoinPath(path, folder.View(), kMaterialFile);
        if (object.kind == ObjectKind::Mesh)
        {
            text.Clear();
            WriteMaterial(object, text);
            outcome = WriteFileAtomically(path, text.View(), allocator);
            if (outcome == WriteOutcome::Failed)
            {
                log.Error("Could not write %s", path.CStr());
                ok = false;
            }
            written += outcome == WriteOutcome::Written ? 1 : 0;
        }
        else if (platform::Exists(path.CStr()))
        {
            // Only meshes have a material.
            (void)platform::DeleteFile(path.CStr());
        }

        // The object's Flow; an object whose Flow was removed loses the file.
        (void)JoinPath(path, folder.View(), kFlowFile);
        if (!object.flow.Empty())
        {
            char id[17];
            FormatId(object.id, id);
            if (!WriteFlowFile(text, "object", id, object.flow.View()))
            {
                log.Error("Could not write %s: out of memory", path.CStr());
                ok = false;
                continue;
            }
            outcome = WriteFileAtomically(path, text.View(), allocator);
            if (outcome == WriteOutcome::Failed)
            {
                log.Error("Could not write %s", path.CStr());
                ok = false;
            }
            written += outcome == WriteOutcome::Written ? 1 : 0;
        }
        else if (platform::Exists(path.CStr()) && platform::DeleteFile(path.CStr()).IsError())
        {
            log.Error("Could not delete %s", path.CStr());
            ok = false;
        }
    }

    // 5. Free scripts.
    if (!SaveScripts(scene, log, written))
    {
        ok = false;
    }

    // 6. Level and project files.
    text.Clear();
    String levels(allocator);
    (void)JoinPath(levels, m_folder.View(), kLevelsFolder);
    (void)JoinPath(path, levels.View(), kMainLevelFile);
    if (!WriteLevel(scene, text, allocator))
    {
        log.Error("Could not write the level: out of memory");
        return false;
    }
    WriteOutcome outcome = WriteFileAtomically(path, text.View(), allocator);
    if (outcome == WriteOutcome::Failed)
    {
        log.Error("Could not write %s", path.CStr());
        ok = false;
    }
    written += outcome == WriteOutcome::Written ? 1 : 0;

    text.Clear();
    if (!WriteProjectFile(m_name.View(), text) || !ProjectFilePath(path))
    {
        return false;
    }
    outcome = WriteFileAtomically(path, text.View(), allocator);
    if (outcome == WriteOutcome::Failed)
    {
        log.Error("Could not write %s", path.CStr());
        ok = false;
    }
    written += outcome == WriteOutcome::Written ? 1 : 0;

    // 7. Remember where each object now lives.
    m_objectFolders.Clear();
    for (usize i = 0; i < count; ++i)
    {
        ObjectFolder* entry = m_objectFolders.TryEmplaceBack(allocator);
        if (entry == nullptr)
        {
            return false;
        }
        entry->id = scene.Object(i).id;
        (void)entry->folder.TryAssign(desired[i].View());
    }

    if (ok)
    {
        log.Info("Saved \"%s\": %llu objects, %llu files written", m_name.CStr(),
                 static_cast<unsigned long long>(count), static_cast<unsigned long long>(written));
    }
    else
    {
        log.Error("Saved \"%s\" with errors; see the messages above", m_name.CStr());
    }
    return ok;
}

bool Project::Open(StringView path, Scene& scene, EditorLog& log) noexcept
{
    memory::Allocator& allocator = *m_allocator;
    String target(allocator);
    if (!NormalizePath(target, path))
    {
        return false;
    }
    if (!platform::Exists(target.CStr()))
    {
        log.Error("%s does not exist", target.CStr());
        return false;
    }
    if (platform::IsDirectory(target.CStr()))
    {
        return OpenFolder(target.View(), scene, log);
    }

    String kind(allocator);
    if (!PeekKind(target, allocator, kind))
    {
        log.Error("%s is not a Cyber Engine file", target.CStr());
        return false;
    }
    if (kind.View().Equals("project"))
    {
        return OpenFolder(ParentOf(target.View()), scene, log);
    }
    if (kind.View().Equals("project-link"))
    {
        TextDocument link(allocator);
        if (!ReadDocument(target, "project-link", link, allocator, log))
        {
            return false;
        }
        StringView folder;
        if (!link.GetString(0, "path", folder) || folder.Empty())
        {
            log.Error("%s does not say which project it opens", target.CStr());
            return false;
        }
        String resolved(allocator);
        if (!NormalizePath(resolved, folder) || !platform::IsDirectory(resolved.CStr()))
        {
            log.Error("%s links to %.*s, which no longer exists", target.CStr(), static_cast<int>(folder.Size()),
                      folder.Data());
            return false;
        }
        return OpenFolder(resolved.View(), scene, log);
    }
    // Any other .cyber: open the project it belongs to.
    StringView folder = ParentOf(target.View());
    for (int level = 0; level < 6 && !folder.Empty(); ++level)
    {
        String file(allocator);
        String fileKind(allocator);
        if (FindProjectFile(folder, file, allocator) && PeekKind(file, allocator, fileKind) &&
            fileKind.View().Equals("project"))
        {
            return OpenFolder(folder, scene, log);
        }
        const StringView parent = ParentOf(folder);
        if (parent.Size() == folder.Size())
        {
            break;
        }
        folder = parent;
    }
    log.Error("%s is not inside a project", target.CStr());
    return false;
}

bool Project::OpenFolder(StringView folderPath, Scene& scene, EditorLog& log) noexcept
{
    memory::Allocator& allocator = *m_allocator;
    String folder(allocator);
    String path(allocator);
    if (!NormalizePath(folder, folderPath))
    {
        return false;
    }
    if (!FindProjectFile(folder.View(), path, allocator))
    {
        log.Error("%s is not a project folder: %.*s.cyber is missing", folder.CStr(),
                  static_cast<int>(LeafOf(folder.View()).Size()), LeafOf(folder.View()).Data());
        return false;
    }

    // The project and level files must read before anything changes.
    TextDocument project(allocator);
    if (!ReadDocument(path, "project", project, allocator, log))
    {
        return false;
    }
    ReportUnknownKeys(project, path, kProjectKeys, log);
    StringView name = LeafOf(folder.View());
    (void)project.GetString(0, "name", name);
    StringView startLevel = kStartLevel;
    (void)project.GetString(0, "start_level", startLevel);
    for (usize i = 0; i < startLevel.Size(); ++i)
    {
        if (startLevel[i] == ':' || (startLevel[i] == '.' && i + 1 < startLevel.Size() && startLevel[i + 1] == '.'))
        {
            log.Error("%s: start_level must be a path inside the project", path.CStr());
            return false;
        }
    }
    String levelPath(allocator);
    if (!JoinPath(levelPath, folder.View(), startLevel))
    {
        return false;
    }
    String normalizedLevel(allocator);
    (void)NormalizePath(normalizedLevel, levelPath.View());
    TextDocument level(allocator);
    if (!ReadDocument(normalizedLevel, "level", level, allocator, log))
    {
        return false;
    }
    ReportUnknownKeys(level, normalizedLevel, kLevelKeys, log);

    // Which folder holds which object id.
    String objectsPath(allocator);
    (void)JoinPath(objectsPath, folder.View(), kObjectsFolder);
    memory::DynamicArray<String> folders(allocator);
    if (!ListFolders(objectsPath, folders, allocator))
    {
        log.Error("Could not read %s", objectsPath.CStr());
        return false;
    }
    memory::DynamicArray<u64> folderIds(allocator);
    if (!folderIds.TryResize(folders.Size()))
    {
        return false;
    }
    for (usize f = 0; f < folders.Size(); ++f)
    {
        String objectFolder(allocator);
        (void)JoinPath(objectFolder, objectsPath.View(), folders[f].View());
        folderIds[f] = ReadObjectId(objectFolder, allocator, log);
    }

    // Replace the scene.
    scene.Reset();
    StringView levelName;
    if (level.GetString(0, "name", levelName))
    {
        (void)scene.Name().TryAssign(levelName);
    }
    const Reader read{level, normalizedLevel, log};
    read.Float(0, "unit_scale", scene.UnitScale());
    for (u32 s = level.FindSection("collection"); s != kNoSection; s = level.FindSection("collection", s + 1))
    {
        StringView collectionName = "Collection";
        (void)read.Text(s, "name", collectionName);
        const u32 index = scene.AddCollection(collectionName);
        if (index != kSceneCollection)
        {
            read.Bool(s, "visible_in_viewport", scene.Collection(index).visibleInViewport);
        }
    }
    scene.SetActiveCollection(kSceneCollection);

    Close();
    (void)m_name.TryAssign(name);
    (void)m_folder.TryAssign(folder.View());

    memory::DynamicArray<bool> loaded(allocator);
    if (!loaded.TryResize(folders.Size()))
    {
        return false;
    }
    for (usize f = 0; f < folders.Size(); ++f)
    {
        loaded[f] = false;
    }
    auto loadFolder = [&](usize f) noexcept {
        loaded[f] = true;
        u64 id = folderIds[f];
        if (id == 0)
        {
            return;
        }
        if (id == ~0ull || scene.FindObject(id) != nullptr)
        {
            if (id != ~0ull)
            {
                log.Warning("%s\\%s has the same id as another object; it gets a new id", objectsPath.CStr(),
                            folders[f].CStr());
            }
            id = scene.NewObjectId();
        }
        String objectFolder(allocator);
        (void)JoinPath(objectFolder, objectsPath.View(), folders[f].View());
        if (LoadObject(objectFolder, id, scene, allocator, log) == nullptr)
        {
            return;
        }
        ObjectFolder* entry = m_objectFolders.TryEmplaceBack(allocator);
        if (entry != nullptr)
        {
            entry->id = id;
            (void)entry->folder.TryAssign(folders[f].View());
        }
    };

    // In the level's order first, then any object folder it does not list.
    const TextValue* order = level.Find(0, "objects");
    if (order != nullptr && order->type == TextValueType::Array)
    {
        for (u32 e = 0; e < order->count; ++e)
        {
            u64 id = 0;
            if (!ParseId(level.StringOf(level.Element(*order, e)), id))
            {
                log.Warning("%s: \"objects\" holds an invalid id", normalizedLevel.CStr());
                continue;
            }
            bool found = false;
            for (usize f = 0; f < folders.Size() && !found; ++f)
            {
                if (!loaded[f] && folderIds[f] == id)
                {
                    loadFolder(f);
                    found = true;
                }
            }
            if (!found)
            {
                log.Warning("Object %016llx is listed in the level, but its folder is missing",
                            static_cast<unsigned long long>(id));
            }
        }
    }
    for (usize f = 0; f < folders.Size(); ++f)
    {
        if (!loaded[f] && folderIds[f] != 0)
        {
            log.Info("Added %s\\%s, which the level did not list", objectsPath.CStr(), folders[f].CStr());
            loadFolder(f);
        }
    }

    // Free scripts.
    LoadScripts(scene, log);

    // Where the user was looking.
    const u32 viewSection = level.FindSection("editor_view");
    EditorView view;
    if (viewSection != kNoSection)
    {
        view.valid = true;
        usize workspace = 0;
        read.Enum(viewSection, "workspace", kWorkspaces, workspace);
        view.workspace = static_cast<u8>(workspace);
        read.Floats(viewSection, "target", view.target, 3);
        read.Float(viewSection, "distance", view.distance);
        read.Float(viewSection, "yaw", view.yawDegrees);
        read.Float(viewSection, "pitch", view.pitchDegrees);
    }
    scene.RestoreView(view);

    // Active collection and selection.
    StringView activeCollection;
    if (level.GetString(0, "active_collection", activeCollection))
    {
        scene.SetActiveCollection(FindCollection(scene, activeCollection));
    }
    u64 activeId = 0;
    StringView activeText;
    if (level.GetString(0, "active", activeText) && !activeText.Empty())
    {
        (void)ParseId(activeText, activeId);
    }
    const TextValue* selected = level.Find(0, "selected");
    if (selected != nullptr && selected->type == TextValueType::Array)
    {
        for (u32 e = 0; e < selected->count; ++e)
        {
            u64 id = 0;
            if (!ParseId(level.StringOf(level.Element(*selected, e)), id) || id == activeId)
            {
                continue;
            }
            for (usize i = 0; i < scene.ObjectCount(); ++i)
            {
                if (scene.Object(i).id == id)
                {
                    scene.Select(i, true);
                }
            }
        }
    }
    for (usize i = 0; i < scene.ObjectCount() && activeId != 0; ++i)
    {
        if (scene.Object(i).id == activeId)
        {
            scene.Select(i, true);
        }
    }
    scene.NotifyChanged(SceneChange::Structure);
    log.Info("Opened \"%s\" (%llu objects) from %s", m_name.CStr(), static_cast<unsigned long long>(scene.ObjectCount()),
             m_folder.CStr());
    return true;
}

bool Project::ExportLink(StringView linkPath, EditorLog& log) const noexcept
{
    if (!IsOpen())
    {
        log.Error("No project is open");
        return false;
    }
    String text(*m_allocator);
    TextWriter writer(text);
    writer.Begin("project-link");
    writer.HeaderField("engine", CE_VERSION_STRING);
    writer.String("name", m_name.View());
    writer.String("path", m_folder.View());
    String path(*m_allocator);
    if (!writer.Ok() || !NormalizePath(path, linkPath))
    {
        return false;
    }
    if (WriteFileAtomically(path, text.View(), *m_allocator) == WriteOutcome::Failed)
    {
        log.Error("Could not write %s", path.CStr());
        return false;
    }
    log.Info("Saved a link to \"%s\" as %s", m_name.CStr(), path.CStr());
    return true;
}

}  // namespace cyber::editor
