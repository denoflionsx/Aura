# paraLLEl-GS spike: replays port GS captures through paraLLEl-GS (third_party/parallel-gs, LGPLv3+).
# Standalone project for now:
#   cmake -S tools/pgs_replay -B build/pgs-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake_minimum_required(VERSION 3.18)
project(pgs_replay LANGUAGES CXX C)
set(CMAKE_CXX_STANDARD 17)
set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/parallel-gs parallel-gs EXCLUDE_FROM_ALL)
add_executable(pgs_replay pgs_replay.cpp)
target_link_libraries(pgs_replay PRIVATE parallel-gs)
if (WIN32)
    target_link_options(pgs_replay PRIVATE -static)
endif()
