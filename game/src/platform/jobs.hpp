#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <future>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace dc2::jobs {

// Unlike a packaged_task future, this joins even on early return or exception.
// Declare after all borrowed inputs. get() also reports worker exceptions.
class Job {
    std::future<void> done;
public:
    Job() = default;
    explicit Job(std::future<void> result) : done(std::move(result)) {}
    Job(Job &&) noexcept = default;
    Job &operator=(Job other) noexcept {
        std::swap(done, other.done);
        return *this;
    }
    ~Job() { if (valid()) done.wait(); }
    bool valid() const { return done.valid(); }
    void get() { done.get(); }
};

class Pool {
    using Task = std::packaged_task<void()>;
    inline static thread_local Pool *current = nullptr;
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Task> queue;
    bool stopping = false;
    std::vector<std::thread> threads;
    const bool coordinator;

    void Run() {
        current = this;
        for (;;) {
            Task task;
            {
                std::unique_lock lock(mutex);
                ready.wait(lock, [&] { return stopping || !queue.empty(); });
                if (queue.empty()) break;
                task = std::move(queue.front());
                queue.pop_front();
            }
            task();
        }
        current = nullptr;
    }
public:
    explicit Pool(unsigned count, bool producer = false) : coordinator(producer) {
        threads.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            try {
                threads.emplace_back([this] { Run(); });
            } catch (const std::system_error &) {
                break; // Fewer available threads, including a fully inline fallback.
            } catch (...) {
                Stop();
                throw;
            }
        }
    }
    ~Pool() { Stop(); }
    size_t Size() const { return threads.size(); }

    template<class Work>
    Job Submit(Work &&work) {
        Task task(std::forward<Work>(work));
        auto result = task.get_future();
        // Only a coordinator can fan out to compute workers. Nested jobs on
        // a saturated pool must never wait for a worker that cannot run.
        if (Size() && (!current || (current->coordinator && !coordinator))) {
            std::unique_lock lock(mutex);
            if (!stopping && queue.size() < 4 * Size()) {
                queue.push_back(std::move(task));
                lock.unlock();
                ready.notify_one();
                return Job(std::move(result));
            }
        }
        task();
        return Job(std::move(result));
    }

    template<class Work>
    void ParallelFor(size_t count, Work &&work) {
        if (!count) return;
        if (count == 1 || !Size() || (current && !current->coordinator)) {
            for (size_t i = 0; i < count; ++i) work(i);
            return;
        }
        std::atomic<size_t> next{0};
        auto consume = [&] {
            for (;;) {
                const auto i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= count) return;
                work(i);
            }
        };
        std::vector<Job> pending;
        const auto helpers = std::min(count - 1, Size());
        pending.reserve(helpers);
        for (size_t i = 0; i < helpers && next.load(std::memory_order_relaxed) < count; ++i)
            pending.push_back(Submit(consume));
        consume();
        for (auto &job : pending) job.get();
    }
private:
    void Stop() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        ready.notify_all();
        for (auto &thread : threads) thread.join();
    }
};

inline unsigned WorkerCount() {
    const auto *env = std::getenv("DC2_JOB_WORKERS");
    if (env && env[0] >= '0' && env[0] <= '7' && !env[1]) return unsigned(env[0] - '0');
    return std::clamp(std::thread::hardware_concurrency(), 1u, 8u) - 1;
}

inline Pool &Compute() {
    static Pool pool(WorkerCount());
    return pool;
}

inline Pool &LookAhead() {
    // Construct compute first so it outlives the last coordinator batch.
    static Pool pool(Compute().Size() ? 1 : 0, true);
    return pool;
}
} // namespace dc2::jobs
