#pragma once

#include <thread>
#include <vector>
#include <deque>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <atomic>

class ThreadPool
{
public:
    explicit ThreadPool(int num_threads);
    ~ThreadPool();

    void submit(std::function<void()> task);
    void shutdown();

private:
    void workerLoop();

    std::vector<std::thread> workers;
    std::deque<std::function<void()>> queue;
    std::mutex queue_mutex;
    std::condition_variable cv;
    std::atomic<bool> stopped;
};