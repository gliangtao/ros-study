// The user's submission, verbatim except for the missing <deque> include.
#include <mutex>
#include <deque>   // <-- user's snippet omitted this; deque<int> needs it

class HitCounter {
    std::mutex mtx_;
    std::deque<int> dq_;
public:
    HitCounter() {
    }

    void hit(int timestamp) {
        std::lock_guard<std::mutex> lock(mtx_);
        dq_.push_back(timestamp);
    }

    int getHits(int timestamp) {
        timestamp -= 300;
        std::lock_guard<std::mutex> lock(mtx_);
        while (!dq_.empty() && (dq_.front() <= timestamp)) {
            dq_.pop_front();
        }
        return dq_.size();
    }
};
