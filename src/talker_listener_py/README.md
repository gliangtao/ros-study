# Env setup (Underlay)

```sh
source /opt/ros/lyrical/setup.bash
```

# Build

```sh
colcon build --packages-select talker_listener_py
```

# Test

```sh
colcon test --packages-select talker_listener_py
colcon test-result --verbose
```
