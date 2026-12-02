#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/scripting/flow_graph.h>

#include <cstring>
#include <string>

using namespace cyber;
using namespace cyber::scripting;

namespace
{

// What cyber.flow.code_to_graph writes for the owner's W example.
const char* const kWalkGraph = R"GRAPH(#cyber 1 flow-graph

[[variable]]
name = "speed"
type = "float"
value = "5.0"
order = 0
comment = "How fast."

[[node]]
id = "walk"
type = "on_key_held"
x = 0.0
y = 0.0
order = 1
input_names = ["key"]
input_values = ["'W'"]
function = "walk"

[[node]]
id = "walk/0"
type = "move"
x = 780.0
y = 0.0
order = -1

[[node]]
id = "walk/0/a0"
type = "math"
x = 540.0
y = 0.0
order = -1
operation = "multiply"

[[link]]
from_node = "walk"
from_socket = "exec"
to_node = "walk/0"
to_socket = "exec"

[[link]]
from_node = "walk/0/a0"
from_socket = "value"
to_node = "walk/0"
to_socket = "velocity"
)GRAPH";

const char* const kLibrary = R"LIB(#cyber 1 flow-library

[[node]]
type = "move"
label = "Move"
category = "Object"
kind = "action"
python_name = "move"
description = "Moves this object."
input_names = ["velocity"]
input_types = ["vector"]
input_defaults = ["vector(0, 1, 0)"]
output_names = []
output_types = []

[[node]]
type = "on_mouse_move"
label = "On Mouse Move"
category = "Events"
kind = "event"
python_name = "on_mouse_move"
input_names = []
input_types = []
input_defaults = []
output_names = ["dx", "dy"]
output_types = ["float", "float"]
)LIB";

std::string Text(const memory::String& text)
{
    return std::string(text.CStr());
}

}  // namespace

CE_TEST(GraphReadsNodesLinksAndVariables)
{
    memory::HeapAllocator heap;
    FlowGraph graph(heap);
    serialization::TextError error;
    CE_REQUIRE(graph.Parse(kWalkGraph, error));
    CE_REQUIRE(graph.Variables().Size() == 1);
    CE_EXPECT_EQ(Text(graph.Variables()[0].name), std::string("speed"));
    CE_EXPECT_EQ(Text(graph.Variables()[0].comment), std::string("How fast."));
    CE_REQUIRE(graph.Nodes().Size() == 3);
    const FlowNode* event = graph.FindNode("walk");
    CE_REQUIRE(event != nullptr);
    CE_EXPECT_EQ(event->order, 1);
    CE_REQUIRE(event->Input("key") != nullptr);
    CE_EXPECT_EQ(Text(*event->Input("key")), std::string("'W'"));
    CE_EXPECT_EQ(Text(graph.FindNode("walk/0/a0")->operation), std::string("multiply"));
    CE_EXPECT_NEAR(graph.FindNode("walk/0")->x, 780.0, 0.0);
    const FlowLink* velocity = graph.LinkInto("walk/0", "velocity");
    CE_REQUIRE(velocity != nullptr);
    CE_EXPECT_EQ(Text(velocity->fromNode), std::string("walk/0/a0"));
    CE_EXPECT_TRUE(graph.LinkInto("walk/0", "nothing") == nullptr);
}

CE_TEST(GraphWritesWhatItReads)
{
    memory::HeapAllocator heap;
    FlowGraph graph(heap);
    serialization::TextError error;
    CE_REQUIRE(graph.Parse(kWalkGraph, error));
    // An edit, as the node editor makes them: move a node, add one.
    graph.FindNode("walk/0")->x = 1234.5f;
    FlowNode* added = graph.Nodes().TryEmplaceBack(heap);
    CE_REQUIRE(added != nullptr);
    CE_REQUIRE(added->id.TryAssign("n7") && added->type.TryAssign("code") &&
               added->code.TryAssign("print(\"caf\xC3\xA9\")\nprint(2)"));
    memory::String text(heap);
    CE_REQUIRE(graph.Write(text));
    FlowGraph again(heap);
    CE_REQUIRE(again.Parse(text.View(), error));
    CE_EXPECT_EQ(again.Nodes().Size(), graph.Nodes().Size());
    CE_EXPECT_NEAR(again.FindNode("walk/0")->x, 1234.5, 0.0);
    CE_EXPECT_EQ(Text(again.FindNode("n7")->code), std::string("print(\"caf\xC3\xA9\")\nprint(2)"));
    CE_EXPECT_EQ(again.Links().Size(), graph.Links().Size());
    memory::String second(heap);
    CE_REQUIRE(again.Write(second));
    CE_EXPECT_EQ(Text(second), Text(text));
}

CE_TEST(GraphRefusesBrokenInput)
{
    memory::HeapAllocator heap;
    FlowGraph graph(heap);
    serialization::TextError error;
    CE_EXPECT_FALSE(graph.Parse("#cyber 1 level\n", error));
    CE_EXPECT_TRUE(std::strstr(error.message, "flow-graph") != nullptr);
    CE_EXPECT_FALSE(graph.Parse("#cyber 1 flow-graph\n\n[[node]]\nid = \"a\"\ntype = \"move\"\n"
                                "input_names = [\"x\"]\ninput_values = []\n",
                                error));
    CE_EXPECT_FALSE(graph.Parse("#cyber 1 flow-graph\n\n[[node]]\ntype = \"move\"\n", error));
    CE_EXPECT_EQ(graph.Nodes().Size(), usize{0});
}

CE_TEST(LibraryListsNodeTypesAndSockets)
{
    memory::HeapAllocator heap;
    FlowNodeLibrary library(heap);
    serialization::TextError error;
    CE_REQUIRE(library.Parse(kLibrary, error));
    CE_EXPECT_EQ(library.Count(), usize{2});
    const FlowNodeInfo* move = library.Find("move");
    CE_REQUIRE(move != nullptr);
    CE_EXPECT_EQ(Text(move->kind), std::string("action"));
    CE_REQUIRE(move->inputs.Size() == 1);
    CE_EXPECT_EQ(Text(move->inputs[0].type), std::string("vector"));
    CE_EXPECT_EQ(Text(move->inputs[0].defaultValue), std::string("vector(0, 1, 0)"));
    const FlowNodeInfo* mouse = library.Find("on_mouse_move");
    CE_REQUIRE(mouse != nullptr && mouse->outputs.Size() == 2);
    CE_EXPECT_EQ(Text(mouse->outputs[1].name), std::string("dy"));
    CE_EXPECT_TRUE(library.Find("missing") == nullptr);
}
