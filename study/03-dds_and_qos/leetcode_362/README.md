# LeetCode 362 — Design Hit Counter

Day 03 Code item. The submission is `hit_counter.hpp` (the user's code,
verbatim plus the missing `#include <deque>`); `test.cpp` and `test2.cpp`
are the verification harness.

## What was verified (2026-12-29, g++ 15.2 `-Wall -Wextra -O2`)

| Test                                               | Result                                 |
| -------------------------------------------------- | -------------------------------------- |
| Official example (hit 1,2,3 → getHits 300/301/302) | PASS (3, 2, 1)                         |
| Monotonic stress: 100k hits, getHits(100000)       | PASS (300, capped)                     |
| Window boundary: hit@100,101 → getHits(400)        | PASS (1; `<= timestamp-300` exact)     |
| Concurrent: 4 threads × 25k hits                   | no corruption — mutex correct          |
| Out-of-order input                                 | FAIL (expected — see assumption below) |

## The assumption — now confirmed by the official constraint

`while (dq_.front() <= timestamp) pop_front()` requires **non-decreasing
timestamps**: the front is only the oldest when arrivals are sorted. The
official LeetCode 362 constraint (user-supplied 2026-12-30) confirms it:
_"All the calls are being made to the system in chronological order (i.e.,
timestamp is monotonically increasing)"_, with `1 <= timestamp <= 2 * 10^9`
and at most 300 calls. So the deque approach is correct for the graded problem;
the out-of-order harness case probes an input the problem forbids. The constraint
also bounds memory (≤ 300 calls), so the unbounded-growth note below does not
apply to the graded problem.

## Review notes

1. Missing `#include <deque>` in the original snippet (added here).
2. `timestamp -= 300` mutates the parameter before the lock — harmless (pass by
   value) but `const int cutoff = timestamp - 300;` reads clearer.
3. `return dq_.size()` narrows `size_t` → `int`; fine for LeetCode.
4. **Bounded-resources rule (CLAUDE.md):** the deque only shrinks on `getHits()`.
   1M `hit()` calls with no query hold 1M entries — unbounded if queries stop.
   Fine for LeetCode; a production counter prunes on `hit()` too.
5. The 300-slot ring buffer (`slots_[t % 300] = t`) is **not** a fix for
   out-of-order input: it keeps the _last_ write per residue, not the _max_
   (test2 case C: 7 vs brute-force 37). Arbitrary-order input needs a
   multiset/map or ordering enforced at ingestion.

## Run

```bash
g++ -std=c++17 -Wall -Wextra -O2 test.cpp -o test -pthread && ./test
g++ -std=c++17 -Wall -Wextra -O2 test2.cpp -o test2 -pthread && ./test2
```
