# ---------------------------------------------------------------------------
#  Cityscape -- a city building game in C++ with OpenGL 3.3 Core.
#
#  Windows : cmake -B build -G "Visual Studio 17 2022" -A x64
#            then open build/Cityscape.sln
#  macOS   : cmake -B build -G Xcode          (or -G "Unix Makefiles")
#  Linux   : cmake -B build && cmake --build build -j
#
#  SDL2 is the only third-party dependency. If it is not already installed
#  CMake downloads and builds it, so a fresh clone needs nothing but CMake
#  and a compiler.
# ---------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.16)

project(Cityscape
    VERSION     0.1.0
    DESCRIPTION "City building game -- procedural meshes, no imported art"
    LANGUAGES   CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Put the executable somewhere predictable on every generator, including the
# multi-config ones (Visual Studio, Xcode) that otherwise add a Debug/ level.
foreach(cfg "" _DEBUG _RELEASE _RELWITHDEBINFO _MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY${cfg} "${CMAKE_BINARY_DIR}/bin")
endforeach()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(CITYSCAPE_HEADLESS "Build the offscreen EGL renderer used for screenshot tests" OFF)

# ---------------------------------------------------------------------------
#  SDL2
# ---------------------------------------------------------------------------
find_package(SDL2 QUIET)

if(NOT SDL2_FOUND)
    message(STATUS "SDL2 not found locally -- fetching and building it")
    include(FetchContent)
    set(SDL_SHARED ON  CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    set(SDL_TEST   OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL2
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        SDL2
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(SDL2)
endif()

# ---------------------------------------------------------------------------
#  Sources
# ---------------------------------------------------------------------------
file(GLOB_RECURSE CITYSCAPE_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_SOURCE_DIR}/cpp/src/*.cpp")
file(GLOB_RECURSE CITYSCAPE_HEADERS CONFIGURE_DEPENDS
     "${CMAKE_SOURCE_DIR}/cpp/src/*.h")

# The offscreen backend is Linux-only and off by default.
if(NOT CITYSCAPE_HEADLESS)
    list(FILTER CITYSCAPE_SOURCES EXCLUDE REGEX "platform/platform_headless\\.cpp$")
endif()

add_executable(cityscape ${CITYSCAPE_SOURCES} ${CITYSCAPE_HEADERS})

target_include_directories(cityscape PRIVATE "${CMAKE_SOURCE_DIR}/cpp/src")

# Mirror the source tree in the IDE so Visual Studio and Xcode show real folders.
source_group(TREE "${CMAKE_SOURCE_DIR}/cpp/src"
             PREFIX "src"
             FILES ${CITYSCAPE_SOURCES} ${CITYSCAPE_HEADERS})

if(TARGET SDL2::SDL2)
    target_link_libraries(cityscape PRIVATE SDL2::SDL2)
elseif(TARGET SDL2)
    target_link_libraries(cityscape PRIVATE SDL2)
else()
    target_include_directories(cityscape PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(cityscape PRIVATE ${SDL2_LIBRARIES})
endif()
if(TARGET SDL2::SDL2main)
    target_link_libraries(cityscape PRIVATE SDL2::SDL2main)
endif()

# Moving things are worked out on every core.
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
target_link_libraries(cityscape PRIVATE Threads::Threads)

if(CITYSCAPE_HEADLESS)
    target_compile_definitions(cityscape PRIVATE CITYSCAPE_HEADLESS=1)
    target_link_libraries(cityscape PRIVATE ${CMAKE_DL_LIBS})
endif()

# GL entry points are resolved at runtime, so no GL library is linked here.
# Only the platform's own window-system libraries are needed.
if(APPLE)
    target_link_libraries(cityscape PRIVATE "-framework OpenGL")
elseif(UNIX)
    target_link_libraries(cityscape PRIVATE ${CMAKE_DL_LIBS})
endif()

if(MSVC)
    target_compile_options(cityscape PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(cityscape PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT cityscape)
    # Run from the repo root so relative asset-free resource paths resolve.
    set_target_properties(cityscape PROPERTIES
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
else()
    target_compile_options(cityscape PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# Copy the SDL2 shared library next to the executable on Windows so the game
# runs straight from the IDE without touching PATH.
if(WIN32 AND TARGET SDL2::SDL2)
    add_custom_command(TARGET cityscape POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:cityscape>)
endif()

# Buildings people have added travel with the game.
add_custom_command(TARGET cityscape POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/mods $<TARGET_FILE_DIR:cityscape>/mods)

# So do the bodies of the people in it.
add_custom_command(TARGET cityscape POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/people $<TARGET_FILE_DIR:cityscape>/people)

# And what it needs to film its own trailer.
add_custom_command(TARGET cityscape POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/trailer $<TARGET_FILE_DIR:cityscape>/trailer)

message(STATUS "Cityscape ${PROJECT_VERSION} -- headless=${CITYSCAPE_HEADLESS}")
