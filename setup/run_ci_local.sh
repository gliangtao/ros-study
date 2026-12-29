#!/usr/bin/env bash
# Run the GitHub Actions CI workflow locally, in the same container image.
# Mirrors .github/workflows/ci.yml step for step:
#   ros:lyrical-ros-core container → install rosdep → init/update (retry)
#   → toolchain → rosdep check → colcon build → colcon test → test-result.
#
# Usage:
#   setup/run_ci_local.sh            # test the working tree (current checkout)
#   setup/run_ci_local.sh --clean    # test a pristine clone of HEAD (what CI clones)
#
# Notes:
#   - The container runs as root and has no sudo; the workflow's sudo guard
#     collapses to plain commands here, same as on GitHub.
#   - Root-owned build artifacts may appear in the mounted tree; clean with
#     `docker run --rm -v "$PWD":/w alpine sh -c 'rm -rf /w/build /w/install /w/log'`.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE="ros:lyrical-ros-core"
MODE="worktree"
[[ "${1:-}" == "--clean" ]] && MODE="clean"

WORK="$REPO"
if [[ "$MODE" == "clean" ]]; then
  WORK="$(mktemp -d)/ros-study"
  echo ">> Cloning HEAD into a pristine workdir: $WORK"
  git clone --depth 1 "$REPO" "$WORK"
fi

# Always start from a clean build state, like CI does. Earlier runs (and any
# root-owned artifacts from container tests) would otherwise poison the cache.
docker run --rm -v "$WORK":/w alpine sh -c \
  'rm -rf /w/build /w/install /w/log' 2>/dev/null || true

echo ">> Running CI steps in container $IMAGE (mode: $MODE)"
docker run --rm -v "$WORK":/ws -w /ws "$IMAGE" bash -c '
  set -e
  export DEBIAN_FRONTEND=noninteractive

  # --- step: Install rosdep ---
  if command -v sudo >/dev/null 2>&1; then SUDO="sudo"; else SUDO=""; fi
  $SUDO apt-get update -qq
  $SUDO apt-get install -y -qq python3-rosdep

  # --- step: Initialize rosdep (retry on transient network errors) ---
  rosdep init
  for i in 1 2 3 4 5; do
    if rosdep update; then break; fi
    echo ">> rosdep update failed (attempt $i), retrying in 15s..."
    sleep 15
  done
  rosdep update

  # --- step: Install build toolchain ---
  $SUDO apt-get update -qq
  $SUDO apt-get install -y -qq build-essential cmake python3-colcon-common-extensions

  # --- step: Install declared system dependencies ---
  # rosdep check verifies deps are *installed*, not just declared; the
  # ros-core image lacks some (e.g. example_interfaces, tf2_ros).
  rosdep install --from-paths src --rosdistro lyrical --ignore-src -y

  # --- step: rosdep check ---
  rosdep check --from-paths src --rosdistro lyrical --ignore-src

  # --- step: Build ---
  . /opt/ros/lyrical/setup.bash
  colcon build --symlink-install

  # --- step: Test ---
  . /opt/ros/lyrical/setup.bash
  colcon test --event-handlers console_direct+

  # --- step: Test results (always) ---
  . /opt/ros/lyrical/setup.bash
  colcon test-result --verbose
'
echo ">> Local CI complete."