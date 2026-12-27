# Aggregate robot state, published periodically.
std_msgs/Header header
geometry_msgs/Pose pose
geometry_msgs/Twist twist
float32 battery_percent
bool is_emergency_stopped