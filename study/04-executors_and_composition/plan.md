# Executors and composition

## Study: Executors, callback groups, composition, intra-process communication

## Theory: Callback groups; MultiThreadedExecutor; intra-process transfer with unique_ptr; Lyrical's EventsCBGExecutor.

## Build: Create and fix a callback deadlock; measure latency

## Code: LeetCode 1115 Print FooBar Alternately with a condition variable.

## Scenario: A timer makes a synchronous service call and the node freezes. Explain and fix.

## Done when: Compare single- and multi-threaded execution

## Read: [ros2/examples](https://github.com/ros2/examples) · [Lyrical release notes](https://docs.ros.org/en/lyrical/Releases/Release-Lyrical-Luth.html)

## Concurrency: SingleThreadedExecutor, MultiThreadedExecutor, mutually-exclusive and reentrant callback groups, callback starvation, priority inversion, deadlock and intra-process communication.

### Interview questions

- How do callback groups affect MultiThreadedExecutor execution?
- How would you debug a ROS 2 deadlock?

## Check after answering: The waiting callback blocks the response callback. Prefer async with a callback; otherwise separate callback groups and a multithreaded executor.