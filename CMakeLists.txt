cmake_minimum_required(VERSION 3.16)
project(bounded_message_queue VERSION 0.1.0 LANGUAGES CXX)

option(BMQ_BUILD_TESTS "Build unit tests" ON)
option(BMQ_BUILD_EXAMPLES "Build examples" ON)
set(BMQ_SANITIZE "" CACHE STRING "Sanitizers to enable, e.g. thread or address,undefined")

set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Threads REQUIRED)

add_library(bmq INTERFACE)
add_library(bmq::bmq ALIAS bmq)
target_include_directories(bmq INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(bmq INTERFACE cxx_std_17)
target_link_libraries(bmq INTERFACE Threads::Threads)

if(BMQ_SANITIZE)
  add_compile_options(-fsanitize=${BMQ_SANITIZE} -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=${BMQ_SANITIZE})
endif()

if(BMQ_BUILD_EXAMPLES)
  add_executable(pipeline examples/pipeline.cpp)
  target_link_libraries(pipeline PRIVATE bmq::bmq)
  target_compile_options(pipeline PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(BMQ_BUILD_TESTS)
  include(FetchContent)
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0)
  FetchContent_MakeAvailable(googletest)
  enable_testing()
  include(GoogleTest)
  add_executable(bmq_tests tests/bounded_queue_test.cpp)
  target_link_libraries(bmq_tests PRIVATE bmq::bmq GTest::gtest_main)
  target_compile_options(bmq_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
  gtest_discover_tests(bmq_tests)
endif()
