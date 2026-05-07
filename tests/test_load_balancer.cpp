#include "../src/load_balancer.hpp"
#include "../src/backend_server.hpp"
#include "../src/payload.hpp"

#include <iostream>
#include <cassert>
#include <thread>
#include <chrono>
#include <future>
#include <vector>
#include <map>
#include <cstring>

#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static std::string sendRequest(int lb_port,
                               const std::string &client_id,
                               const std::string &message)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(lb_port);
    inet_pton(AF_INET, "0.0.0.0", &addr.sin_addr);

    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        throw std::runtime_error("connect() към LB failed: " +
                                 std::string(strerror(errno)));
    }

    Payload p(client_id, message);
    std::string wire = p.serialize();

    send(fd, wire.c_str(), wire.size(), 0);

    char buf[4096];
    ssize_t n = recv(fd, buf, sizeof(buf) - 1, 0);

    close(fd);

    if (n <= 0)
        return "";
    return std::string(buf, n);
}

static int extractServerId(const std::string &response)
{
    auto pos = response.find("server#");
    if (pos == std::string::npos)
        return -1;
    return std::stoi(response.substr(pos + 7));
}

//  Fixture — стартира 3 backends и един LB с proper синхронизация
struct TestFixture
{
    static constexpr int BACKEND_PORT_1 = 9101;
    static constexpr int BACKEND_PORT_2 = 9102;
    static constexpr int BACKEND_PORT_3 = 9103;
    static constexpr int LB_PORT = 9100;

    BackendServer b1{BACKEND_PORT_1, 1};
    BackendServer b2{BACKEND_PORT_2, 2};
    BackendServer b3{BACKEND_PORT_3, 3};

    std::thread t1, t2, t3, tlb;
    std::unique_ptr<LoadBalancer> lb;

    void start(Algorithm algo, int w1 = 1, int w2 = 1, int w3 = 1)
    {
        // Стартираме backends и изчакваме потвърждение
        std::promise<void> p1, p2, p3;
        auto f1 = p1.get_future();
        auto f2 = p2.get_future();
        auto f3 = p3.get_future();

        t1 = std::thread([this, &p1]()
                         {
            p1.set_value();
            b1.start(); });
        t2 = std::thread([this, &p2]()
                         {
            p2.set_value();
            b2.start(); });
        t3 = std::thread([this, &p3]()
                         {
            p3.set_value();
            b3.start(); });

        f1.wait();
        f2.wait();
        f3.wait();
        // Малко допълнително изчакване за bind()/listen()
        std::this_thread::sleep_for(std::chrono::milliseconds(50));

        // Стартираме LB и изчакваме потвърждение
        lb = std::make_unique<LoadBalancer>(LB_PORT, algo, 12);
        lb->addBackend("127.0.0.1", BACKEND_PORT_1, w1);
        lb->addBackend("127.0.0.1", BACKEND_PORT_2, w2);
        lb->addBackend("127.0.0.1", BACKEND_PORT_3, w3);

        std::promise<void> plb;
        auto flb = plb.get_future();

        tlb = std::thread([this, &plb]()
                          {
            plb.set_value();
            lb->start(); });

        flb.wait();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    void stop()
    {
        lb->stop();
        if (tlb.joinable())
            tlb.join();

        b1.stop();
        b2.stop();
        b3.stop();
        if (t1.joinable())
            t1.join();
        if (t2.joinable())
            t2.join();
        if (t3.joinable())
            t3.join();
    }

    ~TestFixture()
    {
        stop();
    };
};

//  Тест 1: Round-Robin — заявките се разпределят циклично
static void testRoundRobin()
{
    std::cout << "\n--- Тест 1: Round-Robin ---\n";

    TestFixture f;
    f.start(Algorithm::ROUND_ROBIN);

    std::vector<int> order;
    for (int i = 0; i < 6; ++i)
    {
        std::string resp = sendRequest(TestFixture::LB_PORT,
                                       "client_1", "hello");

        int id = extractServerId(resp);
        order.push_back(id);
        std::cout << "  Заявка " << i + 1 << " -> server#" << id << "\n";
    }

    // При 3 backends и 6 заявки всеки трябва да получи точно 2
    std::map<int, int> counts;
    for (int id : order)
        counts[id]++;
    assert(counts[1] == 2);
    assert(counts[2] == 2);
    assert(counts[3] == 2);

    // Редът трябва да е 1,2,3,1,2,3
    assert(order == std::vector<int>({1, 2, 3, 1, 2, 3}));

    std::cout << "OK Тест 1: Round-Robin\n";

    f.stop();
}

//  Тест 2: Least-Connections — заявките отиват при backend с най-малко конекции
static void testLeastConnections()
{
    std::cout << "\n--- Тест 2: Least-Connections ---\n";

    TestFixture f;
    f.start(Algorithm::LEAST_CONN);

    // При 0 активни конекции на всички, първите 3 ще се разпределят по 1
    std::map<int, int> counts;
    for (int i = 0; i < 9; ++i)
    {
        std::string resp = sendRequest(TestFixture::LB_PORT,
                                       "client_1", "hello");
        int id = extractServerId(resp);
        counts[id]++;
        std::cout << "  Заявка " << i + 1 << " -> server#" << id << "\n";
    }

    // Всеки backend трябва да получи поне 1 заявка
    assert(counts[1] >= 1);
    assert(counts[2] >= 1);
    assert(counts[3] >= 1);

    std::cout << "OK Тест 2: Least-Connections\n";
    f.stop();
}

//  Тест 3: Weighted RR — backend с по-голяма тежест получава повече заявки
static void testWeightedRoundRobin()
{
    std::cout << "\n--- Тест 3: Weighted Round-Robin (w=1,2,3) ---\n";

    TestFixture f;
    // Backend 1: w=1, Backend 2: w=2, Backend 3: w=3
    f.start(Algorithm::WEIGHTED, 1, 2, 3);

    // 12 заявки -> очакваме 2x server#1, 4x server#2, 6x server#3
    std::map<int, int> counts;
    for (int i = 0; i < 12; ++i)
    {
        std::string resp = sendRequest(TestFixture::LB_PORT,
                                       "client_1", "hello");
        int id = extractServerId(resp);
        counts[id]++;
        std::cout << "  Заявка " << i + 1 << " -> server#" << id << "\n";
    }

    assert(counts[1] == 2);
    assert(counts[2] == 4);
    assert(counts[3] == 6);

    std::cout << "OK Тест 3: Weighted Round-Robin\n";
    f.stop();
}

//  Тест 4: Съдържанието на отговора е правилно (toupper + prefix)
static void testResponseContent()
{
    std::cout << "\n--- Тест 4: Съдържание на отговора ---\n";

    TestFixture f;
    f.start(Algorithm::ROUND_ROBIN);

    std::string resp = sendRequest(TestFixture::LB_PORT,
                                   "client_1", "Hello world!");
    std::cout << "  Отговор: " << resp << "\n";

    // Трябва да съдържа HELLO WORLD! (toupper)
    assert(resp.find("HELLO WORLD!") != std::string::npos);
    // Трябва да започва с "From server#"
    assert(resp.find("From server#") == 0);

    std::cout << "OK Тест 4: Съдържание на отговора\n";
    f.stop();
}

//  Тест 5: Множество клиенти едновременно
static void testConcurrentClients()
{
    std::cout << "\n--- Тест 5: Множество клиенти едновременно ---\n";

    TestFixture f;
    f.start(Algorithm::ROUND_ROBIN);

    const int NUM_CLIENTS = 9;
    std::vector<std::thread> clients;
    std::vector<std::string> responses(NUM_CLIENTS);

    for (int i = 0; i < NUM_CLIENTS; ++i)
    {
        clients.emplace_back([&, i]()
                             { responses[i] = sendRequest(TestFixture::LB_PORT,
                                                          "client_" + std::to_string(i),
                                                          "msg_" + std::to_string(i)); });
    }
    for (auto &t : clients)
        t.join();

    int ok = 0;
    for (int i = 0; i < NUM_CLIENTS; ++i)
    {
        if (!responses[i].empty())
        {
            std::cout << "  client_" << i << " -> " << responses[i] << "\n";
            ok++;
        }
    }

    assert(ok == NUM_CLIENTS);

    f.stop();
    std::cout << "OK Тест 5: " << ok << "/" << NUM_CLIENTS
              << " клиента отговорени\n";
    f.stop();
}

int main()
{
    testRoundRobin();
    testLeastConnections();
    testWeightedRoundRobin();
    testResponseContent();
    testConcurrentClients();

    std::cout << "\nВсички тестове минаха.\n";
    return 0;
}
