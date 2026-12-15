cmake_minimum_required(VERSION 3.13.0)

# ==========================================
# PROJECT CONFIGURATION
# ==========================================

# Minimum required variables/pathes
set(APP_NAME              "basic-test") # only set here. Better not change it, then.
message("===========================================================")
message("=== ${APP_NAME} ===")
message("===========================================================")

if (EMSCRIPTEN)
    message("project EMSCRIPTEN")
    project(${APP_NAME} LANGUAGES CXX C)
elseif (WIN32)
    message("project WIN32")
    project(${APP_NAME} LANGUAGES CXX C RC)
else()
    project(${APP_NAME} LANGUAGES CXX C)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (MSVC)
    # this one fixes intellisense
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /std:c++20 /Zc:__cplusplus")
    # set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug>:EditAndContinue>")
endif()

# Enable Hot Reload for MSVC compilers if supported.
if (POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()




add_compile_definitions(_CRT_SECURE_NO_WARNINGS=1)
add_compile_definitions(_UNICODE=1 UNICODE=1) # Windows needs this

# CMake defines NDEBUG for release builds
add_compile_options("$<$<CONFIG:DEBUG>:-DDEBUG>")
add_compile_options("$<$<CONFIG:DEBUG>:-D_DEBUG>")


# DEBUG and _DEBUG preprocessor defines. NDEBUG is set for release mode by CMake.
if( ("${CMAKE_BUILD_TYPE}" STREQUAL "Debug") OR ("${CMAKE_BUILD_TYPE}" STREQUAL "DEBUG"))
    add_compile_definitions(DEBUG=1 _DEBUG=1)
endif()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/lib")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/lib")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/bin")

if (EMSCRIPTEN)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/bin/html")
endif()

# Unicode build (for Windows runtime)
if (MSVC)
    # add_compile_options("/bigobj") add_compile_options -> does not seem to work. Must use CMAKE_CXX_FLAGS
    # add_compile_options("/MP")
    # set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /bigobj") # Increase Number of Sections in .Obj file
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /MP") # multi-processor compiling
endif()


# === App Source ===
file(GLOB APP_SOURCES # cpp files
    "src/*.cpp" "../../client/tdeck/src/basic.cpp"
    )
file(GLOB APP_HEADERS # headers
    "src/*.h" "../../client/tdeck/src/basic.h"
    )

add_executable(${APP_NAME} "${APP_SOURCES}" "${APP_HEADERS}" "${JS_SOURCES}")
# includes
include_directories(AFTER ./src)
include_directories(AFTER "${CMAKE_CURRENT_LIST_DIR}/../../client/tdeck/src")
