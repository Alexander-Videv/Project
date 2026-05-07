#pragma once

#include "payload.hpp"

#include <string>

class Client
{
public:
    Client(const std::string &client_id,
           const std::string &host,
           int port);
    ~Client();

    void connect();
    std::string send(const std::string &message);
    void disconnect();

private:
    std::string client_id;
    std::string host;
    int port;
    int sock_fd;
};