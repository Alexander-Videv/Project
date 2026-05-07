#include "payload.hpp"

#include <stdexcept>
#include <chrono>
#include <sstream>

Payload::Payload(const std::string &client_id, const std::string &message)
    : client_id(client_id), timestamp(current_time_ms()), message(message)
{
}

std::string Payload::serialize() const
{
    validate();
    return client_id + "|" + std::to_string(timestamp) + "|" + message + "\n";
}

Payload Payload::deserialize(const std::string &raw)
{
    // Премахваме trailing '\n' ако има
    std::string line = raw;
    if (!line.empty() && line.back() == '\n')
    {
        line.pop_back();
    }

    const size_t first = line.find('|');
    const size_t second = line.find('|', first + 1);

    if (first == std::string::npos || second == std::string::npos)
    {
        throw std::invalid_argument(
            "Payload::deserialize: невалиден формат: '" + line + "'");
    }

    Payload p;
    p.client_id = line.substr(0, first);
    p.timestamp = std::stoll(line.substr(first + 1, second - first - 1));
    p.message = line.substr(second + 1);

    p.validate();
    return p;
}

std::string Payload::to_string() const
{
    return "[" + client_id + " @ " + std::to_string(timestamp) + "] " + message;
}

int64_t Payload::current_time_ms()
{
    return time(nullptr);
}

void Payload::validate() const
{
    if (client_id.empty())
    {
        throw std::invalid_argument("Payload: client_id не може да е празен");
    }
    if (client_id.find('|') != std::string::npos)
    {
        throw std::invalid_argument("Payload: client_id съдържа забранен символ '|'");
    }
    if (message.find('|') != std::string::npos)
    {
        throw std::invalid_argument("Payload: message съдържа забранен символ '|'");
    }
}