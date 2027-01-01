#!/usr/bin/env bash
# Memory-safe & fast colcon wrapper — every verb goes through this one script.
#
#   setup/colcon-mem.sh build                [--symlink-install] [flags...]
#   setup/colcon-mem.sh test   [--packages-select X] [flags...]
#   setup/colcon-mem.sh test-result [--test-result-base build] [flags...]
set -euo pipefail

set +u
source /opt/ros/lyrical/setup.bash
set -u

# Enforce system native Python3 to prevent any uv/venv shim recursion
export PATH="/usr/bin:$PATH"
export Python3_EXECUTABLE="/usr/bin/python3"
export PYTHON_EXECUTABLE="/usr/bin/python3"

CALLER_PWD="$(pwd -P)"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
REPO="$(cd "$SCRIPT_DIR/.." && pwd -P)"

usage() {
  sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//'
  exit "${1:-0}"
}

verb="${1:-}"
case "$verb" in
  build|test|test-result) shift ;;
  ""|-h|--help) usage 0 ;;
  *) echo "unknown verb: $verb" >&2; usage 1 ;;
esac

# --- 1. workspace resolution & flag hoisting -------------------------------
has_base_paths=0
has_build_base=0
has_install_base=0
has_log_base=0
has_parallel_workers=0
has_executor=0

PRE_ARGS=()
VERB_ARGS=()

while (( $# > 0 )); do
  case "$1" in
    --log-base)
      has_log_base=1
      PRE_ARGS+=("$1" "${2:-}")
      shift 2
      ;;
    --log-base=*)
      has_log_base=1
      PRE_ARGS+=("$1")
      shift
      ;;
    --base-paths|--base-paths=*|--paths|--paths=*)
      has_base_paths=1
      VERB_ARGS+=("$1")
      shift
      ;;
    --build-base|--build-base=*)
      has_build_base=1
      VERB_ARGS+=("$1")
      shift
      ;;
    --install-base|--install-base=*)
      has_install_base=1
      VERB_ARGS+=("$1")
      shift
      ;;
    --parallel-workers|--parallel-workers=*)
      has_parallel_workers=1
      VERB_ARGS+=("$1")
      shift
      ;;
    --executor|--executor=*)
      has_executor=1
      VERB_ARGS+=("$1")
      shift
      ;;
    *)
      VERB_ARGS+=("$1")
      shift
      ;;
  esac
done

if [[ -n "${COLCON_WORKSPACE:-}" ]]; then
  WORK_DIR="$(cd "$COLCON_WORKSPACE" && pwd -P)"
elif (( has_base_paths == 1 )) && [[ "$CALLER_PWD" != "$REPO" ]]; then
  WORK_DIR="$CALLER_PWD"
elif find "$CALLER_PWD" -maxdepth 4 -name package.xml -print -quit 2>/dev/null | grep -q .; then
  WORK_DIR="$CALLER_PWD"
else
  WORK_DIR="$REPO"
fi

cd "$WORK_DIR"

# --- 2. memory pre-check & Unsloth / llama-server OOM shield ---------------
WARN_MB="${BUILD_WARN_MB:-8192}"
MIN_SAFE_MB="${BUILD_MIN_MB:-3072}"
avail_mb=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)

# Shield active llama-server processes with OOM score -800 (uses passwordless sudo rule)
if command -v choom >/dev/null 2>&1 && pgrep -f "llama-server" >/dev/null 2>&1; then
  for pid in $(pgrep -f "llama-server"); do
    sudo -n choom -p "$pid" -n -800 >/dev/null 2>&1 || true
  done
fi

if (( WARN_MB > 0 && avail_mb < WARN_MB )); then
  echo "WARNING: only ${avail_mb} MiB of RAM available (safe threshold ${WARN_MB} MiB)." >&2
  echo "Top memory consumers right now:" >&2
  ps aux --sort=-rss | awk 'NR>1 && NR<=6 {printf "  %8.0f MB  %s %s\n", $6/1024, $11, $12}' >&2
  echo "Tips to prevent freeze/OOM:" >&2
  echo "  - Lower Unsloth context (-c 262144 -> 131072) to free ~2.5 GiB host RAM" >&2
  echo "  - Ensure 32G /swap.img is active alongside zram0" >&2
fi

if (( avail_mb < MIN_SAFE_MB )); then
  echo "ERROR: MemAvailable (${avail_mb} MiB) < ${MIN_SAFE_MB} MiB. Aborting to protect Unsloth LLM from OOM." >&2
  echo "Override with BUILD_MIN_MB=0 if you really want to force build." >&2
  exit 1
fi

# --- 3. scoped bases & memory-aware parallelism ----------------------------
BASE_FLAGS=()
if [[ "$WORK_DIR" != "$REPO" ]]; then
  (( has_log_base == 0 ))     && PRE_ARGS+=(--log-base "$WORK_DIR/log")
  (( has_build_base == 0 ))   && BASE_FLAGS+=(--build-base "$WORK_DIR/build")
  (( has_install_base == 0 )) && BASE_FLAGS+=(--install-base "$WORK_DIR/install")
fi

# Calculate safe C++ compile threads per package (balances speed & peak RSS)
if [[ -z "${CMAKE_BUILD_PARALLEL_LEVEL:-}" ]]; then
  if (( avail_mb < 6144 )); then
    jobs=2
  elif (( avail_mb < 10240 )); then
    jobs=4
  elif (( avail_mb < 18432 )); then
    jobs=6
  else
    jobs=8
  fi
  export CMAKE_BUILD_PARALLEL_LEVEL="$jobs"
fi

export MAKEFLAGS="${MAKEFLAGS:-"-j${CMAKE_BUILD_PARALLEL_LEVEL} -l${CMAKE_BUILD_PARALLEL_LEVEL}"}"

# Keep package-level workers=1 so all threads focus on one package at a time (predictable peak RSS, zero speed loss)
COLCON_ARGS=("${BASE_FLAGS[@]}")
if [[ "$verb" != "test-result" ]]; then
  if (( has_parallel_workers == 0 )); then
    workers="${COLCON_PARALLEL_WORKERS:-1}"
    COLCON_ARGS+=(--parallel-workers "$workers")
  fi

  if (( has_executor == 0 )) && (( avail_mb < 18432 )); then
    COLCON_ARGS+=(--executor sequential)
  fi
fi

# Inject system Python3 & ccache launcher before user --cmake-args
ccache_status="off"
if [[ "$verb" == "build" ]]; then
  DEFAULT_CMAKE_ARGS=("-DPython3_EXECUTABLE=/usr/bin/python3")
  if command -v ccache >/dev/null 2>&1; then
    DEFAULT_CMAKE_ARGS+=(
      "-DCMAKE_C_COMPILER_LAUNCHER=ccache"
      "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
    )
    ccache_status="on"
  fi
  COLCON_ARGS+=(--cmake-args "${DEFAULT_CMAKE_ARGS[@]}")
fi

COLCON_ARGS+=("${VERB_ARGS[@]}")

# Prefix execution with choom +1000 so compilers are always first in line if global OOM triggers
CMD=(/usr/bin/python3 -m colcon "${PRE_ARGS[@]}" "$verb" "${COLCON_ARGS[@]}")
if command -v choom >/dev/null 2>&1; then
  CMD=(choom -n +1000 -- "${CMD[@]}")
fi

echo "[colcon-mem] MemAvailable=${avail_mb}MiB | jobs=${CMAKE_BUILD_PARALLEL_LEVEL} | ccache=${ccache_status} | MAKEFLAGS='${MAKEFLAGS}'" >&2

# --- 4. cgroup memory sandbox (protects Unsloth / llama-server) ------------
# Reserve 3.5 GiB for OS + Unsloth runtime; cap colcon cgroup below that without early throttling (95% high).
if [[ "${COLCON_NO_CGROUP:-0}" != "1" ]] && command -v systemd-run >/dev/null 2>&1; then
  cap_mb=$(( avail_mb - 3584 ))
  (( cap_mb < 2048 )) && cap_mb=2048
  high_mb=$(( cap_mb * 95 / 100 ))

  echo "[colcon-mem] Cgroup sandbox: MemoryHigh=${high_mb}M, MemoryMax=${cap_mb}M, OOMAdj=+1000" >&2
  exec systemd-run --user --scope --quiet \
    -p "MemoryHigh=${high_mb}M" \
    -p "MemoryMax=${cap_mb}M" \
    -p "MemorySwapMax=24G" \
    -p "OOMPolicy=kill" \
    -- "${CMD[@]}"
else
  exec "${CMD[@]}"
fi
