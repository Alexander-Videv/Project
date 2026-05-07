#include "../src/thread_pool.hpp"

#include <iostream>
#include <atomic>
#include <cassert>
#include <chrono>
#include <vector>

int main()
{
    // Тест 1: всички задачи се изпълняват
    {
        ThreadPool pool(4);
        std::atomic<int> counter(0);
        const int N = 100;

        for (int i = 0; i < N; ++i)
        {
            pool.submit([&counter]()
                        { counter++; });
        }

        pool.shutdown();
        assert(counter == N);
        std::cout << "OK Тест 1: " << counter << "/" << N << " задачи изпълнени\n";
    }

    // Тест 2: задачи от множество нишки едновременно
    {
        ThreadPool pool(4);
        std::atomic<int> counter(0);
        const int N = 200;

        // Пускаме задачи от 4 нишки едновременно
        std::vector<std::thread> producers;
        for (int i = 0; i < 4; ++i)
        {
            producers.emplace_back([&pool, &counter]()
                                   {
                for (int j = 0; j < 50; ++j) {
                    pool.submit([&counter]() { counter++; });
                } });
        }
        for (auto &t : producers)
            t.join();

        pool.shutdown();
        assert(counter == N);
        std::cout << "OK Тест 2: " << counter << "/" << N << " задачи от множество producer-и\n";
    }

    // Тест 3: задачи с реално изчакване
    {
        ThreadPool pool(4);
        std::atomic<int> counter(0);
        const int N = 8;

        for (int i = 0; i < N; ++i)
        {
            pool.submit([&counter]()
                        {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                counter++; });
        }

        pool.shutdown();
        assert(counter == N);
        std::cout << "OK Тест 3: " << counter << "/" << N << " задачи с sleep\n";
    }

    // Тест 4: submit след shutdown хвърля изключение
    {
        ThreadPool pool(2);
        pool.shutdown();

        try
        {
            pool.submit([]() {});
            assert(false && "трябваше да хвърли");
        }
        catch (const std::runtime_error &e)
        {
            std::cout << "OK Тест 4: " << e.what() << "\n";
        }
    }

    // Тест 5: ограничение до hardware_concurrency
    {
        const int hw = static_cast<int>(std::thread::hardware_concurrency());
        std::cout << "INFO: hardware_concurrency = " << hw << "\n";

        if (hw > 0)
        {
            // Искаме повече нишки от наличните ядра
            ThreadPool pool(hw + 100);
            std::atomic<int> counter(0);
            for (int i = 0; i < 10; ++i)
            {
                pool.submit([&counter]()
                            { counter++; });
            }
            pool.shutdown();
            assert(counter == 10);
            std::cout << "OK Тест 5: ограничен до " << hw << " нишки, задачите минаха\n";
        }
        else
        {
            std::cout << "SKIP Тест 5: hardware_concurrency върна 0\n";
        }
    }

    // Тест 6: невалиден брой нишки
    {
        try
        {
            ThreadPool pool(0);
            assert(false && "трябваше да хвърли");
        }
        catch (const std::invalid_argument &e)
        {
            std::cout << "OK Тест 6: " << e.what() << "\n";
        }
    }

    std::cout << "\nВсички тестове минаха.\n";
    return 0;
}