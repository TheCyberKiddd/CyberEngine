"""The Flow graph: what the node editor shows (ADR 0022).

Crosses into C++ as Cyber Text (kind "flow-graph"):

    [[variable]]   name, type, value (Python source), order, comment
    [[node]]       id, type, x, y, order, input_names/input_values (Python
                   source of unconnected inputs), and per kind: function,
                   params, operation, variable, scope, code, comment
    [[link]]       from_node, from_socket, to_node, to_socket

Execution sockets are "exec" (in) and "then" (out); a Branch has "true",
"false" and "then" (after either).
"""

import math
import tomllib


class Variable:
    def __init__(self, name, type="any", value="0.0", order=0, comment=""):
        self.name = name
        self.type = type
        self.value = value
        self.order = order
        self.comment = comment


class Node:
    # Properties a node may carry, all strings unless noted.
    PROPERTIES = ("function", "operation", "variable", "scope", "code", "comment")

    def __init__(self, id, type, x=None, y=None, order=-1):
        self.id = id
        self.type = type
        self.x = x
        self.y = y
        self.order = order
        self.inputs = {}  # socket name -> Python source of its value
        self.params = []  # event nodes: the function's parameter names
        self.props = {}

    def prop(self, name, default=""):
        return self.props.get(name, default)


class Link:
    def __init__(self, from_node, from_socket, to_node, to_socket):
        self.from_node = from_node
        self.from_socket = from_socket
        self.to_node = to_node
        self.to_socket = to_socket


class Graph:
    def __init__(self):
        self.variables = []
        self.nodes = []
        self.links = []
        self.trailing_comment = ""

    def node(self, id):
        for node in self.nodes:
            if node.id == id:
                return node
        return None

    def link_into(self, node_id, socket):
        for link in self.links:
            if link.to_node == node_id and link.to_socket == socket:
                return link
        return None

    def links_from(self, node_id, socket):
        return [link for link in self.links if link.from_node == node_id and link.from_socket == socket]


# ---------------------------------------------------------------------------
# Cyber Text


def quote(text):
    out = ['"']
    for character in text:
        code = ord(character)
        if character == '"':
            out.append('\\"')
        elif character == "\\":
            out.append("\\\\")
        elif character == "\n":
            out.append("\\n")
        elif character == "\r":
            out.append("\\r")
        elif character == "\t":
            out.append("\\t")
        elif code < 0x20 or code == 0x7F:
            out.append(f"\\u{code:04X}")
        else:
            out.append(character)
    out.append('"')
    return "".join(out)


def number(value):
    value = float(value)
    if math.isnan(value):
        return "nan"
    if math.isinf(value):
        return "inf" if value > 0 else "-inf"
    text = repr(value)
    return text if ("." in text or "e" in text or "n" in text) else text + ".0"


def strings(values):
    return "[" + ", ".join(quote(value) for value in values) + "]"


class Writer:
    def __init__(self, kind):
        self.lines = [f"#cyber 1 {kind}", ""]
        self.body = False

    def section(self, name):
        if self.body:
            self.lines.append("")
        self.lines.append(f"[[{name}]]")
        self.body = True

    def key(self, name, text):
        self.lines.append(f"{name} = {text}")
        self.body = True

    def text(self):
        return "\n".join(self.lines) + "\n"


def to_text(graph):
    writer = Writer("flow-graph")
    if graph.trailing_comment:
        writer.key("trailing_comment", quote(graph.trailing_comment))
    for variable in graph.variables:
        writer.section("variable")
        writer.key("name", quote(variable.name))
        writer.key("type", quote(variable.type))
        writer.key("value", quote(variable.value))
        writer.key("order", str(int(variable.order)))
        if variable.comment:
            writer.key("comment", quote(variable.comment))
    for node in graph.nodes:
        writer.section("node")
        writer.key("id", quote(node.id))
        writer.key("type", quote(node.type))
        writer.key("x", number(node.x or 0.0))
        writer.key("y", number(node.y or 0.0))
        writer.key("order", str(int(node.order)))
        if node.inputs:
            names = list(node.inputs)
            writer.key("input_names", strings(names))
            writer.key("input_values", strings([node.inputs[name] for name in names]))
        if node.params:
            writer.key("params", strings(node.params))
        for name in Node.PROPERTIES:
            if node.props.get(name):
                writer.key(name, quote(node.props[name]))
    for link in graph.links:
        writer.section("link")
        writer.key("from_node", quote(link.from_node))
        writer.key("from_socket", quote(link.from_socket))
        writer.key("to_node", quote(link.to_node))
        writer.key("to_socket", quote(link.to_socket))
    return writer.text()


class GraphFormatError(ValueError):
    pass


def from_text(text):
    first = text.lstrip("﻿").split("\n", 1)[0].strip()
    if first != "#cyber 1 flow-graph":
        raise GraphFormatError("not a flow graph (expected \"#cyber 1 flow-graph\")")
    try:
        data = tomllib.loads(text.lstrip("﻿"))
    except tomllib.TOMLDecodeError as error:
        raise GraphFormatError(str(error)) from None
    graph = Graph()
    graph.trailing_comment = data.get("trailing_comment", "")
    for item in data.get("variable", []):
        graph.variables.append(Variable(item["name"], item.get("type", "any"), item.get("value", "None"),
                                        int(item.get("order", 0)), item.get("comment", "")))
    for item in data.get("node", []):
        node = Node(item["id"], item["type"], float(item.get("x", 0.0)), float(item.get("y", 0.0)),
                    int(item.get("order", -1)))
        names = item.get("input_names", [])
        values = item.get("input_values", [])
        if len(names) != len(values):
            raise GraphFormatError(f"node {node.id!r}: input_names and input_values differ in length")
        node.inputs = dict(zip(names, values))
        node.params = list(item.get("params", []))
        for name in Node.PROPERTIES:
            if name in item:
                node.props[name] = item[name]
        graph.nodes.append(node)
    for item in data.get("link", []):
        graph.links.append(Link(item["from_node"], item["from_socket"], item["to_node"], item["to_socket"]))
    return graph
