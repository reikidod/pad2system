cmake_minimum_required(VERSION 3.24)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PAD2SYSTEM_VERSION LIMIT_COUNT 1)
if(NOT PAD2SYSTEM_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "VERSION must contain MAJOR.MINOR.PATCH.")
endif()

project(Pad2System VERSION ${PAD2SYSTEM_VERSION} LANGUAGES C CXX RC)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Pad2System currently supports Windows x64 with the MSVC toolchain only.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Only 64-bit Windows builds are supported.")
endif()

# Use the icon committed to the repository as the single source of truth for
# the executable, taskbar, shortcuts and installer.
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app_icon.ico"
    "${CMAKE_CURRENT_BINARY_DIR}/app_icon.ico"
    COPYONLY
)

configure_file(src/pad2steam.rc "${CMAKE_CURRENT_BINARY_DIR}/pad2steam.rc" @ONLY)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

# Static SDL2 keeps the release folder free from SDL runtime DLLs.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_FORCE_STATIC_VCRT ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-2.30.11
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(SDL2)

FetchContent_Declare(
    dearimgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.8
    GIT_SHALLOW TRUE
)
FetchContent_GetProperties(dearimgui)
if(NOT dearimgui_POPULATED)
    FetchContent_Populate(dearimgui)
endif()

# ViGEmClient is retired upstream. Keep the exact SDK version fixed and
# compile its static client source into this application.
FetchContent_Declare(
    vigemclient
    GIT_REPOSITORY https://github.com/nefarius/ViGEmClient.git
    GIT_TAG v1.16.18.0
    GIT_SHALLOW TRUE
)
FetchContent_GetProperties(vigemclient)
if(NOT vigemclient_POPULATED)
    FetchContent_Populate(vigemclient)
endif()

add_library(imgui STATIC
    ${dearimgui_SOURCE_DIR}/imgui.cpp
    ${dearimgui_SOURCE_DIR}/imgui_draw.cpp
    ${dearimgui_SOURCE_DIR}/imgui_tables.cpp
    ${dearimgui_SOURCE_DIR}/imgui_widgets.cpp
    ${dearimgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${dearimgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)
target_include_directories(imgui PUBLIC
    ${dearimgui_SOURCE_DIR}
    ${dearimgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC SDL2::SDL2-static)

add_library(vigemclient STATIC
    ${vigemclient_SOURCE_DIR}/src/ViGEmClient.cpp
)
target_include_directories(vigemclient PUBLIC
    ${vigemclient_SOURCE_DIR}/include
)
target_link_libraries(vigemclient PUBLIC setupapi)

add_executable(Pad2System WIN32
    src/main.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/pad2steam.rc
)

target_compile_definitions(Pad2System PRIVATE SDL_MAIN_HANDLED PAD2SYSTEM_VERSION="${PROJECT_VERSION}")
target_compile_options(Pad2System PRIVATE /utf-8 /W4 /permissive-)
target_include_directories(Pad2System PRIVATE
    src
    ${dearimgui_SOURCE_DIR}
    ${dearimgui_SOURCE_DIR}/backends
    ${vigemclient_SOURCE_DIR}/include
)
target_link_libraries(Pad2System PRIVATE
    imgui
    SDL2::SDL2-static
    vigemclient
    bcrypt
    bluetoothapis
    shell32
    shlwapi
    urlmon
    winmm
    setupapi
    cfgmgr32
    ole32
    advapi32
    user32
    gdi32
    comctl32
    version
    winhttp
)

# main.cpp deliberately uses the standard C main() entry point.
target_link_options(Pad2System PRIVATE /ENTRY:mainCRTStartup)
set_target_properties(Pad2System PROPERTIES
    OUTPUT_NAME "Pad2System"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/out"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/out"
)


include(CTest)
if(BUILD_TESTING)
    add_executable(Pad2SystemCoreTests tests/core_tests.cpp)
    target_compile_definitions(Pad2SystemCoreTests PRIVATE SDL_MAIN_HANDLED)
    target_include_directories(Pad2SystemCoreTests PRIVATE src ${vigemclient_SOURCE_DIR}/include)
    target_compile_options(Pad2SystemCoreTests PRIVATE /utf-8 /W4 /permissive-)
    target_link_libraries(Pad2SystemCoreTests PRIVATE SDL2::SDL2-static bcrypt winhttp urlmon)
    add_test(NAME Pad2SystemCoreTests COMMAND Pad2SystemCoreTests)
endif()
