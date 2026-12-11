#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace optprice {

/// Lightweight C++17 fixed-size thread pool built on std::thread.
class ThreadPool {
public:
    explicit ThreadPool(std::size_t num_threads = 0) {
        const std::size_t count = (num_threads == 0)
                                      ? std::max<std::size_t>(1, std::thread::hardware_concurrency())
                                      : num_threads;
        workers_.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            workers_.emplace_back([this]() { worker_loop(); });
        }
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : workers_) {
            if (t.joinable()) {
                t.join();
            }
        }
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    [[nodiscard]] std::size_t thread_count() const noexcept { return workers_.size(); }

    /// Enqueues a callable task and returns a std::future for its result.
    template <typename F, typename... Args>
    auto submit(F&& f, Args&&... args)
        -> std::future<std::invoke_result_t<F, Args...>> {
        using ReturnType = std::invoke_result_t<F, Args...>;

        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...));
        std::future<ReturnType> result = task->get_future();

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stop_) {
                throw std::runtime_error("Cannot submit to stopped ThreadPool");
            }
            tasks_.emplace([task]() { (*task)(); });
        }
        cv_.notify_one();
        return result;
    }

    /// Executes `task_count` indexed tasks across the pool and waits for completion.
    template <typename Fn>
    void parallel_for(std::size_t task_count, Fn&& fn) {
        if (task_count == 0) {
            return;
        }
        if (task_count == 1 || workers_.size() <= 1) {
            for (std::size_t i = 0; i < task_count; ++i) {
                fn(i);
            }
            return;
        }

        std::vector<std::future<void>> futures;
        futures.reserve(task_count);
        for (std::size_t i = 0; i < task_count; ++i) {
            futures.push_back(submit([&fn, i]() { fn(i); }));
        }
        for (auto& fut : futures) {
            fut.get();
        }
    }

private:
    void worker_loop() {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this]() { return stop_ || !tasks_.empty(); });
                if (stop_ && tasks_.empty()) {
                    return;
                }
                task = std::move(tasks_.front());
                tasks_.pop();
            }
            task();
        }
    }

    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_{false};
};

}  // namespace optprice
