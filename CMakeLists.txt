cmake_minimum_required(VERSION 3.16)
project(nexus60 LANGUAGES CXX)

add_library(nexus60 INTERFACE)
target_include_directories(nexus60 INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(nexus60 INTERFACE cxx_std_17)

enable_testing()
add_executable(test60 test60.cpp)
target_link_libraries(test60 PRIVATE nexus60)
add_test(NAME nexus60_tests COMMAND test60)
