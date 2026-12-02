"""Places nodes that have no saved position (ADR 0022).

Execution runs left to right. A step's inputs fan out to its left, so the
step moves right far enough to leave room for them. A Branch runs True on
its own row and False below; the step after the Branch comes after both.
Each event's chain sits below the one before it. Nodes with a saved
position never move.
"""

from ..nodes import REGISTRY
from .translate import EXEC_OUT

STEP_X = 300.0  # from one step to the next, before room for inputs
INPUT_X = 240.0  # from a node to the nodes feeding it
ROW_Y = 130.0  # between stacked inputs
BLOCK_GAP_Y = 220.0  # between events


def layout(graph):
    by_id = {node.id: node for node in graph.nodes}
    placed = {node.id for node in graph.nodes if node.x is not None and node.y is not None}
    bottom = [max((node.y for node in graph.nodes if node.id in placed), default=-BLOCK_GAP_Y)]

    def is_event(node):
        spec = REGISTRY.get(node.type)
        return spec is not None and spec.kind == "event"

    def inputs_of(node):
        spec = REGISTRY.get(node.type)
        order = [socket.name for socket in spec.inputs] if spec else []
        sources = []
        for link in sorted((link for link in graph.links if link.to_node == node.id and link.to_socket != "exec"),
                           key=lambda link: order.index(link.to_socket) if link.to_socket in order else len(order)):
            source = by_id.get(link.from_node)
            if source is not None and not is_event(source) and source not in sources:
                sources.append(source)
        return sources

    def depth(node, guard=0):
        """How many columns of inputs a node has to its left."""
        sources = inputs_of(node)
        if not sources or guard > 64:
            return 0
        return 1 + max(depth(source, guard + 1) for source in sources)

    def place(node, x, y):
        if node.id not in placed:
            node.x, node.y = x, y
            placed.add(node.id)
        bottom[0] = max(bottom[0], node.y)

    def place_inputs(node, guard=0):
        """Stacks inputs to the left; returns the lowest y used."""
        y = node.y
        lowest = node.y
        for source in inputs_of(node):
            if guard > 64:
                break
            place(source, node.x - INPUT_X, y)
            lowest = max(lowest, place_inputs(source, guard + 1))
            y = lowest + ROW_Y
        return lowest

    def next_of(node, socket):
        links = graph.links_from(node.id, socket)
        return by_id.get(links[0].to_node) if links else None

    def chain(node, socket, x, y, seen):
        """Places the chain leaving node.socket at row y after column x.
        Returns (rightmost x, lowest y) used."""
        right, lowest = x, y
        target = next_of(node, socket)
        while target is not None and target.id not in seen:
            seen.add(target.id)
            place(target, right + STEP_X + depth(target) * INPUT_X, y)
            lowest = max(lowest, place_inputs(target))
            right = max(right, target.x)
            if target.type == "branch":
                true_right, true_low = chain(target, "true", target.x, target.y, seen)
                false_y = max(true_low, lowest) + ROW_Y * 1.5
                if graph.links_from(target.id, "false"):
                    false_right, false_low = chain(target, "false", target.x, false_y, seen)
                else:
                    false_right, false_low = target.x, true_low
                right = max(right, true_right, false_right)
                lowest = max(lowest, true_low, false_low)
            target = next_of(target, EXEC_OUT)
        return right, lowest

    tops = sorted((node for node in graph.nodes if node.order >= 0), key=lambda node: node.order)
    seen = set()
    for node in tops:
        if node.id not in placed:
            place(node, 0.0, bottom[0] + BLOCK_GAP_Y)
        _, lowest = chain(node, "exec", node.x, node.y, seen)
        bottom[0] = max(bottom[0], lowest)
    # Anything not reached (a node the editor left unconnected) goes below.
    for node in graph.nodes:
        if node.id not in placed:
            place(node, 0.0, bottom[0] + ROW_Y)
            bottom[0] = max(bottom[0], place_inputs(node))
    return graph
