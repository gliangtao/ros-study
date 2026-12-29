# ============================================================================
# SensorReading.msg — a custom message type.
#
# A .msg file is the simplest possible data contract: one field per line,
# written as "<type> <name>". There is no code here to compile by hand —
# rosidl_generate_interfaces() (see ../CMakeLists.txt) turns this file into
# a real C++ class (sensor_interfaces::msg::SensorReading) and a Python
# class at build time.
#
# THE FIELD TYPES YOU WILL SEE:
#   bool, byte, char, float32, float64, int8..int64, uint8..uint64
#   string            — variable-length text
#   <pkg>/msg/<Type> — another message, nested (see below)
#   fixed arrays:      float64[3]   (exactly three)
#   variable arrays:   float64[]    (any number)
#
# Comments start with '#' — the same convention as .srv and .action files.
# ============================================================================

# A timestamp plus coordinate-frame name. std_msgs/Header is the standard
# "when and where" preamble that virtually every ROS message begins with,
# so custom messages usually start with it too. Nesting an existing message
# is exactly like declaring a field of a built-in type.
std_msgs/Header header

# Which sensor produced this sample ("imu", "lidar", ...). Kept as a string
# rather than an enum on purpose: it keeps the type open-ended, which matters
# when you do not control every publisher on the network.
string sensor_id

# The measurement itself. float64 (double precision) is the safe default for
# sensor data; use float32 only when bandwidth genuinely matters.
float64 value

# Physical unit ("deg", "m/s^2", ...). Carrying the unit in the message
# rather than assuming it is a small habit that prevents real bugs.
string unit