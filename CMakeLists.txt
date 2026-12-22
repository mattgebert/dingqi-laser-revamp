cmake_minimum_required(VERSION 3.16)
project(dingqi_laser VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "The serial host library currently supports Linux only")
endif()

add_library(dingqi_grbl host/grbl.cpp)
target_include_directories(dingqi_grbl PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(dingqi_grbl PUBLIC cxx_std_17)
target_compile_options(dingqi_grbl PRIVATE -Wall -Wextra -Wpedantic)

add_executable(dingqi-identify examples/identify.cpp)
target_link_libraries(dingqi-identify PRIVATE dingqi_grbl)
target_compile_options(dingqi-identify PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)
if(BUILD_TESTING)
  find_package(Threads REQUIRED)
  add_executable(grbl_test tests/grbl_test.cpp)
  target_link_libraries(grbl_test PRIVATE dingqi_grbl Threads::Threads)
  target_compile_options(grbl_test PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME grbl_serial_protocol COMMAND grbl_test)
  set_tests_properties(grbl_serial_protocol PROPERTIES TIMEOUT 20)
endif()

install(TARGETS dingqi_grbl EXPORT dingqiTargets)
install(DIRECTORY include/ DESTINATION include)
install(EXPORT dingqiTargets NAMESPACE dingqi:: DESTINATION lib/cmake/dingqi)
