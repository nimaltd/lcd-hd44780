cmake_minimum_required(VERSION 3.16)

# For a CMake project that does not use libnima. In your CMakeLists.txt:
#
#   add_subdirectory(osal)
#   add_subdirectory(lcd-hd44780)
#   target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::clcd)
#
# INTERFACE on purpose, the same kind of target libnima writes: clcd.c is
# compiled as part of your own target, so it finds main.h and the HAL with your
# include paths and defines. The host tests are a project of their own, in test/.

add_library(clcd_lib INTERFACE)
add_library(nimaltd::clcd ALIAS clcd_lib)

target_sources(clcd_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/clcd.c)
target_include_directories(clcd_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(clcd_lib INTERFACE c_std_11)

# clcd locks through osal. Add it to the build as well, with
# add_subdirectory(osal), before or after this one.
target_link_libraries(clcd_lib INTERFACE nimaltd::osal)
