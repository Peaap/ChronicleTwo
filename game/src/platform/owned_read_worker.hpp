#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace dc2::io::detail {

// No scene, registration or destination pointers cross this boundary.
class ReadWorker {
public:
    using Bytes = std::vector<std::uint8_t>;
    using Task = std::packaged_task<Bytes()>;
    struct Ticket {
        std::shared_ptr<Task> task;
        std::future<Bytes> result;
    };

    ReadWorker() : thread([this] { Run(); }) {}
    ~ReadWorker() {
        {
            const std::lock_guard lock(mutex);
            stopping = true;
        }
        changed.notify_one();
        thread.join();
    }

    template<typename F>
    Ticket Submit(F &&work) {
        auto task = std::make_shared<Task>(std::forward<F>(work));
        auto result = task->get_future();
        {
            const std::lock_guard lock(mutex);
            // The owner holds at most BG_READ_MAX tickets. Drop cancelled work
            // even when a slow in-flight read spans many scene transitions.
            std::erase_if(queue, [](const auto &item) { return item.expired(); });
            queue.emplace_back(task);
        }
        changed.notify_one();
        return {std::move(task), std::move(result)};
    }

private:
    void Run() {
        for (;;) {
            std::shared_ptr<Task> task;
            {
                std::unique_lock lock(mutex);
                changed.wait(lock, [this] { return stopping || !queue.empty(); });
                if (stopping) return;
                task = queue.front().lock();
                queue.pop_front();
            }
            if (task) (*task)(); // packaged_task delivers exceptions to the owner.
        }
    }

    std::mutex mutex;
    std::condition_variable changed;
    std::deque<std::weak_ptr<Task>> queue;
    bool stopping = false;
    std::thread thread;
};

inline ReadWorker &BackgroundReads() {
    static ReadWorker worker;
    return worker;
}
} // namespace dc2::io::detail
