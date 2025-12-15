cmake_minimum_required(VERSION 3.20)

project(break-out C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(SDL2 CONFIG REQUIRED)

if (WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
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
    src/banned_words.c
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
target_link_libraries(break-out PRIVATE SDL2::SDL2-static SDL2::SDL2main CURL::libcurl)

if (WIN32)
    # Keep console in Debug, hide it for other configs.
    target_link_options(break-out PRIVATE
        $<$<CONFIG:Debug>:/SUBSYSTEM:CONSOLE>
        $<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS>
    )
endif()

if (APPLE)
    # Build a bundle in non-Debug configs to avoid launching a terminal and embed the app icon.
    set_target_properties(break-out PROPERTIES
        MACOSX_BUNDLE $<$<NOT:$<CONFIG:Debug>>:ON>
        MACOSX_BUNDLE_ICON_FILE $<$<NOT:$<CONFIG:Debug>>:break-out.icns>
    )
    target_sources(break-out PRIVATE
        $<$<NOT:$<CONFIG:Debug>>:${CMAKE_SOURCE_DIR}/assets/macos/break-out.icns>
    )
    set_source_files_properties(${CMAKE_SOURCE_DIR}/assets/macos/break-out.icns
        PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
endif()

# Link libm explicitly on Linux to satisfy lroundf and similar symbols; other
# platforms already get these from their C runtime.
if (UNIX AND NOT APPLE)
    target_link_libraries(break-out PRIVATE m)
endif()

if (WIN32)
    target_link_libraries(break-out PRIVATE psapi bcrypt)
endif()
