#include "../src/reactor.hpp"

#include <iostream>
#include <atomic>
#include <cassert>
#include <thread>
#include <cstring>

#include <unistd.h>

int main()
{
    // Тест 1: handler се вика при данни в pipe
    {
        int pipefd[2];
        assert(pipe(pipefd) == 0); // pipefd[0] = read, pipefd[1] = write

        Reactor reactor(2);
        std::atomic<bool> handled(false);

        reactor.addHandler(pipefd[0], [&](int fd)
                           {
            char buf[64];
            ssize_t n = read(fd, buf, sizeof(buf));
            if (n > 0) {
                buf[n] = '\0';
                std::cout << "  Получено: " << buf << "\n";
                handled = true;
            } });

        // Стартираме reactor в отделна нишка
        std::thread reactor_thread([&]()
                                   { reactor.run(); });

        // Пишем в pipe — трябва да събуди handler-а
        const char *msg = "hello reactor";
        write(pipefd[1], msg, strlen(msg));

        sleep(1);

        reactor.stop();
        reactor_thread.join();

        close(pipefd[0]);
        close(pipefd[1]);

        assert(handled);
        std::cout << "OK Тест 1: handler извикан при данни в pipe\n";
    }

    // Тест 2: множество fd-та — всеки получава своя handler
    {
        int pipe1[2], pipe2[2];
        assert(pipe(pipe1) == 0);
        assert(pipe(pipe2) == 0);

        Reactor reactor(2);
        std::atomic<int> counter(0);

        reactor.addHandler(pipe1[0], [&](int fd)
                           {
            char buf[64];
            if (read(fd, buf, sizeof(buf)) > 0) counter++; });

        reactor.addHandler(pipe2[0], [&](int fd)
                           {
            char buf[64];
            if (read(fd, buf, sizeof(buf)) > 0) counter++; });

        std::thread reactor_thread([&]()
                                   { reactor.run(); });

        write(pipe1[1], "a", 1);
        write(pipe2[1], "b", 1);

        sleep(1);

        reactor.stop();
        reactor_thread.join();

        close(pipe1[0]);
        close(pipe1[1]);
        close(pipe2[0]);
        close(pipe2[1]);

        assert(counter == 2);
        std::cout << "OK Тест 2: " << counter << "/2 handler-а извикани\n";
    }

    // Тест 3: removeHandler — handler не се вика след премахване
    {
        int pipefd[2];
        assert(pipe(pipefd) == 0);

        Reactor reactor(2);
        std::atomic<bool> handled(false);

        reactor.addHandler(pipefd[0], [&](int fd)
                           {
            char buf[64];
            read(fd, buf, sizeof(buf));
            handled = true; });

        reactor.removeHandler(pipefd[0]);

        std::thread reactor_thread([&]()
                                   { reactor.run(); });

        write(pipefd[1], "test", 4);

        sleep(1);

        reactor.stop();
        reactor_thread.join();

        close(pipefd[0]);
        close(pipefd[1]);

        assert(!handled);
        std::cout << "OK Тест 3: handler не се вика след removeHandler\n";
    }

    std::cout << "\nВсички тестове минаха.\n";
    return 0;
}
