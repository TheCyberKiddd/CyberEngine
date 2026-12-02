#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/scripting/flow_graph.h>
#include <cyber/scripting/python_runtime.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace cyber;
using namespace cyber::scripting;

namespace
{

// One interpreter for the whole test program (one per process, ADR 0022).
struct Python
{
    memory::HeapAllocator heap;
    PythonRuntime runtime{heap};
    bool started = false;
    std::string failure;

    Python()
    {
        ScriptError error(heap);
        started = runtime.Start({}, error);
        failure = error.message.CStr();
    }
};

Python& Shared()
{
    static Python python;
    return python;
}

PythonRuntime& Runtime()
{
    Python& python = Shared();
    if (!python.started)
    {
        std::fprintf(stderr, "python did not start: %s\n", python.failure.c_str());
    }
    CE_REQUIRE(python.started);
    return python.runtime;
}

const char* const kWalk = "from cyber import *\n"
                          "\n"
                          "speed = 5.0\n"
                          "\n"
                          "\n"
                          "@on_key_held('W')\n"
                          "def walk():\n"
                          "    move(forward() * speed)\n";

// A game stand-in that records what Flows ask for.
class RecordingHost final : public FlowHost
{
public:
    std::vector<std::string> keysHeld;
    std::vector<std::string> log;
    std::vector<std::string> calls;
    f32 heading[3] = {0.0f, 1.0f, 0.0f};

    void Log(FlowLogLevel level, memory::StringView text) noexcept override
    {
        log.push_back(std::string(level == FlowLogLevel::Error ? "error: " : "info: ") +
                      std::string(text.Data(), text.Size()));
    }

    void Move(u64 object, const f32 velocity[3]) noexcept override
    {
        char call[128];
        std::snprintf(call, sizeof(call), "move %llu %.2f %.2f %.2f", static_cast<unsigned long long>(object),
                      static_cast<double>(velocity[0]), static_cast<double>(velocity[1]),
                      static_cast<double>(velocity[2]));
        calls.push_back(call);
    }

    void Jump(u64 object, f32 height) noexcept override
    {
        char call[64];
        std::snprintf(call, sizeof(call), "jump %llu %.2f", static_cast<unsigned long long>(object),
                      static_cast<double>(height));
        calls.push_back(call);
    }

    void Look(u64 object, f32 yaw, f32 pitch) noexcept override
    {
        char call[64];
        std::snprintf(call, sizeof(call), "look %llu %.2f %.2f", static_cast<unsigned long long>(object),
                      static_cast<double>(yaw), static_cast<double>(pitch));
        calls.push_back(call);
    }

    void Forward(u64, f32 out[3]) noexcept override
    {
        out[0] = heading[0];
        out[1] = heading[1];
        out[2] = heading[2];
    }

    bool KeyDown(memory::StringView key) noexcept override
    {
        for (const std::string& held : keysHeld)
        {
            if (held == std::string(key.Data(), key.Size()))
            {
                return true;
            }
        }
        return false;
    }
};

bool Contains(const std::string& text, const char* fragment)
{
    return text.find(fragment) != std::string::npos;
}

}  // namespace

CE_TEST(InterpreterStartsIsolatedWithTheEnginePackage)
{
    CE_EXPECT_TRUE(PythonRuntime::IsAvailable());
    PythonRuntime& runtime = Runtime();
    CE_EXPECT_TRUE(runtime.IsRunning());
    // A second interpreter in the same process is refused.
    memory::HeapAllocator heap;
    PythonRuntime second(heap);
    ScriptError error(heap);
    CE_EXPECT_FALSE(second.Start({}, error));
    CE_EXPECT_TRUE(Contains(error.message.CStr(), "already running"));
}

CE_TEST(PackageTestsPassInsideTheEngine)
{
    PythonRuntime& runtime = Runtime();
    memory::HeapAllocator heap;
    memory::String report(heap);
    const u32 failures = runtime.RunSelfTest(report);
    if (failures != 0)
    {
        std::fprintf(stderr, "%s\n", report.CStr());
    }
    CE_EXPECT_EQ(failures, 0u);
    CE_EXPECT_TRUE(Contains(report.CStr(), "OK"));
}

CE_TEST(CodeBecomesAGraphAndBack)
{
    PythonRuntime& runtime = Runtime();
    memory::HeapAllocator heap;
    ScriptError error(heap);
    memory::String graphText(heap);
    CE_REQUIRE(runtime.CodeToGraph(kWalk, graphText, error));
    FlowGraph graph(heap);
    serialization::TextError textError;
    CE_REQUIRE(graph.Parse(graphText.View(), textError));
    CE_REQUIRE(graph.FindNode("walk") != nullptr);
    CE_REQUIRE(graph.FindNode("walk/0") != nullptr);
    CE_EXPECT_EQ(std::string(graph.FindNode("walk/0")->type.CStr()), std::string("move"));

    // Move a node in C++, as the editor will, and write the code back.
    graph.FindNode("walk/0")->x = 901.0f;
    memory::String edited(heap);
    CE_REQUIRE(graph.Write(edited));
    memory::String body(heap);
    CE_REQUIRE(runtime.GraphToCode(edited.View(), body, error));
    CE_EXPECT_TRUE(Contains(body.CStr(), kWalk));
    CE_EXPECT_TRUE(Contains(body.CStr(), "#@ walk/0 901 0"));
}

CE_TEST(SyntaxErrorsComeBackWithTheirPlace)
{
    PythonRuntime& runtime = Runtime();
    memory::HeapAllocator heap;
    ScriptError error(heap);
    memory::String graph(heap);
    CE_EXPECT_FALSE(runtime.CodeToGraph("from cyber import *\n\ndef broken(:\n", graph, error));
    CE_EXPECT_EQ(error.line, 3u);
    CE_EXPECT_TRUE(error.column > 0);
    CE_EXPECT_FALSE(error.message.Empty());
    // Not a graph at all.
    CE_EXPECT_FALSE(runtime.GraphToCode("hello", graph, error));
    CE_EXPECT_TRUE(Contains(error.message.CStr(), "flow graph"));
}

CE_TEST(NodeLibraryReachesCpp)
{
    PythonRuntime& runtime = Runtime();
    memory::HeapAllocator heap;
    ScriptError error(heap);
    memory::String text(heap);
    CE_REQUIRE(runtime.NodeLibrary(text, error));
    FlowNodeLibrary library(heap);
    serialization::TextError textError;
    CE_REQUIRE(library.Parse(text.View(), textError));
    CE_EXPECT_TRUE(library.Count() > 40u);
    const char* expected[] = {"on_key_held", "move", "forward", "look", "math", "branch", "code", "print"};
    for (const char* type : expected)
    {
        CE_EXPECT_TRUE(library.Find(type) != nullptr);
    }
    memory::String body(heap);
    CE_REQUIRE(runtime.NewFlowBody(body, error));
    CE_EXPECT_EQ(std::string(body.CStr()), std::string("from cyber import *\n"));
}

CE_TEST(FlowsDriveTheGameThroughTheHost)
{
    PythonRuntime& runtime = Runtime();
    RecordingHost host;
    // A whole flow file, header and layout included, as saved on disk.
    const std::string file = std::string("#cyber 1 flow\n#object 0000000000000007\n\n") + kWalk +
                             "\n@on_key_pressed('Space')\ndef hop():\n    jump(1.5)\n"
                             "\n@on_mouse_move\ndef turn(dx, dy):\n    look(dx * 0.1, dy)\n"
                             "\n#@layout\n#@ walk 0 0\n";
    FlowInstance* flow = runtime.CreateFlow("Player/flow.cyber", 7, file.c_str(), host);
    CE_REQUIRE(flow != nullptr);
    CE_EXPECT_FALSE(flow->Failed());
    CE_EXPECT_EQ(flow->Object(), u64{7});
    flow->Start();
    flow->Update();
    CE_EXPECT_TRUE(host.calls.empty());
    host.keysHeld.push_back("W");
    host.heading[0] = 1.0f;
    host.heading[1] = 0.0f;
    flow->Update();
    flow->KeyPressed("space");
    flow->MouseMove(20.0f, -4.0f);
    CE_REQUIRE(host.calls.size() == 3u);
    CE_EXPECT_EQ(host.calls[0], std::string("move 7 5.00 0.00 0.00"));
    CE_EXPECT_EQ(host.calls[1], std::string("jump 7 1.50"));
    CE_EXPECT_EQ(host.calls[2], std::string("look 7 2.00 -4.00"));
    CE_EXPECT_TRUE(host.log.empty());
    runtime.DestroyFlow(flow);
}

CE_TEST(FlowErrorsAreLoggedAndNeverStopTheGame)
{
    PythonRuntime& runtime = Runtime();
    RecordingHost host;
    FlowInstance* flow = runtime.CreateFlow("Crate/flow.cyber", 3,
                                            "from cyber import *\n\n@on_update\ndef tick():\n    jump(1)\n"
                                            "    undefined_name()\n",
                                            host);
    CE_REQUIRE(flow != nullptr);
    flow->Update();
    flow->Update();
    CE_EXPECT_EQ(host.calls.size(), size_t{2});
    CE_REQUIRE(host.log.size() == 2u);
    CE_EXPECT_TRUE(Contains(host.log[0], "error: Crate/flow.cyber:6: NameError"));
    runtime.DestroyFlow(flow);

    // print() reaches the log; a broken file loads as a failed Flow.
    RecordingHost other;
    FlowInstance* printing = runtime.CreateFlow("p", 1, "print('hello from python')\n", other);
    CE_REQUIRE(printing != nullptr);
    CE_REQUIRE(other.log.size() == 1u);
    CE_EXPECT_EQ(other.log[0], std::string("info: hello from python"));
    runtime.DestroyFlow(printing);

    RecordingHost broken;
    FlowInstance* failed = runtime.CreateFlow("Broken/flow.cyber", 2, "def nope(:\n", broken);
    CE_REQUIRE(failed != nullptr);
    CE_EXPECT_TRUE(failed->Failed());
    failed->Update();
    CE_REQUIRE(!broken.log.empty());
    CE_EXPECT_TRUE(Contains(broken.log[0], "Broken/flow.cyber:1"));
    runtime.DestroyFlow(failed);
}
