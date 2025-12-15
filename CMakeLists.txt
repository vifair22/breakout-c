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
    src/palette.c
)

if (WIN32)
    target_sources(break-out PRIVATE resources/break-out.rc)
endif()

target_compile_definitions(break-out PRIVATE $<$<CONFIG:Debug>:DEBUG>)
target_link_libraries(break-out PRIVATE SDL2::SDL2 SDL2::SDL2main CURL::libcurl)

# Link libm explicitly on Linux to satisfy lroundf and similar symbols; other
# platforms already get these from their C runtime.
if (UNIX AND NOT APPLE)
    target_link_libraries(break-out PRIVATE m)
endif()

if (WIN32)
    target_link_libraries(break-out PRIVATE psapi)
endif()
