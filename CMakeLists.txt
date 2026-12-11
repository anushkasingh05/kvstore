cmake_minimum_required(VERSION 3.14)
project(kvstore VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

find_package(Threads REQUIRED)

# Core library target (everything except main.cpp)
add_library(kvstore_lib
    src/KVStore.cpp
    src/ThreadPool.cpp
    src/Socket.cpp
    src/CommandHandler.cpp
    src/Server.cpp
)

target_include_directories(kvstore_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(kvstore_lib
    PUBLIC
        Threads::Threads
)

target_compile_options(kvstore_lib
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

# Server executable
add_executable(kvstore_server
    src/main.cpp
)

target_link_libraries(kvstore_server
    PRIVATE
        kvstore_lib
)

target_compile_options(kvstore_server
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

# Unit tests with GoogleTest via FetchContent
include(CTest)
if(BUILD_TESTING)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    )
    # Prevent overriding the parent project's compiler/linker settings on Windows
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(kvstore_tests
        tests/test_kvstore.cpp
        tests/test_command_handler.cpp
        tests/test_thread_pool.cpp
    )

    target_link_libraries(kvstore_tests
        PRIVATE
            kvstore_lib
            GTest::gtest_main
    )

    target_compile_options(kvstore_tests
        PRIVATE
            -Wall
            -Wextra
            -Wpedantic
    )

    include(GoogleTest)
    gtest_discover_tests(kvstore_tests)
endif()
