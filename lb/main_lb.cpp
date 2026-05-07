#include "../src/load_balancer.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

static LoadBalancer *g_lb = nullptr;

static void printUsage(const char *prog)
{
    std::cerr << "Usage: " << prog
              << " <port> <algorithm> <backend1_host:port:weight> ... [num_threads] (defaults is 4) \n\n";
    std::cerr << "  algorithm: round_robin | least_conn | weighted\n\n";
    std::cerr << "Example:\n";
    std::cerr << "  " << prog
              << " 9000 round_robin "
              << "127.0.0.1:9001:1 127.0.0.1:9002:1 127.0.0.1:9003:1\n";
    std::cerr << "  " << prog
              << " 9000 weighted "
              << "127.0.0.1:9001:1 127.0.0.1:9002:2 127.0.0.1:9003:3\n";
}

static Algorithm parseAlgorithm(const std::string &str)
{
    if (str == "round_robin")
        return Algorithm::ROUND_ROBIN;
    if (str == "least_conn")
        return Algorithm::LEAST_CONN;
    if (str == "weighted")
        return Algorithm::WEIGHTED;
    throw std::invalid_argument("Непознат алгоритъм: " + str);
}

// Парсва "host:port:weight" или "host:port" (weight=1 по подразбиране)
static std::tuple<std::string, int, int> parseBackend(const std::string &str)
{
    auto first = str.find(':');
    if (first == std::string::npos)
    {
        throw std::invalid_argument("Невалиден backend формат: " + str);
    }

    auto second = str.find(':', first + 1);

    std::string host = str.substr(0, first);
    int port = std::stoi(str.substr(first + 1,
                                    second == std::string::npos
                                        ? std::string::npos
                                        : second - first - 1));
    int weight = (second == std::string::npos)
                     ? 1
                     : std::stoi(str.substr(second + 1));

    if (port < 1 || port > 65535)
    {
        throw std::invalid_argument("Невалиден порт: " + std::to_string(port));
    }
    if (weight <= 0)
    {
        throw std::invalid_argument("Weight трябва да е > 0");
    }

    return {host, port, weight};
}

// Usage: ./lb <port> <algorithm> <host:port:weight> [<host:port:weight> ...] [num_threads]
int main(int argc, char *argv[])
{
    if (argc < 4)
    {
        printUsage(argv[0]);
        return 1;
    }

    int lb_port;
    try
    {
        lb_port = std::stoi(argv[1]);
    }
    catch (const std::exception &)
    {
        std::cerr << "Грешка: port трябва да е цяло число\n";
        return 1;
    }

    Algorithm algo;
    try
    {
        algo = parseAlgorithm(argv[2]);
    }
    catch (const std::invalid_argument &e)
    {
        std::cerr << "Грешка: " << e.what() << "\n";
        printUsage(argv[0]);
        return 1;
    }

    int num_threads;
    try
    {
        num_threads = std::stoi(argv[argc - 1]);
    }
    catch (const std::exception &e)
    {
        num_threads = 4;
    }

    try
    {
        LoadBalancer lb(lb_port, algo, num_threads);
        g_lb = &lb;

        for (int i = 3; i < argc - 1; ++i)
        {
            auto [host, port, weight] = parseBackend(argv[i]);
            lb.addBackend(host, port, weight);
        }

        lb.start();
    }
    catch (const std::exception &e)
    {
        std::cerr << "[LB] Грешка: " << e.what() << "\n";
        return 1;
    }

    return 0;
}