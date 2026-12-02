#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>
#include <cyber/serialization/cyber_text.h>

// The Flow graph and the node library as C++ data (ADR 0022). The editor's
// node canvas (Flow Phase 3) works on these; PythonRuntime turns Python into
// a graph and back. Both travel as Cyber Text: kind "flow-graph" and kind
// "flow-library".

namespace cyber::scripting
{

using cyber::core::f32;
using cyber::core::i32;
using cyber::core::u32;
using cyber::core::usize;

// An input with a value typed on the socket, as Python source ("5.0",
// "'W'", "vector(0, 1, 0)").
struct FlowInputValue
{
    memory::String socket;
    memory::String value;

    explicit FlowInputValue(memory::Allocator& allocator) noexcept : socket(allocator), value(allocator) {}
};

struct FlowNode
{
    memory::String id;
    memory::String type;
    f32 x = 0.0f;
    f32 y = 0.0f;
    // Position among the file's top-level items (events, Python blocks);
    // -1 for nodes inside a chain.
    i32 order = -1;
    memory::DynamicArray<FlowInputValue> inputs;
    // Event nodes: the handler's parameter names.
    memory::DynamicArray<memory::String> params;
    memory::String function;   // event nodes: the handler's name
    memory::String operation;  // math, compare, boolean, set
    memory::String variable;   // get, set
    memory::String scope;      // get, set: "global" or "local"
    memory::String code;       // Python Code nodes
    memory::String comment;

    explicit FlowNode(memory::Allocator& allocator) noexcept;

    // The value typed on `socket`, or nullptr.
    [[nodiscard]] const memory::String* Input(memory::StringView socket) const noexcept;
};

struct FlowLink
{
    memory::String fromNode;
    memory::String fromSocket;
    memory::String toNode;
    memory::String toSocket;

    explicit FlowLink(memory::Allocator& allocator) noexcept
        : fromNode(allocator), fromSocket(allocator), toNode(allocator), toSocket(allocator)
    {
    }
};

struct FlowVariable
{
    memory::String name;
    memory::String type;
    memory::String value;
    memory::String comment;
    i32 order = 0;

    explicit FlowVariable(memory::Allocator& allocator) noexcept
        : name(allocator), type(allocator), value(allocator), comment(allocator)
    {
    }
};

class FlowGraph
{
public:
    explicit FlowGraph(memory::Allocator& allocator) noexcept;

    FlowGraph(const FlowGraph&) = delete;
    FlowGraph& operator=(const FlowGraph&) = delete;

    // Reads a flow-graph text. On failure the graph is empty.
    [[nodiscard]] bool Parse(memory::StringView text, serialization::TextError& error) noexcept;
    // Writes the graph as flow-graph text. False only when out of memory.
    [[nodiscard]] bool Write(memory::String& out) const noexcept;
    void Clear() noexcept;

    [[nodiscard]] memory::DynamicArray<FlowNode>& Nodes() noexcept
    {
        return m_nodes;
    }
    [[nodiscard]] const memory::DynamicArray<FlowNode>& Nodes() const noexcept
    {
        return m_nodes;
    }
    [[nodiscard]] memory::DynamicArray<FlowLink>& Links() noexcept
    {
        return m_links;
    }
    [[nodiscard]] const memory::DynamicArray<FlowLink>& Links() const noexcept
    {
        return m_links;
    }
    [[nodiscard]] memory::DynamicArray<FlowVariable>& Variables() noexcept
    {
        return m_variables;
    }
    [[nodiscard]] const memory::DynamicArray<FlowVariable>& Variables() const noexcept
    {
        return m_variables;
    }
    [[nodiscard]] memory::String& TrailingComment() noexcept
    {
        return m_trailingComment;
    }

    [[nodiscard]] FlowNode* FindNode(memory::StringView id) noexcept;
    [[nodiscard]] const FlowNode* FindNode(memory::StringView id) const noexcept;
    // The link into (node, socket), or nullptr.
    [[nodiscard]] const FlowLink* LinkInto(memory::StringView node, memory::StringView socket) const noexcept;

private:
    memory::Allocator* m_allocator;
    memory::DynamicArray<FlowVariable> m_variables;
    memory::DynamicArray<FlowNode> m_nodes;
    memory::DynamicArray<FlowLink> m_links;
    memory::String m_trailingComment;
};

// One socket of a node type.
struct FlowSocketInfo
{
    memory::String name;
    // exec, float, int, bool, vector, string, key, object, any.
    memory::String type;
    // Python source of the default ("" when the input has none).
    memory::String defaultValue;

    explicit FlowSocketInfo(memory::Allocator& allocator) noexcept
        : name(allocator), type(allocator), defaultValue(allocator)
    {
    }
};

struct FlowNodeInfo
{
    memory::String type;
    memory::String label;
    memory::String category;
    // event, action, pure, branch, math, compare, boolean, get, set,
    // separate, code, code_value, module_code.
    memory::String kind;
    memory::String pythonName;
    memory::String description;
    memory::DynamicArray<FlowSocketInfo> inputs;
    memory::DynamicArray<FlowSocketInfo> outputs;

    explicit FlowNodeInfo(memory::Allocator& allocator) noexcept;
};

// Every node type, in the order the Add menu lists them.
class FlowNodeLibrary
{
public:
    explicit FlowNodeLibrary(memory::Allocator& allocator) noexcept;

    [[nodiscard]] bool Parse(memory::StringView text, serialization::TextError& error) noexcept;
    [[nodiscard]] usize Count() const noexcept
    {
        return m_nodes.Size();
    }
    [[nodiscard]] const FlowNodeInfo& At(usize index) const noexcept
    {
        return m_nodes[index];
    }
    [[nodiscard]] const FlowNodeInfo* Find(memory::StringView type) const noexcept;

private:
    memory::Allocator* m_allocator;
    memory::DynamicArray<FlowNodeInfo> m_nodes;
};

}  // namespace cyber::scripting
