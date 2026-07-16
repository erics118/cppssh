cmake_minimum_required(VERSION 3.28)

project(cppssh VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSSH REQUIRED IMPORTED_TARGET libssh)

add_library(cppssh-warnings INTERFACE)
target_compile_options(cppssh-warnings INTERFACE -Wall -Wextra -Wpedantic)

add_library(cppssh-lib
    src/cppssh/net.cpp
    src/cppssh/host_key.cpp
    src/cppssh/public_key.cpp
    src/cppssh/channel_streambuf.cpp
    src/cppssh/session.cpp
    src/cppssh/server.cpp
    src/cppssh/connection.cpp
    src/cppssh/event_loop.cpp
)
target_include_directories(cppssh-lib PUBLIC src)
target_link_libraries(cppssh-lib PUBLIC PkgConfig::LIBSSH PRIVATE cppssh-warnings)

include(CTest)
if(BUILD_TESTING)
    find_package(doctest REQUIRED)
    add_executable(cppssh-tests
        tests/main.cpp
        tests/test_auth.cpp
        tests/test_disconnect.cpp
        tests/test_error.cpp
        tests/test_host_key.cpp
        tests/test_io.cpp
        tests/test_net.cpp
        tests/test_public_key.cpp
        tests/test_session.cpp
        tests/test_task.cpp
        tests/test_rendezvous.cpp
    )
    target_link_libraries(cppssh-tests PRIVATE
        cppssh-lib
        cppssh-warnings
        PkgConfig::LIBSSH
        doctest::doctest
    )
    include(doctest)
    doctest_discover_tests(cppssh-tests)
endif()

add_executable(cppssh-echo examples/echo_server.cpp)
target_link_libraries(cppssh-echo PRIVATE cppssh-lib cppssh-warnings)

add_executable(cppssh-kv examples/kv_server.cpp)
target_link_libraries(cppssh-kv PRIVATE cppssh-lib cppssh-warnings)

add_executable(cppssh-pipe examples/pipe_server.cpp)
target_link_libraries(cppssh-pipe PRIVATE cppssh-lib cppssh-warnings)
