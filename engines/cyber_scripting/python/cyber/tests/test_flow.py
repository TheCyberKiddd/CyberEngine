"""Python <-> graph translation, flow files and the node library."""

import textwrap
import tomllib
import unittest

from cyber import flow
from cyber.flow import graph as graph_module
from cyber.flow.translate import FlowSyntaxError, code_to_graph, graph_to_code
from cyber.nodes import REGISTRY


def code(text):
    return textwrap.dedent(text).lstrip("\n")


WALK = code("""
    from cyber import *

    speed = 5.0


    @on_key_held('W')
    def walk():
        move(forward() * speed)
""")


def round_trip(text):
    """code -> graph text -> graph -> code (through the Cyber Text the engine sees)."""
    graph = graph_module.from_text(flow.code_to_graph(text))
    return graph_to_code(graph)[0]


class Translation(unittest.TestCase):
    def test_the_owners_example_becomes_nodes(self):
        graph = code_to_graph(WALK)
        self.assertEqual([variable.name for variable in graph.variables], ["speed"])
        self.assertEqual(graph.variables[0].value, "5.0")
        types = {node.id: node.type for node in graph.nodes}
        self.assertEqual(types["walk"], "on_key_held")
        self.assertEqual(types["walk/0"], "move")
        self.assertEqual(types["walk/0/a0"], "math")
        self.assertEqual(types["walk/0/a0/l"], "forward")
        self.assertEqual(types["walk/0/a0/r"], "get")
        self.assertEqual(graph.node("walk").inputs, {"key": "'W'"})
        links = {(link.from_node, link.from_socket, link.to_node, link.to_socket) for link in graph.links}
        self.assertIn(("walk", "exec", "walk/0", "exec"), links)
        self.assertIn(("walk/0/a0", "value", "walk/0", "velocity"), links)

    def test_canonical_code_round_trips_exactly(self):
        self.assertEqual(round_trip(WALK), WALK)

    def test_round_trip_is_stable_for_everything(self):
        source = code("""
            from cyber import *

            # How fast the player walks.
            speed: float = 5
            jumps = 0
            name = 'Player'
            home = vector(0, 0, 1)


            # Movement.
            @on_key_held('W')
            def walk():
                move(forward() * speed)  # forward
                if on_ground() and not key_down('Left Shift'):
                    look(1.5, -2)
                elif position().z < -10:
                    set_position(home)
                else:
                    print('falling')
                print('done')


            @on_key_pressed('Space')
            def hop():
                global jumps
                jumps += 1
                jump(1.2)
                height = position().z
                print(height * 2)


            @on_mouse_move
            def turn(dx, dy):
                look(dx * 0.1, -dy * 0.1)


            def helper(value):
                return value * 2


            @on_update
            def tick():
                for step in range(2):
                    print(step)
                print(helper(delta_time()))

            # The end.
        """)
        once = round_trip(source)
        twice = round_trip(once)
        self.assertEqual(once, twice)
        # Nothing the user wrote is lost.
        for fragment in ("How fast the player walks.", "speed: float = 5", "global jumps", "jumps += 1",
                         "for step in range(2):", "def helper(value):", "return value * 2", "# forward",
                         "# The end.", "elif position().z < -10:", "set_position(home)", "dx * 0.1"):
            self.assertIn(fragment, once)

    def test_cyber_module_style_is_read(self):
        source = code("""
            import cyber

            @cyber.on_key_held('D')
            def strafe():
                cyber.move(cyber.right() * 3)
        """)
        graph = code_to_graph(source)
        self.assertEqual(graph.node("strafe").type, "on_key_held")
        self.assertEqual(graph.node("strafe/0").type, "move")
        self.assertIn("move(right() * 3)", graph_to_code(graph)[0])

    def test_unknown_code_is_kept_verbatim(self):
        source = code("""
            from cyber import *
            import math


            class Weapon:
                damage = 10


            @on_start
            def begin():
                while False:
                    pass
                value = math.pi
                print(value)
        """)
        graph = code_to_graph(source)
        kinds = sorted(node.type for node in graph.nodes)
        self.assertIn("module_code", kinds)
        self.assertIn("code", kinds)
        written = graph_to_code(graph)[0]
        self.assertIn("import math", written)
        self.assertIn("class Weapon:\n    damage = 10", written)
        self.assertIn("while False:\n        pass", written)

    def test_event_parameters_link_from_the_event(self):
        source = code("""
            from cyber import *


            @on_mouse_move
            def turn(across, down):
                look(across, down)
        """)
        graph = code_to_graph(source)
        links = {(link.from_node, link.from_socket, link.to_socket) for link in graph.links}
        self.assertIn(("turn", "dx", "yaw"), links)
        self.assertIn(("turn", "dy", "pitch"), links)
        self.assertIn("def turn(across, down):", graph_to_code(graph)[0])

    def test_syntax_errors_report_line_and_column(self):
        with self.assertRaises(FlowSyntaxError) as raised:
            code_to_graph("from cyber import *\n\ndef broken(:\n    pass\n")
        self.assertEqual(raised.exception.line, 3)
        self.assertEqual(flow.check("x = (\n"), "1:5: '(' was never closed")

    def test_empty_and_new_flows(self):
        self.assertEqual(round_trip(flow.NEW_FLOW), flow.NEW_FLOW)
        self.assertEqual(round_trip(""), flow.NEW_FLOW)

    def test_nodes_made_in_the_editor_become_code(self):
        # The editor adds nodes with its own ids and links them.
        graph = code_to_graph(flow.NEW_FLOW)
        event = graph_module.Node("n1", "on_key_pressed", 10, 20, order=0)
        event.inputs["key"] = "'Space'"
        action = graph_module.Node("n2", "jump", 300, 20)
        action.inputs["height"] = "2.5"
        graph.nodes += [event, action]
        graph.links.append(graph_module.Link("n1", "exec", "n2", "exec"))
        body = flow.graph_to_code(graph_module.to_text(graph))
        python, positions = flow.split_body(body)
        self.assertIn("@on_key_pressed('Space')\ndef when_key_pressed():\n    jump(2.5)", python)
        # Positions move to the ids the nodes have in the code.
        self.assertEqual(positions["when_key_pressed"], (10.0, 20.0))
        self.assertEqual(positions["when_key_pressed/0"], (300.0, 20.0))


class FlowFiles(unittest.TestCase):
    def test_layout_survives_a_round_trip(self):
        graph_text = flow.code_to_graph(WALK)
        graph = graph_module.from_text(graph_text)
        graph.node("walk/0").x = 777.0
        graph.node("walk/0").y = -12.5
        body = flow.graph_to_code(graph_module.to_text(graph))
        again = graph_module.from_text(flow.code_to_graph(body))
        self.assertEqual((again.node("walk/0").x, again.node("walk/0").y), (777.0, -12.5))

    def test_the_header_is_skipped_and_the_body_is_valid_python(self):
        text = "#cyber 1 flow\n#id 00000000000000aa\n#engine 0.1.0\n\n" + flow.graph_to_code(flow.code_to_graph(WALK))
        python, positions = flow.split_body(text)
        compile(text, "flow", "exec")  # the whole file is Python
        self.assertEqual(python, WALK)
        self.assertIn("walk", positions)

    def test_every_node_gets_a_position(self):
        graph = graph_module.from_text(flow.code_to_graph(WALK))
        for node in graph.nodes:
            self.assertIsNotNone(node.x)
        event, step = graph.node("walk"), graph.node("walk/0")
        self.assertLess(event.x, step.x)  # execution runs left to right
        self.assertLess(graph.node("walk/0/a0").x, step.x)  # inputs to the left
        # ...but never behind the event.
        self.assertGreater(graph.node("walk/0/a0/l").x, event.x)

    def test_layout_never_stacks_nodes(self):
        source = code("""
            from cyber import *


            @on_key_held('W')
            def walk():
                move(forward() * 5)
                if on_ground() and not key_down('Left Shift'):
                    look(1.5, -2)
                elif position().z < -10:
                    set_position(vector(0, 0, 1))
                print('done')


            @on_start
            def begin():
                print(position())
        """)
        graph = graph_module.from_text(flow.code_to_graph(source))
        spots = [(node.x, node.y) for node in graph.nodes]
        self.assertEqual(len(spots), len(set(spots)))
        # The step after the if comes after both of its branches.
        after = graph.node("walk/2")
        for node_id in ("walk/1/t/0", "walk/1/f/0/t/0"):
            self.assertGreater(after.x, graph.node(node_id).x)
        # The second event sits below everything of the first.
        self.assertGreater(graph.node("begin").y, max(node.y for node in graph.nodes if node.id.startswith("walk")))


class Library(unittest.TestCase):
    def test_library_lists_every_node_with_sockets(self):
        data = tomllib.loads(flow.node_library())
        types = {item["type"]: item for item in data["node"]}
        self.assertEqual(len(types), len(REGISTRY))
        move = types["move"]
        self.assertEqual(move["kind"], "action")
        self.assertEqual(move["input_names"], ["velocity"])
        self.assertEqual(move["input_types"], ["vector"])
        self.assertEqual(move["input_defaults"], ["vector(0, 1, 0)"])
        self.assertEqual(types["on_mouse_move"]["output_names"], ["dx", "dy"])
        self.assertEqual(types["forward"]["kind"], "pure")
        self.assertEqual(types["print"]["kind"], "action")
        for item in data["node"]:
            self.assertEqual(len(item["input_names"]), len(item["input_types"]))
            self.assertEqual(len(item["input_names"]), len(item["input_defaults"]))

    def test_every_function_node_reads_and_writes(self):
        # Each library function, called in a handler, becomes its node and
        # comes back as the same call.
        for spec in REGISTRY.values():
            # vector(...) of plain numbers is a value on the socket, as in
            # Blender's vector fields, not a node.
            if spec.kind not in ("action", "pure") or spec.type == "vector":
                continue
            call = f"{spec.python_name}()"
            line = call if spec.kind == "action" else f"print({call})"
            source = f"from cyber import *\n\n\n@on_start\ndef begin():\n    {line}\n"
            graph = code_to_graph(source)
            self.assertIn(spec.type, {node.type for node in graph.nodes}, spec.type)
            self.assertEqual(graph_to_code(graph)[0], source, spec.type)


if __name__ == "__main__":
    unittest.main()
