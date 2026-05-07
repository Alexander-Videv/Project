#pragma once

#include <string>
#include <atomic>

class BackendServer
{
public:
    BackendServer(int port, int server_id);
    ~BackendServer();

    void start();
    void stop();

private:
    void handleClient(int client_fd);
    std::string processMessage(const std::string &raw) const;

    int port;
    int server_id;
    int listen_fd;
    std::atomic<bool> running;
};