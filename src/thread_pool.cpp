#include "thread_pool.hpp"

#include <iostream>
#include <stdexcept>

ThreadPool::ThreadPool(int num_threads)
    : stopped(false)
{
    if (num_threads <= 0)
    {
        throw std::invalid_argument("ThreadPool: брой нишки трябва да е > 0");
    }

    const int max_threads = static_cast<int>(std::thread::hardware_concurrency());
    if (max_threads > 0 && num_threads > max_threads)
    {
        std::cerr << "[ThreadPool] Предупреждение: поискани " << num_threads
                  << " нишки, но машината има " << max_threads
                  << " логически ядра. Ограничаване до " << max_threads << ".\n";
        num_threads = max_threads;
    }

    workers.reserve(num_threads);
    for (int i = 0; i < num_threads; ++i)
    {
        workers.emplace_back(&ThreadPool::workerLoop, this);
    }
}

ThreadPool::~ThreadPool()
{
    shutdown();
}

void ThreadPool::submit(std::function<void()> task)
{
    {
        std::lock_guard<std::mutex> lock(queue_mutex);
        if (stopped)
        {
            throw std::runtime_error("ThreadPool: submit след shutdown");
        }
        queue.push_back(std::move(task));
    }
    cv.notify_one();
}

void ThreadPool::shutdown()
{
    {
        std::lock_guard<std::mutex> lock(queue_mutex);
        if (stopped)
            return;
        stopped = true;
    }
    cv.notify_all();

    for (auto &worker : workers)
    {
        if (worker.joinable())
            worker.join();
    }
    workers.clear();
}

void ThreadPool::workerLoop()
{
    while (true)
    {
        std::function<void()> task;

        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            cv.wait(lock, [this]
                    { return stopped || !queue.empty(); });

            if (stopped && queue.empty())
                return;

            task = std::move(queue.front());
            queue.pop_front();
        }

        try
        {
            task();
        }
        catch (const std::exception &e)
        {
            std::cerr << "[ThreadPool] Грешка в задача: " << e.what() << "\n";
        }
        catch (...)
        {
            std::cerr << "[ThreadPool] Непозната грешка в задача\n";
        }
    }
}