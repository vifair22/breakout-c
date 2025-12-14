cmake_minimum_required(VERSION 3.20)

project(break-out C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(SDL2 CONFIG REQUIRED)

if (WIN32)
    find_package(CURL CONFIG REQUIRED)
else()
    find_package(CURL REQUIRED)
endif()

add_executable(break-out
    src/main.c
    src/render.c
    src/draw.c
    src/perf.c
    src/highscores.c
    src/game.c
    src/ui.c
    src/audio.c
    src/score_sync.c
    src/score_service.c
)

target_link_libraries(break-out PRIVATE SDL2::SDL2 SDL2::SDL2main CURL::libcurl)

if (WIN32)
    target_link_libraries(break-out PRIVATE psapi)
endif()
