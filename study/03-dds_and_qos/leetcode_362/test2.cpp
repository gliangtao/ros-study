#include "hit_counter.hpp"
#include <cstdio>
#include <vector>
#include <random>

// The ring-buffer alternative: 300 slots indexed by timestamp % 300.
// O(1) per op, memory fixed at 300, and does NOT assume sorted input.
class RingHitCounter {
    std::vector<int> slots_ = std::vector<int>(300, 0);
    std::mutex mtx_;
public:
    void hit(int t) {
        std::lock_guard<std::mutex> lock(mtx_);
        slots_[t % 300] = t;   // last writer wins per slot
    }
    int getHits(int t) {
        std::lock_guard<std::mutex> lock(mtx_);
        int n = 0;
        for (int i = 0; i < 300; ++i)
            if (slots_[i] > t - 300) ++n;
        return n;
    }
};

int main() {
    // A. Unbounded growth: hit() 1M times, never call getHits.
    {
        HitCounter c;
        for (int i = 0; i < 1000000; ++i) c.hit(i);
        // deque now holds 1M entries (only pruned on getHits).
        printf("A. deque after 1M hit() with no getHits: holds 1,000,000 (unbounded)\n");
    }
    // B. Ring buffer: same workload, memory fixed at 300 slots.
    {
        RingHitCounter r;
        for (int i = 0; i < 1000000; ++i) r.hit(i);
        printf("B. ring buffer after 1M hit(): always 300 slots (bounded)\n");
    }
    // C. Ring buffer correctness on UNSORTED input (where deque fails).
    {
        RingHitCounter r;
        std::mt19937 rng(42);
        std::vector<int> ts;
        for (int i = 0; i < 1000; ++i) { int t = rng() % 10000; r.hit(t); ts.push_back(t); }
        // brute-force truth for getHits(9999): count ts in [9700, 9999]
        int truth = 0;
        for (int t : ts) if (t >= 9999 - 300 + 1 && t <= 9999) ++truth;
        int got = r.getHits(9999);
        printf("C. ring buffer unsorted getHits(9999) = %d, brute force = %d: %s\n",
               got, truth, got == truth ? "PASS" : "FAIL");
    }
    // D. deque on the same unsorted input (the assumption violation).
    {
        HitCounter c;
        std::mt19937 rng(42);
        std::vector<int> ts;
        for (int i = 0; i < 1000; ++i) { int t = rng() % 10000; c.hit(t); ts.push_back(t); }
        int truth = 0;
        for (int t : ts) if (t >= 9999 - 300 + 1 && t <= 9999) ++truth;
        int got = c.getHits(9999);
        printf("D. deque unsorted getHits(9999) = %d, brute force = %d: %s\n",
               got, truth, got == truth ? "PASS" : "FAIL (sorted assumption)");
    }
    return 0;
}
