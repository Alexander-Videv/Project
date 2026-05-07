#include "../src/backend_server.hpp"
#include "../src/payload.hpp"

#include <iostream>
#include <thread>
#include <cassert>
#include <cstring>

#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static std::string send_and_receive(int port, const std::string &raw)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        throw std::runtime_error("connect() failed: " + std::string(strerror(errno)));
    }

    send(fd, raw.c_str(), raw.size(), 0);

    char buf[4096];
    ssize_t n = recv(fd, buf, sizeof(buf) - 1, 0);
    buf[n] = '\0';

    close(fd);
    return std::string(buf, n);
}

int main()
{
    const int PORT = 9001;

    BackendServer server(PORT, 1);
    std::thread server_thread([&]()
                              { server.start(); });

    // Тест 1: нормален Payload
    {
        Payload p("client_1", "Hello world!");
        std::string response = send_and_receive(PORT, p.serialize());
        std::cout << "Тест 1 отговор: " << response << "\n";
        assert(response == "From server#1: HELLO WORLD!\n");
        std::cout << "OK Тест 1\n";
    }

    // Тест 2: различен клиент
    {
        Payload p("client_2", "test message");
        std::string response = send_and_receive(PORT, p.serialize());
        std::cout << "Тест 2 отговор: " << response << "\n";
        assert(response == "From server#1: TEST MESSAGE\n");
        std::cout << "OK Тест 2\n";
    }

    // Тест 3: невалиден Payload — сървърът не трябва да се срине
    {
        std::string response = send_and_receive(PORT, "garbage_no_pipes\n");
        std::cout << "Тест 3 отговор: \"" << response << "\"\n";
        assert(response.empty());
        std::cout << "OK Тест 3\n";
    }

    server.stop();
    server_thread.join();

    std::cout << "\nВсички тестове минаха.\n";
    return 0;
}