#include <cyber/scripting/flow_graph.h>

#include <cstdio>

namespace cyber::scripting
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

void Fail(TextError& error, u32 line, const char* format, StringView detail) noexcept
{
    error.line = line;
    error.column = 0;
    std::snprintf(error.message, sizeof(error.message), format, static_cast<int>(detail.Size()), detail.Data());
}

// Reads a string key into `out` (left empty when missing).
bool ReadString(const TextDocument& document, u32 section, StringView key, String& out) noexcept
{
    out.Clear();
    StringView text;
    if (!document.GetString(section, key, text))
    {
        return true;
    }
    return out.TryAssign(text);
}

// Reads an array of strings.
bool ReadStrings(const TextDocument& document, u32 section, StringView key, memory::Allocator& allocator,
                 memory::DynamicArray<String>& out) noexcept
{
    out.Clear();
    const TextValue* value = document.Find(section, key);
    if (value == nullptr)
    {
        return true;
    }
    if (value->type != TextValueType::Array)
    {
        return false;
    }
    for (u32 i = 0; i < value->count; ++i)
    {
        const TextValue& element = document.Element(*value, i);
        if (element.type != TextValueType::String)
        {
            return false;
        }
        String* item = out.TryEmplaceBack(allocator);
        if (item == nullptr || !item->TryAssign(document.StringOf(element)))
        {
            return false;
        }
    }
    return true;
}

i32 ReadOrder(const TextDocument& document, u32 section, i32 fallback) noexcept
{
    cyber::core::i64 value = 0;
    return document.GetInteger(section, "order", value) ? static_cast<i32>(value) : fallback;
}

void WriteStrings(TextWriter& writer, StringView key, const memory::DynamicArray<String>& values,
                  memory::Allocator& allocator, bool& ok) noexcept
{
    memory::DynamicArray<StringView> views(allocator);
    if (!views.TryReserve(values.Size()))
    {
        ok = false;
        return;
    }
    for (usize i = 0; i < values.Size(); ++i)
    {
        (void)views.TryPushBack(values[i].View());
    }
    writer.Strings(key, views.Data(), views.Size());
}

bool ReadSockets(const TextDocument& document, u32 section, StringView names, StringView types,
                 StringView defaults, memory::Allocator& allocator,
                 memory::DynamicArray<FlowSocketInfo>& out) noexcept
{
    memory::DynamicArray<String> nameList(allocator);
    memory::DynamicArray<String> typeList(allocator);
    memory::DynamicArray<String> defaultList(allocator);
    if (!ReadStrings(document, section, names, allocator, nameList) ||
        !ReadStrings(document, section, types, allocator, typeList) ||
        (!defaults.Empty() && !ReadStrings(document, section, defaults, allocator, defaultList)))
    {
        return false;
    }
    if (typeList.Size() != nameList.Size() || (!defaults.Empty() && defaultList.Size() != nameList.Size()))
    {
        return false;
    }
    for (usize i = 0; i < nameList.Size(); ++i)
    {
        FlowSocketInfo* socket = out.TryEmplaceBack(allocator);
        if (socket == nullptr || !socket->name.TryAssign(nameList[i].View()) ||
            !socket->type.TryAssign(typeList[i].View()) ||
            (!defaults.Empty() && !socket->defaultValue.TryAssign(defaultList[i].View())))
        {
            return false;
        }
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// FlowGraph

FlowNode::FlowNode(memory::Allocator& allocator) noexcept
    : id(allocator), type(allocator), inputs(allocator), params(allocator), function(allocator),
      operation(allocator), variable(allocator), scope(allocator), code(allocator), comment(allocator)
{
}

const memory::String* FlowNode::Input(StringView socket) const noexcept
{
    for (usize i = 0; i < inputs.Size(); ++i)
    {
        if (inputs[i].socket.View().Equals(socket))
        {
            return &inputs[i].value;
        }
    }
    return nullptr;
}

FlowGraph::FlowGraph(memory::Allocator& allocator) noexcept
    : m_allocator(&allocator), m_variables(allocator), m_nodes(allocator), m_links(allocator),
      m_trailingComment(allocator)
{
}

void FlowGraph::Clear() noexcept
{
    m_variables.Clear();
    m_nodes.Clear();
    m_links.Clear();
    m_trailingComment.Clear();
}

bool FlowGraph::Parse(StringView text, TextError& error) noexcept
{
    Clear();
    memory::Allocator& allocator = *m_allocator;
    TextDocument document(allocator);
    if (!document.Parse(text, error))
    {
        return false;
    }
    if (!document.Kind().Equals("flow-graph"))
    {
        Fail(error, 1, "expected a flow-graph, found \"%.*s\"", document.Kind());
        return false;
    }
    bool ok = ReadString(document, 0, "trailing_comment", m_trailingComment);
    for (u32 s = document.FindSection("variable"); ok && s != kNoSection; s = document.FindSection("variable", s + 1))
    {
        FlowVariable* variable = m_variables.TryEmplaceBack(allocator);
        ok = variable != nullptr && ReadString(document, s, "name", variable->name) &&
             ReadString(document, s, "type", variable->type) && ReadString(document, s, "value", variable->value) &&
             ReadString(document, s, "comment", variable->comment);
        if (ok)
        {
            variable->order = ReadOrder(document, s, 0);
        }
    }
    for (u32 s = document.FindSection("node"); ok && s != kNoSection; s = document.FindSection("node", s + 1))
    {
        FlowNode* node = m_nodes.TryEmplaceBack(allocator);
        if (node == nullptr)
        {
            ok = false;
            break;
        }
        ok = ReadString(document, s, "id", node->id) && ReadString(document, s, "type", node->type) &&
             ReadString(document, s, "function", node->function) &&
             ReadString(document, s, "operation", node->operation) &&
             ReadString(document, s, "variable", node->variable) && ReadString(document, s, "scope", node->scope) &&
             ReadString(document, s, "code", node->code) && ReadString(document, s, "comment", node->comment) &&
             ReadStrings(document, s, "params", allocator, node->params);
        (void)document.GetFloat(s, "x", node->x);
        (void)document.GetFloat(s, "y", node->y);
        node->order = ReadOrder(document, s, -1);
        memory::DynamicArray<String> names(allocator);
        memory::DynamicArray<String> values(allocator);
        if (ok && (!ReadStrings(document, s, "input_names", allocator, names) ||
                   !ReadStrings(document, s, "input_values", allocator, values) || names.Size() != values.Size()))
        {
            Fail(error, 0, "node \"%.*s\": input_names and input_values do not match", node->id.View());
            Clear();
            return false;
        }
        for (usize i = 0; ok && i < names.Size(); ++i)
        {
            FlowInputValue* input = node->inputs.TryEmplaceBack(allocator);
            ok = input != nullptr && input->socket.TryAssign(names[i].View()) &&
                 input->value.TryAssign(values[i].View());
        }
        if (ok && (node->id.Empty() || node->type.Empty()))
        {
            Fail(error, 0, "a node has no id or type%.*s", StringView(""));
            Clear();
            return false;
        }
    }
    for (u32 s = document.FindSection("link"); ok && s != kNoSection; s = document.FindSection("link", s + 1))
    {
        FlowLink* link = m_links.TryEmplaceBack(allocator);
        ok = link != nullptr && ReadString(document, s, "from_node", link->fromNode) &&
             ReadString(document, s, "from_socket", link->fromSocket) &&
             ReadString(document, s, "to_node", link->toNode) && ReadString(document, s, "to_socket", link->toSocket);
    }
    if (!ok)
    {
        Fail(error, 0, "out of memory or a value of the wrong type%.*s", StringView(""));
        Clear();
        return false;
    }
    return true;
}

bool FlowGraph::Write(String& out) const noexcept
{
    out.Clear();
    memory::Allocator& allocator = *m_allocator;
    TextWriter writer(out);
    bool ok = true;
    writer.Begin("flow-graph");
    if (!m_trailingComment.Empty())
    {
        writer.String("trailing_comment", m_trailingComment.View());
    }
    for (usize i = 0; i < m_variables.Size(); ++i)
    {
        const FlowVariable& variable = m_variables[i];
        writer.ArraySection("variable");
        writer.String("name", variable.name.View());
        writer.String("type", variable.type.View());
        writer.String("value", variable.value.View());
        writer.Integer("order", variable.order);
        if (!variable.comment.Empty())
        {
            writer.String("comment", variable.comment.View());
        }
    }
    for (usize i = 0; i < m_nodes.Size(); ++i)
    {
        const FlowNode& node = m_nodes[i];
        writer.ArraySection("node");
        writer.String("id", node.id.View());
        writer.String("type", node.type.View());
        writer.Float("x", node.x);
        writer.Float("y", node.y);
        writer.Integer("order", node.order);
        if (!node.inputs.Empty())
        {
            memory::DynamicArray<String> names(allocator);
            memory::DynamicArray<String> values(allocator);
            for (usize k = 0; k < node.inputs.Size(); ++k)
            {
                String* name = names.TryEmplaceBack(allocator);
                String* value = values.TryEmplaceBack(allocator);
                ok = ok && name != nullptr && value != nullptr && name->TryAssign(node.inputs[k].socket.View()) &&
                     value->TryAssign(node.inputs[k].value.View());
            }
            WriteStrings(writer, "input_names", names, allocator, ok);
            WriteStrings(writer, "input_values", values, allocator, ok);
        }
        if (!node.params.Empty())
        {
            WriteStrings(writer, "params", node.params, allocator, ok);
        }
        const struct
        {
            const char* key;
            const String* value;
        } properties[] = {{"function", &node.function}, {"operation", &node.operation}, {"variable", &node.variable},
                          {"scope", &node.scope},       {"code", &node.code},           {"comment", &node.comment}};
        for (const auto& property : properties)
        {
            if (!property.value->Empty())
            {
                writer.String(property.key, property.value->View());
            }
        }
    }
    for (usize i = 0; i < m_links.Size(); ++i)
    {
        const FlowLink& link = m_links[i];
        writer.ArraySection("link");
        writer.String("from_node", link.fromNode.View());
        writer.String("from_socket", link.fromSocket.View());
        writer.String("to_node", link.toNode.View());
        writer.String("to_socket", link.toSocket.View());
    }
    return ok && writer.Ok();
}

FlowNode* FlowGraph::FindNode(StringView id) noexcept
{
    for (usize i = 0; i < m_nodes.Size(); ++i)
    {
        if (m_nodes[i].id.View().Equals(id))
        {
            return &m_nodes[i];
        }
    }
    return nullptr;
}

const FlowNode* FlowGraph::FindNode(StringView id) const noexcept
{
    return const_cast<FlowGraph*>(this)->FindNode(id);
}

const FlowLink* FlowGraph::LinkInto(StringView node, StringView socket) const noexcept
{
    for (usize i = 0; i < m_links.Size(); ++i)
    {
        if (m_links[i].toNode.View().Equals(node) && m_links[i].toSocket.View().Equals(socket))
        {
            return &m_links[i];
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// FlowNodeLibrary

FlowNodeInfo::FlowNodeInfo(memory::Allocator& allocator) noexcept
    : type(allocator), label(allocator), category(allocator), kind(allocator), pythonName(allocator),
      description(allocator), inputs(allocator), outputs(allocator)
{
}

FlowNodeLibrary::FlowNodeLibrary(memory::Allocator& allocator) noexcept : m_allocator(&allocator), m_nodes(allocator)
{
}

bool FlowNodeLibrary::Parse(StringView text, TextError& error) noexcept
{
    m_nodes.Clear();
    memory::Allocator& allocator = *m_allocator;
    TextDocument document(allocator);
    if (!document.Parse(text, error))
    {
        return false;
    }
    if (!document.Kind().Equals("flow-library"))
    {
        Fail(error, 1, "expected a flow-library, found \"%.*s\"", document.Kind());
        return false;
    }
    for (u32 s = document.FindSection("node"); s != kNoSection; s = document.FindSection("node", s + 1))
    {
        FlowNodeInfo* node = m_nodes.TryEmplaceBack(allocator);
        const bool ok = node != nullptr && ReadString(document, s, "type", node->type) &&
                        ReadString(document, s, "label", node->label) &&
                        ReadString(document, s, "category", node->category) &&
                        ReadString(document, s, "kind", node->kind) &&
                        ReadString(document, s, "python_name", node->pythonName) &&
                        ReadString(document, s, "description", node->description) &&
                        ReadSockets(document, s, "input_names", "input_types", "input_defaults", allocator,
                                    node->inputs) &&
                        ReadSockets(document, s, "output_names", "output_types", StringView(), allocator,
                                    node->outputs);
        if (!ok || node->type.Empty())
        {
            Fail(error, 0, "node type \"%.*s\" is incomplete", node != nullptr ? node->type.View() : StringView(""));
            m_nodes.Clear();
            return false;
        }
    }
    return true;
}

const FlowNodeInfo* FlowNodeLibrary::Find(StringView type) const noexcept
{
    for (usize i = 0; i < m_nodes.Size(); ++i)
    {
        if (m_nodes[i].type.View().Equals(type))
        {
            return &m_nodes[i];
        }
    }
    return nullptr;
}

}  // namespace cyber::scripting
