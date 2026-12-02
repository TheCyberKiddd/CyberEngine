#pragma once

#include <cyber/memory/allocator.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>
#include <cyber/scripting/flow_host.h>

// The embedded Python interpreter and Flow (ADR 0022).
//
// One PythonRuntime exists per process. It starts CPython isolated, with the
// standard library from python314.zip and the engine's `cyber` package from
// python/, both next to the executable (or in the folder given to Start).
// Use it from one thread: the one that started it.

namespace cyber::scripting
{

// A problem in Python, with where it is when known (1-based; 0 = unknown).
struct ScriptError
{
    u32 line = 0;
    u32 column = 0;
    memory::String message;

    explicit ScriptError(memory::Allocator& allocator) noexcept : message(allocator) {}
};

class FlowInstance;

class PythonRuntime
{
public:
    explicit PythonRuntime(memory::Allocator& allocator) noexcept;
    // Finalizes the interpreter. Destroy every FlowInstance first.
    ~PythonRuntime();

    PythonRuntime(const PythonRuntime&) = delete;
    PythonRuntime& operator=(const PythonRuntime&) = delete;

    // Starts the interpreter. `home` holds python314.zip and python/; empty
    // means the executable's folder. Fails (with the reason in `error`) when
    // Python is missing, another PythonRuntime is running, or this build has
    // no Python.
    [[nodiscard]] bool Start(memory::StringView home, ScriptError& error) noexcept;
    [[nodiscard]] bool IsRunning() const noexcept
    {
        return m_running;
    }
    // True when this build was made with Python (CMake found it).
    [[nodiscard]] static bool IsAvailable() noexcept;

    // --- Flow tooling (the editor) ---

    // A flow file (or its body) -> its graph as Cyber Text (kind
    // flow-graph). A syntax error comes back with its line and column.
    [[nodiscard]] bool CodeToGraph(memory::StringView flowText, memory::String& graphText,
                                   ScriptError& error) noexcept;
    // A graph -> the flow file body (Python, then the layout block).
    [[nodiscard]] bool GraphToCode(memory::StringView graphText, memory::String& body, ScriptError& error) noexcept;
    // Every node type as Cyber Text (kind flow-library).
    [[nodiscard]] bool NodeLibrary(memory::String& libraryText, ScriptError& error) noexcept;
    // The body a new Flow starts with.
    [[nodiscard]] bool NewFlowBody(memory::String& body, ScriptError& error) noexcept;

    // Runs the cyber package's own tests in this interpreter. Returns the
    // number of failures; `report` gets the test output.
    [[nodiscard]] u32 RunSelfTest(memory::String& report) noexcept;

    // --- Running Flows (the game) ---

    // Loads a Flow for `object`. A Flow with errors still loads: the errors
    // go to the host's log and the broken Flow does nothing (Failed()).
    // Returns nullptr only when the runtime is not running or out of memory.
    [[nodiscard]] FlowInstance* CreateFlow(memory::StringView name, u64 object, memory::StringView flowText,
                                           FlowHost& host) noexcept;
    void DestroyFlow(FlowInstance* flow) noexcept;

private:
    [[nodiscard]] bool CallText(const char* function, memory::StringView argument, memory::String& result,
                                ScriptError& error) noexcept;

    memory::Allocator* m_allocator;
    bool m_running = false;
};

// One Flow running for one object. The engine calls these at the matching
// moments; each runs the Flow's handlers for that event.
class FlowInstance
{
public:
    void Start() noexcept;
    // Once per frame: on_update handlers, then held keys.
    void Update() noexcept;
    void KeyPressed(memory::StringView key) noexcept;
    void KeyReleased(memory::StringView key) noexcept;
    void MouseMove(f32 dx, f32 dy) noexcept;
    void Collision(u64 other) noexcept;

    // The Flow did not load (a syntax error, or an error at its top level).
    [[nodiscard]] bool Failed() const noexcept;
    [[nodiscard]] u64 Object() const noexcept
    {
        return m_object;
    }

private:
    friend class PythonRuntime;
    FlowInstance(void* module, u64 object, FlowHost& host) noexcept;
    ~FlowInstance();
    void Call(const char* method, void* arguments) noexcept;

    void* m_module;  // the Python FlowModule
    u64 m_object;
    FlowHost* m_host;
};

}  // namespace cyber::scripting
