# The host tests, a CMake project of their own: python test/run_tests.py builds
# and runs them. The CMakeLists.txt at the top of the repository is the one for
# your application, and has nothing of the tests.
cmake_minimum_required(VERSION 3.16)
project(clcd_tests LANGUAGES C)
enable_testing()

# Unity is vendored in test/unity. It is third party code, so it is built as its
# own target and is deliberately left out of this project's -Werror.
add_library(unity STATIC unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unity)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(CLCD_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wundef -Wformat -Wformat-security)
endif()

# clcd as the tests build it. The stub main.h stands in for your project's, and the
# osal in fake/ for the real one, which has its own tests. clcd has no settings, so
# one build covers it all. The test file has a HD44780 and the clock.
add_executable(test_clcd test_clcd.c ../src/clcd.c)
target_include_directories(test_clcd PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/stub
    ${CMAKE_CURRENT_SOURCE_DIR}/fake)
target_compile_features(test_clcd PRIVATE c_std_11)
target_compile_options(test_clcd PRIVATE ${CLCD_WARNINGS})
target_link_libraries(test_clcd PRIVATE unity)
add_test(NAME clcd COMMAND test_clcd)
