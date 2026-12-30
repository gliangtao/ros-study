---
name: code-style
description: Production code standards for this ROS 2 repository — bounded resources, deterministic lifecycle, immutable snapshots, validate-before-commit, and comment discipline. Apply whenever writing or reviewing C++/Python in src/, and when writing notes that describe code. Use when the user asks to write production-quality code, review code, or invokes /code-style.
---

# code-style

The standard for code in this repository: **the concise, production-ready
version, written on the first draft** — not a toy version to be cleaned up
later. Set by an expert review of `src/goal_action_server_cpp` (day 02) and
enforced by `colcon test` (lint + gtest) and CI.

## The rules

1. **Bounded resources.** No unbounded threads, queues, or containers that grow
   with input. Cap concurrency and queue depth. Reject or abort excess work at
   admission so every caller receives a terminal state — never let a caller hang
   or be silently dropped.
2. **Deterministic lifecycle.** Own every thread you create. Join in the
   destructor. Stop ingress (reset the server / handle / subscription) _before_
   tearing down state. Never `std::thread(...).detach()` a thread that captures
   `this` — a detached thread outliving its node is undefined behaviour.
3. **Immutable snapshots.** Long-running operations read configuration from a
   copy taken at start, swapped atomically under a mutex. Never read live
   mutable state mid-operation; a parameter change must affect future operations
   only, and that must be documented behaviour, not an accident.
4. **Validate before commit.** Check the whole batch (parameters, events, a
   whole config update), stage onto locals, commit only if all pass —
   all-or-nothing semantics. A partial commit is a bug waiting for a reader.
5. **Delete what must not be copied.** Types that own OS threads, file
   descriptors, or other exclusive resources delete copy constructor and copy
   assignment. Make the non-copyable contract part of the type, not a comment.
6. **Document the locking and the why.** One line per mutex stating what it
   guards. Comments carry design decisions, invariants, and traps — not narration
   of obvious code. A comment that restates the line above it is noise.

## Comment discipline

- Header block: what the file is, for a newcomer; the design decisions and the
  traps that shaped it. Not a tutorial on C++.
- Inline: _why_, not _what_. "Reject here so the caller gets a terminal state"
  beats "check the queue size".
- Every day-02-style pitfall (removed macros, namespace-scoped names, stale test
  binaries, lint test_depends) is recorded at the point it would bite, with the
  exact error text, so the next reader recognises it.
- Keep lines ≤ 80 chars. Run `ament_uncrustify --reformat` before committing.

## Verification before "done"

- `colcon build` → 0 errors, 0 warnings.
- `colcon test` → the package's gtest + lint tests pass. **Build explicitly
  first**: `colcon test` can run a stale test binary (day-02 pitfall #3).
- Lint tests only exist if `package.xml` declares the `ament_lint` test_depends
  (day-02 pitfall #5).
- Runtime smoke for anything user-visible: run the node, exercise the path, and
  record the observed output in the notes.
- `./setup/run_ci_local.sh` before pushing — the same container as GitHub CI.

## Common Lyrical traps (verify, don't assume)

- `ament_target_dependencies` does not exist; link namespaced targets
  (`rclcpp::rclcpp`, `pkg::pkg`).
- Action names are namespace-scoped (`/N/<action_name>`), not node-scoped.
- `Node::get_name()`/`get_namespace()` return `const char*`; no `get_full_name()`.
- `Client::async_send_goal` takes `const Goal&`; `ClientGoalHandle::async_get_result`
  is private; `get_status()` returns `int8_t`.
- A trailing `\` in a `//` comment triggers `-Wcomment`; cpplint rejects C types.
- docs.ros.org restructured its paths — verify Read links resolve.
