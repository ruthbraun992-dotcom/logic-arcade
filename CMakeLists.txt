cmake_minimum_required(VERSION 3.20)
project(games_site CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(server src/main.cpp)

target_include_directories(server PRIVATE
    third_party/Crow/include
    third_party/asio/asio/include)

target_compile_definitions(server PRIVATE
    ASIO_STANDALONE
    _WIN32_WINNT=0x0A00)

if(MSVC)
    target_compile_options(server PRIVATE /utf-8 /bigobj)
endif()

if(WIN32)
    target_link_libraries(server PRIVATE ws2_32 mswsock)
endif()