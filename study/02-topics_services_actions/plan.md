# Topics, services, actions

## Study: Nodes, topics, services, actions, custom messages

## Theory: Choose by duration, feedback and cancellation; custom interfaces; why a blocking call in a callback is risky.

## Build: C++ sensor publisher, processing node and action server

## Code: LeetCode 933 Number of Recent Calls, then turn it into a message-rate monitor.

## Scenario: Should 'drive to goal' be a service? Defend your interface.

## Done when: Tests cover success, timeout and cancellation

## Read: [C++ publisher and subscriber tutorial](https://docs.ros.org/en/lyrical/ROS-Framework/client-libraries/Working-with-Client-Libraries/Writing-A-Simple-Cpp-Publisher-And-Subscriber.html) · [ros2/demos](https://github.com/ros2/demos)

## Communication semantics: topics for asynchronous data distribution, services for short request/response work, actions for long-running operations with feedback and cancellation, parameters for configuration, and lifecycle for controlled activation.

## Check after answering: Undeclared dependency (run rosdep in a clean container), stale install/ overlay sourced (new shell, delete build and install), untracked or generated file (fresh clone in CI).

## Lab (run each long-running command in its own terminal; source the setup file)

```sh
sudo apt install ros-lyrical-desktop
source /opt/ros/lyrical/setup.bash

# Topic
ros2 run demo_nodes_cpp talker
ros2 topic info -v /chatter
ros2 topic hz /chatter

# Service
ros2 run demo_nodes_cpp add_two_ints_server
ros2 service call /add_two_ints example_interfaces/srv/AddTwoInts "{a: 2, b: 3}"

# TF2
ros2 run tf2_ros static_transform_publisher --x 0.2 --y 0 --z 0.1 --frame-id base_link --child-frame-id laser
ros2 run tf2_ros tf2_echo base_link laser
```

Pass criteria: the service returns sum 5, tf2_echo shows translation (0.2, 0, 0.1), and you can explain why static transforms use transient-local durability. Then rewrite each demo yourself in C++.
