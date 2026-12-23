cmake_minimum_required(VERSION 3.16)
project(dingqi_laser VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT WIN32)
  message(FATAL_ERROR "The serial host library supports Linux and Windows")
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core SerialPort)

function(dingqi_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive-)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

add_library(dingqi_grbl host/grbl.cpp host/flash.cpp)
target_include_directories(dingqi_grbl PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(dingqi_grbl PUBLIC cxx_std_17)
target_link_libraries(dingqi_grbl PRIVATE Qt6::Core Qt6::SerialPort)
dingqi_warnings(dingqi_grbl)

add_executable(dingqi-identify examples/identify.cpp)
target_link_libraries(dingqi-identify PRIVATE dingqi_grbl Qt6::Core)
dingqi_warnings(dingqi-identify)

add_executable(dingqi-flash examples/flash.cpp)
target_link_libraries(dingqi-flash PRIVATE dingqi_grbl Qt6::Core)
dingqi_warnings(dingqi-flash)

include(CTest)
if(BUILD_TESTING)
  add_executable(flash_test tests/flash_test.cpp)
  target_link_libraries(flash_test PRIVATE dingqi_grbl Qt6::Core)
  dingqi_warnings(flash_test)
  add_test(NAME nano_firmware_flash COMMAND flash_test)
  set_tests_properties(nano_firmware_flash PROPERTIES TIMEOUT 20)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Threads REQUIRED)
    add_executable(grbl_test tests/grbl_test.cpp)
    target_link_libraries(grbl_test PRIVATE dingqi_grbl Qt6::Core Threads::Threads)
    dingqi_warnings(grbl_test)
    add_test(NAME grbl_serial_protocol COMMAND grbl_test)
    set_tests_properties(grbl_serial_protocol PROPERTIES TIMEOUT 20)
  endif()
endif()

install(TARGETS dingqi_grbl EXPORT dingqiTargets)
install(DIRECTORY include/ DESTINATION include)
install(EXPORT dingqiTargets NAMESPACE dingqi:: DESTINATION lib/cmake/dingqi)
