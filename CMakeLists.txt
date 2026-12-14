cmake_minimum_required(VERSION 3.20)
project(games_site C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(server src/main.cpp)

add_library(sqlite3_lib STATIC third_party/sqlite/sqlite3.c)
target_include_directories(sqlite3_lib PUBLIC third_party/sqlite)

add_library(argon2_lib STATIC
    third_party/argon2/src/argon2.c
    third_party/argon2/src/core.c
    third_party/argon2/src/encoding.c
    third_party/argon2/src/thread.c
    third_party/argon2/src/ref.c
    third_party/argon2/src/blake2/blake2b.c)
target_include_directories(argon2_lib PUBLIC third_party/argon2/include PRIVATE third_party/argon2/src)

add_library(games_core STATIC src/tictactoe.cpp src/game_catalog.cpp src/protocol.cpp src/room.cpp src/room_manager.cpp src/user_store.cpp src/password_hasher.cpp src/account_service.cpp)
target_include_directories(games_core PUBLIC src)
target_link_libraries(games_core PUBLIC sqlite3_lib argon2_lib)
target_link_libraries(server PRIVATE games_core)

target_include_directories(games_core PUBLIC third_party/json/include)

target_include_directories(server PRIVATE
    third_party/Crow/include
    third_party/asio/asio/include
    third_party/json/include)

target_compile_definitions(server PRIVATE
    ASIO_STANDALONE
    _WIN32_WINNT=0x0A00)

if(MSVC)
    target_compile_options(server PRIVATE /utf-8 /bigobj)
endif()

if(WIN32)
    target_link_libraries(server PRIVATE ws2_32 mswsock)
endif()

add_subdirectory(third_party/Catch2)

add_executable(tests tests/tictactoe_tests.cpp 
        tests/protocol_tests.cpp tests/room_tests.cpp tests/room_manager_tests.cpp tests/user_store_tests.cpp tests/password_hasher_tests.cpp tests/account_service_tests.cpp)

target_link_libraries(tests PRIVATE games_core Catch2::Catch2WithMain)