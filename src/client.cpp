#include "client.hpp"

#include <iostream>
#include <stdexcept>
#include <cstring>

#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <chrono>

Client::Client(const std::string &client_id,
               const std::string &host,
               int port)
    : client_id(client_id), host(host), port(port), sock_fd(-1)
{
}

Client::~Client()
{
    disconnect();
}

void Client::connect()
{
    if (sock_fd >= 0)
    {
        throw std::runtime_error("Client: вече е свързан");
    }

    sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0)
    {
        throw std::runtime_error("socket() failed: " +
                                 std::string(strerror(errno)));
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0)
    {
        close(sock_fd);
        sock_fd = -1;
        throw std::runtime_error("Невалиден адрес: " + host);
    }

    if (::connect(sock_fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        close(sock_fd);
        sock_fd = -1;
        throw std::runtime_error("connect() към " + host + ":" +
                                 std::to_string(port) + " failed: " +
                                 std::string(strerror(errno)));
    }

    std::cout << "[" << client_id << "] Свързан към "
              << host << ":" << port << "\n";
}

std::string Client::send(const std::string &message)
{
    if (sock_fd < 0)
    {
        throw std::runtime_error("Client: не е свързан");
    }

    Payload p(client_id, message);
    std::string wire = p.serialize();

    ssize_t sent = ::send(sock_fd, wire.c_str(), wire.size(), 0);
    if (sent < 0)
    {
        throw std::runtime_error("send() failed: " +
                                 std::string(strerror(errno)));
    }

    char buf[4096];
    ssize_t n = recv(sock_fd, buf, sizeof(buf) - 1, 0);
    if (n < 0)
    {
        throw std::runtime_error("recv() failed: " +
                                 std::string(strerror(errno)));
    }
    if (n == 0)
    {
        throw std::runtime_error("Сървърът затвори връзката");
    }

    std::string response(buf, n);

    std::cout << "[" << client_id << "] \""
              << message << "\" -> \"" << response << "\"\n";

    return response;
}

void Client::disconnect()
{
    if (sock_fd < 0)
        return;

    close(sock_fd);
    sock_fd = -1;

    std::cout << "[" << client_id << "] Disconnected\n";
}