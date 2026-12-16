#pragma once

#include "dream/runtime/fenv.h"
#include <condition_variable>
#include <future>
#include <mutex>
#include <thread>
#include <utility>

namespace dream::render {

// A single producer schedules one job and consumes its future before reusing
// any shared inputs or scheduling the next job. Starting is lazy. Shutdown
// joins even if the caller is unwinding with one outstanding job.
template<class Result>
class RenderWorker {
public:
    ~RenderWorker() {
        if (!thread_.joinable()) return;
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
        }
        wake_.notify_one();
        thread_.join();
    }
    bool start() {
        if (thread_.joinable()) return true;
        if (unavailable_) return false;
        try {
            thread_ = std::thread([this] {
                for (;;) {
                    std::unique_lock lock(mutex_);
                    wake_.wait(lock, [this] { return task_.valid() || stop_; });
                    if (!task_.valid()) return;
                    auto job = std::move(task_);
                    lock.unlock();
                    job();
                }
            });
            return true;
        } catch (const std::system_error&) {
            unavailable_ = true;
            return false;
        }
    }
    template<class F>
    std::future<Result> schedule(F fn) {
        // Match the calling thread's SH-4 rounding and denormal settings.
        std::packaged_task<Result()> job([mode = fenv::current(), fn = std::move(fn)]() mutable {
            fenv::apply(mode);
            return fn();
        });
        auto result = job.get_future();
        {
            std::lock_guard lock(mutex_);
            task_ = std::move(job);
        }
        wake_.notify_one();
        return result;
    }

private:
    std::mutex mutex_;
    std::condition_variable wake_;
    std::packaged_task<Result()> task_;
    std::thread thread_;
    bool stop_ = false, unavailable_ = false;
};

}  // namespace dream::render
