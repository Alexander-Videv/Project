#include "reactor.hpp"

#include <iostream>
#include <stdexcept>
#include <cstring>

#include <unistd.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>

static constexpr int MAX_EVENTS = 64;

Reactor::Reactor(int num_threads)
    : epoll_fd(-1), wakeup_fd(-1), running(false), pool(num_threads)
{
    epoll_fd = epoll_create1(0);
    if (epoll_fd < 0)
    {
        throw std::runtime_error("epoll_create1() failed: " +
                                 std::string(strerror(errno)));
    }

    // eventfd — пишем в него за да събудим epoll_wait при stop()
    wakeup_fd = eventfd(0, EFD_NONBLOCK);
    if (wakeup_fd < 0)
    {
        close(epoll_fd);
        throw std::runtime_error("eventfd() failed: " +
                                 std::string(strerror(errno)));
    }

    epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = wakeup_fd;
    epoll_ctl(epoll_fd, EPOLL_CTL_ADD, wakeup_fd, &ev);
}

Reactor::~Reactor()
{
    stop();

    if (epoll_fd >= 0)
    {
        close(epoll_fd);
        epoll_fd = -1;
    }
    if (wakeup_fd >= 0)
    {
        close(wakeup_fd);
        wakeup_fd = -1;
    }

    pool.shutdown();
}

void Reactor::addHandler(int fd, Handler handler, bool isListen)
{
    {
        std::lock_guard<std::mutex> lock(handlers_mutex);
        handlers[fd] = std::move(handler);
    }

    epoll_event ev{};
    ev.data.fd = fd;
    if (isListen)
        ev.events = EPOLLIN;
    else
        ev.events = EPOLLIN | EPOLLONESHOT;

    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &ev) < 0)
    {
        std::lock_guard<std::mutex> lock(handlers_mutex);
        handlers.erase(fd);
        throw std::runtime_error("epoll_ctl(ADD) failed за fd=" +
                                 std::to_string(fd) + ": " +
                                 std::string(strerror(errno)));
    }
}

void Reactor::rearmHandler(int fd)
{
    epoll_event ev{};
    ev.events = EPOLLIN | EPOLLONESHOT;
    ev.data.fd = fd;
    epoll_ctl(epoll_fd, EPOLL_CTL_MOD, fd, &ev);
}

void Reactor::setListenFd(int fd)
{
    listen_fd = fd;
    return;
}

void Reactor::removeHandler(int fd)
{
    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, nullptr);

    std::lock_guard<std::mutex> lock(handlers_mutex);
    handlers.erase(fd);
}

void Reactor::run()
{
    running = true;
    epoll_event events[MAX_EVENTS];

    while (running)
    {
        int n = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);

        if (n < 0)
        {
            if (errno == EINTR)
                continue;

            if (!running)
                break;

            std::cerr << "[Reactor] epoll_wait() error: " << strerror(errno) << "\n";
            break;
        }

        for (int i = 0; i < n; ++i)
        {
            int fd = events[i].data.fd;

            if (fd == listen_fd)
            {
                processEvent(listen_fd);
                continue;
            }

            if (fd == wakeup_fd)
                break;

            pool.submit([this, fd]()
                        { processEvent(fd); });
        }
    }
}

void Reactor::stop()
{
    if (!running.exchange(false))
        return;

    // Събуждаме epoll_wait чрез запис в wakeup_fd
    uint64_t val = 1;
    write(wakeup_fd, &val, sizeof(val));
}

void Reactor::processEvent(int fd)
{
    Handler handler;
    {
        std::lock_guard<std::mutex> lock(handlers_mutex);

        auto it = handlers.find(fd);

        if (it == handlers.end())
            return;

        handler = it->second;
    }

    try
    {
        handler(fd);
    }
    catch (const std::exception &e)
    {
        std::cerr << "[Reactor] Грешка в handler за fd=" << fd
                  << ": " << e.what() << "\n";
    }
}