#!/usr/bin/env bash
set -euo pipefail

# Prevent running as root so sudo prompts and ~/.bashrc updates stay scoped to the user.
if [[ "${EUID}" -eq 0 ]]; then
  echo "Run this script as a regular user (sudo is invoked when needed), not as root."
  exit 1
fi

if [[ ! -r /etc/os-release ]]; then
  echo "Cannot read /etc/os-release."
  exit 1
fi

# shellcheck disable=SC1091
source /etc/os-release

if [[ "${ID:-}" != "ubuntu" ]]; then
  echo "Unsupported OS: ${ID:-unknown}. Only Ubuntu is supported."
  exit 1
fi

# Map Ubuntu LTS codenames to ROS 2 distros and Gazebo/robotics package sets.
case "${VERSION_CODENAME:-}" in
  jammy)
    ROS_DISTRO="humble"
    GAZEBO_BRIDGE_PKG="ros-humble-ros-gz"
    GAZEBO_STANDALONE_PKG="gazebo"
    ;;
  noble)
    ROS_DISTRO="jazzy"
    GAZEBO_BRIDGE_PKG="ros-jazzy-ros-gz"
    GAZEBO_STANDALONE_PKG="gz-harmonic"
    ;;
  resolute)
    ROS_DISTRO="lyrical"
    GAZEBO_BRIDGE_PKG="ros-lyrical-ros-gz"
    GAZEBO_STANDALONE_PKG="gz-jetty"
    ;;
  *)
    echo "Unsupported Ubuntu codename: ${VERSION_CODENAME:-unknown} (supported: jammy, noble, resolute)."
    exit 1
    ;;
esac

echo "==> Detected Ubuntu ${VERSION_ID} (${VERSION_CODENAME}); installing ROS 2 ${ROS_DISTRO} + MuJoCo stack"

export DEBIAN_FRONTEND=noninteractive

echo "==> 1. Configure UTF-8 locale"
sudo apt-get update
sudo apt-get install -y locales software-properties-common curl gnupg lsb-release
sudo locale-gen en_US en_US.UTF-8
sudo update-locale LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8
export LANG=en_US.UTF-8

echo "==> 2. Enable universe and configure the ROS 2 APT repository"
sudo add-apt-repository -y universe

# Install the official ros-apt-source package matching the detected Ubuntu codename.
ROS_APT_SOURCE_VERSION="$(
  curl -fsSL -o /dev/null -w '%{url_effective}' \
    https://github.com/ros-infrastructure/ros-apt-source/releases/latest \
    | awk -F/ '{print $NF}'
)"
curl -fsSL -o /tmp/ros2-apt-source.deb \
  "https://github.com/ros-infrastructure/ros-apt-source/releases/download/${ROS_APT_SOURCE_VERSION}/ros2-apt-source_${ROS_APT_SOURCE_VERSION}.${VERSION_CODENAME}_all.deb"
sudo dpkg -i /tmp/ros2-apt-source.deb

echo "==> 3. Install ROS 2 Desktop (RViz2), ros_gz, Nav2, MoveIt 2, ros2_control, and Gazebo"
sudo apt-get update

CORE_PKGS=(
  "ros-${ROS_DISTRO}-desktop"
  "ros-${ROS_DISTRO}-rviz2"
  "ros-${ROS_DISTRO}-xacro"
  "ros-${ROS_DISTRO}-joint-state-publisher-gui"
  "ros-${ROS_DISTRO}-robot-state-publisher"
  "ros-dev-tools"
  "${GAZEBO_BRIDGE_PKG}"
  "ros-${ROS_DISTRO}-navigation2"
  "ros-${ROS_DISTRO}-nav2-bringup"
  "ros-${ROS_DISTRO}-moveit"
  "ros-${ROS_DISTRO}-ros2-control"
  "ros-${ROS_DISTRO}-ros2-controllers"
  "ros-${ROS_DISTRO}-gz-ros2-control"
)

sudo apt-get install -y "${CORE_PKGS[@]}"

# Install standalone Gazebo CLI/sim package if available in APT for the target distro.
if apt-cache show "${GAZEBO_STANDALONE_PKG}" >/dev/null 2>&1; then
  sudo apt-get install -y "${GAZEBO_STANDALONE_PKG}"
fi

echo "==> 4. Install MuJoCo native C/C++ library (APT) and Python bindings"
# Ubuntu 26.04 universe provides libmujoco-dev (e.g., MuJoCo 3.5.0); fall back gracefully on older releases.
if apt-cache show libmujoco-dev >/dev/null 2>&1; then
  sudo apt-get install -y libmujoco-dev
else
  echo "Note: libmujoco-dev not in APT for ${VERSION_CODENAME}; install C++ binaries from google-deepmind/mujoco releases if needed."
fi

# Install Python bindings into a dedicated venv so system Python (PEP 668) stays untouched.
MUJOCO_VENV="${HOME}/.venvs/mujoco"
sudo apt-get install -y python3-venv python3-pip
if [[ ! -d "${MUJOCO_VENV}" ]]; then
  python3 -m venv "${MUJOCO_VENV}"
fi
"${MUJOCO_VENV}/bin/pip" install --upgrade pip mujoco

echo "==> 5. Add idempotent environment sourcing to ~/.bashrc"
ENV_LINE="source /opt/ros/${ROS_DISTRO}/setup.bash"
if ! grep -qxF "${ENV_LINE}" "${HOME}/.bashrc"; then
  {
    echo ""
    echo "# ROS 2 ${ROS_DISTRO}"
    echo "${ENV_LINE}"
  } >> "${HOME}/.bashrc"
fi

echo "==> Installation complete."
echo "Open a new shell or run: source /opt/ros/${ROS_DISTRO}/setup.bash"
echo "Launch RViz2:          ros2 run rviz2 rviz2"
if [[ "${ROS_DISTRO}" == "humble" ]]; then
  echo "Launch Gazebo:         gazebo --verbose"
else
  echo "Launch Gazebo:         gz sim"
fi
echo "Test MuJoCo (Python):  ${MUJOCO_VENV}/bin/python -c 'import mujoco; print(mujoco.__version__)'"
