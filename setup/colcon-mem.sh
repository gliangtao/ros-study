#!/usr/bin/env bash
# Memory-safe colcon wrapper — every verb goes through this one script.
#
# WHY THIS EXISTS (diagnosed 2026-12-29, see CLAUDE.md "Memory-constrained
# machine"): the PC runs chronically memory-saturated — the 35B llama-server
# holding 14-16 GB at a large context, Chrome ~4.7 GB, swap growing with use.
# A build/test allocation spike is the last straw: the system enters direct
# reclaim + swap thrash (the "freeze"), then systemd-oomd / the kernel
# OOM-kill whatever is largest. The fix is not a cleverer colcon invocation;
# it is fewer simultaneous spikes, lower build priority, and a warning when
# the machine is already in pressure.
#
# This single script covers every colcon verb used in this repo:
#
#   setup/colcon-mem.sh build                [--symlink-install] [flags...]
#   setup/colcon-mem.sh test   [--packages-select X] [flags...]
#   setup/colcon-mem.sh test-result [--test-result-base build] [flags...]
#
# The memory guard runs once per invocation (before exec), so even a
# --packages-select test is checked. It cannot create memory — it only shapes
# how much the machine asks for at once.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO"

usage() {
  sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
  exit "${1:-0}"
}

verb="${1:-}"
case "$verb" in
  build|test|test-result) shift ;;
  ""|-h|--help) usage 0 ;;
  *) echo "unknown verb: $verb" >&2; usage 1 ;;
esac

# --- 1. memory pre-check ---------------------------------------------------
# Advisory only: we warn and continue, never refuse. BUILD_WARN_MB overrides;
# 0 silences. This is the part that would have told you *before* the freeze
# that the machine was already at 444 MiB free.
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

# --- 2. memory-aware parallelism ---------------------------------------------
# ~1 package per GiB available, clamped to [1, nproc]. colcon's own default is
# nproc (24 here), which is a spike machine on a saturated system. An explicit
# --parallel in the passed flags comes later and wins (argparse takes the
# last flag). test-result is a tiny pure-python XML read and rejects
# --parallel, so the flag is injected conditionally.
if [[ "$verb" != "test-result" && -z "${COLCON_PARALLEL:-}" ]]; then
  COLCON_PARALLEL=$(( avail_mb / 1024 ))
  (( COLCON_PARALLEL < 1 )) && COLCON_PARALLEL=1
  (( COLCON_PARALLEL > "$(nproc)" )) && COLCON_PARALLEL="$(nproc)"
fi
if [[ "$verb" != "test-result" ]]; then
  COLCON_ARGS=(--parallel "$COLCON_PARALLEL" "$@")
else
  COLCON_ARGS=("$@")
fi

# --- 3. run, contained and with system python ---------------------------------
# nice -n 10: children (cmake, g++, make, pytest) inherit the lower CPU
# priority, so the desktop keeps responding while the build reclaims memory.
# ionice -c2 -n7: best-effort, lowest priority — swap thrash IO yields to the
# desktop instead of competing with it.
# env PATH=/usr/bin:/bin: the day-01 pitfall #1 fix — system python 3.14
# ahead of any conda env, PYTHONPATH left intact by the sourced underlay.
#
# test-result is a tiny pure-python read of already-written XML; it is
# included for symmetry and gets the same guard for free.
exec nice -n 10 ionice -c2 -n7 env PATH=/usr/bin:/bin \
  /usr/bin/python3 -m colcon "$verb" "${COLCON_ARGS[@]}"