# WHIP publisher with libdatachannel: cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
cmake_minimum_required(VERSION 3.20)
project(cookbook_whip CXX C)
set(CMAKE_CXX_STANDARD 23)
include(FetchContent)
set(NO_WEBSOCKET ON CACHE BOOL "")
set(NO_EXAMPLES ON CACHE BOOL "")
set(NO_TESTS ON CACHE BOOL "")
FetchContent_Declare(libdatachannel GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
                     GIT_TAG v0.25.0 GIT_SHALLOW ON GIT_SUBMODULES_RECURSE ON)
FetchContent_MakeAvailable(libdatachannel)
add_executable(whip whip.cpp)
target_link_libraries(whip PRIVATE LibDataChannel::LibDataChannelStatic)
