# lc1115.cpp — LeetCode 1115, four synchronisation styles

Study artifact for day 04 (`plan.md`: "Code: LC 1115 with cv"). Two threads
must print `foo`/`bar` exactly alternately, n times each; the file contains
four implementations, one per synchronisation primitive:

| Class | Primitive | Cost / print (measured) |
|---|---|---|
| `FooBar0` | two `std::binary_semaphore` (C++20) | 0.17–0.19 µs |
| `FooBar` | `std::atomic<T>::wait/notify` (C++20) | 0.11–0.14 µs |
| `FooBar3` | CAS state machine | 0.12–0.14 µs |
| `FooBar2` | `std::mutex` + `condition_variable` (the plan's requested answer; C++11-portable) | 1.8–2.1 µs (~13×) |

Measured 2026-12-31, g++ 15.2 `-O2`, 2 threads, n = 10 000, 3 repeats; all
four produce strict alternation. Full reasoning (why FooBar2 is ~13× slower —
the per-handoff mutex acquisition, not `notify_all`) is in the file header and
in `notes.md` (Theory: "LeetCode 1115").

## Compiling

The file has **no `main()`** — it is a submission-style artifact, not a
program. Two of the four classes need C++20 (`std::binary_semaphore`,
`std::atomic::wait/notify`), while the repo's ament packages target C++17,
so this file is compiled outside the colcon build:

```bash
# syntax check (the whole file must parse):
g++ -std=c++20 -O2 -pthread -fsyntax-only lc1115.cpp
```

To reproduce the timings, write a small harness (two `std::thread`s calling
`foo`/`bar` with a printing callback, n iterations, wall-clock timing) and
link it against the class you want to measure — the header comment of each
class states its measured cost so you can compare.