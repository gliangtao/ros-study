# Day 04 notes — Executors and composition

Dates: 2026-12-30 → 2026-12-31 · Ubuntu 26.04.1 LTS, ROS 2 Lyrical, g++ 15.2.0, system Python 3.14.4, Fast DDS (default RMW)

## Theory

### Callback groups decide parallelism — not thread count

The day's central finding, established by sweep (see Q3): a MutuallyExclusive
callback group serialises everything on it, so a callback that *blocks* (the
sync service call in the timer) occupies its group's thread until the response
arrives — and the response callback, sitting on the same group, can never run.
The node freezes at **any** thread count. Adding threads does not help; moving
the response callback to a **second** MutuallyExclusive group does, and exactly
two threads suffice. The unit of parallelism is the group, not the thread.

| Configuration | Executor | Groups | Threads | Responses / 5 s (fresh, 12-31) |
|---|---|---|---|---|
| `sync_single_threaded` (BROKEN) | SingleThreaded | 1 (default ME) | 1 | **0** — frozen |
| `async_single_threaded` (fix 1) | SingleThreaded | 1 | 1 | 49 |
| `sync_multi_threaded` (fix 2a) | MultiThreaded (4) | 1 (default ME) | 1/2/4 | **0 at every count** — frozen |
| `sync_multi_threaded_groups` (fix 2b) | MultiThreaded | 2 ME | 1 → 0; 2 → 39; 3 → 48; 4 → 49 | works from 2 threads |
| `events_cbg` (fix 3) | EventsCBGExecutor (4) | 2 ME | 4 | 48 |

(The 12-30 run of the same sweep gave 0/138/0/139/99 over a longer window; the
pattern is identical — two broken configs at 0, three fixes working.)

### The three fixes for the scenario (timer + synchronous service call)

1. **Async** (`kAsyncSingleThreaded`): the timer callback sends the request and
   returns; a result callback delivers the answer on the executor thread. The
   thread is never blocked, so no deadlock is possible. This is the plan's
   preferred fix ("Prefer async with a callback").
2. **Separate groups + MultiThreadedExecutor** (`kSyncMultiThreadedGroups`):
   keep the sync call, but put the timer on `timer_group_` and the client on
   `client_group_`. The response callback gets its own thread. Needs ≥ 2 threads
   (Q3).
3. **EventsCBGExecutor** (`kEventsCBG`): Lyrical's callback-group-aware
   executor; behaves like fix 2b in this workload (see Q4).

### EventsCBGExecutor (Lyrical-specific)

Bundled with Lyrical's rclcpp (`rclcpp/executors/events_cbg_executor/`),
copyright Cellumation GmbH 2024 — a vendor contribution, not an upstream
core executor. Constructor: `(ExecutorOptions, number_of_threads, timeout)`;
`number_of_threads = 0` (default) uses the CPU core count (minimum 2). It
schedules work by callback group rather than by node. In our demo it matched
MTE + separate groups exactly (48 responses at 4 threads); no measurable
advantage over fix 2b in this workload. Pros/cons in Q4; the dispatcher
design — why it needs no WaitSet or rcl_wait — is Q7.

### Composition and intra-process communication

Composition = several nodes in one process sharing one executor (here: two
`Node` objects added to one `SingleThreadedExecutor`; the production machinery
is `rclcpp_components`' ComponentManager loading node classes into a container).
Intra-process transfer = when publisher and subscriber are in one process **and**
both have `use_intra_process_comms` on (default false, `node_options.hpp:47`),
the message buffer is **moved** (unique_ptr) instead of serialised →
transported → deserialised.

**Measured result — first experiment, honest negative.** Timer-limited
throughput is identical for `mode:=intra` and `mode:=inter` at every rate
tested:

| Timer rate | intra (msg/s) | inter (msg/s) |
|---|---|---|
| 100 Hz (default) | ~100 | ~100 |
| 1 000 Hz | 1 000 | 1 000 |
| 10 000 Hz | 9 987 | 9 985 |
| 100 000 Hz | 18 024 | 18 759 (noise) |

The publisher's timer is the bottleneck in both modes, so the serialisation
saving is invisible in a rate-limited throughput measurement — a measurement
that cannot fail is not evidence (pitfall 5). The intra-process path
demonstrably *works* (separate-process `ros2 topic echo /counted` received
messages with comms on), so the question became: what measurement *can* fail?

**Second experiment (12-31): burst mode — the fair axis.** The timer was
removed as the bottleneck: `burst_count:=N` publishes N messages as fast as
the publisher allows (main thread = producer, executor thread = consumer),
and `payload_kb:=K` sizes the payload so serialisation dominates. Same
process, same executor, same code in both modes — only
`use_intra_process_comms` differs. 3 repetitions per cell; medians (range):

| payload_kb | burst | intra msg/s (median) | inter msg/s (median) | intra/inter |
|---|---|---|---|---|
| 0 | 100 000 | 926 269 (880k–948k) | 348 484 (348k–365k) | **2.7×** |
| 64 | 10 000 | 326 541 (209k–438k) | 151 768 (86k–155k) | **2.2×** |
| 1024 | 1 000 | 48 785 (41k–52k) | 7 027 (7.0k–10.3k) | **6.9×** |

The intra-process win is **real and measurable**, and it grows with payload
size (2.2–2.7× at small payloads → ~7× at 1 MB): the serialisation stack
(CDR encode + transport + decode) is payload-proportional; the unique_ptr
move is not. Two honest caveats: (1) the *received/dropped* counts are QoS
artifacts, not a throughput axis — with KEEP_LAST depth 100 the writer evicts
when the producer outruns the consumer (~50–63% dropped at 0 KB in both
modes; 0 dropped at 1 MB), and they vary run to run; (2) the "MB moved"
figure in the demo's report is *notional* for intra mode — intra moves
pointers, not bytes; the notional volume is what the inter path would have
serialised. Q5 is now resolved by measurement.

### LeetCode 1115 — four synchronisation styles, measured

All four produce strict foo/bar alternation (verified 12-31, g++ 15.2 -O2,
2 threads, n = 10 000, 3 repeats; numbers recorded in `lc1115.cpp` header):

| Implementation | Primitive | Cost / print | Notes |
|---|---|---|---|
| `FooBar` | `std::atomic::wait/notify` | **0.11–0.14 µs** | fastest; lock-free, explicit ordering |
| `FooBar3` | CAS state machine | 0.12–0.14 µs | correct; complexity without benefit here |
| `FooBar0` | `std::binary_semaphore` | 0.17–0.19 µs | most readable for this problem |
| `FooBar2` | mutex + condition_variable | 1.8–2.1 µs (~13×) | the plan's requested answer; most portable (C++11) |

The FooBar2 gap is **not** `notify_all` (notify_one measured the same): it is
the per-handoff mutex acquisition the cv path requires. With
`std::atomic::wait`, the *store* is what unblocks the waiter — notify is a
performance hint; with `condition_variable`, the notify *is* the correctness
mechanism. That is the conceptual difference to internalise.

## Pitfalls

1. **Parameter type mismatch.** Declared `rate_hz` as `double`; passing
   `-p rate_hz:=10000` (integer) aborted with `parameter 'rate_hz' has invalid
   type: ... setting it to {integer} is not allowed`. Fix: pass `10000.0`.
   Rule: CLI parameter overrides must match the declared type exactly.
2. **cpplint `include <utility>` for `std::move`.** Hit in both
   `composition_demo/src/main.cpp` and the header — `<memory>` alone does not
   satisfy cpplint's include-what-you-use for `std::move`; add `<utility>`
   explicitly. (Same class of rule as day 02's `long long` → `int64_t` +
   `PRId64`, which recurred here and was fixed the same way.)
3. **Cleaning build/install/log removes installed packages.** After
   `docker run ... rm -rf /w/build /w/install /w/log`, `ros2 run` failed with
   `Package 'executor_deadlock_demo' not found` until a rebuild. Rule: a clean
   is not a no-op — rebuild before running anything from install/.
4. **The deadlock demo needs its service server.** Every mode reports
   `responses received: 0` when no `add_two_ints` server exists —
   indistinguishable from the deadlock. Run
   `ros2 run lab_demos_cpp lab_add_two_ints_server` first, or the "broken vs
   fixed" comparison is meaningless.
5. **Measurement design flaw (self-caught).** The composition throughput
   comparison cannot show the intra-process advantage because the publisher's
   timer rate caps both modes. Recorded as a negative result instead of tuning
   until a difference appeared. Rule: a measurement that cannot fail is not
   evidence.
6. **(carried from 12-30, recurred 12-31)** trailing `\` inside a `//` comment
   triggers `-Wcomment` (main.cpp usage comment, again); cpplint rejects C
   types (`long long`). Rule: never end a `//` line with `\`.

## Questions & Answers

### Q1: How do callback groups affect MultiThreadedExecutor execution? *(plan interview question)*

Groups, not threads, decide what runs concurrently. MTE gives you a thread
pool, but callbacks within one MutuallyExclusive group are serialised regardless
of pool size — verified: `sync_multi_threaded` returns 0 responses at 1, 2, and
4 threads because the blocking sync call holds the group's only logical slot.
Two MutuallyExclusive groups need exactly two threads (Q3). Reentrant groups
allow concurrent callbacks within the group. Evidence: `deadlock_node.hpp`
modes, sweep table above.

### Q2: How would you debug a ROS 2 deadlock? *(plan interview question)*

1. Reproduce with a minimal configuration (this day's demo: one timer, one sync
   service call, one node — the freeze reproduces in 5 lines of setup).
2. Identify the blocked callback: the sync `future.wait_for()` inside the timer
   callback is the blocker; the response callback is the work that cannot run.
3. Check callback-group membership of both (`ros2 node info` shows groups in
   Lyrical; or inspect `create_callback_group` calls).
4. Fix: prefer async (the caller never blocks); otherwise separate groups +
   MTE with ≥ 2 threads. The plan's Check-after-answering line matches exactly:
   "The waiting callback blocks the response callback. Prefer async with a
   callback; otherwise separate callback groups and a multithreaded executor."

### Q3: Do 2 MutuallyExclusive callback groups only need 2 threads instead of 3 or more?

**Yes — exactly 2.** Fresh sweep (12-31, `sync_multi_threaded_groups`, 5 s
window, 100 ms timer): threads 1 → 0 responses; 2 → 39; 3 → 48; 4 → 49. With
one thread the blocked sync call occupies the only executor thread and the
response callback (second group) has nowhere to run → 0 forever. With two, one
thread blocks on the call while the other delivers the response. Threads 3–4
do not increase throughput beyond the timer's 100 ms cap (~50 per 5 s), so
"exactly 2" is the honest rule for this workload; more threads only help when
there are more concurrently-blocking callbacks to serve.

### Q4: Pros and cons of EventsCBGExecutor?

- **Pro:** callback-group-aware scheduling (schedules by group, not by node);
  constructor exposes thread count and a wait timeout; `yield_before_execute`
  option exists specifically for reproducing scheduling bugs.
- **Con:** Lyrical-only — code using it does not port to upstream distros
  (Humble/Jazzy); it is a vendor contribution (Cellumation GmbH, 2024) with
  less field exposure than the core executors.
- **Measured:** in our workload it behaved identically to MTE + separate
  groups (48 vs 39–49 responses; both timer-capped). No performance case for
  it over fix 2b here. `(unverified)` whether it differs under heavier
  multi-group contention — not tested this day.

### Q5: What does intra-process communication actually save? — RESOLVED (12-31)

At timer-limited rates: nothing measurable (table above) — the timer is the
bottleneck in both modes, so that comparison cannot fail. The fair axis is
producer-side cost at unbounded publish rate with large payloads: with
`burst_count:=N` and `payload_kb:=K`, intra beat inter on the publish side in
every one of 18 runs — 2.7× at 0 KB, 2.2× (noisy) at 64 KB, 6.9× at 1 MB
(medians; Theory table). What it saves is the serialisation stack (CDR encode
+ transport + decode), which is payload-proportional; the unique_ptr move is
not, so the advantage grows with payload. What it does *not* save: the
per-message allocation, the queue bookkeeping, or (in this demo) the
pattern→data string copy that both modes pay on the producer side.

### Q6: How do you understand rclcpp::WaitSet? — mental model

WaitSet is the **pull-side multiplexer**: a typed collection of waitable
entities (subscriptions, guard conditions, timers, clients, services, custom
`Waitable`s) wrapping an `rcl_wait_set_t`, whose `wait()` maps 1:1 onto
`rcl_wait()`. Every classic executor is a loop around one — the `Executor`
base class owns `rclcpp::WaitSet wait_set_` (executor.hpp:602). Understanding
WaitSet *is* understanding what the executors do internally.

The API is policy-composed, not inherited: `WaitSetTemplate` is `final` and
*privately* inherits both policies (wait_set_template.hpp:46-47) — composition
over inheritance; you pick the policy by picking the alias:

| Alias | Synchronization | Storage | When |
|---|---|---|---|
| `WaitSet` (wait_set.hpp:45) | Sequential | Dynamic (heap, grows) | default; mutate only outside wait |
| `StaticWaitSet` (wait_set.hpp:73) | Sequential | Static (fixed capacity) | deterministic allocation |
| `ThreadSafeWaitSet` (wait_set.hpp:99) | ThreadSafe | Dynamic | mutate concurrently with wait |

Facts that shape usage (all verified against the installed headers):

- **Single membership is enforced by the API.** `add_subscription` throws
  `std::runtime_error` if the subscription "has already been added or is
  associated with another wait set" — the never-add-to-two-sets rule is a
  guarantee, not a convention.
- **wait() semantics** (wait_set_template.hpp:640-695): `>0` waits up to that
  duration, `==0` is a non-blocking poll, `<0` waits indefinitely. Returns a
  `WaitResult` whose kind is `Ready / Timeout / Empty / Invalid`
  (wait_result_kind.hpp:24-29); `Empty` exists so an indefinite wait on an
  empty set fails fast instead of blocking forever.
- **Introspect after wait, never during.** The header says it verbatim:
  "introspecting the wait set during a call to wait is never safe" — read
  `num_*` / `is_*` / entity getters only once `wait()` has returned.
- **No cancel.** An indefinite wait can only be interrupted by triggering a
  `GuardCondition` that is in the set; there is no `cancel()` on WaitSet.
- **Thread safety is the policy's job.** With `ThreadSafeSynchronization`,
  `wait()` pauses to admit a concurrent add/remove, then resumes (while the
  timeout allows); with the sequential policy, concurrent mutation during wait
  is documented unsafe.

When to use one directly: custom multiplexing or scheduling outside an
executor, non-blocking polling (`wait(0)`), or teaching yourself the executor
internals. `Waitable` (waitable.hpp:33) is the extension point for entities
that are not subscriptions/timers/services.

### Q7: Does EventsCBGExecutor use WaitSet/rcl_wait? — the dispatcher

**No.** Zero grep hits for `rcl_wait|WaitSet` in the executor's source tree.
It is a **push model**: entities notify the scheduler when work arrives and a
thread pool drains it via a condition variable — no wait-set multiplexing
anywhere. Evidence chain (each link verified):

1. `nm -D librcl.so` shows `rcl_subscription_set_on_new_message_callback` /
   `..._service_..._request_...` / `..._client_..._response_...` defined (T),
   calling the undefined `rmw_*` counterparts → the RMW layer (Fast DDS)
   invokes a callback **from its receive thread** when data arrives.
2. The callback signature is `(size_t nr_messages)` — a *notification*, not
   data; the entity is re-read from the RMW layer when it is scheduled.
3. `GuardCondition::trigger()` calls `on_trigger_callback_(1)` synchronously
   on the **triggering thread** under a recursive mutex
   (guard_condition.cpp:78-84) — a trigger is a function call, not a wakeup.

Dispatcher, top to bottom (5 layers):

| Layer | Component | Role |
|---|---|---|
| L1 | `RegisteredEntityCache` (per group) | diff-based `regenerate_events()`; RAII cleanup when entities die |
| L2 | `FirstInFirstOutCallbackGroupHandle` | per-group private `std::deque<ReadyEntity>` (first_in_first_out_scheduler.hpp:63), monotonic `GlobalEventId` |
| L3 | `CBGScheduler` / `FirstInFirstOutScheduler` | global deque of group handles + condvar; `get_next_ready_entity()` checks `needs_sync` **first** and returns the sync function as an `ExecutableEntity` with `callback_handle=nullptr` |
| L4 | `EventsCBGExecutor` thread pool | N = hardware_concurrency (min 2); `spin()` spawns N−1 + the caller |

Design decisions worth stealing:

- **Sync-as-high-priority-work.** L3 checks `needs_sync` before the ready
  queue, so a group with a pending sync callback is scheduled ahead of plain
  ready work — the sync caller's thread is blocked, and the work that unblocks
  it gets priority. That is how the executor fixes the day's deadlock scenario
  without the user changing callback groups.
- **MTE semantics preserved:** `mark_as_executing()` sets `not_ready` on
  non-Reentrant groups, so a MutuallyExclusive group still serialises.
- **Timers are a separate sub-design:** `TimerManager` holds 3 `TimerQueues`
  (RCL_ROS_TIME / SYSTEM / STEADY), each with a **dedicated thread** sleeping
  on a `ClockWaiter`. ROS-time timers register
  `rcl_timer_set_on_schedule_change_callback` → `rekey_pending` → multimap
  re-key after a clock jump (simulated time support).

Traps (read from source, not speculative):

- The per-group deque at first_in_first_out_scheduler.hpp:63 is **unbounded** —
  a fast publisher can grow it without limit (violates the bounded-resources
  bar; the classic executors' RMW-side queues are the bounded counterpart).
- `interrupt_guard_condition_` is registered with an **empty** on-trigger
  function (events_cbg_executor.cpp:97-99): triggering it is a no-op for
  dispatch — vestigial; don't rely on it for cancellation.
- Thread count still doesn't buy parallelism: callback groups decide (Q1/Q3
  apply unchanged). And each executor adds **+3 timer threads** on top of its
  pool.

One-sentence interview answer: *"EventsCBGExecutor is push-based — RMW receive
threads and guard-condition triggers feed per-callback-group FIFO queues that a
thread pool drains via a condition variable; no WaitSet, no rcl_wait, unlike
the pull-based classic executors, each of which owns a `rclcpp::WaitSet`
(executor.hpp:602)."*

## Practices

| Artifact | What it is | Verified |
|---|---|---|
| `src/executor_deadlock_demo/` | 5-mode deadlock repro/fix; header-only `DeadlockNode`; `mode:=` + `threads:=` params | builds clean; sweep table above |
| `src/composition_demo/` | `CounterNode`/`SinkNode`, `mode:=intra\|inter`, timer throughput + `burst_count:=N`/`payload_kb:=K` burst mode | builds clean; cpplint/uncrustify/cppcheck 0 failures; 18-run burst matrix in Theory |
| `study/04-.../lc1115.cpp` | 4 FooBar sync styles, annotated with measured µs/print | compiles -std=c++20; timings in header |
| full workspace | `colcon test` | **164 tests, 0 errors, 0 failures, 19 skipped** (12-31) |

Working commands:

```bash
# deadlock demo (needs the service server running first):
ros2 run lab_demos_cpp lab_add_two_ints_server &
ros2 run executor_deadlock_demo executor_deadlock_demo --ros-args \
  -p mode:=sync_multi_threaded_groups -p threads:=2
# modes: sync_single_threaded | async_single_threaded | sync_multi_threaded
#        | sync_multi_threaded_groups | events_cbg

# composition demo, timer mode:
ros2 run composition_demo composition_demo --ros-args \
  -p mode:=intra -p rate_hz:=1000.0    # note: rate_hz is double — pass 1000.0
# composition demo, burst mode (the fair intra-vs-inter axis — see Q5):
ros2 run composition_demo composition_demo --ros-args \
  -p mode:=intra -p burst_count:=100000 -p payload_kb:=0
```

Code changes this day: added `threads:=` parameter to `DeadlockNode` (was
hard-coded 4) so the thread sweep is reproducible at runtime; cpplint fixes
(`<utility>` includes, `int64_t` + `PRId64`).

## Gates passed

| Plan gate | Status | Evidence |
|---|---|---|
| Build: create and fix a callback deadlock | **passed** | 5 modes; broken configs 0 responses, fixes 37–49 (fresh 12-31 sweep) |
| Build: measure latency | **passed** | per-mode last-latency printed (`875–1636 µs` round trips, 12-31) |
| Code: LC 1115 with a condition variable | **passed** | `lc1115.cpp` FooBar2 + 3 alternatives, all verified alternating |
| Scenario: timer + sync service call freezes | **passed** | reproduced (0 responses) and fixed three ways |
| Done when: compare single- and multi-threaded | **passed** | thread sweep 1→0, 2→39, 3→48, 4→49 (separate groups); same-group 0 at all counts |
| Read: ros2/examples · Lyrical release notes | **passed** | user finished reading (12-31); packages mapped below |
| Interview questions (2) | **passed** | Q1, Q2 above |
| Check after answering | **passed** | verified: async preferred; separate groups + MTE works (Q2) |
| Study: composition, intra-process | **passed** | mechanism verified working; fair burst experiment now measures the win: intra 2.2–2.7× at small payloads, 6.9× at 1 MB (Q5, 18 runs) |

Reading map for `ros2/examples` (identified 12-31, read by user 12-31):
`rclcpp/composition/minimal_composition` (composed.cpp vs standalone_*.cpp —
the composition comparison), `rclcpp/executors/cbg_executor` (ping/pong —
the same group-deadlock shape as our demo),
`rclcpp/executors/multithreaded_executor`, `rclcpp/timers/minimal_timer`,
`rclcpp/wait_set` (the non-blocking alternative to a sync call in a timer).

## Close-out

- **What broke:** parameter type mismatch (integer vs double), cpplint
  `<utility>`/`long long`, cleaned install tree breaking `ros2 run`, missing
  service server making every mode look deadlocked.
- **How I found it:** exact error text in each case (pitfalls 1–4); the
  measurement flaw was caught by designing the experiment to be able to fail
  (pitfall 5).
- **What I would change in a real vehicle:** the deadlock fix is structural —
  never make a synchronous service call from a callback on the same group as
  the response; prefer async services or action clients for anything that can
  block. Composition trades process isolation for message cost: in a
  safety-critical path, keep the safety node in its own process even if the
  rest is composed.