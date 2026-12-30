# Env setup (Underlay)

```sh
source /opt/ros/lyrical/setup.bash
```

# Build

```sh
colcon build --packages-select fd_wrapper
```

# Test

```sh
colcon test --packages-select fd_wrapper
colcon test-result --verbose
```
