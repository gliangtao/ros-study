# DDS and QoS

## Study: DDS, RMW, QoS, discovery, domain ID

## Theory: Discovery and domain ID; offered vs requested QoS; reliability, durability, deadline, liveliness.

## Build: Reproduce reliability/durability/deadline incompatibilities

## Code: LeetCode 362 Design Hit Counter; make it thread-safe.

## Scenario: A late-starting subscriber never receives the map. Find the cause.

## Done when: Explain and diagnose QoS mismatch with ros2 topic info -v

## Read: [ros2/demos](https://github.com/ros2/demos) · [Lyrical release notes](https://docs.ros.org/en/lyrical/Releases/Release-Lyrical-Luth.html)

## QoS: reliability, durability, history, depth, deadline, lifespan and liveliness. Be able to reproduce incompatible publisher/subscriber profiles.

### Interview questions

- Explain the ROS 2 architecture and how DDS discovery works.
- What happens when publisher and subscriber QoS are incompatible?

## Check after answering: Likely durability: publisher and subscriber both need transient_local with enough depth. Confirm with ros2 topic info -v.
