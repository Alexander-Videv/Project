#include "../src/client.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <chrono>

int main()
{
    int SEND_COUNT = 100000;

    time_t start = time(nullptr);

    Client c("client-3", "127.0.0.1", 9000);
    c.connect();
    for (size_t i = 0; i < SEND_COUNT; i++)
    {
        c.send("Message" + std::to_string(i + 1));
    }
    c.disconnect();

    time_t end = time(nullptr);

    std::cout << "[Time] Time taken to send " << SEND_COUNT << " per client is :\n"
              << end - start << std::endl;
}
