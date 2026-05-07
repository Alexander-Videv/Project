#include "../src/backend_server.hpp"

#include <iostream>
#include <stdexcept>

static BackendServer *g_server = nullptr;

int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        std::cerr << "Usage: " << argv[0] << " <port> <server_id>\n";
        std::cerr << "Example: " << argv[0] << " 9001 1\n";
        return 1;
    }

    int port, server_id;
    try
    {
        port = std::stoi(argv[1]);
        server_id = std::stoi(argv[2]);
    }
    catch (const std::exception &)
    {
        std::cerr << "Грешка: port и server_id трябва да са цели числа\n";
        return 1;
    }

    if (port < 1 || port > 65535)
    {
        std::cerr << "Грешка: port трябва да е между 1 и 65535\n";
        return 1;
    }

    try
    {
        BackendServer server(port, server_id);
        g_server = &server;
        server.start();
    }
    catch (const std::exception &e)
    {
        std::cerr << "[Backend] Грешка: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
