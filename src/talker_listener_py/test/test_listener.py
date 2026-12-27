"""Smoke test: the listener node constructs and subscribes without error."""

import unittest

import rclpy
from rclpy.node import Node

from talker_listener_py.listener import Listener


class TestListener(unittest.TestCase):
    def test_construction(self):
        rclpy.init()
        try:
            node = Listener()
            self.assertIsInstance(node, Node)
            node.destroy_node()
        finally:
            rclpy.try_shutdown()


if __name__ == '__main__':
    unittest.main()