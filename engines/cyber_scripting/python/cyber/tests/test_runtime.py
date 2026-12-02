"""Running Flows: events, the object context, errors and print."""

import textwrap
import unittest

from cyber import _engine
from cyber.runtime import FlowModule


class FakeEngine:
    """Stands in for the game: records what Flows ask for."""

    def __init__(self):
        self.held = set()
        self.calls = []
        self.logs = []
        self.positions = {}
        self.dt = 0.5

    def log(self, level, text):
        self.logs.append((level, text))

    def key_down(self, key):
        return key.lower() in self.held

    def move(self, obj, x, y, z):
        self.calls.append(("move", obj, x, y, z))

    def jump(self, obj, height):
        self.calls.append(("jump", obj, height))

    def look(self, obj, yaw, pitch):
        self.calls.append(("look", obj, yaw, pitch))

    def forward(self, obj):
        return (0.0, 1.0, 0.0)

    def right(self, obj):
        return (1.0, 0.0, 0.0)

    def position(self, obj):
        return self.positions.get(obj, (0.0, 0.0, 0.0))

    def set_position(self, obj, x, y, z):
        self.positions[obj] = (x, y, z)

    def on_ground(self, obj):
        return True

    def delta_time(self):
        return self.dt

    def time(self):
        return 3.0


def flow(text, object_id=7, name="Player/flow.cyber"):
    return FlowModule(name, object_id, textwrap.dedent(text).lstrip("\n"))


class Runtime(unittest.TestCase):
    def setUp(self):
        self.engine = FakeEngine()
        self.previous = _engine.use(self.engine)

    def tearDown(self):
        _engine.use(self.previous)

    def test_held_key_moves_the_owner(self):
        module = flow("""
            from cyber import *

            speed = 5.0

            @on_key_held('W')
            def walk():
                move(forward() * speed)
        """)
        module.update()
        self.assertEqual(self.engine.calls, [])
        self.engine.held.add("w")
        module.update()
        self.assertEqual(self.engine.calls, [("move", 7, 0.0, 5.0, 0.0)])

    def test_pressed_and_released_keys_ignore_case(self):
        module = flow("""
            from cyber import *

            @on_key_pressed('Space')
            def hop():
                jump(1.5)

            @on_key_released('space')
            def land():
                print('landed')
        """)
        module.key_pressed("SPACE")
        module.key_pressed("W")
        module.key_released("Space")
        self.assertEqual(self.engine.calls, [("jump", 7, 1.5)])
        # No errors. (Inside the engine print() lands in the log as info;
        # outside it goes to stdout.)
        self.assertEqual([text for level, text in self.engine.logs if level != 0], [])

    def test_start_update_mouse_and_collision(self):
        module = flow("""
            from cyber import *

            count = 0

            @on_start
            def begin():
                set_position(vector(1, 2, 3))

            @on_update
            def tick():
                global count
                count += 1

            @on_mouse_move
            def turn(dx, dy):
                look(dx * 0.5, -dy)

            @on_mouse_move
            def only_x(dx):
                look(dx, 0)

            @on_collision
            def hit(other):
                jump(other)
        """)
        module.start()
        module.update()
        module.update()
        module.mouse_move(4, 2)
        module.collision(9)
        self.assertEqual(self.engine.positions[7], (1.0, 2.0, 3.0))
        self.assertEqual(module.namespace["count"], 2)
        self.assertEqual(self.engine.calls,
                         [("look", 7, 2.0, -2.0), ("look", 7, 4.0, 0.0), ("jump", 7, 9.0)])

    def test_errors_are_logged_with_the_line_and_the_game_goes_on(self):
        module = flow("""
            from cyber import *

            @on_update
            def tick():
                jump(1)
                missing_function()
        """)
        module.update()
        module.update()
        self.assertEqual(self.engine.calls, [("jump", 7, 1.0), ("jump", 7, 1.0)])
        self.assertEqual(len(self.engine.logs), 2)
        level, text = self.engine.logs[0]
        self.assertEqual(level, 2)
        self.assertIn("Player/flow.cyber:6: NameError", text)

    def test_a_broken_flow_is_reported_not_raised(self):
        module = flow("""
            from cyber import *

            def broken(:
                pass
        """)
        self.assertTrue(module.failed)
        self.assertIn("Player/flow.cyber:3", self.engine.logs[0][1])
        module.update()  # nothing to run, nothing raised

    def test_each_flow_acts_on_its_own_object(self):
        source = """
            from cyber import *

            @on_update
            def tick():
                jump(2)
        """
        first = flow(source, object_id=1, name="a")
        second = flow(source, object_id=2, name="b")
        first.update()
        second.update()
        self.assertEqual(self.engine.calls, [("jump", 1, 2.0), ("jump", 2, 2.0)])

    def test_outside_a_game_library_calls_say_so(self):
        _engine.use(None)
        from cyber import position
        with self.assertRaises(_engine.NotInGame):
            position()


if __name__ == "__main__":
    unittest.main()
