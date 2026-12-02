"""Flow tooling: Python <-> graph, flow files, and the node library.

The engine (cyber_scripting, C++) calls the functions below with text and
gets text back; the graph travels as Cyber Text (kind "flow-graph").

A flow file's body is Python, then the node positions:

    from cyber import *
    ...
    #@layout
    #@ walk 0 0
    #@ walk/0 300 0
"""

from ..nodes import REGISTRY
from . import graph as _graph
from .layout import layout
from .translate import FlowSyntaxError, code_to_graph as _code_to_graph, graph_to_code as _graph_to_code

LAYOUT_MARKER = "#@layout"

# A new Flow (an object's, or a free script) starts like this.
NEW_FLOW = "from cyber import *\n"


def split_body(text):
    """(Python, {node id: (x, y)}) from a flow file or its body. The #cyber
    header lines, if present, are dropped."""
    lines = text.lstrip("﻿").replace("\r\n", "\n").split("\n")
    if lines and lines[0].startswith("#cyber "):
        index = 1
        while index < len(lines) and lines[index].startswith("#") and len(lines[index]) > 1 and \
                (lines[index][1].isalnum() or lines[index][1] in "_-"):
            index += 1
        if index < len(lines) and lines[index] == "":
            index += 1
        lines = lines[index:]
    positions = {}
    code_lines = lines
    for index, line in enumerate(lines):
        if line.strip() == LAYOUT_MARKER:
            code_lines = lines[:index]
            for entry in lines[index + 1:]:
                parts = entry.strip().split()
                if len(parts) == 4 and parts[0] == "#@":
                    try:
                        positions[parts[1]] = (float(parts[2]), float(parts[3]))
                    except ValueError:
                        pass
            break
    code = "\n".join(code_lines).rstrip("\n")
    return (code + "\n") if code else "", positions


def join_body(code, positions):
    """A flow file body: the Python, then the layout block."""
    text = code.rstrip("\n") + "\n"
    if positions:
        text += "\n" + LAYOUT_MARKER + "\n"
        for node_id, (x, y) in positions.items():
            text += f"#@ {node_id} {_short(x)} {_short(y)}\n"
    return text


def _short(value):
    rounded = round(float(value), 1)
    return str(int(rounded)) if rounded == int(rounded) else str(rounded)


def code_to_graph(flow_text):
    """Flow file (or body) -> graph text. Raises FlowSyntaxError."""
    code, positions = split_body(flow_text)
    graph = _code_to_graph(code)
    for node in graph.nodes:
        if node.id in positions:
            node.x, node.y = positions[node.id]
    layout(graph)
    return _graph.to_text(graph)


def graph_to_code(graph_text):
    """Graph text -> flow file body (Python and layout)."""
    graph = _graph.from_text(graph_text)
    code, renamed = _graph_to_code(graph)
    positions = {}
    for node in graph.nodes:
        new_id = renamed.get(node.id)
        if new_id is not None and node.x is not None:
            positions[new_id] = (node.x, node.y)
    return join_body(code, positions)


def format_body(flow_text):
    """Canonical form of a flow body: Python -> graph -> Python."""
    return graph_to_code(code_to_graph(flow_text))


def node_library():
    """Every node type as Cyber Text (kind "flow-library"), for the editor."""
    writer = _graph.Writer("flow-library")
    for spec in REGISTRY.values():
        writer.section("node")
        writer.key("type", _graph.quote(spec.type))
        writer.key("label", _graph.quote(spec.label))
        writer.key("category", _graph.quote(spec.category))
        writer.key("kind", _graph.quote(spec.kind))
        writer.key("python_name", _graph.quote(spec.python_name))
        if spec.description:
            writer.key("description", _graph.quote(spec.description))
        writer.key("input_names", _graph.strings([socket.name for socket in spec.inputs]))
        writer.key("input_types", _graph.strings([socket.type for socket in spec.inputs]))
        writer.key("input_defaults", _graph.strings(
            [repr(socket.default) if socket.has_default else "" for socket in spec.inputs]))
        writer.key("output_names", _graph.strings([socket.name for socket in spec.outputs]))
        writer.key("output_types", _graph.strings([socket.type for socket in spec.outputs]))
    return writer.text()


def check(flow_text):
    """'' when the Python reads, else "line:column: message"."""
    try:
        _code_to_graph(split_body(flow_text)[0])
        return ""
    except FlowSyntaxError as error:
        return f"{error.line}:{error.column}: {error.message}"


__all__ = ["code_to_graph", "graph_to_code", "format_body", "node_library", "check", "split_body", "join_body",
           "NEW_FLOW", "FlowSyntaxError"]
