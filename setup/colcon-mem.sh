#!/usr/bin/env bash
# Memory-safe colcon wrapper — every verb goes through this one script.
#
#   setup/colcon-mem.sh build                [--symlink-install] [flags...]
#   setup/colcon-mem.sh test   [--packages-select X] [flags...]
#   setup/colcon-mem.sh test-result [--test-result-base build] [flags...]
set -euo pipefail

set +u
source /opt/ros/lyrical/setup.bash
set -u

export COLCON_PARALLEL=1
export CMAKE_BUILD_PARALLEL_LEVEL=1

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

# --- 2. memory pre-check ---------------------------------------------------
WARN_MB="${BUILD_WARN_MB:-3072}"
avail_mb=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
if (( WARN_MB > 0 && avail_mb < WARN_MB )); then
  echo "WARNING: only ${avail_mb} MiB of memory available (threshold ${WARN_MB} MiB)." >&2
  echo "Top memory consumers right now:" >&2
  ps aux --sort=-rss | awk 'NR>1 && NR<=6 {printf "  %8.0f MB  %s %s\n", $6/1024, $11, $12}' >&2
  echo "The ${verb} may thrash swap or trigger OOM kills. Biggest levers:" >&2
  echo "  - reduce the llama-server context (unsloth studio: -c 535296 -> 131072)" >&2
  echo "  - close Chrome tabs; add zram headroom (sudo apt install zram-tools)" >&2
fi

# --- 3. scoped bases & memory-aware parallelism ----------------------------
BASE_FLAGS=()
if [[ "$WORK_DIR" != "$REPO" ]]; then
  (( has_log_base == 0 ))     && PRE_ARGS+=(--log-base "$WORK_DIR/log")
  (( has_build_base == 0 ))   && BASE_FLAGS+=(--build-base "$WORK_DIR/build")
  (( has_install_base == 0 )) && BASE_FLAGS+=(--install-base "$WORK_DIR/install")
fi

# Keep C++ link/compile spikes bounded when MemAvailable is tight.
if [[ "$verb" == "build" && -z "${CMAKE_BUILD_PARALLEL_LEVEL:-}" ]]; then
  if (( avail_mb < 3072 )); then
    export CMAKE_BUILD_PARALLEL_LEVEL=1
  elif (( avail_mb < 6144 )); then
    export CMAKE_BUILD_PARALLEL_LEVEL=2
  fi
fi

if [[ "$verb" != "test-result" ]]; then
  if [[ -z "${COLCON_PARALLEL:-}" ]]; then
    nproc_val="$(nproc)"
    COLCON_PARALLEL=$(( avail_mb / 1024 ))
    (( COLCON_PARALLEL < 1 )) && COLCON_PARALLEL=1
    (( COLCON_PARALLEL > nproc_val )) && COLCON_PARALLEL="$nproc_val"
  fi
  COLCON_ARGS=(--parallel "$COLCON_PARALLEL" "${BASE_FLAGS[@]}" "${VERB_ARGS[@]}")
else
  COLCON_ARGS=("${BASE_FLAGS[@]}" "${VERB_ARGS[@]}")
fi

exec /usr/bin/python3 -m colcon "${PRE_ARGS[@]}" "$verb" "${COLCON_ARGS[@]}"
