"""Python <-> Flow graph (ADR 0022).

code_to_graph reads Python with the `ast` and `tokenize` modules and builds
the graph the node editor shows; graph_to_code writes the graph back as
canonical Python. Nothing is lost: code without a node becomes a Python Code
node that keeps it verbatim, and comments stay with the statement after them.

Node ids are paths through the code ("walk", "walk/0", "walk/0/a1") and are
the same in both directions, so node positions survive a round trip.
"""

import ast
import io
import textwrap
import tokenize

from ..nodes import BOOLEAN_OPERATIONS, COMPARE_OPERATIONS, MATH_OPERATIONS, REGISTRY, SET_OPERATIONS, BY_PYTHON_NAME
from .graph import Graph, Link, Node, Variable

EXEC_IN = "exec"
EXEC_OUT = "then"


class FlowSyntaxError(ValueError):
    def __init__(self, message, line=0, column=0):
        super().__init__(message)
        self.message = message
        self.line = line
        self.column = column


_AST_MATH = {ast.Add: "add", ast.Sub: "subtract", ast.Mult: "multiply", ast.Div: "divide",
             ast.FloorDiv: "floor_divide", ast.Mod: "modulo", ast.Pow: "power"}
_AST_COMPARE = {ast.Eq: "equal", ast.NotEq: "not_equal", ast.Lt: "less", ast.LtE: "less_equal", ast.Gt: "greater",
                ast.GtE: "greater_equal"}
_AST_AUGMENT = {ast.Add: "+=", ast.Sub: "-=", ast.Mult: "*=", ast.Div: "/="}
_MATH_AST = {value: key for key, value in _AST_MATH.items()}
_COMPARE_AST = {value: key for key, value in _AST_COMPARE.items()}


def _literal(node):
    """True for constants a socket can hold: numbers, text, booleans, None,
    negative numbers, and vector(...) of numbers."""
    if isinstance(node, ast.Constant):
        return True
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, (ast.USub, ast.UAdd)):
        return isinstance(node.operand, ast.Constant) and isinstance(node.operand.value, (int, float))
    if isinstance(node, ast.Call) and _call_name(node) == "vector" and not node.keywords:
        return all(_literal(arg) and not isinstance(arg, ast.Call) for arg in node.args)
    return False


def _call_name(call):
    """The library name a call refers to (move, cyber.move), or None."""
    function = call.func
    if isinstance(function, ast.Name) and function.id in BY_PYTHON_NAME:
        return function.id
    if (isinstance(function, ast.Attribute) and isinstance(function.value, ast.Name) and function.value.id == "cyber"
            and function.attr in BY_PYTHON_NAME):
        return function.attr
    return None


def _spec_of_call(call):
    name = _call_name(call)
    return REGISTRY[BY_PYTHON_NAME[name]] if name else None


def _value_type(node):
    if isinstance(node, ast.Constant):
        value = node.value
        if isinstance(value, bool):
            return "bool"
        if isinstance(value, int):
            return "int"
        if isinstance(value, float):
            return "float"
        if isinstance(value, str):
            return "string"
        return "any"
    if isinstance(node, ast.UnaryOp):
        return _value_type(node.operand)
    if isinstance(node, ast.Call):
        return "vector"
    return "any"


_ANNOTATION_TYPES = {"float": "float", "int": "int", "bool": "bool", "str": "string", "Vector": "vector",
                     "Key": "key", "Object": "object"}
_TYPE_HINTS = {value: key for key, value in _ANNOTATION_TYPES.items()}

# ---------------------------------------------------------------------------
# Comments


def _comments(source):
    """(full-line comments by line, inline comments by line)."""
    full = {}
    inline = {}
    try:
        tokens = list(tokenize.generate_tokens(io.StringIO(source).readline))
    except (tokenize.TokenError, IndentationError, SyntaxError):
        return full, inline
    lines = source.splitlines()
    for token in tokens:
        if token.type != tokenize.COMMENT:
            continue
        line, column = token.start
        text = token.string[1:]
        if text.startswith(" "):
            text = text[1:]
        before = lines[line - 1][:column] if line - 1 < len(lines) else ""
        (full if before.strip() == "" else inline)[line] = text
    return full, inline


def _comment_lines(comment):
    return [("# " + line).rstrip() if line else "#" for line in comment.split("\n")] if comment else []


# ---------------------------------------------------------------------------
# Python -> graph


class _Anchor:
    """A statement comments can attach to."""

    def __init__(self, start, end, target, verbatim):
        self.start = start
        self.end = end
        self.target = target  # a Node or a Variable
        self.verbatim = verbatim  # its own text keeps comments inside it


class _Reader:
    def __init__(self, source):
        self.source = source
        self.lines = source.splitlines()
        self.graph = Graph()
        self.anchors = []
        self.order = 0
        self.module_variables = set()

    # Helpers ---------------------------------------------------------------

    def text_of(self, node):
        """The statement's own lines, dedented (decorators included)."""
        start = node.lineno
        for decorator in getattr(node, "decorator_list", []):
            start = min(start, decorator.lineno)
        return textwrap.dedent("\n".join(self.lines[start - 1:node.end_lineno]))

    def add(self, node, statement, verbatim=False):
        self.graph.nodes.append(node)
        if statement is not None:
            start = statement.lineno
            for decorator in getattr(statement, "decorator_list", []):
                start = min(start, decorator.lineno)
            self.anchors.append(_Anchor(start, statement.end_lineno, node, verbatim))
        return node

    def link(self, from_node, from_socket, to_node, to_socket):
        self.graph.links.append(Link(from_node, from_socket, to_node, to_socket))

    def next_order(self):
        order = self.order
        self.order += 1
        return order

    # Module ------------------------------------------------------------------

    def module(self, tree):
        for statement in tree.body:
            if self.is_cyber_import(statement):
                continue
            variable = self.variable(statement)
            if variable is not None:
                self.graph.variables.append(variable)
                self.anchors.append(_Anchor(statement.lineno, statement.end_lineno, variable, False))
                self.module_variables.add(variable.name)
                continue
            if isinstance(statement, ast.FunctionDef) and self.event_of(statement) is not None:
                if self.event(statement):
                    continue
            node = Node(f"block{self.order}", "module_code", order=self.next_order())
            node.props["code"] = self.text_of(statement)
            self.add(node, statement, verbatim=True)

    @staticmethod
    def is_cyber_import(statement):
        if isinstance(statement, ast.ImportFrom):
            return statement.module == "cyber" and [alias.name for alias in statement.names] == ["*"]
        if isinstance(statement, ast.Import):
            return [(alias.name, alias.asname) for alias in statement.names] == [("cyber", None)]
        return False

    def variable(self, statement):
        if isinstance(statement, ast.Assign):
            if len(statement.targets) != 1 or not isinstance(statement.targets[0], ast.Name):
                return None
            target, value, annotation = statement.targets[0], statement.value, None
        elif isinstance(statement, ast.AnnAssign):
            if not isinstance(statement.target, ast.Name) or statement.value is None:
                return None
            target, value, annotation = statement.target, statement.value, statement.annotation
        else:
            return None
        if not _literal(value):
            return None
        type = _value_type(value)
        if isinstance(annotation, ast.Name) and annotation.id in _ANNOTATION_TYPES:
            type = _ANNOTATION_TYPES[annotation.id]
        return Variable(target.id, type, ast.unparse(value), self.next_order())

    # Events ------------------------------------------------------------------

    @staticmethod
    def event_of(function):
        """(spec, decorator call or None) when the function is an event handler."""
        if len(function.decorator_list) != 1:
            return None
        decorator = function.decorator_list[0]
        call = decorator if isinstance(decorator, ast.Call) else None
        target = call.func if call is not None else decorator
        probe = ast.Call(func=target, args=[], keywords=[])
        spec = _spec_of_call(probe)
        if spec is None or spec.kind != "event":
            return None
        return spec, call

    def event(self, function):
        spec, call = self.event_of(function)
        arguments = function.args
        if (arguments.vararg or arguments.kwarg or arguments.kwonlyargs or arguments.defaults
                or arguments.posonlyargs or len(arguments.args) > len(spec.outputs)):
            return False
        inputs = {}
        if call is not None:
            mapped = self.map_arguments(spec, call)
            if mapped is None or any(not _literal(value) for value in mapped.values()):
                return False
            inputs = {name: ast.unparse(value) for name, value in mapped.items()}
        node = Node(function.name, spec.type, order=self.next_order())
        node.props["function"] = function.name
        node.params = [argument.arg for argument in arguments.args]
        node.inputs = inputs
        self.add(node, function)
        scope = _Scope(node, spec, function)
        self.chain(function.body, function.name, node.id, "exec", scope)
        return True

    @staticmethod
    def map_arguments(spec, call):
        """Socket name -> argument expression, or None when it does not fit."""
        if any(isinstance(arg, ast.Starred) for arg in call.args) or len(call.args) > len(spec.inputs):
            return None
        mapped = {spec.inputs[index].name: arg for index, arg in enumerate(call.args)}
        for keyword in call.keywords:
            if keyword.arg is None or spec.input(keyword.arg) is None or keyword.arg in mapped:
                return None
            mapped[keyword.arg] = keyword.value
        return mapped

    # Statements --------------------------------------------------------------

    def chain(self, statements, prefix, from_node, from_socket, scope):
        # Global declarations are written back automatically.
        index = 0
        for statement in statements:
            if isinstance(statement, ast.Global):
                scope.globals.update(statement.names)
                continue
            if isinstance(statement, ast.Pass):
                continue
            path = f"{prefix}/{index}"
            index += 1
            node, out_socket = self.statement(statement, path, scope)
            self.link(from_node, from_socket, node.id, EXEC_IN)
            from_node, from_socket = node.id, out_socket

    def statement(self, statement, path, scope):
        if isinstance(statement, ast.Expr) and isinstance(statement.value, ast.Call):
            spec = _spec_of_call(statement.value)
            if spec is not None and spec.kind == "action":
                mapped = self.map_arguments(spec, statement.value)
                if mapped is not None:
                    node = self.add(Node(path, spec.type), statement)
                    self.inputs(node, mapped, path, scope)
                    return node, EXEC_OUT
        if isinstance(statement, ast.If):
            node = self.add(Node(path, "branch"), statement)
            self.input(node, "condition", statement.test, f"{path}/c", scope)
            self.chain(statement.body, f"{path}/t", node.id, "true", scope)
            self.chain(statement.orelse, f"{path}/f", node.id, "false", scope)
            return node, EXEC_OUT
        if isinstance(statement, (ast.Assign, ast.AugAssign)):
            node = self.assignment(statement, path, scope)
            if node is not None:
                return node, EXEC_OUT
        node = self.add(Node(path, "code"), statement, verbatim=True)
        node.props["code"] = self.text_of(statement)
        # Names a code statement assigns are locals from here on.
        for target in ast.walk(statement):
            if isinstance(target, ast.Name) and isinstance(target.ctx, ast.Store):
                scope.locals.add(target.id)
        return node, EXEC_OUT

    def assignment(self, statement, path, scope):
        if isinstance(statement, ast.Assign):
            if len(statement.targets) != 1 or not isinstance(statement.targets[0], ast.Name):
                return None
            name, operation, value = statement.targets[0].id, "=", statement.value
        else:
            if not isinstance(statement.target, ast.Name) or type(statement.op) not in _AST_AUGMENT:
                return None
            name, operation, value = statement.target.id, _AST_AUGMENT[type(statement.op)], statement.value
        is_global = name in scope.globals
        node = self.add(Node(path, "set"), statement)
        node.props["variable"] = name
        node.props["scope"] = "global" if is_global else "local"
        if operation != "=":
            node.props["operation"] = operation
        self.input(node, "value", value, f"{path}/v", scope)
        if not is_global:
            scope.locals.add(name)
        return node

    # Expressions ---------------------------------------------------------------

    def inputs(self, node, mapped, path, scope):
        spec = REGISTRY[node.type]
        for index, socket in enumerate(spec.inputs):
            if socket.name in mapped:
                self.input(node, socket.name, mapped[socket.name], f"{path}/a{index}", scope)

    def input(self, node, socket, expression, path, scope):
        """Connects `expression` to the node's input: a value on the socket,
        a link from an event value, or a link from a new node."""
        if _literal(expression):
            node.inputs[socket] = ast.unparse(expression)
            return
        source = self.expression(expression, path, scope)
        self.link(source[0], source[1], node.id, socket)

    def expression(self, expression, path, scope):
        """(node id, output socket) of the value."""
        if isinstance(expression, ast.Name):
            event_socket = scope.event_value(expression.id)
            if event_socket is not None:
                return scope.event.id, event_socket
            if expression.id in scope.locals or expression.id in scope.globals or \
                    expression.id in self.module_variables:
                node = self.add(Node(path, "get"), None)
                node.props["variable"] = expression.id
                node.props["scope"] = "local" if expression.id in scope.locals else "global"
                return node.id, "value"
        if isinstance(expression, ast.Call):
            spec = _spec_of_call(expression)
            if spec is not None and spec.kind == "pure":
                mapped = self.map_arguments(spec, expression)
                if mapped is not None:
                    node = self.add(Node(path, spec.type), None)
                    self.inputs(node, mapped, path, scope)
                    return node.id, spec.outputs[0].name
        if isinstance(expression, ast.BinOp) and type(expression.op) in _AST_MATH:
            node = self.add(Node(path, "math"), None)
            node.props["operation"] = _AST_MATH[type(expression.op)]
            self.input(node, "a", expression.left, f"{path}/l", scope)
            self.input(node, "b", expression.right, f"{path}/r", scope)
            return node.id, "value"
        if isinstance(expression, ast.UnaryOp) and isinstance(expression.op, ast.USub):
            node = self.add(Node(path, "negate"), None)
            self.input(node, "value", expression.operand, f"{path}/o", scope)
            return node.id, "value"
        if isinstance(expression, ast.UnaryOp) and isinstance(expression.op, ast.Not):
            node = self.add(Node(path, "boolean"), None)
            node.props["operation"] = "not"
            self.input(node, "a", expression.operand, f"{path}/o", scope)
            return node.id, "result"
        if isinstance(expression, ast.BoolOp):
            return self.boolean(expression.op, expression.values, path, scope)
        if isinstance(expression, ast.Compare) and len(expression.ops) == 1 and \
                type(expression.ops[0]) in _AST_COMPARE:
            node = self.add(Node(path, "compare"), None)
            node.props["operation"] = _AST_COMPARE[type(expression.ops[0])]
            self.input(node, "a", expression.left, f"{path}/l", scope)
            self.input(node, "b", expression.comparators[0], f"{path}/r", scope)
            return node.id, "result"
        if isinstance(expression, ast.Attribute) and expression.attr in ("x", "y", "z") and \
                not (isinstance(expression.value, ast.Name) and expression.value.id == "cyber"):
            node = self.add(Node(path, "separate"), None)
            self.input(node, "vector", expression.value, f"{path}/o", scope)
            return node.id, expression.attr
        node = self.add(Node(path, "code_value"), None)
        node.props["code"] = ast.unparse(expression)
        return node.id, "value"

    def boolean(self, operator, values, path, scope):
        operation = "and" if isinstance(operator, ast.And) else "or"
        node = self.add(Node(path, "boolean"), None)
        node.props["operation"] = operation
        if len(values) > 2:
            left = self.boolean(operator, values[:-1], f"{path}/l", scope)
            self.link(left[0], left[1], node.id, "a")
        else:
            self.input(node, "a", values[0], f"{path}/l", scope)
        self.input(node, "b", values[-1], f"{path}/r", scope)
        return node.id, "result"

    # Comments ------------------------------------------------------------------

    def attach_comments(self, full, inline):
        verbatim = [anchor for anchor in self.anchors if anchor.verbatim]

        def inside_verbatim(line):
            return any(anchor.start <= line <= anchor.end for anchor in verbatim)

        trailing = []
        for line in sorted(full):
            if inside_verbatim(line):
                continue
            following = [anchor for anchor in self.anchors if anchor.start > line]
            if following:
                target = min(following, key=lambda anchor: anchor.start).target
                _append_comment(target, full[line])
            else:
                trailing.append(full[line])
        for line in sorted(inline):
            if inside_verbatim(line):
                continue
            containing = [anchor for anchor in self.anchors if anchor.start <= line <= anchor.end]
            if containing:
                target = min(containing, key=lambda anchor: anchor.end - anchor.start).target
                _append_comment(target, inline[line])
            else:
                trailing.append(inline[line])
        self.graph.trailing_comment = "\n".join(trailing)


def _append_comment(target, text):
    if isinstance(target, Variable):
        target.comment = f"{target.comment}\n{text}" if target.comment else text
    else:
        current = target.props.get("comment", "")
        target.props["comment"] = f"{current}\n{text}" if current else text


class _Scope:
    """Names visible inside one event handler."""

    def __init__(self, event_node, spec, function):
        self.event = event_node
        self.spec = spec
        self.params = [argument.arg for argument in function.args.args]
        self.globals = set()
        self.locals = set()
        for statement in ast.walk(function):
            if isinstance(statement, ast.Global):
                self.globals.update(statement.names)

    def event_value(self, name):
        if name in self.params:
            return self.spec.outputs[self.params.index(name)].name
        return None


def code_to_graph(code):
    """The graph of a Flow's Python (no header, no layout block)."""
    try:
        tree = ast.parse(code)
    except SyntaxError as error:
        raise FlowSyntaxError(error.msg, error.lineno or 0, error.offset or 0) from None
    reader = _Reader(code)
    reader.module(tree)
    full, inline = _comments(code)
    reader.attach_comments(full, inline)
    return reader.graph


# ---------------------------------------------------------------------------
# Graph -> Python


class _Writer:
    def __init__(self, graph):
        self.graph = graph
        self.lines = []
        # Old node id -> the id the node has in the written code.
        self.renamed = {}
        self.used_functions = set()

    # Values ------------------------------------------------------------------

    def value(self, node, socket, path, scope):
        """The expression feeding a node's input, as an AST node."""
        link = self.graph.link_into(node.id, socket)
        if link is None:
            text = node.inputs.get(socket)
            if text is None:
                spec_socket = REGISTRY[node.type].input(socket) if node.type in REGISTRY else None
                text = repr(spec_socket.default) if spec_socket is not None and spec_socket.has_default else "None"
            return _parse_expression(text)
        source = self.graph.node(link.from_node)
        if source is None:
            return ast.Constant(None)
        if REGISTRY.get(source.type) is not None and REGISTRY[source.type].kind == "event":
            return ast.Name(scope.param_for(source, link.from_socket))
        return self.expression(source, link.from_socket, path, scope)

    def expression(self, node, socket, path, scope):
        self.renamed[node.id] = path
        spec = REGISTRY.get(node.type)
        kind = spec.kind if spec else "code_value"
        operation = node.prop("operation")
        if kind == "pure":
            return ast.Call(ast.Name(spec.python_name), self.arguments(node, spec, path, scope), [])
        if node.type == "math":
            return ast.BinOp(self.value(node, "a", f"{path}/l", scope), _MATH_AST.get(operation, ast.Add)(),
                             self.value(node, "b", f"{path}/r", scope))
        if node.type == "negate":
            return ast.UnaryOp(ast.USub(), self.value(node, "value", f"{path}/o", scope))
        if node.type == "compare":
            return ast.Compare(self.value(node, "a", f"{path}/l", scope), [_COMPARE_AST.get(operation, ast.Eq)()],
                               [self.value(node, "b", f"{path}/r", scope)])
        if node.type == "boolean":
            if operation == "not":
                return ast.UnaryOp(ast.Not(), self.value(node, "a", f"{path}/o", scope))
            operator = ast.Or() if operation == "or" else ast.And()
            return ast.BoolOp(operator, [self.value(node, "a", f"{path}/l", scope),
                                         self.value(node, "b", f"{path}/r", scope)])
        if node.type == "get":
            return ast.Name(node.prop("variable") or "_")
        if node.type == "separate":
            return ast.Attribute(self.value(node, "vector", f"{path}/o", scope),
                                 socket if socket in ("x", "y", "z") else "x")
        return _parse_expression(node.prop("code") or "None")

    def arguments(self, node, spec, path, scope):
        """Positional arguments in socket order, leaving out trailing ones that
        hold their default."""
        values = []
        for index, socket in enumerate(spec.inputs):
            linked = self.graph.link_into(node.id, socket.name) is not None
            text = node.inputs.get(socket.name)
            values.append((linked, text, socket, index))
        while values:
            linked, text, socket, _ = values[-1]
            if linked:
                break
            if text is None or (socket.has_default and _same_value(text, socket.default)):
                values.pop()
                continue
            break
        return [self.value(node, socket.name, f"{path}/a{index}", scope) for _, _, socket, index in values]

    # Statements --------------------------------------------------------------

    def emit(self, indent, text):
        self.lines.append(("    " * indent + text) if text else "")

    def comment(self, indent, node_or_variable):
        comment = node_or_variable.comment if isinstance(node_or_variable, Variable) else node_or_variable.prop(
            "comment")
        for line in _comment_lines(comment):
            self.emit(indent, line)

    def chain(self, start_node, start_socket, prefix, indent, scope, visited):
        index = 0
        links = self.graph.links_from(start_node.id, start_socket)
        node = self.graph.node(links[0].to_node) if links else None
        wrote = False
        while node is not None and node.id not in visited:
            visited.add(node.id)
            path = f"{prefix}/{index}"
            index += 1
            wrote = True
            self.statement(node, path, indent, scope, visited)
            following = self.graph.links_from(node.id, EXEC_OUT)
            node = self.graph.node(following[0].to_node) if following else None
        return wrote

    def statement(self, node, path, indent, scope, visited):
        self.renamed[node.id] = path
        self.comment(indent, node)
        spec = REGISTRY.get(node.type)
        if node.type == "branch":
            self.branch(node, path, indent, scope, visited, "if")
            return
        if node.type == "set":
            name = node.prop("variable") or "_"
            operation = node.prop("operation") or "="
            value = ast.unparse(self.value(node, "value", f"{path}/v", scope))
            self.emit(indent, f"{name} {operation} {value}")
            return
        if node.type == "code":
            for line in (node.prop("code") or "pass").split("\n"):
                self.emit(indent, line)
            return
        if spec is not None and spec.kind == "action":
            call = ast.Call(ast.Name(spec.python_name), self.arguments(node, spec, path, scope), [])
            self.emit(indent, ast.unparse(call))
            return
        # A pure node or anything else used as a statement: keep it as code.
        self.emit(indent, ast.unparse(self.expression(node, "value", path, scope)))

    def branch(self, node, path, indent, scope, visited, keyword):
        condition = ast.unparse(self.value(node, "condition", f"{path}/c", scope))
        self.emit(indent, f"{keyword} {condition}:")
        if not self.chain(node, "true", f"{path}/t", indent + 1, scope, visited):
            self.emit(indent + 1, "pass")
        false_links = self.graph.links_from(node.id, "false")
        if not false_links:
            return
        # A False chain that is one Branch and nothing after it is an elif;
        # Python reads both forms the same way, so ids stay stable.
        first = self.graph.node(false_links[0].to_node)
        if (first is not None and first.type == "branch" and first.id not in visited
                and not self.graph.links_from(first.id, EXEC_OUT) and not first.prop("comment")):
            visited.add(first.id)
            self.renamed[first.id] = f"{path}/f/0"
            self.branch(first, f"{path}/f/0", indent, scope, visited, "elif")
            return
        self.emit(indent, "else:")
        self.chain(node, "false", f"{path}/f", indent + 1, scope, visited)

    def event(self, node):
        spec = REGISTRY[node.type]
        name = node.prop("function") or node.type.replace("on_", "when_")
        base, number = name, 2
        while name in self.used_functions:
            name = f"{base}_{number}"
            number += 1
        self.used_functions.add(name)
        self.renamed[node.id] = name
        scope = _WriteScope(node, spec)
        self.comment(0, node)
        if spec.inputs:
            arguments = [self.value(node, socket.name, "", scope) for socket in spec.inputs]
            self.emit(0, "@" + ast.unparse(ast.Call(ast.Name(spec.python_name), arguments, [])))
        else:
            self.emit(0, f"@{spec.python_name}")
        self.emit(0, f"def {name}({', '.join(scope.params)}):")
        globals_used = sorted(self.globals_in_chain(node))
        if globals_used:
            self.emit(1, f"global {', '.join(globals_used)}")
        if not self.chain(node, "exec", name, 1, scope, set()) and not globals_used:
            self.emit(1, "pass")

    def globals_in_chain(self, event_node):
        names = set()
        pending = [event_node.id]
        seen = set()
        while pending:
            current = pending.pop()
            if current in seen:
                continue
            seen.add(current)
            node = self.graph.node(current)
            if node is not None and node.type == "set" and node.prop("scope", "global") == "global":
                names.add(node.prop("variable"))
            for link in self.graph.links:
                if link.from_node == current and link.from_socket in (EXEC_OUT, "exec", "true", "false"):
                    pending.append(link.to_node)
        names.discard("")
        return names

    def module(self):
        self.emit(0, "from cyber import *")
        items = [(variable.order, 0, variable) for variable in self.graph.variables]
        items += [(node.order, 1, node) for node in self.graph.nodes
                  if node.order >= 0 and REGISTRY.get(node.type) is not None
                  and REGISTRY[node.type].kind in ("event", "module_code")]
        items.sort(key=lambda item: (item[0], item[1]))
        previous = None
        for _, _, item in items:
            is_variable = isinstance(item, Variable)
            kind = "variable" if is_variable else REGISTRY[item.type].kind
            # PEP 8: one blank line between variables and other code, two
            # around functions.
            if previous is None:
                self.emit(0, "")
                if kind == "event":
                    self.emit(0, "")
            elif kind == "event" or previous == "event":
                self.emit(0, "")
                self.emit(0, "")
            elif kind != previous:
                self.emit(0, "")
            if is_variable:
                self.comment(0, item)
                inferred = _value_type(_parse_expression(item.value))
                hint = _TYPE_HINTS.get(item.type)
                if hint is not None and item.type != inferred:
                    self.emit(0, f"{item.name}: {hint} = {item.value}")
                else:
                    self.emit(0, f"{item.name} = {item.value}")
            elif kind == "event":
                self.event(item)
            else:
                self.renamed[item.id] = item.id
                self.comment(0, item)
                for line in (item.prop("code") or "").split("\n"):
                    self.emit(0, line)
            previous = kind
        if self.graph.trailing_comment:
            self.emit(0, "")
            for line in _comment_lines(self.graph.trailing_comment):
                self.emit(0, line)
        return "\n".join(self.lines).rstrip("\n") + "\n"


class _WriteScope:
    def __init__(self, event_node, spec):
        self.spec = spec
        names = list(event_node.params)
        for index, socket in enumerate(spec.outputs):
            if index >= len(names):
                names.append(socket.name)
        self.params = names[:len(spec.outputs)]

    def param_for(self, event_node, socket):
        for index, output in enumerate(self.spec.outputs):
            if output.name == socket:
                return self.params[index]
        return socket


def _parse_expression(text):
    try:
        return ast.parse(text, mode="eval").body
    except SyntaxError:
        # Keep the user's text even if it is not valid on its own; the next
        # read reports it with its line.
        return ast.Name(text)


def _same_value(text, default):
    try:
        return ast.literal_eval(text) == default
    except (ValueError, SyntaxError):
        return text == repr(default)


def graph_to_code(graph):
    """(Python source, {old node id: new node id})."""
    writer = _Writer(graph)
    code = writer.module()
    return code, writer.renamed
