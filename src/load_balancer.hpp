#pragma once

#include "reactor.hpp"
#include "payload.hpp"

#include <string>
#include <vector>
#include <atomic>
#include <mutex>

enum class Algorithm
{
    ROUND_ROBIN,
    LEAST_CONN,
    WEIGHTED
};

struct BackendInfo
{
    std::string host;
    int port;
    int weight;                    // за Weighted RR
    std::atomic<int> active_conns; // за Least-Connections

    BackendInfo(const std::string &host, int port, int weight);

    BackendInfo(const BackendInfo &) = delete;
    BackendInfo &operator=(const BackendInfo &) = delete;
};

class LoadBalancer
{
public:
    LoadBalancer(int port, Algorithm algorithm, int num_threads = 4);
    ~LoadBalancer();

    void addBackend(const std::string &host, int port, int weight = 1);

    void start();
    void stop();

private:
    // Reactor handlers
    void onNewConnection(int listen_fd);
    void onWrite(int client_fd);

    BackendInfo &pickBackend();
    BackendInfo &roundRobin();
    BackendInfo &leastConnections();
    BackendInfo &weightedRoundRobin();

    std::string forwardToBackend(BackendInfo &backend, const Payload &payload);

    int createListenSocket();

    int port;
    int listen_fd;
    Algorithm algorithm;
    Reactor reactor;
    std::vector<std::unique_ptr<BackendInfo>> backends;
    std::mutex backends_mutex;
    std::atomic<bool> running;

    std::unordered_map<int, std::string> recv_buffers;
    std::mutex recv_buffers_mutex;

    // Round-Robin / Weighted state
    std::atomic<int> rr_index;
};
