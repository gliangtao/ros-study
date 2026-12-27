"""Publishes a custom robot_interfaces/RobotState message at 1 Hz."""

import rclpy
from rclpy.node import Node

from robot_interfaces.msg import RobotState


class Talker(Node):
    def __init__(self):
        super().__init__('talker')
        self.pub_ = self.create_publisher(RobotState, 'robot_state', 10)
        self.timer_ = self.create_timer(1.0, self.tick)
        self.count_ = 0

    def tick(self):
        msg = RobotState()
        msg.header.stamp = self.get_clock().now().to_msg()
        msg.header.frame_id = 'base_link'
        msg.battery_percent = float(self.count_ % 100)
        msg.is_emergency_stopped = False
        self.pub_.publish(msg)
        self.get_logger().info(f'published robot_state #{self.count_}')
        self.count_ += 1


def main(args=None):
    rclpy.init(args=args)
    node = Talker()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        rclpy.try_shutdown()


if __name__ == '__main__':
    main()