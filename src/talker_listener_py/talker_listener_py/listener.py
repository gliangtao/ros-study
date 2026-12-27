"""Subscribes to robot_interfaces/RobotState and logs each receipt."""

import rclpy
from rclpy.node import Node

from robot_interfaces.msg import RobotState


class Listener(Node):
    def __init__(self):
        super().__init__('listener')
        self.sub_ = self.create_subscription(
            RobotState, 'robot_state', self.on_state, 10)

    def on_state(self, msg):
        self.get_logger().info(
            f'got robot_state battery={msg.battery_percent:.1f}% '
            f'estop={msg.is_emergency_stopped}')


def main(args=None):
    rclpy.init(args=args)
    node = Listener()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        rclpy.try_shutdown()


if __name__ == '__main__':
    main()