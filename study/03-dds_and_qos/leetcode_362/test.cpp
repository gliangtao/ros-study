#include "hit_counter.hpp"
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>

int main() {
    // 1. Official LeetCode example
    {
        HitCounter c;
        c.hit(1); c.hit(2); c.hit(3);
        assert(c.getHits(300) == 3);
        assert(c.getHits(301) == 2);   // window [2,301]: hit@1 expired
        assert(c.getHits(302) == 1);   // window [3,302]: hit@2 expired
    }
    printf("official example: PASS\n");

    // 2. Monotonic stress: N hits at 1..N, getHits(N) must be 300 (capped)
    {
        HitCounter c;
        const int N = 100000;
        for (int t = 1; t <= N; ++t) c.hit(t);
        int got = c.getHits(N);
        printf("monotonic stress getHits(%d) = %d (expect 300): %s\n",
               N, got, got == 300 ? "PASS" : "FAIL");
    }

    // 3. Window boundary: hits exactly at t-300 and t-299
    {
        HitCounter c;
        c.hit(100);    // should be EXPIRED at getHits(400): 400-300=100, <=100 pops it
        c.hit(101);    // should be ALIVE at getHits(400): 101 > 100
        int got = c.getHits(400);
        printf("boundary getHits(400) after hit@100,101 = %d (expect 1): %s\n",
               got, got == 1 ? "PASS" : "FAIL");
    }

    // 4. Out-of-order timestamps: does the front-pop invariant break?
    {
        HitCounter c;
        c.hit(500); c.hit(100); c.hit(300);   // NOT sorted
        int got = c.getHits(500);
        // deque order: [500,100,300]; front=500 > 200 -> nothing pops -> returns 3
        // true window [201,500] contains 300 and 500 -> should be 2
        printf("out-of-order getHits(500) = %d (true answer 2): %s\n",
               got, got == 2 ? "PASS" : "FAIL (assumption violated)");
    }

    // 5. Concurrent hit() from 4 threads: total hits preserved?
    {
        HitCounter c;
        const int T = 4, per = 25000;
        std::vector<std::thread> ts;
        for (int t = 0; t < T; ++t)
            ts.emplace_back([&c, per]{ for (int i = 0; i < per; ++i) c.hit(i % 1000); });
        for (auto& th : ts) th.join();
        int got = c.getHits(999);   // window [699,999]
        printf("concurrent 4x%d hits, getHits(999) = %d (expect <=1000): %s\n",
               per, got, got <= 1000 ? "PASS (no corruption)" : "FAIL");
    }
    return 0;
}
