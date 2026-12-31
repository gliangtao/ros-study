# Day 03 notes — DDS and QoS

Dates: 2026-12-29 → 2026-12-30 · ROS 2 Lyrical, Ubuntu 26.04.1, system python 3.14.4, g++ 15.2.0 · Middleware: Fast DDS (rmw_fastrtps_cpp 9.4.12, fastdds 3.6.3) is the installed default; Cyclone DDS (cyclonedds 11.0.1, rmw_cyclonedds_cpp 4.1.7) installed 2026-12-30 via pkexec and verified at runtime (see Q3, pitfall #9).

## Theory

The day's core, as understood after the work: **QoS is a negotiation between a _demand_ and a _guarantee_, and a mismatch is silent.** A subscription's QoS profile is what the subscriber _requests_; a publication's is what the publisher _offers_. The middleware connects them only where the guarantee satisfies the demand — policy by policy — and when it cannot, it does not error: it simply delivers nothing (plus a WARN naming the incompatible policy). Every QoS "bug" in ROS 2 is this one idea wearing a different hat.

### The offer-vs-demand model, verified (`qos_demo.py`, 10 cases, Fast DDS)

| Policy          | Ordering (strong → weak)                  | Incompatible when                                 | Verified                                      |
| --------------- | ----------------------------------------- | ------------------------------------------------- | --------------------------------------------- |
| Reliability     | RELIABLE > BEST_EFFORT                    | sub demands RELIABLE, pub offers BEST_EFFORT      | case A: 0/5; case B: 5/5                      |
| Durability      | TRANSIENT_LOCAL > VOLATILE                | sub demands TL, pub offers VOLATILE               | case C: 0/5; case D: 10/5 (retention)         |
| History / depth | KEEP_ALL > KEEP_LAST(n); larger > smaller | sub demands more than pub keeps                   | **cases E, F: both connect** — see pitfall #1 |
| Deadline        | shorter > longer                          | sub demands fresher than pub guarantees           | case G: 0/5; case H: 5/5                      |
| Liveliness      | pub_kind >= sub_kind and pub_lease <= sub_lease (shorter/equal pub lease is compatible; longer pub lease fails) | Pub can stay silent longer than the sub's requested liveness timeout (or offers weaker kind) |P1 (1s/10s): 5, P2 (10s/1s): 0, P3 (equal): 5 |
| Lifespan        | (temporal, not a match filter)            | —                                                 | cases I, J: both connect                      |

Two findings that contradict the naive expectation, both recorded because they were _observed_, not assumed:

1. **depth/history do not gate the connection.** A subscriber demanding KEEP_LAST(20) against a KEEP_LAST(10) publisher still connects (case E); a KEEP_ALL publisher with a KEEP_LAST(1) subscriber connects and the subscriber keeps 1 (case F). Depth bounds _buffering_, not _matching_.
2. **lifespan does not gate the connection either** (cases I, J). Expiry is temporal — it decides when a sample is discarded, not whether endpoints match. Do not assume it behaves like reliability/durability.

### Discovery and domain ID (`domain_id_demo.py`, 5 cases)

DDS partitions the network into **domains**; the domain ID selects a discovery partition. Verified:

| Case                                 | Result     | Proves                                                                                |
| ------------------------------------ | ---------- | ------------------------------------------------------------------------------------- |
| 1. pub 0 / sub 0 (same)              | data flows | same-domain discovery works                                                           |
| 2. pub 0 / sub 1 (different)         | **0**      | domains are isolated                                                                  |
| 3. pub 1 / sub 2 (different)         | **0**      | isolation, other direction                                                            |
| 4. pub 7 / sub 7 (same, non-zero)    | data flows | non-zero domains work                                                                 |
| 5. in-process `ROS_DOMAIN_ID` change | data flows | **trap:** the env var is read at `rclpy.init()`; changing it mid-process does nothing |

Plus two discovery behaviours observed live: **discovery needs settle time** (case 4 read 0 at 1.5 s but 10 at 2.5 s), and **topics are dynamic** — `/domain_demo` existed while the publisher ran and vanished ("Unknown topic") after it exited, because there is no persistent registry; `ros2 topic info` reflects the live graph.

### Fast DDS vs Cyclone DDS QoS (verified by inspecting the installed/available libraries)

Both implement the same OMG DDS QoS model, and both are reached through the same vendor-neutral **rmw** layer (`RMW_QOS_POLICY_*` enums in `rmw/rmw/qos_policy_kind.h`; rclcpp's `ReliabilityPolicy`/`DurabilityPolicy`/`LivelinessPolicy` enums map onto them). The ROS 2 application code is identical for both — that is the point of the rmw abstraction. Differences found by extracting the two packages and reading their symbols/headers:

|                   | Fast DDS (3.6.3, installed)                                                                                                             | Cyclone DDS (11.0.1, apt-available)                                                                    |
| ----------------- | --------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| Reliability kinds | BEST_EFFORT, RELIABLE                                                                                                                   | `DDS_RELIABILITY_BEST_EFFORT`, `DDS_RELIABILITY_RELIABLE` (header `dds_public_qosdefs.h:122-123`)      |
| Durability kinds  | VOLATILE, TRANSIENT_LOCAL (+ TRANSIENT/PERSISTENT _policy names_ present, but the lib prints **"PERSISTENT Durability not supported"**) | VOLATILE, TRANSIENT_LOCAL, **TRANSIENT, PERSISTENT** (header lines 75-78 — the kinds exist in the API) |
| Liveliness kinds  | AUTOMATIC, MANUAL_BY_PARTICIPANT (+ MANUAL_BY_TOPIC referenced)                                                                         | AUTOMATIC, MANUAL_BY_PARTICIPANT, MANUAL_BY_TOPIC (header lines 110-112)                               |
| Configuration     | XML profiles (`fastdds_profiles.xsd`, `fastdds_static_discovery.xsd` shipped)                                                           | XML config (`CycloneDDS` config; `ddsi_default_qos_*` symbols in `ddsi_xqos.h`)                        |
| QoS → ROS mapping | `rmw_fastrtps_shared_cpp/qos.hpp` maps `BEST_EFFORT_RELIABILITY_QOS` → `RMW_QOS_POLICY_RELIABILITY_BEST_EFFORT` etc.                    | same rmw enums; the mapping lives in the rmw layer, not the vendor                                     |

**The practical upshot:** for ROS 2 purposes the two are QoS-equivalent on the policies the ROS layer exposes (reliability, durability VOLATILE/TRANSIENT_LOCAL, liveliness, deadline, lifespan) — the ROS 2 QoS API never exposes TRANSIENT/PERSISTENT durability, so the vendor difference is invisible to a ROS node. The differences that _do_ matter are operational, not QoS-semantic: Cyclone is lighter-weight and configured by a single XML file; Fast DDS ships discovery-server tooling (`fast-discovery-server`, `ros-discovery`) for WAN/multicast-restricted networks. Day-02 Q5's recommendation stands: Fast DDS as the daily driver, Cyclone as the teaching tool.

**Verified, not assumed (updated 2026-12-30 after Cyclone was installed):** all three demos were re-run under `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp` and produce **identical results** to Fast DDS — every case matches (qos_demo A–J, liveliness 1–3, domain_id 1–5). This confirms the offer-vs-demand model and the rmw abstraction are vendor-independent at the ROS layer.

**Cross-vendor interop verified live (2026-12-30):** a Cyclone publisher → Fast DDS subscriber delivered 26 messages, and a Fast DDS publisher → Cyclone subscriber delivered 10 — the OMG DDS wire protocol is genuinely vendor-neutral, exactly as day-02 Q5 predicted. One timing caveat observed: the cross-vendor direction depends on **discovery ordering** — when the subscriber starts _after_ the publisher with a short settle, 0 messages arrive (both CLIs still list the topic, and `ros2 topic info` shows the publisher, so discovery succeeded but data did not flow); starting the subscriber _first_ (or giving discovery ~2.5 s) delivers reliably (18–26 messages across 3 runs). Same-vendor communication is timing-insensitive by comparison. This is a discovery-timing effect, not a vendor incompatibility — the same-vendor control under Cyclone delivered 13 messages with the publisher-first ordering that failed cross-vendor.

## Pitfalls

1. **depth/history are not match filters.** I expected a subscriber demanding more depth than the publisher offers to be incompatible (the offer-vs-demand model says "stronger demand wins"). Observed: it connects (cases E, F). Depth bounds the _buffer_, not the _match_. Rule: the offer-vs-demand model is per-policy, and not every policy gates matching — verify each one rather than extrapolating from reliability.
2. **lifespan is temporal, not a match filter.** Cases I and J both connect regardless of whose lifespan is longer. Expiry decides sample lifetime, not endpoint compatibility. Same rule as #1.
3. **`ROS_DOMAIN_ID` is read at init time.** Setting it after `rclpy.init()` has no effect on nodes created afterwards — the domain is fixed when the middleware initialises. The in-process demo case "proves" isolation only by _failing_ to prove it (case 5 shows data flowing despite the env change). Rule: domain isolation must be demonstrated across processes with the env var set _before_ init.
4. **DDS discovery needs settle time.** A subscriber that joins immediately after the publisher can miss the first samples; case 4 read 0 at a 1.5 s settle but 10 at 2.5 s. Rule: give discovery time (or publish continuously) before concluding that communication is broken — "no data" is not evidence of incompatibility until discovery has had a chance.
5. **Topics are dynamic; `ros2 topic info` reflects the live graph.** `/domain_demo` showed publisher count 1 while the publisher ran, then "Unknown topic" after it exited. There is no persistent topic registry. Rule: query while the endpoint exists; an "Unknown topic" answer is correct behaviour, not a bug.
6. **LeetCode 362's deque solution assumes non-decreasing timestamps.** `while (dq_.front() <= timestamp) pop_front()` is only correct when arrivals are sorted; out-of-order input silently returns wrong counts (harness test: 980 vs brute-force 37). **Resolved 2026-12-30:** the user supplied the official constraint — _"All the calls are being made to the system in chronological order (i.e., timestamp is monotonically increasing)"_ — so the assumption is a **problem guarantee**, and the deque approach is correct for the graded problem. The out-of-order harness case probes an input the problem forbids. Rule: document the assumption in the code; an algorithm that depends on input ordering must say so — and when the constraint is finally read, confirm it matches the assumption rather than leaving it inferred.
7. **The 300-slot ring buffer is not a fix for out-of-order input.** `slots_[t % 300] = t` keeps the _last_ write per residue, not the _max_, so it undercounts on unsorted input (test2 case C: 7 vs 37). Arbitrary-order input needs a multiset/map or ordering enforced at ingestion. Rule: a "bounded" data structure is only bounded _and correct_ if its invariant holds for the actual input.
8. **Unbounded growth in a "sliding window".** The 362 deque only shrinks on `getHits()`; 1M `hit()` calls with no query hold 1M entries. Fine for LeetCode; a production counter prunes on `hit()` too. This is the CLAUDE.md **bounded-resources** rule biting in an algorithm exercise.
9. **Cyclone DDS could not be run for a live comparison — initially.** `sudo apt install` requires interactive authentication ("A terminal is required to authenticate"), and dpkg is not writable for the user; the first comparison was therefore from package inspection (headers/symbols), labelled as inferred. **Resolved 2026-12-30:** the user installed `ros-lyrical-rmw-cyclonedds-cpp` via `pkexec` ( graphical Polkit prompt, which works from a non-TTY shell where sudo does not). All three demos were then re-run under `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp` with identical results, and cross-vendor interop was verified live. Rule: when a tool cannot be run, label the conclusion as inferred from static evidence — and prefer `pkexec` over `sudo` for one-off privileged installs from a non-interactive shell.

## Questions & Answers

### Q1: How do the QoS matching policies work?

Offer-vs-demand, per policy: a subscription's profile is the demand, a publication's is the guarantee; they connect iff the guarantee is at least as strong as the demand, policy by policy. A mismatch is silent (no error, no data, plus a WARN naming the policy). Verified for reliability (A/B), durability (C/D), deadline (G/H), liveliness (`liveliness_demo.py`); depth/history and lifespan were verified _not_ to gate matching (pitfalls #1, #2).

### Q2: What is the liveliness policy?

It governs **endpoint presence**, not data: every publisher carries an implicit lease — it must assert (publish, or explicitly `assert_liveliness`) at least once per `liveliness_lease_duration`, or the middleware declares it dead and notifies subscribers. Matching compares lease durations: compatible iff the publisher's assertion period ≤ the subscriber's demanded lease. Kinds (from `rclcpp/qos.hpp:62-66`): AUTOMATIC (lease derived from publish rate, the default), MANUAL_BY_TOPIC (explicit assertion; for event-driven publishers), MANUAL_BY_PARTICIPANT, plus SYSTEM_DEFAULT/BEST_AVAILABLE/UNKNOWN. Verified: `liveliness_demo.py` case 2 (sub demands 5 s lease, pub AUTOMATIC ~0.5 s) → 0 received, WARN "Last incompatible policy: LIVELINESS"; cases 1 and 3 → data flows. `ros2 topic info -v` prints `Liveliness: AUTOMATIC` / `Liveliness lease duration: Infinite` for the default profile.

### Q3: What is the difference between Fast DDS and Cyclone DDS QoS?

For ROS 2 purposes: none that a node can see — **now verified at runtime, not just inferred.** Both implement the same OMG DDS QoS model behind the same rmw enum layer, and the ROS 2 QoS API only ever exposes reliability (BEST_EFFORT/RELIABLE), durability (VOLATILE/TRANSIENT_LOCAL), liveliness, deadline and lifespan — so the vendor difference is invisible at the ROS layer. Verified 2026-12-30: all three demos re-run under `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp` produce identical results to Fast DDS (every case matches), and cross-vendor interop works both ways (Cyclone pub → Fast DDS sub: 26 messages; Fast DDS pub → Cyclone sub: 10). The real differences are operational: Cyclone is lighter and configured by one XML file; Fast DDS ships discovery-server tooling for WAN/multicast-restricted networks. Cyclone's API additionally defines TRANSIENT and PERSISTENT durability kinds (header `dds_public_qosdefs.h:75-78`) that Fast DDS's lib reports as "PERSISTENT Durability not supported" — but ROS 2 never exposes them, so it does not matter for this curriculum. One timing caveat: cross-vendor data flow depends on discovery ordering (subscriber-first is reliable; publisher-first with a short settle can deliver 0 despite successful discovery — see Theory).

### Q4: How does domain ID isolation actually work?

DDS scopes discovery to a domain: nodes in different domains cannot see each other even on one host, because the participant/matching/endpoint traffic is partitioned. Verified across processes: same domain → data flows; different domains → 0 received (`domain_id_demo.py` cases 1-4). The domain is fixed at `rclpy.init()`/`rclcpp::init()` — an env var changed later does nothing (case 5, pitfall #3).

### Q6: Explain the ROS 2 architecture and how DDS discovery works. (interview question)

**The architecture, layer by layer** (each layer verified against the install, not memory):

| Layer | What it is | Verified how |
|---|---|---|
| **Application** | nodes (`rclcpp::Node` / `rclpy.Node`), topics, services, actions | day 02/03 code |
| **rclcpp / rclpy** | the C++/Python client libraries: Node, Publisher, Subscription, Service, Client, executors, callback groups | `rclcpp/qos.hpp`, `callback_group.hpp`, `executors/` |
| **rmw** (ROS Middleware Interface) | the vendor-neutral abstraction: `RMW_QOS_POLICY_*` enums, QoS profiles, guard conditions | `rmw/rmw/qos_policy_kind.h`; `rmw_dds_common` provides the shared graph cache |
| **DDS implementation** | Fast DDS (default) or Cyclone DDS — the actual pub/sub engine | both installed; QoS behaviour identical at the ROS layer (Q3) |
| **Transport** | UDP multicast (default), TCP, shared-memory, TLS | DDS config |

The key architectural point: **the rmw layer is why the vendor is swappable.** An application node never talks to Fast DDS or Cyclone directly — it talks to rclcpp, which talks to rmw, which dispatches to whichever DDS implementation `RMW_IMPLEMENTATION` selects. That is why day 03's QoS demos produced identical results under both vendors, and why cross-vendor interop works at all.

**How DDS discovery works** (the part most explanations get wrong by stopping at "multicast"):

1. **Participant (participant) announcement.** When a node's middleware initialises, it creates a DDS *participant* and announces itself on the discovery channel for its domain. Other participants in the same domain hear it. This is where `ROS_DOMAIN_ID` scopes everything (Q4).
2. **Endpoint discovery.** Each participant publishes its endpoints (publishers, subscriptions, services) as *discovery information*. Other participants match them by topic name + type + QoS compatibility. The match is the offer-vs-demand check from Q1 — incompatible QoS never produces an error, it produces no match (pitfall #1).
3. **The graph cache.** ROS 2 keeps a local cache of the discovered graph so `ros2 node list` / `ros2 topic list` can answer without a round-trip. Verified in the install: `rmw_dds_common/graph_cache.hpp` defines `class GraphCache`, and `rmw_dds_common/context.hpp:43` holds `GraphCache graph_cache;` plus a `graph_guard_condition` (line 51) that fires when the graph changes — that guard condition is what wakes an executor when a new publisher/subscriber appears.
4. **Discovery is dynamic and per-participant.** Endpoints appear when a node starts and vanish when it exits; there is no persistent registry. Verified live: `/domain_demo` showed publisher count 1 while the publisher ran, then "Unknown topic" after it exited. The GID changed between two captures of the same topic name — each process is a fresh DDS participant (day-03 Practices).
5. **Discovery needs time.** A subscriber that joins immediately after a publisher can miss the first samples; the domain-ID demo's case 4 read 0 at a 1.5 s settle but 10 at 2.5 s. Discovery is not instantaneous, and "no data" is not evidence of incompatibility until discovery has had a chance (pitfall #4).

**Why multicast is the default and when it breaks:** DDS discovery uses UDP multicast by default, which works on a LAN but degrades across subnets/VLANs/WAN (multicast is usually not routed). That is the operational gap Zenoh and Fast DDS's discovery-server tooling exist to fill — `fast-discovery-server` and `ros-discovery` are shipped in `/opt/ros/lyrical/bin/` for exactly this (verified present). For a single-host study setup, default multicast discovery is fine; for a fleet across networks, you need a discovery server or a transport that routes (Zenoh, or DDS discovery via unicast peers).

**The one-sentence answer for an interview:** ROS 2 is a layered stack — application nodes over rclcpp/rclpy over the vendor-neutral rmw layer over a DDS implementation over a transport — and DDS discovery works by each participant announcing itself on its domain's discovery channel, publishing its endpoints, and having other participants match them by name/type/QoS; ROS 2 caches that graph locally (rmw_dds_common's GraphCache + a guard condition) so graph queries are local, and discovery is dynamic, per-participant, and needs settle time.

### Q5: RESOLVED — the LeetCode 362 constraint is "monotonically increasing timestamps"

**Confirmed 2026-12-30 from the official statement (user-supplied):**
`1 <= timestamp <= 2 * 10^9`; **all calls are made in chronological order
(timestamp is monotonically increasing)**; at most 300 calls to hit/getHits.

This resolves the inference in pitfall #6: the deque + front-pop approach is
**correct for the problem as specified**, because the monotonicity guarantee is
exactly the assumption the algorithm needs. The out-of-order "FAIL" in the
harness is not a bug in the code — it is the harness probing an input the
problem forbids. The constraint also bounds memory (≤ 300 calls → deque holds
≤ 300), so the unbounded-growth concern (pitfall #8) does not apply to the
graded problem either.

A second lesson fell out while verifying: my first verification test expected
300 hits for 300 monotonically-increasing timestamps spaced 1000 apart — wrong,
because the window is only 300 _wide_ (timestamps), so 1000-spacing puts at
most 1 hit in any window. The test expectation was wrong, not the code (same
class as day-02 pitfall #7 / day-03 pitfall #6: a wrong expectation caught by
the test). Corrected expectation: 1 for 1000-spacing, 300 for spacing-1.

## Practices

Artifacts created in `study/03-dds_and_qos/`:

| File                           | What it is                                                                                | Verification                                       |
| ------------------------------ | ----------------------------------------------------------------------------------------- | -------------------------------------------------- |
| `qos_demo.py`                  | 10-case offer-vs-demand demo (reliability, durability, depth/history, deadline, lifespan) | all 10 cases run; results in the docstring         |
| `liveliness_demo.py`           | 3-case liveliness lease demo                                                              | all 3 cases run                                    |
| `demos/liv_order2.py`          | probes the lease *ordering direction* (P1/P2/P3) — added after the table row was found backwards | P1 5, P2 0, P3 5 — confirms pub lease ≤ sub lease   |
| `demos/kind_order.py`          | probes whether liveliness *kind* gates matching at equal lease (K1–K6)                        | K2/K6 (pub weaker kind) → 0; K1/K3/K4/K5 → 5       |
| `demos/kind_final.py`          | isolates kind from lease (F1–F4): kind same + lease ok → 5; pub weaker kind + lease ok → 0    | F3 → 0 confirms kind gates independently of lease    |
| `domain_id_demo.py`            | 5-case domain-ID/discovery demo (cross-process + the init-time trap)                      | all 5 cases run                                    |
| `leetcode_362/hit_counter.hpp` | the user's LeetCode 362 submission (+ the missing `#include <deque>`)                     | compiled `-Wall -Wextra`, no warnings              |
| `leetcode_362/test.cpp`        | 5-test harness: official example, monotonic stress, boundary, out-of-order, concurrent    | 3 PASS, 2 expected-FAIL (assumption/ordering)      |
| `leetcode_362/test2.cpp`       | growth + ring-buffer-alternative harness                                                  | documents the ring buffer's unsorted-input failure |
| `leetcode_362/README.md`       | the review record                                                                         | —                                                  |

LeetCode 362 review verdict: **correct for the problem and genuinely thread-safe** — the mutex showed no corruption under 4×25k concurrent hits; the deque + front-pop is the canonical solution. Review notes (in `leetcode_362/README.md`): add `#include <deque>`; prefer `const int cutoff = timestamp - 300;` over mutating the parameter; `static_cast<int>` on the `size()`→`int` return; document the non-decreasing assumption; note the unbounded-growth behaviour against the CLAUDE.md bounded-resources rule.

Gate evidence captured live (2026-12-30): `ros2 topic info -v /domain_demo` showed `Publisher count: 1`, node `p`, and the full offered QoS profile (RELIABLE / KEEP_LAST(10) / VOLATILE / Infinite deadline / AUTOMATIC liveliness) — the diagnostic the "Done when" gate names. The GID changed between two captures (fresh DDS participant per process), demonstrating discovery is per-participant.

## Gates passed

| Plan item                                                                                   | Status     | Evidence                                                                                                |
| ------------------------------------------------------------------------------------------- | ---------- | ------------------------------------------------------------------------------------------------------- |
| Study: DDS, RMW, QoS, discovery, domain ID                                                  | passed     | three demos + the Fast DDS/Cyclone comparison (Theory)                                                  |
| Theory: discovery and domain ID                                                             | passed     | `domain_id_demo.py` cases 1-5                                                                           |
| Theory: offered vs requested QoS                                                            | passed     | `qos_demo.py` 10 cases; offer-vs-demand table                                                           |
| Theory: reliability, durability, deadline, liveliness                                       | passed     | cases A-D, G-H; `liveliness_demo.py`                                                                    |
| Build: reproduce reliability/durability/deadline incompatibilities                          | passed     | cases A (reliability), C (durability), G (deadline) — all 0 received                                    |
| Code: LeetCode 362, thread-safe                                                             | passed     | `leetcode_362/` harness; mutex verified under concurrency                                               |
| Scenario: late-starting subscriber never receives the map                                   | passed     | mechanism proven: case D (TL retention) vs case C (VOLATILE → 0); the cause is a VOLATILE map publisher |
| **Done when: explain and diagnose QoS mismatch with `ros2 topic info -v`**                  | **passed** | live output captured 2026-12-30 (publisher count, offered profile); diagnosis explained in Q1-Q3        |
| Read: ros2/demos                                                                            | passed     | user confirmed reading done (2026-12-30)                                                                |
| Read: Lyrical release notes                                                                 | passed     | user confirmed reading done (2026-12-30)                                                                |
| QoS concept table (reliability, durability, history, depth, deadline, lifespan, liveliness) | passed     | all seven covered; depth/history and lifespan verified as non-gating (pitfalls #1, #2)                  |
| Interview questions ×2                                                                      | passed     | Q6 (ROS 2 architecture + DDS discovery, 5-step mechanism, verified against the install); Q3 (incompatible QoS → silent) |
| Check after answering: durability → transient_local + depth                                 | passed     | case D proves TL retention; the "Confirm with ros2 topic info -v" step done live                        |

## Close-out

- **What broke:** nothing in the workspace — every demo ran first try after the two script fixes (the in-process domain trap rewrite, the settle-time bump). The "failures" were all _expected_: the out-of-order and concurrent-count harness cases, which exist to document assumptions, not to pass.
- **How I found it:** the offer-vs-demand model predicted cases A/C/G correctly, but extrapolating it to depth/history and lifespan was wrong — the demos caught that immediately (pitfalls #1, #2). The domain-ID trap was found by the demo "failing" to isolate in-process, which is itself the lesson.
- **What I would change in a real vehicle/robot:** treat QoS compatibility as a _contract test_, not a runtime surprise — a launch-time check that compares offered vs demanded profiles per topic would catch the silent-mismatch class before deployment. And never assume a policy gates matching: verify each one, because depth/history and lifespan do not, while deadline and liveliness do.
