#pragma once

#include <string>
#include <cstdint>

// Wire format: client_id|timestamp|message\n
// Символът '|' е забранен в client_id и message
struct Payload
{
    std::string client_id;
    int64_t timestamp; // Unix time в milliseconds
    std::string message;

    Payload(const std::string &client_id, const std::string &message);

    Payload() = default;

    std::string serialize() const;
    static Payload deserialize(const std::string &raw);

    std::string to_string() const;

    static int64_t current_time_ms();

private:
    void validate() const;
};