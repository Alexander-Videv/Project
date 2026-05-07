#include "load_balancer.hpp"

#include <iostream>
#include <stdexcept>
#include <cstring>

#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>

BackendInfo::BackendInfo(const std::string &host, int port, int weight)
    : host(host), port(port), weight(weight), active_conns(0)
{
}

LoadBalancer::LoadBalancer(int port, Algorithm algorithm, int num_threads)
    : port(port), listen_fd(-1), algorithm(algorithm), reactor(num_threads), rr_index(0)
{
}

LoadBalancer::~LoadBalancer()
{
    stop();
}

void LoadBalancer::addBackend(const std::string &host, int port, int weight)
{
    if (weight <= 0)
    {
        throw std::invalid_argument("addBackend: weight трябва да е > 0");
    }

    std::lock_guard<std::mutex> lock(backends_mutex);
    backends.push_back(std::make_unique<BackendInfo>(host, port, weight));

    std::cout << "[LB] Backend добавен: " << host << ":" << port
              << " (weight=" << weight << ")\n";
}

void LoadBalancer::start()
{
    if (backends.empty())
    {
        throw std::runtime_error("LoadBalancer: няма регистрирани backends");
    }

    rr_index = 0;
    running = true;

    listen_fd = createListenSocket();

    reactor.setListenFd(listen_fd);

    reactor.addHandler(listen_fd, [this](int fd)
                       { onNewConnection(fd); }, true);

    std::cout << "[LB] Стартиран на порт " << port << " с "
              << backends.size() << " backend(s)\n";

    reactor.run();
}

void LoadBalancer::stop()
{
    if (!running.exchange(false))
        return;

    if (listen_fd >= 0)
    {
        reactor.removeHandler(listen_fd);
        shutdown(listen_fd, SHUT_RDWR);
        close(listen_fd);
        listen_fd = -1;
    }

    reactor.stop();

    std::cout << "[LB] Спрян.\n";
}

int LoadBalancer::createListenSocket()
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
    {
        throw std::runtime_error("socket() failed: " + std::string(strerror(errno)));
    }

    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        close(fd);
        throw std::runtime_error("bind() failed: " + std::string(strerror(errno)));
    }

    if (listen(fd, SOMAXCONN) < 0)
    {
        close(fd);
        throw std::runtime_error("listen() failed: " + std::string(strerror(errno)));
    }

    return fd;
}

void LoadBalancer::onNewConnection(int listening_fd)
{
    if (listen_fd < 0)
        return;

    sockaddr_in client_addr{};
    socklen_t client_len = sizeof(client_addr);

    int client_fd = accept(listening_fd,
                           reinterpret_cast<sockaddr *>(&client_addr),
                           &client_len);
    if (client_fd < 0)
    {
        if (errno != EINVAL && errno != EBADF)
        {
            std::cerr << "[LB] accept() error: " << strerror(errno) << "\n";
        }
        return;
    }

    std::cout << "[LB] Нова връзка от "
              << inet_ntoa(client_addr.sin_addr) << "\n";

    int flags = fcntl(client_fd, F_GETFL, 0);
    fcntl(client_fd, F_SETFL, flags | O_NONBLOCK);

    {
        std::lock_guard<std::mutex> lock(recv_buffers_mutex);
        recv_buffers[client_fd] = "";
    }

    reactor.addHandler(client_fd, [this](int fd)
                       { onWrite(fd); });
}

void LoadBalancer::onWrite(int client_fd)
{
    while (true)
    {
        char buf[4096];
        ssize_t n = recv(client_fd, buf, sizeof(buf) - 1, 0);

        if (n <= 0)
        {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;

            // Реална грешка

            reactor.removeHandler(client_fd);
            {
                std::lock_guard<std::mutex> lock(recv_buffers_mutex);
                recv_buffers.erase(client_fd);
            }
            close(client_fd);
            return;
        }

        {
            std::lock_guard<std::mutex> lock(recv_buffers_mutex);
            recv_buffers[client_fd].append(buf, n);
        }
    }

    while (true)
    {
        std::string line;
        {
            std::lock_guard<std::mutex> lock(recv_buffers_mutex);
            auto &buffer = recv_buffers[client_fd];
            auto pos = buffer.find('\n');
            if (pos == std::string::npos)
                break;
            line = buffer.substr(0, pos + 1);
            buffer.erase(0, pos + 1);
        }

        try
        {
            Payload payload = Payload::deserialize(line);
            BackendInfo &backend = pickBackend();
            std::string response = forwardToBackend(backend, payload);

            std::cout << "[LB] " << payload.client_id
                      << " -> backend " << backend.host << ":" << backend.port
                      << " | \"" << payload.message << "\""
                      << " -> \"" << response << "\"\n";

            send(client_fd, response.c_str(), response.size(), 0);
        }
        catch (const std::exception &e)
        {
            std::cerr << "[LB] Грешка при обработка: " << e.what() << "\n";
            const std::string err = "ERROR: " + std::string(e.what());
            send(client_fd, err.c_str(), err.size(), 0);
        }
    }

    reactor.rearmHandler(client_fd);
}

std::string LoadBalancer::forwardToBackend(BackendInfo &backend,
                                           const Payload &payload)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
    {
        throw std::runtime_error("socket() към backend failed: " +
                                 std::string(strerror(errno)));
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(backend.port);
    inet_pton(AF_INET, backend.host.c_str(), &addr.sin_addr);

    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        close(fd);
        throw std::runtime_error("connect() към " + backend.host + ":" +
                                 std::to_string(backend.port) + " failed: " +
                                 std::string(strerror(errno)));
    }

    backend.active_conns++;

    std::string serialized = payload.serialize();
    send(fd, serialized.c_str(), serialized.size(), 0);

    char buf[4096];
    std::string response;

    while (true)
    {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);

        if (n < 0)
        {
            if (errno == EINTR)
                continue;

            close(fd);
            backend.active_conns--;
            throw std::runtime_error("recv() failed");
        }

        if (n == 0)
        {
            break;
        }

        response.append(buf, n);

        if (response.find('\n') != std::string::npos)
            break;
    }

    close(fd);

    backend.active_conns--;

    if (!response.empty() && response.back() == '\n')
        response.pop_back();

    return response;
}

BackendInfo &LoadBalancer::pickBackend()
{
    std::lock_guard<std::mutex> lock(backends_mutex);

    if (backends.empty())
    {
        throw std::runtime_error("pickBackend: няма налични backends");
    }

    switch (algorithm)
    {
    case Algorithm::ROUND_ROBIN:
        return roundRobin();
    case Algorithm::LEAST_CONN:
        return leastConnections();
    case Algorithm::WEIGHTED:
        return weightedRoundRobin();
    }

    return roundRobin(); // fallback
}

BackendInfo &LoadBalancer::roundRobin()
{
    int idx = rr_index.fetch_add(1) % static_cast<int>(backends.size());
    return *backends[idx];
}

BackendInfo &LoadBalancer::leastConnections()
{
    int best_idx = 0;
    int best_conn = backends[0]->active_conns.load();

    for (int i = 1; i < static_cast<int>(backends.size()); ++i)
    {
        int conns = backends[i]->active_conns.load();
        if (conns < best_conn)
        {
            best_conn = conns;
            best_idx = i;
        }
    }

    return *backends[best_idx];
}

// ------------------------------------------------------------------ //
//  weightedRoundRobin
//
//  Строи виртуален списък според тежестите и върти индекс в него:
//  backends = {A(w=3), B(w=1), C(w=2)}
//  списък    = {A, A, A, B, C, C}
// ------------------------------------------------------------------ //
BackendInfo &LoadBalancer::weightedRoundRobin()
{
    std::vector<int> slots;
    for (int i = 0; i < static_cast<int>(backends.size()); ++i)
    {
        for (int w = 0; w < backends[i]->weight; ++w)
        {
            slots.push_back(i);
        }
    }

    int idx = rr_index.fetch_add(1) % static_cast<int>(slots.size());
    return *backends[slots[idx]];
}