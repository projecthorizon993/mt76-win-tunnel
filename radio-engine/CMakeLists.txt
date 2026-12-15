cmake_minimum_required(VERSION 3.20)
project(mt76_win_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mt76_core STATIC
  src/reg_transport.cpp
  src/firmware_loader.cpp
  src/mt76_device.cpp
)

target_include_directories(mt76_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/../driver/regproxy
)

if(MSVC)
  target_compile_options(mt76_core PRIVATE /W4 /permissive- /utf-8)
  target_link_libraries(mt76_core PUBLIC setupapi)
endif()

add_executable(mt76_win_engine src/main.cpp)
target_link_libraries(mt76_win_engine PRIVATE mt76_core)
if(MSVC)
  target_compile_options(mt76_win_engine PRIVATE /W4 /permissive- /utf-8)
endif()

enable_testing()
add_executable(test_mt76_engine tests/test_mt76_engine.cpp)
target_link_libraries(test_mt76_engine PRIVATE mt76_core)
if(MSVC)
  target_compile_options(test_mt76_engine PRIVATE /W4 /permissive- /utf-8)
endif()
add_test(NAME mt76_engine_tests COMMAND test_mt76_engine)
