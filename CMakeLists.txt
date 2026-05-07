cmake_minimum_required(VERSION 3.16)
project(LoadBalancer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra -O2)

# ---- OUTPUT директории ----
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# ---- Core library ----
add_library(lb_core
    src/payload.cpp
    src/backend_server.cpp
    src/thread_pool.cpp
    src/reactor.cpp
    src/load_balancer.cpp
    src/client.cpp
)

target_include_directories(lb_core PUBLIC src)
target_link_libraries(lb_core PUBLIC pthread)

# ---- Applications ----
add_executable(backend_app backend/main_backend.cpp)
target_link_libraries(backend_app PRIVATE lb_core)

add_executable(lb_app lb/main_lb.cpp)
target_link_libraries(lb_app PRIVATE lb_core)

add_executable(client_app client/main_client.cpp)
target_link_libraries(client_app PRIVATE lb_core)

add_executable(timed_client_app client/main_client_timer.cpp)
target_link_libraries(timed_client_app PRIVATE lb_core)

# ---- Tests ----
enable_testing()

add_executable(test_backend tests/test_backend.cpp)
add_executable(test_thread_pool tests/test_thread_pool.cpp)
add_executable(test_reactor tests/test_reactor.cpp)
add_executable(test_load_balancer tests/test_load_balancer.cpp)

foreach(test_target
    test_backend
    test_thread_pool
    test_reactor
    test_load_balancer)

    target_link_libraries(${test_target} PRIVATE lb_core)
    add_test(NAME ${test_target} COMMAND ${test_target})
endforeach()