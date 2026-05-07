#pragma once

#include "thread_pool.hpp"

#include <unordered_map>
#include <mutex>
#include <atomic>

class Reactor
{
public:
    using Handler = std::function<void(int fd)>;

    explicit Reactor(int num_threads);
    ~Reactor();

    void addHandler(int fd, Handler handler, bool isListen = false);
    void removeHandler(int fd);
    void rearmHandler(int fd);

    void setListenFd(int fd);

    void run(); // блокиращ event loop
    void stop();

private:
    void processEvent(int fd);

    int epoll_fd;
    int wakeup_fd;
    int listen_fd;
    std::atomic<bool> running;
    ThreadPool pool;
    std::unordered_map<int, Handler> handlers;
    std::mutex handlers_mutex;
};