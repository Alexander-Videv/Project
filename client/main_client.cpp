#include "../src/client.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

static void printUsage(const char *prog)
{
    std::cerr << "Usage: " << prog
              << " <client_id> <lb_host> <lb_port> <message> [count]\n\n";
    std::cerr << "Example:\n";
    std::cerr << "  " << prog << " client_1 127.0.0.1 9000 \"Hello world!\"\n";
}

// Usage: ./client <client_id> <lb_host> <lb_port> <message> [count]
int main(int argc, char *argv[])
{
    int COUNT = 100;

    if (argc == 6)
        COUNT = std::stoi(argv[argc - 1]);

    if (argc < 5)
    {
        printUsage(argv[0]);
        return 1;
    }

    std::string client_id = argv[1];
    std::string lb_host = argv[2];
    int lb_port;
    std::string message = argv[4];

    try
    {
        lb_port = std::stoi(argv[3]);
    }
    catch (const std::exception &)
    {
        std::cerr << "Грешка: lb_port трябва да е цяло число\n";
        return 1;
    }

    if (lb_port < 1 || lb_port > 65535)
    {
        std::cerr << "Грешка: lb_port трябва да е между 1 и 65535\n";
        return 1;
    }

    if (client_id.empty() || message.empty())
    {
        std::cerr << "Грешка: client_id и message не могат да са празни\n";
        return 1;
    }

    try
    {
        Client client(client_id, lb_host, lb_port);
        client.connect();

        for (size_t i = 0; i < COUNT; i++)
        {
            client.send(message + " - " + std::to_string(i + 1));
        }

        client.disconnect();
    }
    catch (const std::exception &e)
    {
        std::cerr << "[" << client_id << "] Грешка: " << e.what() << "\n";
        return 1;
    }

    return 0;
}