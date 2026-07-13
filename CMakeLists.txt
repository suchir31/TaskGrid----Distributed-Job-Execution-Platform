cmake_minimum_required(VERSION 3.16)
project(taskgrid LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(taskgrid-scheduler src/scheduler.cpp src/http.cpp)
target_include_directories(taskgrid-scheduler PRIVATE include)
target_link_libraries(taskgrid-scheduler PRIVATE Threads::Threads)

add_executable(taskgrid-worker src/worker.cpp src/http.cpp)
target_include_directories(taskgrid-worker PRIVATE include)
target_link_libraries(taskgrid-worker PRIVATE Threads::Threads)

if(MSVC)
  target_compile_options(taskgrid-scheduler PRIVATE /W4)
  target_compile_options(taskgrid-worker PRIVATE /W4)
else()
  target_compile_options(taskgrid-scheduler PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_options(taskgrid-worker PRIVATE -Wall -Wextra -Wpedantic)
endif()
