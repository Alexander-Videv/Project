#include "backend_server.hpp"
#include "payload.hpp"

#include <iostream>
#include <stdexcept>
#include <cstring>

#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

BackendServer::BackendServer(int port, int server_id)
    : port(port), server_id(server_id), listen_fd(-1), running(false)
{
}

BackendServer::~BackendServer()
{
    stop();
}

void BackendServer::start()
{
    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0)
    {
        throw std::runtime_error("socket() failed: " + std::string(strerror(errno)));
    }

    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(listen_fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        throw std::runtime_error("bind() failed: " + std::string(strerror(errno)));
    }

    if (listen(listen_fd, 1) < 0)
    {
        throw std::runtime_error("listen() failed: " + std::string(strerror(errno)));
    }

    running = true;
    std::cout << "[Backend " << server_id << "] Слуша на порт " << port << "\n";

    // Блокиращ цикъл — приема само LB
    while (running)
    {
        sockaddr_in lb_addr{};
        socklen_t lb_len = sizeof(lb_addr);

        int client_fd = accept(listen_fd,
                               reinterpret_cast<sockaddr *>(&lb_addr),
                               &lb_len);
        if (client_fd < 0)
        {
            if (running)
            {
                std::cerr << "[Backend " << server_id << "] accept() error: "
                          << strerror(errno) << "\n";
            }
            break;
        }

        handleClient(client_fd);
    }
}

void BackendServer::stop()
{
    if (!running.exchange(false))
        return;

    if (listen_fd >= 0)
    {
        shutdown(listen_fd, SHUT_RDWR);
        close(listen_fd);
        listen_fd = -1;
    }

    std::cout << "[Backend " << server_id << "] Спрян.\n";
}

void BackendServer::handleClient(int client_fd)
{
    char buf[4096];
    ssize_t n = recv(client_fd, buf, sizeof(buf) - 1, 0);

    if (n <= 0)
    {
        if (n < 0)
        {
            std::cerr << "[Backend " << server_id << "] recv() error: "
                      << strerror(errno) << "\n";
        }
        close(client_fd);
        return;
    }

    buf[n] = '\0';

    try
    {
        Payload p = Payload::deserialize(std::string(buf, n));
        std::string response = processMessage(p.message);

        std::cout << "[Backend " << server_id << "] "
                  << p.client_id << " -> " << p.message
                  << " => " << response;

        send(client_fd, response.c_str(), response.size(), 0);
    }
    catch (const std::invalid_argument &e)
    {
        std::cerr << "[Backend " << server_id << "] Невалиден Payload: "
                  << e.what() << "\n";
    }

    close(client_fd);
}

std::string BackendServer::processMessage(const std::string &msg) const
{
    std::string upper;

    for (char i : msg)
    {
        upper += toupper(i);
    }

    return "From server#" + std::to_string(server_id) + ": " + upper + '\n';
}