"""Launches talker and listener together."""

from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    return LaunchDescription([
        Node(package='talker_listener_py', executable='talker', name='talker'),
        Node(package='talker_listener_py', executable='listener', name='listener'),
    ])