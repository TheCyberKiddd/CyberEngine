#include <cyber/scripting/python_runtime.h>

#include <cstdio>
#include <new>
#include <utility>

#if CYBER_SCRIPTING_HAS_PYTHON

#include <cyber/platform/filesystem.h>

#include "cyber_module.h"
#include "python_include.h"

namespace cyber::scripting
{
namespace
{

// One interpreter per process (ADR 0005, ADR 0022).
bool g_started = false;

// Owns one reference.
class Ref
{
public:
    explicit Ref(PyObject* object = nullptr) noexcept : m_object(object) {}
    ~Ref()
    {
        Py_XDECREF(m_object);
    }
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;

    [[nodiscard]] PyObject* Get() const noexcept
    {
        return m_object;
    }
    [[nodiscard]] PyObject* Release() noexcept
    {
        PyObject* object = m_object;
        m_object = nullptr;
        return object;
    }
    explicit operator bool() const noexcept
    {
        return m_object != nullptr;
    }

private:
    PyObject* m_object;
};

void SetMessage(memory::String& out, const char* text) noexcept
{
    if (!out.TryAssign(text != nullptr ? text : "unknown error"))
    {
        out.Clear();
    }
}

bool AppendUtf8(memory::String& out, PyObject* text) noexcept
{
    Py_ssize_t size = 0;
    const char* data = PyUnicode_AsUTF8AndSize(text, &size);
    if (data == nullptr)
    {
        PyErr_Clear();
        return false;
    }
    return out.TryAppend(memory::StringView(data, static_cast<usize>(size)));
}

// Moves the pending Python exception into `error`: a FlowSyntaxError keeps
// its line and column; others give "Type: message".
void TakeError(ScriptError& error) noexcept
{
    error.line = 0;
    error.column = 0;
    error.message.Clear();
    PyObject* raised = PyErr_GetRaisedException();
    if (raised == nullptr)
    {
        SetMessage(error.message, "Python call failed");
        return;
    }
    Ref exception(raised);
    Ref message(PyObject_GetAttrString(raised, "message"));
    if (message && PyUnicode_Check(message.Get()))
    {
        Ref line(PyObject_GetAttrString(raised, "line"));
        Ref column(PyObject_GetAttrString(raised, "column"));
        if (line && PyLong_Check(line.Get()))
        {
            error.line = static_cast<u32>(PyLong_AsUnsignedLong(line.Get()));
        }
        if (column && PyLong_Check(column.Get()))
        {
            error.column = static_cast<u32>(PyLong_AsUnsignedLong(column.Get()));
        }
        (void)AppendUtf8(error.message, message.Get());
        PyErr_Clear();
        return;
    }
    PyErr_Clear();
    Ref type(PyObject_GetAttrString(reinterpret_cast<PyObject*>(Py_TYPE(raised)), "__name__"));
    Ref text(PyObject_Str(raised));
    if (type)
    {
        (void)AppendUtf8(error.message, type.Get());
        (void)error.message.TryAppend(": ");
    }
    if (text)
    {
        (void)AppendUtf8(error.message, text.Get());
    }
    PyErr_Clear();
}

// Adds a UTF-8 path to a PyConfig wide-string list.
bool AppendPath(PyWideStringList& list, const char* utf8Path) noexcept
{
    wchar_t* wide = Py_DecodeLocale(utf8Path, nullptr);
    if (wide == nullptr)
    {
        return false;
    }
    const PyStatus status = PyWideStringList_Append(&list, wide);
    PyMem_RawFree(wide);
    return !PyStatus_Exception(status);
}

PyObject* ImportFunction(const char* module, const char* function) noexcept
{
    Ref imported(PyImport_ImportModule(module));
    if (!imported)
    {
        return nullptr;
    }
    return PyObject_GetAttrString(imported.Get(), function);
}

}  // namespace

PythonRuntime::PythonRuntime(memory::Allocator& allocator) noexcept : m_allocator(&allocator) {}

PythonRuntime::~PythonRuntime()
{
    if (m_running)
    {
        (void)Py_FinalizeEx();
        m_running = false;
        g_started = false;
    }
}

bool PythonRuntime::IsAvailable() noexcept
{
    return true;
}

bool PythonRuntime::Start(memory::StringView home, ScriptError& error) noexcept
{
    error.line = 0;
    error.column = 0;
    error.message.Clear();
    if (m_running)
    {
        return true;
    }
    if (g_started || Py_IsInitialized())
    {
        SetMessage(error.message, "Python is already running in this process");
        return false;
    }

    // Where python314.zip and python/ are.
    memory::String folder(*m_allocator);
    if (home.Empty())
    {
        auto directory = platform::ExecutableDirectory(*m_allocator);
        if (directory.IsError())
        {
            SetMessage(error.message, "could not find the executable's folder");
            return false;
        }
        folder = std::move(directory.Value());
    }
    else if (!folder.TryAssign(home))
    {
        return false;
    }
    char zip[2048];
    char package[2048];
    if (std::snprintf(zip, sizeof(zip), "%s/python%d%d.zip", folder.CStr(), PY_MAJOR_VERSION, PY_MINOR_VERSION) >=
            static_cast<int>(sizeof(zip)) ||
        std::snprintf(package, sizeof(package), "%s/python", folder.CStr()) >= static_cast<int>(sizeof(package)))
    {
        SetMessage(error.message, "the Python folder path is too long");
        return false;
    }
    if (!platform::Exists(zip))
    {
        char message[2200];
        std::snprintf(message, sizeof(message), "%s is missing (the Python standard library)", zip);
        SetMessage(error.message, message);
        return false;
    }
    char init[2100];
    std::snprintf(init, sizeof(init), "%s/cyber/__init__.py", package);
    if (!platform::Exists(init))
    {
        char message[2200];
        std::snprintf(message, sizeof(message), "%s is missing (the engine's cyber package)", init);
        SetMessage(error.message, message);
        return false;
    }

    // UTF-8 everywhere, nothing from the environment or the user's Python.
    PyPreConfig preconfig;
    PyPreConfig_InitIsolatedConfig(&preconfig);
    preconfig.utf8_mode = 1;
    PyStatus status = Py_PreInitialize(&preconfig);
    if (PyStatus_Exception(status))
    {
        SetMessage(error.message, status.err_msg);
        return false;
    }
    if (PyImport_AppendInittab("_cyber", &detail::InitializeCyberModule) != 0)
    {
        SetMessage(error.message, "could not register the _cyber module");
        return false;
    }

    PyConfig config;
    PyConfig_InitIsolatedConfig(&config);
    config.site_import = 0;
    config.write_bytecode = 0;
    config.install_signal_handlers = 0;
    config.parse_argv = 0;
    config.user_site_directory = 0;
    config.safe_path = 1;
    config.module_search_paths_set = 1;
    bool ok = AppendPath(config.module_search_paths, zip) && AppendPath(config.module_search_paths, package);
    if (ok)
    {
        status = PyConfig_SetBytesString(&config, &config.program_name, "CyberEngine");
        ok = !PyStatus_Exception(status);
    }
    if (ok)
    {
        status = PyConfig_SetBytesString(&config, &config.home, folder.CStr());
        ok = !PyStatus_Exception(status);
    }
    if (ok)
    {
        status = Py_InitializeFromConfig(&config);
        ok = !PyStatus_Exception(status);
    }
    PyConfig_Clear(&config);
    if (!ok)
    {
        SetMessage(error.message, PyStatus_Exception(status) && status.err_msg != nullptr
                                      ? status.err_msg
                                      : "Python could not start");
        return false;
    }
    g_started = true;
    m_running = true;

    // print() and stray errors go to the engine log from now on.
    Ref install(ImportFunction("cyber.runtime", "install_log_output"));
    Ref result(install ? PyObject_CallNoArgs(install.Get()) : nullptr);
    if (!result)
    {
        TakeError(error);
        return false;
    }
    return true;
}

bool PythonRuntime::CallText(const char* function, memory::StringView argument, memory::String& result,
                             ScriptError& error) noexcept
{
    result.Clear();
    error.line = 0;
    error.column = 0;
    error.message.Clear();
    if (!m_running)
    {
        SetMessage(error.message, "Python is not running");
        return false;
    }
    Ref callable(ImportFunction("cyber.flow", function));
    if (!callable)
    {
        TakeError(error);
        return false;
    }
    Ref text(PyUnicode_DecodeUTF8(argument.Data(), static_cast<Py_ssize_t>(argument.Size()), "strict"));
    if (!text)
    {
        TakeError(error);
        return false;
    }
    Ref value(PyObject_CallOneArg(callable.Get(), text.Get()));
    if (!value)
    {
        TakeError(error);
        return false;
    }
    if (!PyUnicode_Check(value.Get()) || !AppendUtf8(result, value.Get()))
    {
        SetMessage(error.message, "cyber.flow returned something other than text");
        return false;
    }
    return true;
}

bool PythonRuntime::CodeToGraph(memory::StringView flowText, memory::String& graphText, ScriptError& error) noexcept
{
    return CallText("code_to_graph", flowText, graphText, error);
}

bool PythonRuntime::GraphToCode(memory::StringView graphText, memory::String& body, ScriptError& error) noexcept
{
    return CallText("graph_to_code", graphText, body, error);
}

bool PythonRuntime::NodeLibrary(memory::String& libraryText, ScriptError& error) noexcept
{
    libraryText.Clear();
    if (!m_running)
    {
        SetMessage(error.message, "Python is not running");
        return false;
    }
    Ref callable(ImportFunction("cyber.flow", "node_library"));
    Ref value(callable ? PyObject_CallNoArgs(callable.Get()) : nullptr);
    if (!value || !PyUnicode_Check(value.Get()) || !AppendUtf8(libraryText, value.Get()))
    {
        TakeError(error);
        return false;
    }
    return true;
}

bool PythonRuntime::NewFlowBody(memory::String& body, ScriptError& error) noexcept
{
    body.Clear();
    if (!m_running)
    {
        SetMessage(error.message, "Python is not running");
        return false;
    }
    Ref value(ImportFunction("cyber.flow", "NEW_FLOW"));
    if (!value || !PyUnicode_Check(value.Get()) || !AppendUtf8(body, value.Get()))
    {
        TakeError(error);
        return false;
    }
    return true;
}

u32 PythonRuntime::RunSelfTest(memory::String& report) noexcept
{
    report.Clear();
    if (!m_running)
    {
        SetMessage(report, "Python is not running");
        return 1;
    }
    Ref run(ImportFunction("cyber.selftest", "run"));
    Ref result(run ? PyObject_CallNoArgs(run.Get()) : nullptr);
    if (!result || !PyTuple_Check(result.Get()) || PyTuple_Size(result.Get()) != 2)
    {
        ScriptError error(*m_allocator);
        TakeError(error);
        (void)report.TryAssign(error.message.View());
        return 1;
    }
    (void)AppendUtf8(report, PyTuple_GetItem(result.Get(), 1));
    return static_cast<u32>(PyLong_AsUnsignedLong(PyTuple_GetItem(result.Get(), 0)));
}

FlowInstance* PythonRuntime::CreateFlow(memory::StringView name, u64 object, memory::StringView flowText,
                                        FlowHost& host) noexcept
{
    if (!m_running)
    {
        return nullptr;
    }
    detail::HostScope scope(&host);
    // The file's body: Python without the #cyber header and the layout
    // block (which are comments anyway; dropping them keeps line numbers
    // matching what the code editor shows).
    Ref split(ImportFunction("cyber.flow", "split_body"));
    Ref type(ImportFunction("cyber.runtime", "FlowModule"));
    Ref text(PyUnicode_DecodeUTF8(flowText.Data(), static_cast<Py_ssize_t>(flowText.Size()), "replace"));
    Ref title(PyUnicode_DecodeUTF8(name.Data(), static_cast<Py_ssize_t>(name.Size()), "replace"));
    Ref parts(split && text ? PyObject_CallOneArg(split.Get(), text.Get()) : nullptr);
    if (!type || !title || !parts || !PyTuple_Check(parts.Get()))
    {
        ScriptError error(*m_allocator);
        TakeError(error);
        host.Log(FlowLogLevel::Error, error.message.View());
        return nullptr;
    }
    Ref id(PyLong_FromUnsignedLongLong(object));
    Ref module(PyObject_CallFunctionObjArgs(type.Get(), title.Get(), id.Get(), PyTuple_GetItem(parts.Get(), 0),
                                            nullptr));
    if (!module)
    {
        ScriptError error(*m_allocator);
        TakeError(error);
        host.Log(FlowLogLevel::Error, error.message.View());
        return nullptr;
    }
    void* memory = m_allocator->Allocate(sizeof(FlowInstance), alignof(FlowInstance));
    if (memory == nullptr)
    {
        return nullptr;
    }
    return new (memory) FlowInstance(module.Release(), object, host);
}

void PythonRuntime::DestroyFlow(FlowInstance* flow) noexcept
{
    if (flow == nullptr)
    {
        return;
    }
    flow->~FlowInstance();
    m_allocator->Deallocate(flow);
}

// ---------------------------------------------------------------------------
// FlowInstance

FlowInstance::FlowInstance(void* module, u64 object, FlowHost& host) noexcept
    : m_module(module), m_object(object), m_host(&host)
{
}

FlowInstance::~FlowInstance()
{
    Py_XDECREF(static_cast<PyObject*>(m_module));
}

void FlowInstance::Call(const char* method, void* arguments) noexcept
{
    detail::HostScope scope(m_host);
    PyObject* module = static_cast<PyObject*>(m_module);
    Ref name(PyUnicode_FromString(method));
    Ref callable(name ? PyObject_GetAttr(module, name.Get()) : nullptr);
    Ref args(static_cast<PyObject*>(arguments));
    Ref result(callable ? (args ? PyObject_CallObject(callable.Get(), args.Get())
                                : PyObject_CallNoArgs(callable.Get()))
                        : nullptr);
    if (!result)
    {
        // Handlers report their own errors; this is the machinery failing.
        char message[256];
        PyObject* raised = PyErr_GetRaisedException();
        Ref exception(raised);
        Ref text(raised != nullptr ? PyObject_Str(raised) : nullptr);
        const char* utf8 = text ? PyUnicode_AsUTF8(text.Get()) : nullptr;
        std::snprintf(message, sizeof(message), "flow %s failed: %s", method, utf8 != nullptr ? utf8 : "unknown");
        PyErr_Clear();
        m_host->Log(FlowLogLevel::Error, message);
    }
}

void FlowInstance::Start() noexcept
{
    Call("start", nullptr);
}

void FlowInstance::Update() noexcept
{
    Call("update", nullptr);
}

void FlowInstance::KeyPressed(memory::StringView key) noexcept
{
    Call("key_pressed", Py_BuildValue("(s#)", key.Data(), static_cast<Py_ssize_t>(key.Size())));
}

void FlowInstance::KeyReleased(memory::StringView key) noexcept
{
    Call("key_released", Py_BuildValue("(s#)", key.Data(), static_cast<Py_ssize_t>(key.Size())));
}

void FlowInstance::MouseMove(f32 dx, f32 dy) noexcept
{
    Call("mouse_move", Py_BuildValue("(dd)", static_cast<double>(dx), static_cast<double>(dy)));
}

void FlowInstance::Collision(u64 other) noexcept
{
    Call("collision", Py_BuildValue("(K)", static_cast<unsigned long long>(other)));
}

bool FlowInstance::Failed() const noexcept
{
    Ref failed(PyObject_GetAttrString(static_cast<PyObject*>(m_module), "failed"));
    const bool result = !failed || PyObject_IsTrue(failed.Get()) != 0;
    PyErr_Clear();
    return result;
}

}  // namespace cyber::scripting

#else  // no Python in this build

namespace cyber::scripting
{
namespace
{
const char* const kNoPython = "this build of Cyber Engine has no Python (CMake did not find Python 3.14)";
}

PythonRuntime::PythonRuntime(memory::Allocator& allocator) noexcept : m_allocator(&allocator) {}
PythonRuntime::~PythonRuntime() = default;

bool PythonRuntime::IsAvailable() noexcept
{
    return false;
}

bool PythonRuntime::Start(memory::StringView, ScriptError& error) noexcept
{
    (void)error.message.TryAssign(kNoPython);
    return false;
}

bool PythonRuntime::CallText(const char*, memory::StringView, memory::String& result, ScriptError& error) noexcept
{
    result.Clear();
    (void)error.message.TryAssign(kNoPython);
    return false;
}

bool PythonRuntime::CodeToGraph(memory::StringView, memory::String& graph, ScriptError& error) noexcept
{
    return CallText(nullptr, {}, graph, error);
}

bool PythonRuntime::GraphToCode(memory::StringView, memory::String& body, ScriptError& error) noexcept
{
    return CallText(nullptr, {}, body, error);
}

bool PythonRuntime::NodeLibrary(memory::String& text, ScriptError& error) noexcept
{
    return CallText(nullptr, {}, text, error);
}

bool PythonRuntime::NewFlowBody(memory::String& body, ScriptError& error) noexcept
{
    return CallText(nullptr, {}, body, error);
}

u32 PythonRuntime::RunSelfTest(memory::String& report) noexcept
{
    (void)report.TryAssign(kNoPython);
    return 1;
}

FlowInstance* PythonRuntime::CreateFlow(memory::StringView, u64, memory::StringView, FlowHost&) noexcept
{
    return nullptr;
}

void PythonRuntime::DestroyFlow(FlowInstance*) noexcept {}

FlowInstance::FlowInstance(void* module, u64 object, FlowHost& host) noexcept
    : m_module(module), m_object(object), m_host(&host)
{
}
FlowInstance::~FlowInstance() = default;
void FlowInstance::Call(const char*, void*) noexcept {}
void FlowInstance::Start() noexcept {}
void FlowInstance::Update() noexcept {}
void FlowInstance::KeyPressed(memory::StringView) noexcept {}
void FlowInstance::KeyReleased(memory::StringView) noexcept {}
void FlowInstance::MouseMove(f32, f32) noexcept {}
void FlowInstance::Collision(u64) noexcept {}
bool FlowInstance::Failed() const noexcept
{
    return true;
}

}  // namespace cyber::scripting

#endif
